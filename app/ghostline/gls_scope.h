/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 *
 * GHOSTLINE STATION oscilloscope tap. The audio ISR writes every 8th frame of
 * the finished mix (L+R, top 8 bits) into a 256-byte ring; the perform screen
 * reads it from the control task and draws a triggered trace. One writer, one
 * reader, byte-sized samples: no lock is needed, a torn frame only shows a
 * glitch for one screen refresh. */
#ifndef GLS_SCOPE_H
#define GLS_SCOPE_H
#include <stdint.h>
#include "fm1_block.h"

#define GLS_SCOPE_LEN   256U
#define GLS_SCOPE_DECIM 8U
extern int8_t gls_scope_buf[GLS_SCOPE_LEN];
extern volatile uint32_t gls_scope_head;

/* `out`: FM1_BLOCK_FRAMES interleaved stereo Q23 samples. */
static inline __attribute__((always_inline)) void gls_scope_feed(const int32_t *out)
{
    uint32_t h = gls_scope_head;
    for (unsigned i = 0; i < FM1_BLOCK_FRAMES; i += GLS_SCOPE_DECIM)
        gls_scope_buf[h++ & (GLS_SCOPE_LEN - 1U)] = (int8_t)((out[2U * i] + out[2U * i + 1U]) >> 17);
    gls_scope_head = h;
}
#endif
