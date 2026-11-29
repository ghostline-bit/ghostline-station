/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 *
 * GHOSTLINE PERCUSSION (v2.1): a world-percussion ensemble that plays with
 * you. There is no step editor: the patterns are generated, and only the
 * engine's hidden step clock plays them, so they keep the device tempo (or
 * the MIDI clock from Ableton) exactly.
 *
 *   T4 DRUMS  808     kendhang, taiko, djembe, tabla, samba drums
 *   T5 GONG   DX7     gong ageng, kempul, kenong; drones
 *   T6 METAL  DX7     saron / log drum / kalimba / gender / singing bowl
 *
 * The gong and metal parts follow the key, the mode (with pelog and slendro
 * tuning) and the chord you hold: they never play a note outside the mode.
 * PLAY starts and stops it. */
#ifndef GLS_PERC_H
#define GLS_PERC_H
#include <stdint.h>

enum { GLS_T_DRUMS = 3, GLS_T_GONG = 4, GLS_T_METAL = 5 };
enum { GLS_PERC_STYLES = 6, GLS_PERC_DENSITY_MAX = 8, GLS_PERC_VARIATIONS = 16 };
enum { GLS_V_GONG, GLS_V_SARON, GLS_V_LOG, GLS_V_KALIMBA, GLS_V_GENDER, GLS_V_BOWL, GLS_PERC_VOICES };
extern const uint8_t gls_perc_voices[GLS_PERC_VOICES][128];

const char *gls_perc_style_name(unsigned style);
unsigned gls_perc_style(void);
unsigned gls_perc_density(void);
unsigned gls_perc_variation(void);
/* K1 style, K2 density, K3 tempo, K4 variation. */
void gls_perc_knob(unsigned knob, int delta);
/* Writes the patterns and returns the MIDI realtime byte to post: 0xfa
 * (start) when stopped, 0xfc (stop) when playing. Safe to call again when
 * the post has to be retried. */
unsigned gls_perc_play(void);
unsigned gls_perc_playing(void);
/* Every control poll: rewrites the pitched parts when key, mode or the held
 * chord changed. Cheap when nothing changed. */
void gls_perc_tick(void);
/* Tracks 5 and 6 as DX7 with the gong and style voices. 0 or an error. */
int gls_perc_setup(void);

/* Levels: K1 bass, K2 chords, K3 melody, K4 percussion (T4..T6). 0..127. */
void gls_level_turn(unsigned knob, int delta);
unsigned gls_level(unsigned knob);

#endif
