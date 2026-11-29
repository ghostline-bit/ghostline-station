# Install Ghostline Station on your M-VAVE FM-1

Ghostline Station is a free, open-source firmware for the **M-VAVE FM-1**. It turns the FM-1 into a perform instrument where no wrong note is possible: seven chord keys, nine melody keys, Messiaen modes, gamelan tunings (pelog, slendro), HAUNT reverb, bird calls, and a generated world-percussion section (gamelan, taiko, kuku, tabla, samba, ritual) that follows your key, your chord and your tempo.

It is built on M-VAVE's official open firmware **fm1_open V14** (GPL-3.0). This is an unofficial community project: it is not made or supported by M-VAVE.

**Version:** 2.1 · **Price:** free · **License:** GPL-3.0 (source code included, see the end of this file)

---

## What you need

- An **M-VAVE FM-1**.
- A **USB cable that carries data**, not a charge-only cable. If the FM-1 is not detected, the cable is the first thing to change.
- A computer (Mac, Windows or Linux) with **Google Chrome** or **Microsoft Edge**. The installer uses Web MIDI, which Safari does not support.
- About 5 minutes.

## Before you start: back up

Installing the firmware can replace what is on the device. Back up anything you want to keep:

1. Open the installer page (see step 2 below) and go to **Projects & sounds**.
2. Export your **projects**, your **DX7 voice banks** (groups A to D, one at a time) and your **sample bank**.

Project files do not contain the sample audio, so back up the samples separately.

---

## Installation

### 1. Download

