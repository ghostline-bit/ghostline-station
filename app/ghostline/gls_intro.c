/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
#include "gls_intro.h"

GLS_SMALL unsigned gls_intro_level(uint32_t elapsed)
{
    if (elapsed >= GLS_INTRO_MS) return 0;
    if (elapsed < GLS_INTRO_FADE_IN)
        return (unsigned)(elapsed * GLS_INTRO_LEVELS / GLS_INTRO_FADE_IN);
    if (elapsed < GLS_INTRO_HOLD_END) return GLS_INTRO_LEVELS;
    return (unsigned)((GLS_INTRO_MS - elapsed) * GLS_INTRO_LEVELS / (GLS_INTRO_MS - GLS_INTRO_HOLD_END));
}

GLS_SMALL void gls_intro_fade(uint16_t out[GLS_INTRO_COLOURS], unsigned level)
{
    if (level > GLS_INTRO_LEVELS) level = GLS_INTRO_LEVELS;
    for (unsigned i = 0; i < GLS_INTRO_COLOURS; ++i) {
        unsigned c = gls_intro_palette[i];
        unsigned r = ((c >> 11) & 31U) * level / GLS_INTRO_LEVELS;
        unsigned g = ((c >> 5) & 63U) * level / GLS_INTRO_LEVELS;
        unsigned b = (c & 31U) * level / GLS_INTRO_LEVELS;
        out[i] = (uint16_t)((r << 11) | (g << 5) | b);
    }
}

GLS_SMALL void gls_intro_row(uint16_t *dst, unsigned y, unsigned x0, unsigned x1,
                   const uint16_t palette[GLS_INTRO_COLOURS])
{
    if (y >= GLS_INTRO_SIZE) return;
    if (x1 > GLS_INTRO_SIZE) x1 = GLS_INTRO_SIZE;
    const uint8_t *run = gls_intro_rle + gls_intro_rows[y / GLS_INTRO_SCALE];
    /* Screen x of the current run start, end; runs cover the row exactly. */
    for (unsigned start = 0; start < x1; ++run) {
        unsigned end = start + ((*run & 15U) + 1U) * GLS_INTRO_SCALE;
        uint16_t colour = palette[*run >> 4];
        for (unsigned x = start < x0 ? x0 : start; x < end && x < x1; ++x) *dst++ = colour;
        start = end;
    }
}
