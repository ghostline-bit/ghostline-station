/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 * Desktop tests for the Ghostline Station boot intro.
 *   cc -std=c99 -Wall -Wextra -Iapp/ghostline tests/test_intro.c \
 *      app/ghostline/gls_intro.c app/ghostline/gls_intro_image.c -o test_intro && ./test_intro */
#include "gls_intro.h"
#include <stdio.h>

static int failures;
#define CHECK(c) do { if (!(c)) { ++failures; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

int main(void)
{
    /* Fade curve: black -> full -> hold -> black, never above full. */
    CHECK(gls_intro_level(0) == 0);
    CHECK(gls_intro_level(GLS_INTRO_FADE_IN) == GLS_INTRO_LEVELS);
    CHECK(gls_intro_level(1500) == GLS_INTRO_LEVELS);
    CHECK(gls_intro_level(GLS_INTRO_HOLD_END) == GLS_INTRO_LEVELS);
    CHECK(gls_intro_level(GLS_INTRO_MS - 1) <= 1);
    CHECK(gls_intro_level(GLS_INTRO_MS) == 0);
    CHECK(gls_intro_level(0xffffffffUL) == 0);
    unsigned prev = 0, ok_up = 1, ok_down = 1;
    for (uint32_t t = 0; t <= GLS_INTRO_MS; ++t) {
        unsigned l = gls_intro_level(t);
        if (l > GLS_INTRO_LEVELS) ok_up = 0;
        if (t <= GLS_INTRO_HOLD_END && l < prev) ok_up = 0;
        if (t > GLS_INTRO_HOLD_END && l > prev) ok_down = 0;
        prev = l;
    }
    CHECK(ok_up); CHECK(ok_down);

    /* Palette: full level is the image, level 0 is black. */
    uint16_t pal[GLS_INTRO_COLOURS];
    gls_intro_fade(pal, GLS_INTRO_LEVELS);
    for (unsigned i = 0; i < GLS_INTRO_COLOURS; ++i) CHECK(pal[i] == gls_intro_palette[i]);
    gls_intro_fade(pal, 0);
    for (unsigned i = 0; i < GLS_INTRO_COLOURS; ++i) CHECK(pal[i] == 0);
    gls_intro_fade(pal, 99);                        /* clamped */
    for (unsigned i = 0; i < GLS_INTRO_COLOURS; ++i) CHECK(pal[i] == gls_intro_palette[i]);

    /* Row decode: high nibble first, partial spans line up with full rows. */
    uint16_t ident[GLS_INTRO_COLOURS], full[GLS_INTRO_SIZE], part[GLS_INTRO_SIZE];
    for (unsigned i = 0; i < GLS_INTRO_COLOURS; ++i) ident[i] = (uint16_t)i;
    gls_intro_row(full, 0, 0, GLS_INTRO_SIZE, ident);
    /* Stored 120x120, shown 2x2: screen x 0,1 = stored pixel 0 (high
     * nibble), screen x 2,3 = stored pixel 1 (low nibble). */
    CHECK(full[0] == gls_intro_pixels[0] >> 4 && full[1] == full[0]);
    CHECK(full[2] == (gls_intro_pixels[0] & 15U) && full[3] == full[2]);
    {
        uint16_t odd[GLS_INTRO_SIZE];
        gls_intro_row(odd, 1, 0, GLS_INTRO_SIZE, ident);      /* row 1 repeats row 0 */
        for (unsigned x = 0; x < GLS_INTRO_SIZE; ++x) CHECK(odd[x] == full[x]);
        CHECK(sizeof gls_intro_pixels == GLS_INTRO_STORED * GLS_INTRO_STORED / 2U);
    }
    for (unsigned y = 0; y < GLS_INTRO_SIZE; y += 37) {
        gls_intro_row(full, y, 0, GLS_INTRO_SIZE, ident);
        gls_intro_row(part, y, 37, 203, ident);
        for (unsigned x = 37; x < 203; ++x) CHECK(part[x - 37] == full[x]);
    }
    part[0] = 0xbeef;
    gls_intro_row(part, GLS_INTRO_SIZE, 0, 10, ident);  /* out of range: untouched */
    CHECK(part[0] == 0xbeef);

    /* The picture is not blank and uses most of its palette. */
    unsigned used = 0, seen[GLS_INTRO_COLOURS] = {0};
    for (unsigned i = 0; i < sizeof gls_intro_pixels; ++i) { seen[gls_intro_pixels[i] >> 4] = 1; seen[gls_intro_pixels[i] & 15U] = 1; }
    for (unsigned i = 0; i < GLS_INTRO_COLOURS; ++i) used += seen[i];
    CHECK(used >= 12);
    printf("intro: %u of %u colours used, %u bytes of image\n", used, GLS_INTRO_COLOURS,
           (unsigned)(sizeof gls_intro_pixels + sizeof gls_intro_palette));

    if (failures) { printf("%d FAILURES\n", failures); return 1; }
    printf("ALL INTRO TESTS PASSED\n");
    return 0;
}
