# Ghostline Station

Custom firmware layer for the M-VAVE FM-1, built on M-VAVE's official open firmware **fm1_open V14** (GPL-3.0).
You can't play a wrong note on it, and every step of every sequence stays in harmony with the others.

## Version 2: a perform instrument

There is no sequencer any more. The FM-1 boots on the ghost picture (fade in, fade out, any key skips it) and lands on one screen, made to be played:

```
 MESSIAEN 3                 KEY C      mode (gamelan modes in amber) and key
            E♭*                         the chord, large (dim once released)
  ∿∿∿∿∿∿∿∿∿∿∿∿∿∿∿∿∿∿∿∿∿∿∿∿∿∿∿∿∿         oscilloscope of the output
 ALG 05  GHOST VOX            033       algorithm, voice name, program
 HAUNT   OISEAUX   STRUM   SPREAD       what K1..K4 hold
```

Turn any control and its value fills the centre of the screen for 1.4 s; ALGO and PRESETS show the DX7 algorithm diagram for 2.2 s.

| Control | Perform screen |
|---|---|
| SELECT | Mode: the 7 church modes, Messiaen 2 to 7, pelog, slendro (starts on Messiaen 3) |
| ALGORITHM | DX7 algorithm of chords and melody, levels rebalanced so every algorithm sounds |
| PRESETS | DX7 voice of chords and melody (1 to 32 built in, 33 to 128 from the user banks) |
| K1 | HAUNT: cavern reverb, delay and slow drift, back to the dry sound at 0 |
| K2 | OISEAUX: Messiaen-style bird calls answer the melody keys, in the mode, an octave up (trills, cascades, repeated calls, arpeggios). Higher = more often and longer |
| K3 | STRUM, 0 to 150 ms |
| K4 | SPREAD: close, open, wide (starts wide) |
| OCT- / OCT+ | Melody octave |
| HOME | Project list (HOME again returns); HOME + PLAY still stops every note |
| EDIT, FX, ENV, LFO, SCL | The original DX7 and effect editors, on the chords track |

### Layers (v2.1)

The four knobs K1..K4 have three layers; the bars at the bottom show which one is active.

| Button | Layer | K1 | K2 | K3 | K4 |
|---|---|---|---|---|---|
| (default) | SON | HAUNT | OISEAUX | STRUM | SPREAD |
| GLO (tap again to go back) | NIVEAUX | bass level (T1) | chords level (T2) | melody level (T3) | percussion level (T4..T6) |
| SEQ (tap again to go back) | PERCUSSION | style | density | tempo | variation |

The MIX page (mute/solo tiles) no longer opens from the perform screen: a level at 0 mutes a voice, for example to record the percussion and the voices on separate takes in Ableton.

### Percussion mode (v2.1)

PLAY starts and stops a world-percussion ensemble (`app/ghostline/gls_perc.c`). There is no step editor: the patterns are generated from the style and the variation, and only the engine's hidden step clock plays them. They keep the device tempo (K3 on the percussion layer, or HOME + SEQ to tap), or the MIDI clock from Ableton when the clock source is set to MIDI.

