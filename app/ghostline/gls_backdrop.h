/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 *
 * GHOSTLINE STATION perform-screen backdrop (v2.2): a dim, moving picture
 * behind the perform screen. Stored at 60x60 in 4 tones (900 bytes), shown at
 * 240x240 with smooth interpolation, tinted in the Ghostline colours, and
 * deformed by what the player does:
 *
 *   HAUNT     the picture undulates, melts and doubles (a ghost echo), violet
 *   OISEAUX   amber sparks flicker in the upper part
 *   STRUM     a scan line sweeps down, faster with a longer strum
 *   SPREAD    the picture stretches sideways (close, open, wide)
 *   percussion  the picture pulses on every beat
 *   a chord   the picture brightens while it sounds
 *
 * screen.c paints it wherever the perform screen paints its black background,
 * so text and the scope stay on top. Integer only, no image copy in RAM. */
#ifndef GLS_BACKDROP_H
#define GLS_BACKDROP_H
#include <stdint.h>
#include "gls_attr.h"

#define GLS_BACKDROP_N 60U            /* stored size */
#define GLS_BACKDROP_SIZE 240U        /* on screen */
#define GLS_BACKDROP_FRAME_MS 150U    /* animation step */

extern const uint8_t gls_backdrop_tones[GLS_BACKDROP_N * GLS_BACKDROP_N / 4];

struct gls_backdrop_in {
    uint32_t ms;        /* time */
    unsigned haunt;     /* 0..255 */
    unsigned birds;     /* 0..255 */
    unsigned strum;     /* 0..255 */
    unsigned spread;    /* 0 close, 1 open, 2 wide */
    unsigned beat;      /* 0..255: 255 on a percussion beat, decaying; 0 when stopped */
    unsigned sounding;  /* a chord sounds */
};

/* Once per animation step: palette, warps, sparks for this frame. */
void gls_backdrop_frame(const struct gls_backdrop_in *in);
/* The backdrop pixel at screen (x, y), RGB565. */
uint16_t gls_backdrop_pixel(unsigned x, unsigned y);

#endif
