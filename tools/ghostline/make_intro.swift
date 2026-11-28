// SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
// Builds the Ghostline Station boot image for the FM-1 (240x240 LCD).
//
//   swift tools/ghostline/make_intro.swift <image> <bpp 4|8> <out.c> [preview.png]
//
// Crops the picture to a square, scales it to 240x240, darkens the bottom and
// sets the title, then reduces it to a 16- or 256-colour palette (median cut,
// Floyd-Steinberg dither) stored as packed indices in flash. The firmware
// decodes it band by band and fades it through the palette.
import AppKit
import CoreGraphics
import Foundation

let args = CommandLine.arguments
guard args.count >= 4, let bpp = Int(args[2]), bpp == 4 || bpp == 8 else {
    FileHandle.standardError.write("usage: make_intro.swift <image> <4|8> <out.c> [preview.png]\n".data(using: .utf8)!)
    exit(2)
}
let N = 240
guard let src = NSImage(contentsOfFile: args[1]),
      let cg = src.cgImage(forProposedRect: nil, context: nil, hints: nil) else { fatalError("cannot read \(args[1])") }

// ---- Compose at 240x240 ------------------------------------------------------
let space = CGColorSpace(name: CGColorSpace.sRGB)!
let ctx = CGContext(data: nil, width: N, height: N, bitsPerComponent: 8, bytesPerRow: N * 4,
                    space: space, bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
ctx.interpolationQuality = .high
let side = min(cg.width, cg.height)
// Keep the top of the picture (hat) and centre horizontally.
let crop = cg.cropping(to: CGRect(x: (cg.width - side) / 2, y: 0, width: side, height: side))!
ctx.draw(crop, in: CGRect(x: 0, y: 0, width: N, height: N))

// Bottom shade so the title reads over the jacket.
let shade = CGGradient(colorsSpace: space, colors: [
    CGColor(srgbRed: 0.03, green: 0.03, blue: 0.10, alpha: 0.0),
    CGColor(srgbRed: 0.03, green: 0.03, blue: 0.10, alpha: 0.88)] as CFArray, locations: [0, 1])!
ctx.drawLinearGradient(shade, start: CGPoint(x: 0, y: 92), end: CGPoint(x: 0, y: 18), options: [.drawsAfterEndLocation])

func draw(_ s: String, font: NSFont, color: NSColor, kern: CGFloat, baseline: CGFloat) {
    let attr = NSAttributedString(string: s, attributes: [.font: font, .foregroundColor: color, .kern: kern])
    let line = CTLineCreateWithAttributedString(attr)
    let w = CTLineGetTypographicBounds(line, nil, nil, nil) - Double(kern)
    ctx.saveGState()
    ctx.setShadow(offset: CGSize(width: 0, height: -1), blur: 3, color: CGColor(gray: 0, alpha: 0.9))
    ctx.textPosition = CGPoint(x: (CGFloat(N) - CGFloat(w)) / 2, y: baseline)
    CTLineDraw(line, ctx)
    ctx.restoreGState()
}
func font(_ names: [String], _ size: CGFloat) -> NSFont {
    for n in names { if let f = NSFont(name: n, size: size) { return f } }
    return NSFont.boldSystemFont(ofSize: size)
}
draw("GHOSTLINE", font: font(["AvenirNextCondensed-Heavy", "Futura-CondensedExtraBold", "Futura-Bold"], 38),
     color: NSColor(srgbRed: 0.96, green: 0.93, blue: 0.86, alpha: 1), kern: 2.5, baseline: 34)
draw("STATION", font: font(["AvenirNextCondensed-DemiBold", "Futura-Medium"], 15),
     color: NSColor(srgbRed: 0.86, green: 0.72, blue: 0.86, alpha: 1), kern: 9, baseline: 14)

let raw = ctx.data!.bindMemory(to: UInt8.self, capacity: N * N * 4)
var px = [[Double]](repeating: [0, 0, 0], count: N * N)
for i in 0..<(N * N) { px[i] = [Double(raw[i * 4]), Double(raw[i * 4 + 1]), Double(raw[i * 4 + 2])] }

// Quantised at 120x120 (2x2 averages, GLS_INTRO_SCALE 2); the firmware doubles
// each pixel. INTRO_HALF=0 keeps 240x240 (needs GLS_INTRO_SCALE 1). INTRO_DITHER: error-diffusion strength, 0 (none, best for RLE) .. 1.
let env = ProcessInfo.processInfo.environment
let S = env["INTRO_HALF"] == "0" ? 1 : 2, G = N / S   // firmware expects 2 (GLS_INTRO_SCALE)
let ditherAmount = Double(env["INTRO_DITHER"] ?? "0") ?? 0   // no dither: long runs, smaller flash
if S == 2 {
    var small = [[Double]](repeating: [0, 0, 0], count: G * G)
    for y in 0..<G { for x in 0..<G { for c in 0..<3 {
        small[y * G + x][c] = (px[(2 * y) * N + 2 * x][c] + px[(2 * y) * N + 2 * x + 1][c] + px[(2 * y + 1) * N + 2 * x][c] + px[(2 * y + 1) * N + 2 * x + 1][c]) / 4
    } } }
    px = small
}

// ---- Median-cut palette ------------------------------------------------------
let colours = 1 << bpp
var boxes: [[Int]] = [Array(0..<(G * G))]
func range(_ b: [Int], _ c: Int) -> Double {
    var lo = 255.0, hi = 0.0
    for i in b { lo = min(lo, px[i][c]); hi = max(hi, px[i][c]) }
    return hi - lo
}
while boxes.count < colours {
    // Split the box with the largest (range x population) on its widest channel.
    var best = -1, bestScore = -1.0, bestC = 0
    for (k, b) in boxes.enumerated() where b.count > 1 {
        let r = (0..<3).map { range(b, $0) }
        let c = r.firstIndex(of: r.max()!)!
        let score = r[c] * Double(b.count).squareRoot()
        if score > bestScore { bestScore = score; best = k; bestC = c }
    }
    if best < 0 { break }
    let b = boxes[best].sorted { px[$0][bestC] < px[$1][bestC] }
    boxes[best] = Array(b[..<(b.count / 2)])
    boxes.append(Array(b[(b.count / 2)...]))
}
var palette: [[Double]] = boxes.map { b in
    var s = [0.0, 0.0, 0.0]
    for i in b { for c in 0..<3 { s[c] += px[i][c] } }
    return s.map { $0 / Double(b.count) }
}
// A few k-means passes tighten the palette.
for _ in 0..<6 {
    var sum = [[Double]](repeating: [0, 0, 0], count: palette.count), n = [Int](repeating: 0, count: palette.count)
    for p in px {
        var bi = 0, bd = Double.infinity
        for (k, q) in palette.enumerated() {
            let d = (p[0]-q[0])*(p[0]-q[0])*0.30 + (p[1]-q[1])*(p[1]-q[1])*0.59 + (p[2]-q[2])*(p[2]-q[2])*0.11
            if d < bd { bd = d; bi = k }
        }
        for c in 0..<3 { sum[bi][c] += p[c] }; n[bi] += 1
    }
    for k in 0..<palette.count where n[k] > 0 { palette[k] = sum[k].map { $0 / Double(n[k]) } }
}
while palette.count < colours { palette.append([0, 0, 0]) }

// ---- Dither to indices ---------------------------------------------------------
var work = px, index = [Int](repeating: 0, count: G * G)
for y in 0..<G {
    for x in 0..<G {
        let i = y * G + x, p = work[i].map { min(255, max(0, $0)) }
        var bi = 0, bd = Double.infinity
        for (k, q) in palette.enumerated() {
            let d = (p[0]-q[0])*(p[0]-q[0])*0.30 + (p[1]-q[1])*(p[1]-q[1])*0.59 + (p[2]-q[2])*(p[2]-q[2])*0.11
            if d < bd { bd = d; bi = k }
        }
        index[i] = bi
        // Lighter dither (x0.75) keeps the flat painted areas calm.
        let e = (0..<3).map { (p[$0] - palette[bi][$0]) * ditherAmount }
        func push(_ dx: Int, _ dy: Int, _ w: Double) {
            let xx = x + dx, yy = y + dy
            if xx >= 0 && xx < G && yy < G { for c in 0..<3 { work[yy * G + xx][c] += e[c] * w } }
        }
        push(1, 0, 7/16); push(-1, 1, 3/16); push(0, 1, 5/16); push(1, 1, 1/16)
    }
}

// ---- Emit C: per-row run-length code, one byte per run (colour << 4 | length - 1) ----
func rgb565(_ p: [Double]) -> Int {
    let r = Int(min(255, max(0, p[0].rounded()))), g = Int(min(255, max(0, p[1].rounded()))), b = Int(min(255, max(0, p[2].rounded())))
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
}
precondition(bpp == 4, "the firmware decoder reads 16-colour runs")
var rle: [UInt8] = [], rows: [Int] = []
for y in 0..<G {
    rows.append(rle.count)
    var x = 0
    while x < G {
        var n = 1
        while x + n < G && n < 16 && index[y * G + x + n] == index[y * G + x] { n += 1 }
        rle.append(UInt8(index[y * G + x] << 4 | (n - 1)))
        x += n
    }
}
var out = """
/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 * GENERATED by tools/ghostline/make_intro.swift: do not edit.
 * Ghostline Station boot image, \(G)x\(G) stored, shown at \(N)x\(N), \(colours) colours, run-length coded rows. */
#include "gls_intro.h"

const uint16_t gls_intro_palette[\(colours)] = {

"""
for (k, p) in palette.enumerated() { out += String(format: "0x%04x,%@", rgb565(p), k % 8 == 7 ? "\n" : " ") }
out += "};\n\nconst uint16_t gls_intro_rows[\(G)] = {\n"
for (k, r) in rows.enumerated() { out += String(format: "%d,%@", r, k % 16 == 15 ? "\n" : "") }
out += "};\n\nconst uint8_t gls_intro_rle[\(rle.count)] = {\n"
for (k, b) in rle.enumerated() { out += String(format: "%d,%@", b, k % 24 == 23 ? "\n" : "") }
out += "};\n"
try! out.write(toFile: args[3], atomically: true, encoding: .utf8)
print("wrote \(args[3]): \(rle.count + G * 2 + colours * 2) bytes of flash")

// ---- Preview of what the LCD will show (palette rounded to RGB565) -------------
if args.count >= 5 {
    let rep = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: N, pixelsHigh: N, bitsPerSample: 8, samplesPerPixel: 3,
                               hasAlpha: false, isPlanar: false, colorSpaceName: .deviceRGB, bytesPerRow: N * 3, bitsPerPixel: 24)!
    let d = rep.bitmapData!
    for i in 0..<(N * N) {
        let v = rgb565(palette[index[((i / N) / S) * G + (i % N) / S]])
        d[i * 3] = UInt8(((v >> 11) & 31) * 255 / 31); d[i * 3 + 1] = UInt8(((v >> 5) & 63) * 255 / 63); d[i * 3 + 2] = UInt8((v & 31) * 255 / 31)
    }
    try! rep.representation(using: .png, properties: [:])!.write(to: URL(fileURLWithPath: args[4]))
    print("preview \(args[4])")
}

