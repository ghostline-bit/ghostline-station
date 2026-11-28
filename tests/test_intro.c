/* Ghostline boot intro: the RLE rows decode to exactly 240 pixels each, any
 * column window matches the full row, and the fade reaches black and full.
 *   cc -std=c99 -Wall -Wextra -Iapp/ghostline tests/test_intro.c app/ghostline/gls_intro.c app/ghostline/gls_intro_image.c
 * With an argument, also writes the decoded picture as a PPM. */
#include "gls_intro.h"
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

int main(int argc, char **argv)
{
    static uint16_t full[240][240];
    uint16_t pal[16];
    gls_intro_fade(pal, GLS_INTRO_LEVELS);
    for (unsigned i = 0; i < 16; ++i) CHECK(pal[i] == gls_intro_palette[i]);
    for (unsigned y = 0; y < 240; ++y) {
        /* runs of a stored row must add up to 120 pixels */
        const uint8_t *r = gls_intro_rle + gls_intro_rows[y / 2];
        unsigned n = 0;
        while (n < 120) n += (*r++ & 15U) + 1U;
        CHECK(n == 120);
        uint16_t row[241];
        row[240] = 0xbeef;
        gls_intro_row(row, y, 0, 240, pal);
        CHECK(row[240] == 0xbeef);
        memcpy(full[y], row, sizeof full[y]);
        for (unsigned x0 = 0; x0 < 240; x0 += 37) {
            uint16_t part[240];
            unsigned x1 = x0 + 53 > 240 ? 240 : x0 + 53;
            gls_intro_row(part, y, x0, x1, pal);
            CHECK(!memcmp(part, row + x0, (x1 - x0) * 2));
        }
    }
    CHECK(gls_intro_level(0) == 0);
    CHECK(gls_intro_level(GLS_INTRO_FADE_IN) == GLS_INTRO_LEVELS);
    CHECK(gls_intro_level(GLS_INTRO_MS) == 0);
    gls_intro_fade(pal, 0);
    for (unsigned i = 0; i < 16; ++i) CHECK(pal[i] == 0);
    if (argc > 1) {
        FILE *f = fopen(argv[1], "wb");
        fprintf(f, "P6 240 240 255\n");
        for (unsigned y = 0; y < 240; ++y) for (unsigned x = 0; x < 240; ++x) {
            unsigned c = full[y][x];
            unsigned char p[3] = {(unsigned char)((c >> 11) * 255 / 31), (unsigned char)(((c >> 5) & 63) * 255 / 63), (unsigned char)((c & 31) * 255 / 31)};
            fwrite(p, 1, 3, f);
        }
        fclose(f);
    }
    if (fails) { printf("%d FAILURES\n", fails); return 1; }
    printf("ALL TESTS PASSED\n");
    return 0;
}
