# Installs the JieLi Windows toolchain non-interactively into $env:JL_HOME\pi32.
# 1. identify the installer type, 2. try matching silent switches,
# 3. fall back to extracting it with innoextract or 7-Zip.
$ErrorActionPreference = 'Stop'
$ver       = $env:JL_VERSION
$jlHome    = $env:JL_HOME
$url       = "https://jl-update.oss-cn-shenzhen.aliyuncs.com/$ver.exe"
$installer = Join-Path $jlHome "$ver.exe"
$target    = Join-Path $jlHome 'pi32'
$logDir    = Join-Path $env:GITHUB_WORKSPACE 'logs'
$log       = Join-Path $logDir 'jieli-install.log'
New-Item -ItemType Directory -Force $jlHome, $logDir | Out-Null
function Log($m) { Write-Host $m; Add-Content -LiteralPath $log -Value $m }

function Find-Pi32([string[]]$roots) {
    foreach ($r in $roots) {
        if (!(Test-Path -LiteralPath $r)) { continue }
        $hit = Get-ChildItem -LiteralPath $r -Recurse -Filter 'clang.exe' -File -ErrorAction SilentlyContinue |
            Where-Object { $_.Directory.Name -eq 'bin' -and $_.Directory.Parent.Name -eq 'pi32' } |
            Select-Object -First 1
        if ($hit) { return $hit.Directory.Parent.FullName }
    }
    return $null
}
$searchRoots = @($jlHome, 'C:\JL', "$env:ProgramFiles", "${env:ProgramFiles(x86)}", "$env:LOCALAPPDATA\Programs")

if (Test-Path -LiteralPath (Join-Path $target 'bin\clang.exe')) { Log "Toolchain $ver restored from cache: $target"; exit 0 }

# ---- Download ------------------------------------------------------------
if (!(Test-Path -LiteralPath $installer)) {
    Log "Downloading $url"
    & curl.exe --fail --location --retry 3 --retry-delay 5 --output $installer $url
    if ($LASTEXITCODE) { throw "Download failed ($LASTEXITCODE)" }
}
$size = (Get-Item -LiteralPath $installer).Length
Log ("Installer: {0:N0} bytes, SHA-256 {1}" -f $size, (Get-FileHash -LiteralPath $installer -Algorithm SHA256).Hash.ToLowerInvariant())

