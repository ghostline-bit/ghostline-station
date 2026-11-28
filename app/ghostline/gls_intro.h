/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 *
 * GHOSTLINE STATION boot intro: a 240x240 picture with the title, faded in,
 * held, then faded to black before the instrument pages appear. The picture
 * is a 16-colour palette image in flash (4 bits per pixel, high nibble first);
 * fading only rescales the 16 palette entries, so each frame costs a palette
 * of 32 bytes and no image copy in RAM. Pure C99, no floating point.
 */
#ifndef GLS_INTRO_H
#define GLS_INTRO_H
#include <stdint.h>

#define GLS_INTRO_SIZE     240U
#define GLS_INTRO_COLOURS  16U
#define GLS_INTRO_LEVELS   16U    /* full brightness */
#define GLS_INTRO_FADE_IN  400U   /* ms */
#define GLS_INTRO_HOLD_END 2200U  /* ms: start of the fade to black */
#define GLS_INTRO_MS       3000U  /* ms: black, the instrument takes over */

extern const uint16_t gls_intro_palette[GLS_INTRO_COLOURS];
extern const uint8_t gls_intro_pixels[GLS_INTRO_SIZE * GLS_INTRO_SIZE / 2U];

/* Brightness 0..GLS_INTRO_LEVELS for `elapsed` ms since power-on. */
unsigned gls_intro_level(uint32_t elapsed);
/* The image palette scaled to `level` (RGB565, native endian). */
void gls_intro_fade(uint16_t out[GLS_INTRO_COLOURS], unsigned level);
/* Decode columns [x0, x1) of image row `y` into `dst` through `palette`. */
void gls_intro_row(uint16_t *dst, unsigned y, unsigned x0, unsigned x1,
                   const uint16_t palette[GLS_INTRO_COLOURS]);

#endif
