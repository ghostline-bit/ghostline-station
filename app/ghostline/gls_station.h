/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 *
 * GHOSTLINE STATION: firmware layer for the M-VAVE FM-1 (on fm1_open V14).
 *
 * 1. Chord keyboard, on at power-on: 7 chord keys, 9 melody keys, 11
 *    modifier keys. Every key is in key. You cannot play a wrong note.
 * 2. Harmony lock for external MIDI and the chromatic keyboard (HOME + SCL).
 * 3. Track layout (v2 has no sequencer: the tracks are played live):
 *      T1 BASS    DX7 mono  : chord roots, low, Wendy Carlos territory
 *      T2 CHORDS  DX7 poly  : defines the harmony for the other tracks
 *      T3 MELODY  DX7 poly  : scale melodies and the Omnichord harp
 *      T4 DRUMS   808       : percussion mode drums (gls_perc.h)
 *      T5 GONG    DX7       : percussion mode gongs, in key
 *      T6 METAL   DX7       : percussion mode saron / kalimba / bowls, in key
 *      T7..T8     OFF       : engines released, CPU and voices go to T1..T6
 *
 * The playback engine is a closed SDK library, so the lock works on every
 * way a note can enter the sequencer: panel keys, step recording, knob step
 * edits, external MIDI, project loads, and key/mode changes. A conform pass
 * fixes stored steps; it is undoable like any other edit.
 */
#ifndef GLS_STATION_H
#define GLS_STATION_H
#include <stddef.h>
#include <stdint.h>
#include "gls_core.h"

enum { GLS_T_BASS = 0, GLS_T_CHORDS = 1, GLS_T_MELODY = 2, GLS_T_PERC = 3, GLS_PITCHED = 3 };

/* Same contract as screen.c's post(): 1 queued, 0 queue full (retry). */
typedef int (*gls_post_fn)(uint8_t status, uint8_t data1, uint8_t data2, unsigned bytes);

void gls_station_init(gls_post_fn post);

/* ---- Keyboard (Gamma) mode: HOME + SCL toggles it --------------------- */
unsigned gls_keys_active(void);
int gls_keys_set_active(unsigned on);          /* off releases every note */
/* Replaces the normal keyboard loop while active. `keys` = fm1_controls.keys
 * (bit 0 = F3 ... bit 26 = G5), `octave` = panel octave, `knob` =
 * encoders[2..5] (K1..K4). Returns 1 when all MIDI was queued, 0 to retry. */
int gls_keys_poll(uint32_t keys, int octave, const int16_t knob[4], uint32_t now);
int gls_keys_release_all(void);

/* ---- Harmony lock: HOME + ENV cycles OFF / SCALE / CHORD ---------------- */
unsigned gls_lock_level(void);
void gls_lock_set(unsigned level);             /* conforms the project when raised */
void gls_lock_cycle(void);
/* Call every control poll (keyboard mode or not). Runs pending conform
 * passes: after a recording take ends, after key/mode/lock changes and after
 * a project load. Cheap when there is nothing to do. */
void gls_station_tick(uint32_t now);
/* Snap a live note for `track` (normal chromatic keyboard while locked). */
unsigned gls_lock_note(unsigned track, unsigned note);
/* Knob step edit: move a stored note by scale degrees instead of semitones. */
unsigned gls_lock_step(unsigned track, unsigned note, int delta);
/* External MIDI filter. Rewrites note on/off for the T1..T3 input channels
 * in place, remembering each held note so its note-off matches even if the
 * key changes meanwhile. Safe from the MIDI receive path: table lookups only. */
void gls_station_midi_filter(uint8_t *m, size_t n);
/* Hook from project.c after a project slot loads or imports: detects the
 * project's key, then conforms it if the lock is on. */
void gls_station_project_loaded(void);

/* ---- HAUNT: ALGO knob on the overview while keyboard mode is on ----------
 * 0..GLS_HAUNT_MAX. Raises reverb time/return/sends, delay feedback/sends and
 * a slow pitch drift on the DX7 chord and melody tracks, interpolated from
 * the sound as it was; turning back to 0 restores it. A project load resets
 * HAUNT to 0 and keeps the loaded project's own settings. */
#define GLS_HAUNT_MAX 16U
void gls_haunt_turn(int delta);
unsigned gls_haunt_level(void);

/* ---- ALGO rebalance: the ALGO knob and quick-edit K1 on DX7 tracks ---------
 * Changes the algorithm by `delta` and rebalances the six output levels so
 * every algorithm is audible (gls_algo_levels). Returning to the algorithm
 * the sound was made for restores its levels exactly. -1 if not a DX7 track. */
int gls_algo_turn(unsigned track, int delta);
/* Soft notes: gls_soften_patch on a loaded DX7 track (attack kept on T5..T6).
 * Run on setup, voice changes and project loads. */
void gls_soften(unsigned track);

/* Factory demo projects (app/presets.c): off, to fit the FM1 flash layout.
 * The preset browser and the PRESETS knob then use the user projects. */
#define GLS_FACTORY_DEMOS 0

/* ---- Perform screen (v2: no sequencer) --------------------------------------
 * Knobs on the perform screen: SELECT mode, ALGO algorithm (chords + melody),
 * PRESETS voice (chords + melody), K1 HAUNT, K2 BIRDS, K3 STRUM, K4 SPREAD. */
#define GLS_SEQUENCER 0
#define GLS_BIRDS_MAX 16U
int gls_mode_turn(int delta);                  /* 1 done, 0 retry */
int gls_voice_turn(int delta);
unsigned gls_birds_level(void);
unsigned gls_strum_level(void);                /* ms */
unsigned gls_spread_level(void);               /* 0 close, 1 open, 2 wide */
const char *gls_chord_text(void);              /* last chord symbol, "" before the first */
unsigned gls_chord_sounding(void);
unsigned gls_chord_degree(void);              /* degree 0..6 of the last chord */

/* ---- Key, mode and layout ------------------------------------------------ */
void gls_set_key(unsigned key, unsigned mode);
int gls_four_track_setup(void);                /* 0, or first firmware error */
const struct gls_state *gls_state_get(void);

#endif