# ---- Identify the installer type ------------------------------------------
$fs = [IO.File]::OpenRead($installer)
try {
    $n = [Math]::Min($fs.Length, 32MB); $buf = New-Object byte[] $n
    [void]$fs.Read($buf, 0, $n)
} finally { $fs.Dispose() }
$head = [Text.Encoding]::ASCII.GetString($buf)
$info = (Get-Item -LiteralPath $installer).VersionInfo
Log "VersionInfo: product='$($info.ProductName)' company='$($info.CompanyName)' desc='$($info.FileDescription)' version='$($info.ProductVersion)'"
$type = 'unknown'
if     ($head -match 'Inno Setup')                          { $type = 'inno' }
elseif ($head -match 'Nullsoft|NullsoftInst')               { $type = 'nsis' }
elseif ($head -match 'InstallShield')                       { $type = 'installshield' }
elseif ($head -match 'WixBundle|WiX Toolset|\.wixburn')     { $type = 'wix' }
elseif ($head -match '7-Zip|7zS\.sfx|;!@Install@!UTF-8!')   { $type = '7zsfx' }
elseif ($head -match 'Advanced Installer')                  { $type = 'advanced' }
Log "Installer type: $type"
$sevenZip = Join-Path $env:ProgramFiles '7-Zip\7z.exe'
if (Test-Path -LiteralPath $sevenZip) {
    $listing = & $sevenZip l -slt $installer 2>&1 | Select-Object -First 40
    Log "7-Zip view:`n$($listing -join "`n")"
}

# ---- Silent install attempts -----------------------------------------------
$dir = $jlHome
$attempts = New-Object System.Collections.Generic.List[object]
function Add-Attempt([string[]]$a) { $attempts.Add($a) }
switch ($type) {
    'inno'          { Add-Attempt @('/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART', '/SP-', "/DIR=$dir", "/LOG=$logDir\inno-setup.log") }
    'nsis'          { Add-Attempt @('/S', "/D=$dir") }
    'installshield' { Add-Attempt @('/s', '/v"/qn"'); Add-Attempt @('/quiet', '/norestart') }
    'wix'           { Add-Attempt @('/quiet', '/norestart', '/log', "$logDir\wix.log") }
    'advanced'      { Add-Attempt @('/exenoui', '/qn') }
}
# Generic switches only when the type is unknown. A recognised installer gets
# its own switches once: retrying it with other switches cannot get past a
# dialog its script raises itself (JieLi 2.5.3 is Inno Setup 5.6.1 and its
# [Code] shows a MsgBox about CodeBlocks that /SUPPRESSMSGBOXES cannot
# suppress), so it falls through to extraction instead.
if ($type -eq 'unknown') {
    Add-Attempt @('/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART', '/SP-', "/DIR=$dir")
    Add-Attempt @('/S', "/D=$dir")
    Add-Attempt @('/quiet', '/norestart')
    Add-Attempt @('/silent')
}
function Stop-Tree([int]$id) {
    Get-CimInstance Win32_Process | Where-Object { $_.ParentProcessId -eq $id } | ForEach-Object { Stop-Tree $_.ProcessId }
    Stop-Process -Id $id -Force -ErrorAction SilentlyContinue
}
$found = $null
foreach ($args_ in $attempts) {
    $line = $args_ -join ' '
    Log "Trying: $ver.exe $line"
    $p = Start-Process -FilePath $installer -ArgumentList $args_ -PassThru
    if (!$p.WaitForExit(3 * 60 * 1000)) {
        Log '  still running after 3 min (waiting on a dialog): stopped'
        Stop-Tree $p.Id
        Start-Sleep -Seconds 3
    } else {
        Log "  exit code $($p.ExitCode)"
    }
    $innoLog = Join-Path $logDir 'inno-setup.log'
    if (Test-Path -LiteralPath $innoLog) {
        $box = Select-String -LiteralPath $innoLog -Pattern 'Message box' -SimpleMatch -Quiet
        if ($box) { Log '  the installer raised a message box of its own (see inno-setup.log)' }
    }
    # The files may be in place even when the installer hung at the end.
    $found = Find-Pi32 $searchRoots
    if ($found) { Log "  pi32 found at $found"; break }
}

# ---- Extraction fallback -----------------------------------------------------
if (!$found) {
    $extract = Join-Path $env:RUNNER_TEMP 'jieli-extract'
    if ($type -in @('inno', 'unknown')) {
        Log 'Silent install did not produce pi32; extracting with innoextract'
        choco install innoextract -y --no-progress | Out-Null
        New-Item -ItemType Directory -Force "$extract\inno" | Out-Null   # innoextract does not create it
        Log "  $(& innoextract.exe --version | Select-Object -First 1)"
        & innoextract.exe --silent --extract --output-dir "$extract\inno" $installer
        Log "  innoextract exit $LASTEXITCODE"
        $found = Find-Pi32 @("$extract\inno")
    }
    if (!$found) {
        Log 'Extracting with 7-Zip'
        & $sevenZip x -y "-o$extract\7z" $installer | Out-Null
        Log "  7z exit $LASTEXITCODE"
        $found = Find-Pi32 @("$extract\7z")
        if (!$found) {
            # Some installers carry the toolchain as a nested archive.
            foreach ($inner in Get-ChildItem -LiteralPath "$extract\7z" -Recurse -File -Include *.7z, *.zip, *.cab, *.exe, *.msi -ErrorAction SilentlyContinue | Sort-Object Length -Descending | Select-Object -First 5) {
                Log "  nested: $($inner.FullName) ($($inner.Length) bytes)"
                & $sevenZip x -y "-o$extract\nested\$($inner.BaseName)" $inner.FullName | Out-Null
            }
            $found = Find-Pi32 @("$extract\nested")
        }
    }
    if (!$found) {
        Log 'Extracted tree (top levels):'
        Get-ChildItem -LiteralPath $extract -Recurse -Depth 3 -ErrorAction SilentlyContinue | ForEach-Object { Log "  $($_.FullName)" }
        throw 'Could not obtain pi32\bin\clang.exe from the installer'
    }
}

# ---- Normalise to $env:JL_HOME\pi32 for the cache -------------------------------
if ([IO.Path]::GetFullPath($found).TrimEnd('\') -ne [IO.Path]::GetFullPath($target).TrimEnd('\')) {
    Log "Copying $found -> $target"
    Copy-Item -LiteralPath $found -Destination $target -Recurse -Force
}
Remove-Item -LiteralPath $installer -Force -ErrorAction SilentlyContinue   # keep the cache small
Log "Toolchain ready: $target"
