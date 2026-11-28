/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 *
 * GHOSTLINE STATION boot intro: the ghost picture with its title on the
 * 240x240 LCD, faded in, held, then faded to black before the perform screen.
 * Stored at 120x120 (every pixel shown 2x2) as a 16-colour palette image,
 * run-length coded per row: one byte per run, colour in the high nibble,
 * length - 1 in the low nibble. About 5 KB of flash. Fading only rescales the
 * 16 palette entries. Pure C99, no floating point, no RAM copy of the image.
 */
#ifndef GLS_INTRO_H
#define GLS_INTRO_H
#include <stdint.h>
#include "gls_attr.h"

#define GLS_INTRO_SIZE     240U   /* on screen */
#define GLS_INTRO_SCALE    2U
#define GLS_INTRO_STORED   (GLS_INTRO_SIZE / GLS_INTRO_SCALE)
#define GLS_INTRO_COLOURS  16U
#define GLS_INTRO_LEVELS   16U    /* full brightness */
#define GLS_INTRO_FADE_IN  500U   /* ms */
#define GLS_INTRO_HOLD_END 2400U  /* ms: start of the fade to black */
#define GLS_INTRO_MS       3200U  /* ms: black, the instrument takes over */

extern const uint16_t gls_intro_palette[GLS_INTRO_COLOURS];
extern const uint16_t gls_intro_rows[GLS_INTRO_STORED];   /* row start in gls_intro_rle */
extern const uint8_t gls_intro_rle[];

/* Brightness 0..GLS_INTRO_LEVELS for `elapsed` ms since power-on. */
unsigned gls_intro_level(uint32_t elapsed);
/* The image palette scaled to `level` (RGB565, native endian). */
void gls_intro_fade(uint16_t out[GLS_INTRO_COLOURS], unsigned level);
/* Decode screen columns [x0, x1) of screen row `y` into `dst` through `palette`. */
void gls_intro_row(uint16_t *dst, unsigned y, unsigned x0, unsigned x1,
                   const uint16_t palette[GLS_INTRO_COLOURS]);

#endif