| Style | Drums (T4, 808) | Gongs (T5, DX7 GONG AGENG) | Metal (T6, DX7) |
|---|---|---|---|
| GAMELAN | kendhang (low/high toms, rim) | gong ageng closes the 16-beat cycle, kenong and kempul on the chord, kethuk | SARON balungan landing on the chord; bonang anticipations and interlocking 16ths as density rises |
| TAIKO | don / doko / ka, rolls into the cycle | big gong every 4 bars | LOG DRUM |
| KUKU | bell, djembe, dundun, shaker (light swing) | soft gong at high density | KALIMBA ostinato |
| TABLA | teental theka (dha dhin dhin dha), tirakita into sam | drone on sa and pa | GENDER, a slow raga-like line |
| SAMBA | surdo, tamborim, ganza, agogo (light swing) | none | KALIMBA stabs |
| RITUEL | palindromes (Messiaen's non-retrogradable rhythms), 3-bar cycle against the 4-bar gong and the 2-bar bowls | gong, a strange answer | SINGINGBWL, palindromic |

The gong and metal parts follow the key, the mode (pelog and slendro tuning included) and the chord you hold, and never leave the mode (`tests/test_perc.c` checks every style, mode, key, chord, density and variation). The voices come from the FILM bank, built into the firmware (`gls_perc_voices.c`). Turning a knob back gives back the same groove.

REC does nothing: the sequencer pages, step editing and the lock's conform pass are compiled out (`GLS_SEQUENCER 0` in `gls_station.h`). The chord keyboard below is always on, so no key can play a wrong note. At the first perform frame, if the tracks are not laid out as T1..T3 DX7, T4 808, T5..T6 DX7, Ghostline sets up the bass / chords / melody / drums / gongs / metal layout (T7, T8 off).

The sampler bank for v2, **GHOSTLINE TEMPLE**, is synthesized by `tools/ghostline/temple_samples.c` (GONG AGENG, KEMPUL, SARON, BONANG, TEMPLE BOWL, TAIKO, DJEMBE, LOG DRUM; 14.7 s). Load the WAVs in the workbench (Projects & sounds, 8-slot sample bank).

## What it does

### 1. Chord keyboard (always on in v2)

| Keys | Role |
|---|---|
| White F3 to E4 (7 keys) | The 7 chords of the current key, I to vii. The bass root plays on T1 at the same time |
| White F4 to G5 (9 keys) | Melody: scale notes only, on T3 (7 degrees + octave + 9th). OCT-/OCT+ shift the octave |
| F#3 / G#3 / A#3 | Hold for 7th / sus4 / add9 |
| C#4 | Flip major/minor (borrowed chord, e.g. G instead of Gm in C minor) |
| D#4 | Hold for the next inversion up |
| F#4 | Harp: Omnichord sweep of the chord's tones on T3 |
| G#4 | Latch: the chord, melody and harp notes keep sounding after you let go (up to 6 melody notes ring; they are let go at the next chord, like a sustain pedal). Press again to release |
| A#4 / C#5 | Key down / key up |
| D#5 / F#5 | Previous / next mode |

**Soft notes (v2.1).** The DX7 voices on T1..T3 are softened when they load (setup, PRESETS, project load, power-on): the carriers' attack rate is capped at 85 and their release rate at 60, and oscillator key sync is on, so a note neither starts nor stops with a click. The gong and metal voices keep their strike and get the soft release. Inside that envelope, the ENV page (ATTACK / DECAY / SUSTAIN / RELEASE, 0.1 to 2 s release) shapes each track; `gls_soften_patch` in `gls_core.c`, tested in `tests/test_gls.c`.

Modes (15): major, minor, dorian, phrygian, lydian, mixolydian, harmonic minor; Messiaen's modes of limited transposition 2, 3, 4, 5, 6 and 7; and two Javanese gamelan scales, **pelog** and **slendro**.

- **Messiaen 4 to 7** have 6 to 10 notes. Chords are still stacked from the scale (degrees 1, 3, 5), so the denser modes give clusters, which is the point.
- **Gamelan, really retuned.** Pelog (about 0 120 270 540 670 785 950 cents) is played on the phrygian keys and slendro (five steps of about 240 cents) on C D F G Bb. In these two modes Ghostline sets the FM-1's per-track microtuning on T1 to T3 so the instrument sounds the gamelan intervals, following the key. Leaving the mode puts 12-TET back; a loaded project keeps its own tuning. The drums on T4 are never retuned.
- Slendro has 5 notes, so chord keys 6 and 7 play I and II again (voice leading places them), and the 9 melody keys cover nearly two octaves.

Knobs (overview page, keyboard mode on): **K1** voicing spread (close, open, wide), **K2** strum time (0 to 150 ms), **K3** brightness (filter on T2 and T3), **K4** Martenot vibrato depth on T3, **ALGO = HAUNT**.

**HAUNT** (0 to 100 %, shown on the notice line) pushes the scene into a haunted, cavernous space with the built-in effects only: reverb time to its longest, effect return and reverb sends up (bass less, to keep the low end clear), delay feedback up to about 0.57 and delay sends on chords and melody, plus a slow pitch drift (triangle LFO) on the DX7 chord and melody tracks. Everything is interpolated from the sound as it was when HAUNT left 0, and turning it back to 0 restores those exact settings. Loading a project resets HAUNT to 0 and keeps the project's own settings. Outside keyboard mode, ALGO keeps its normal job.

Built-in voice leading: each new chord picks the inversion that moves the fewest semitones from the last one. That makes C minor, i-VI-III-VII sound smooth, with one or two voices moving per change.

### 2. Harmony lock (HOME + ENV cycles FREE / SCALE / CHORD, default CHORD)

- **SCALE:** every note on T1, T2 and T3 is moved into the key.
- **CHORD:** T2 sets the harmony. On every beat (each 4th step) the bass plays the root of the chord in force at that step, and the melody plays a chord tone. Between beats, the bass stays on chord tones and the melody on scale tones.

The playback engine is a closed SDK library (`libfm1_engine.a`), so the lock covers every way a note can get into the sequencer:

- The panel keys. Even the normal chromatic keyboard is snapped while the lock is on.
- Step recording. After each take, the steps are conformed.
- Knob step editing. A note moves by scale degrees, not semitones.
- External MIDI on the T1 to T3 channels (DIN, USB, BLE). MIDI thru stays untouched.
- Key or mode changes. The whole pattern is re-conformed.
- Project loads. The key is detected first, then the minimum number of steps is moved.

Conforming is a normal edit, so HOME + SAVE (undo) reverts it.

### 3. The 4-track sequencer (`gls_four_track_setup()`)

| Track | Engine | Steps | Job |
|---|---|---|---|
| T1 BASS | DX7 mono | 64 | Chord roots, low register (E1 to D#2) |
| T2 CHORDS | DX7 poly | 64 | Sets the harmony |
| T3 MELODY | DX7 poly | 64 | Melody and harp, delayed sine vibrato |
| T4 PERC | 808 | 16 | Drums, tribal, gongs (unpitched, not locked) |
| T5 to T8 | OFF | | Engines released |

Optimizations:
- **Tracks 5 to 8 are set OFF.** Their engines are released, so CPU and voices go to the four tracks you use.
- **T1 to T3 all run 64 steps** (4 bars of 16ths), so step N of the bass, chords and melody always lines up. The drums loop every bar.
- **Chord shapes are reused.** The firmware stores chords in a 16-slot table of shapes. Voice leading favors shapes already in use, so a long session doesn't run out of slots: in tests, 400 random chords fit in 12 slots.
- **Light on the hardware.** No heap in the audio path, no floating point, all scale tables in flash. Measured with an x86 build, so treat these as estimates: about 11 KB of code and 704 bytes of RAM. Every stack frame is under 400 bytes, against the build's 2560-byte limit. The conform pass borrows about 6 KB temporarily, in the control task only.

### 4. Flash budget, boot screen and built-in voices

The FM-1 application area is fixed by `sdk/Package.cs` (453,921 bytes) and fm1_open V14 alone uses 453,576 of it, leaving 345 bytes. To make room for Ghostline:

- **Ghostline functions are optimised for size** (`GLS_SMALL`, clang `minsize`, the per-function equivalent of the `-Oz` used for the vendor UI files; `sdk/Build.ps1` is unchanged).
- **Only bank A of the V15 factory voices (programs 1 to 32) is built in.** It is the original compressed stream cut after voice 32 and decodes byte-identically to the first 4096 bytes of the full bank (`app/fm_factory.inc`, 2,723 bytes instead of 10,517). Programs 33 to 128 come from the user banks B to D: load GHOSTLINE FILM, NATURE and ALGO LAB there. An empty user bank falls back to bank A.
- **The 16 factory demo projects are left out** (`GLS_FACTORY_DEMOS 0` in `app/ghostline/gls_station.h`; the recipe code stays in `app/presets.c` behind it). The preset browser and the PRESETS knob use the user projects.
- **The boot screen** is the original one (bars, 1.2 s, skippable), titled GHOSTLINE STATION. The picture intro (`tools/ghostline/make_intro.swift`, `intro.png`) did not fit and is not compiled; it stays in the repository for a future layout with more room.

### 5. GHOSTLINE FILM, a 32-voice DX7 bank

`tools/ghostline/ghostline_film.syx` is a standard DX7 32-voice bank (4104 bytes). Load it in the workbench as a DX7 bank: it needs **no firmware update**, so it also works on stock firmware.

| | Voices |
|---|---|
| Gamelan | 1 SARON, 2 BONANG, 3 GENDER, 4 GONG AGENG, 5 KEMPUL, 6 SLENTHEM (detuned pairs for the *ombak* beating) |
| Messiaen | 7 CELESTA, 8 MESS ORGAN, 9 ONDES (Martenot vibrato), 10 OISEAUX, 11 TURANGALIL |
| Haunted / film | 12 DARK CHOIR, 13 HAUNT PAD, 14 DRONE LOW, 15 GHOST VOX, 16 GLASS HARM, 17 MUSIC BOX, 18 BOWED METL, 19 SINGINGBWL, 20 CATHEDRAL, 21 FILM STRGS, 22 LOW BRASS |
| Tribal | 23 TAIKO, 24 DJEMBE, 25 LOG DRUM, 26 KALIMBA, 27 DIDGERIDOO, 28 TRIBAL BAS, 29 SUB BOOM, 30 SHAKER, 31 RAIN STICK, 32 WIND |

The bank is generated by `tools/ghostline/film_bank.c`. Its audition build renders every voice through the FM-1 simulator's own DX7 engine (`web/synth`), writes one WAV per voice, and matches loudness to the median of the 128 V15 factory voices (sustained sounds by RMS, short hits by peak) by moving the carrier levels. The committed `.syx` is that level-matched output; the commands are at the top of the file.

Two more banks come from the same tool (`film_bank [film|lab|nature] out.syx [wav-dir]`):

- **GHOSTLINE NATURE** (`ghostline_nature.syx`): DEEP FORST, HUMID FRST, RAINFOREST, LIGHT RAIN, STORM, THUNDER, CREEK, WATERFALL, OCEAN SURF, WIND HIGH, LEAVES, NIGHT AIR, EARTH RMBL, CICADAS, CRICKETS, FROGS, TREE FROG, BEES, MOSQUITO, BIRD CHIRP, BIRD TRILL, SONGBIRD, OWL, DOVE COO, HAWK CRY, WOODPECKER, WHALE, DRIPS, CAVE DROP, BAMBOO, WIND CHIME, MIST PAD. Noise comes from OP6 in full self-feedback feeding several carriers (algorithm 22); square LFOs pulse insects and frogs, sample-and-hold LFOs scatter rain and leaves, pitch envelopes shape the calls. Hold the ambiences: they fade in over about 2 s.
- **GHOSTLINE ALGO LAB** (`ghostline_algo_lab.syx`): voice *n* uses algorithm *n*, all six operators play, with distinct ratios (four families: HARM, BELL, GLAS, DARK) and balanced levels, so the ALGO knob changes the sound on almost every position even on stock firmware. Measured with `GLS_ALGOSCAN=1` (no rebalance): ALGO LAB averages 25.2 of 31 other algorithms with a clearly different brightness and none near silent; the FILM bank, built for specific sounds, averages 10.6.

On Ghostline firmware, the ALGO knob and quick-edit K1 also **rebalance output levels** on every DX7 voice: operators that become carriers are raised to at least 82, ex-carriers are capped at 78 as modulators, switched-off operators stay off, and carriers follow the carrier count (about 10·log10 n dB). Returning to the voice's own algorithm restores its levels exactly; a level changed by hand becomes the new reference.

## Files

```
app/ghostline/gls_core.[ch]      harmony engine: scales, chords, voice leading, lock, key detection (pure C99)
app/ghostline/gls_station.[ch]   FM-1 layer: keyboard, knobs, lock triggers, MIDI filter, 4-track setup
patches/screen.c.patch           hooks: toggles, keyboard, knobs, notice line, scale step edits
patches/midi_router.c.patch      external MIDI quantize
patches/project.c.patch          key detection + lock after project load/import
tests/test_gls.c                 desktop tests for the engine
app/ghostline/gls_perform.inc    v2 perform screen (included by screen.c)
app/ghostline/gls_scope.h        oscilloscope tap on the audio output
app/ghostline/gls_intro.[ch]     boot picture: run-length rows, palette fade
tools/ghostline/make_intro.swift boot picture converter (writes gls_intro_image.c)
tools/ghostline/temple_samples.c GHOSTLINE TEMPLE sample bank generator
tests/test_intro.c               boot picture decoder tests
tests/test_modes.c               desktop tests for Messiaen 4-7, pelog, slendro
tools/ghostline/film_bank.c      GHOSTLINE FILM bank generator + audition renderer
tools/ghostline/ghostline_film.syx  FILM bank (32 DX7 voices)
tools/ghostline/ghostline_nature.syx  NATURE bank
tools/ghostline/ghostline_algo_lab.syx  ALGO LAB bank
tests/test_algo.c                ALGO rebalance tests (against the DX7 engine table)
```

## Build

1. Get the matching "Source + SDK" kit for V14 from the M-VAVE workbench (open.m-vave.com/fm1-workbench), or clone `github.com/m-vave/fm1_open`.
2. Copy `app/ghostline/` into its `app/` folder. The build compiles everything under `app/` automatically.
3. Apply the patches from the kit root: `patch -p1 < patches/screen.c.patch` (same for the other two).
4. Build on Windows with the JieLi toolchain 2.5.3, as the fm1_open README describes: `./sdk/Build.ps1 -FirmwareOnly -Toolchain 'C:\JL\pi32'`.
5. Back up your projects, voices and samples, then flash through the workbench.

Tests on any computer: `cc -std=c99 -Wall -Iapp/ghostline tests/test_gls.c app/ghostline/gls_core.c -o test && ./test`

## Status and things to check on the device

- The engine passes its tests on desktop. The firmware files compile cleanly against the real SDK headers, but this has **not been flashed or played on an FM-1 yet**.
- Check that HOME + SCL and HOME + ENV don't collide with a shortcut on some page.
- On a project that uses T4 for pitched notes, `gls_four_track_setup()` switches T4 to the 808 and clears T4's melodic steps. Run it on a fresh project. It isn't bound to a button yet: call it from an ACTIONS menu entry.
- Key, mode and lock level reset at power-on to C minor and CHORD. Loading a project detects its key, so it won't be forced into C minor.
- Licence: fm1_open is GPL-3.0, so a firmware you sell or distribute must ship with its full source.