Skip this step if you use the online installer (step 2A). Otherwise, download **`FM1-Official-Open-Source.html`** from the [latest release](https://github.com/ghostline-bit/ghostline-station/releases/latest) of this repository (the **Releases** section, on the right of the GitHub page). That single file is the whole installer: it contains the firmware and the update tool.

### 2. Open the installer

The page has to be opened from `https://` or from `localhost`, so a plain double-click may not work. Use one of these two ways.

**A. Online (easiest).** Open **https://ghostline-bit.github.io/ghostline-station/** in Chrome or Edge. It is the same installer, served by GitHub. Skip step 1.

**B. From your computer.** Put the downloaded file in a folder, then open a terminal in that folder:

- **Mac:** open the Terminal app, type `cd ` (with a space), drag the folder into the window, press Enter, then run:
  ```
  python3 -m http.server 8765 --bind 127.0.0.1
  ```
- **Windows:** in the folder, click the address bar, type `cmd`, press Enter, then run:
  ```
  py -m http.server 8765 --bind 127.0.0.1
  ```
  If `py` is not found, install Python from python.org first.

Then open this address in Chrome or Edge:

```
http://127.0.0.1:8765/FM1-Official-Open-Source.html
```

Leave the terminal open until the update is finished. Close it afterwards; that stops the local server.

### 3. Connect the FM-1

1. Plug the FM-1 into the computer with the USB cable and switch it on.
2. **Quit any music software** that uses MIDI (Ableton Live, Logic, a DAW, another editor). It can keep the FM-1 busy.
3. In the page, open the **Device update** tab and click **Connect device**.
4. If the browser asks to allow MIDI or system-exclusive messages, click **Allow**.
5. The page should show the device name (for example `FM-1_8000014`) and **"FM1 connected. Ready to update"**.

### 4. Update

1. Tick **"I have backed up the sounds, projects and samples I want to keep"**.
2. Click **Start update**.
3. Wait. **Do not unplug the cable and do not switch off the FM-1** while it says *"Device operation in progress"*. The FM-1 restarts and the page checks the new version.
4. It is done when the page says **"Update complete. Your FM1 is ready to use"**.

### 5. First start

The FM-1 boots on the ghost picture and lands on the perform screen. On this first start, Ghostline sets up its tracks by itself:

| Track | Sound | Role |
|---|---|---|
| T1 | DX7, mono | Bass (chord roots) |
| T2 | DX7 | Chords |
| T3 | DX7 | Melody and harp |
| T4 | 808 | Percussion: drums |
| T5 | DX7 | Percussion: gongs, in key |
| T6 | DX7 | Percussion: metal (saron, kalimba, bowls), in key |
| T7, T8 | off | Their CPU and voices go to the other tracks |

Play a white key between F3 and E4: you should hear a chord.

---

## How to play

### Keys

| Keys | What they do |
|---|---|
| White F3 to E4 (7 keys) | The 7 chords of the current key and mode. The bass plays the root |
| White F4 to G5 (9 keys) | Melody: scale notes only. OCT- / OCT+ move the octave |
| F#3 / G#3 / A#3 | Hold for 7th / sus4 / add9 |
| C#4 | Flip the chord major/minor |
| D#4 | Hold for the next inversion up |
| F#4 | Harp: a sweep of the chord's notes |
| **G#4** | **Latch.** Chords, melody and harp keep sounding after you let go, like a sustain pedal. Up to 6 melody notes ring at once; they are released at the next chord. Press G#4 again to release everything |
| A#4 / C#5 | Key down / key up |
| D#5 / F#5 | Previous / next mode |

There are 15 modes: the 7 church modes and harmonic minor, Messiaen's modes 2 to 7, and the gamelan scales pelog and slendro.

### Knobs

| Control | Does |
|---|---|
| SELECT | Mode |
| ALGORITHM | DX7 algorithm of chords and melody (levels rebalanced so each one sounds) |
| PRESETS | DX7 voice of chords and melody |
| K1 to K4 | Depend on the layer below |

The four bars at the bottom of the screen show which layer K1 to K4 are on. Tap the same button again to go back to SON.

| Button | Layer | K1 | K2 | K3 | K4 |
|---|---|---|---|---|---|
| (default) | SON | HAUNT (cave reverb, delay, drift) | OISEAUX (Messiaen bird calls) | STRUM | SPREAD |
| GLO | NIVEAUX (levels) | Bass | Chords | Melody | Percussion |
| SEQ | PERCUSSION | Style | Density | Tempo | Variation |

### Percussion

- **PLAY** starts and stops the percussion. **HOME + PLAY** stops every note.
- Six styles: GAMELAN, TAIKO, TONNERRE, MACHINE, MARCHE, RITUEL. RITUEL uses Messiaen-style palindromic rhythms over cycles of different lengths.
- The gongs and metal follow your key, mode and chord, and never leave the mode.
- Tempo: K3 on the PERCUSSION layer, or tap it with **HOME + SEQ**.

### Shaping the notes

- Ghostline softens the DX7 voices so notes do not click when they start or stop.
- Press **ENV** to shape the chord track with ATTACK, DECAY, SUSTAIN and RELEASE. RELEASE goes from 0.1 to 2 seconds.
- **EDIT, FX, ENV, LFO and SCL** open the original DX7 and effect editors on the chord track.

### Recording in a DAW (Ableton Live and others)

- **Sync:** hold **HOME** and press **GLO** to open the connection page, then turn **K4 CLOCK** to **MIDI**. In your DAW, send MIDI clock to the FM-1 (in Ableton: Preferences, Link/Tempo/MIDI, turn **Sync** on for the FM-1 output). The percussion then follows the DAW's tempo. Turn K4 back to INT to play on its own.
- **Separate takes:** on the NIVEAUX layer (GLO), turn a level to 0 to mute a part. For example, record the percussion alone, then the voices alone, and line them up in your DAW.

---

## Optional extras (no firmware needed)

These files are in the repository, in `tools/ghostline/`. Load them in the installer page, under **Projects & sounds**, as DX7 banks:

- **`ghostline_film.syx`**: gamelan, Messiaen, haunted and tribal voices.
- **`ghostline_nature.syx`**: forest, rain, insects, birds, water.
- **`ghostline_algo_lab.syx`**: one voice per DX7 algorithm.

Ghostline's PRESETS knob plays voices 1 to 32 from the built-in bank. Voices 33 to 128 come from user banks B to D, so load these banks there.

---

## Troubleshooting

| Problem | Try |
|---|---|
| The page says to open it from HTTPS or localhost | Use method B in step 2 (the local address `http://127.0.0.1:8765/...`) |
| **Connect device** finds nothing | Use a data USB cable and another USB port; quit DAWs and MIDI apps; unplug and replug the FM-1; reload the page; make sure you are in Chrome or Edge |
| The browser never asked for MIDI permission | In the browser's site settings for the page, allow MIDI (and MIDI system-exclusive), then reload |
| The update stopped halfway | Keep the FM-1 plugged in and run the update again **with the same file**. If the device stays in update mode, use **Recovery & force update** in the Device update tab |
| No sound from the percussion | Press PLAY; check the PERCU level on the NIVEAUX layer (GLO) |
| "CPU GUARD" on the screen | Too many voices at once: lower the percussion density, use fewer held notes, or shorten RELEASE |
| A small click when changing chords with very long releases | The chord track has run out of voices and cuts an old note. Shorten RELEASE or play smaller chords |

## Going back to the original firmware

Open the installer page, go to **Device update**, open **Recovery & force update** and choose the original M-VAVE firmware (V15). Back up first: projects made with Ghostline may not load the same way on other firmware.

---

## Source code and license

Ghostline Station is free software under the **GNU GPL version 3**, with the FM1 SDK linking exception, the same license as fm1_open (see `LICENSE.md`). You may use it, share it, change it and redistribute it. If you share a modified version, you must also share its source code.

- The source code is in this repository: Ghostline lives in `app/ghostline/`, with tests in `tests/`.
- How to build it: see `GHOSTLINE.md` and `README.md`. Builds run automatically in GitHub Actions.
- The DX7 engine is M-VAVE's binary SDK, which M-VAVE allows to be redistributed for FM-1 devices. See `THIRD_PARTY.md` for its terms and for the third-party licenses.

## Disclaimer

This firmware is provided **as is, without any warranty**. Installing third-party firmware is at your own risk. Always back up first, and keep the FM-1 powered and connected during an update. M-VAVE and FM-1 are names of their owner; they are used here only to say which device this firmware is for.
