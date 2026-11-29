/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
#include "gls_backdrop.h"

/* Source coordinates are in 1/16 of a stored pixel; a stored pixel is 4 screen
 * pixels, so one screen pixel is 4 units. */
#define UNITS ((int)GLS_BACKDROP_N * 16)

static uint16_t palette[16];
static int8_t row_shift[GLS_BACKDROP_SIZE];   /* sideways warp per screen row, units */
static int8_t col_shift[GLS_BACKDROP_SIZE];   /* melt per screen column, units */
static int zoom = 256, echo_dx, echo_dy, echo;
static unsigned scan_y = 999, scan_h, scan_gain, spark_thr, spark_t;
static uint16_t spark;

/* Triangle wave, period 256, -64..63. */
static int tri(int x)
{
    x &= 255;
    return (x < 128 ? x : 255 - x) - 64;
}

static unsigned rgb(unsigned r, unsigned g, unsigned b)
{
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3);
}

static unsigned lerp(unsigned a, unsigned b, unsigned t /* 0..256 */)
{
    return (a * (256U - t) + b * t) >> 8;
}

GLS_SMALL void gls_backdrop_frame(const struct gls_backdrop_in *in)
{
    const int t = (int)(in->ms & 0x3fffffffU), h = (int)in->haunt;

    /* Light: a slow breath, brighter while a chord sounds and on each beat. */
    unsigned light = 150U + (unsigned)(tri(t / 24) + 64) / 2U + (in->sounding ? 34U : 0U) + in->beat * 70U / 255U + (unsigned)h / 6U;
    if (light > 256U) light = 256U;
    /* Four tints: black, a violet shadow, the ghost green, pale bone. HAUNT
     * pulls the shadows and the middle towards violet. Kept dim (at most
     * about a third of full brightness) so the perform screen reads on top. */
    static const uint8_t calm[4][3] = {{0, 0, 0}, {26, 14, 52}, {44, 104, 70}, {104, 116, 96}};
    static const uint8_t haunted[4][3] = {{4, 0, 10}, {64, 22, 102}, {84, 48, 120}, {112, 92, 132}};
    for (unsigned i = 0; i < 16; ++i) {
        unsigned k = i / 5U, f = (i % 5U) * 256U / 5U, c[3];
        if (k > 2) { k = 2; f = 256; }
        for (unsigned j = 0; j < 3; ++j) {
            unsigned a = lerp(calm[k][j], haunted[k][j], (unsigned)h);
            unsigned b = lerp(calm[k + 1][j], haunted[k + 1][j], (unsigned)h);
            c[j] = lerp(a, b, f) * light >> 8;
        }
        palette[i] = (uint16_t)rgb(c[0], c[1], c[2]);
    }

    /* Warps: always a little drift; HAUNT makes it undulate and melt. */
    const int amp = 6 + h * 40 / 255, melt = 5 + h * 22 / 255;
    for (int y = 0; y < (int)GLS_BACKDROP_SIZE; ++y)
        row_shift[y] = (int8_t)((tri(y * 2 + t / 28) * amp + tri(y * 9 - t / 11) * (amp / 3)) / 64);
    for (int x = 0; x < (int)GLS_BACKDROP_SIZE; ++x)
        col_shift[x] = (int8_t)((tri(x * 3 + t / 37) * melt + tri(x * 13 + t / 17) * (melt / 4)) / 64);

    /* HAUNT above a quarter: a ghost echo of the picture, drifting. */
    echo = h > 64 ? (h - 64) * 256 / 191 : 0;
    echo_dx = 40 + tri(t / 40) / 2;
    echo_dy = -24 + tri(t / 53) / 3;

    /* SPREAD stretches sideways; it also breathes a little. */
    zoom = (in->spread >= 2 ? 176 : in->spread == 1 ? 214 : 250) + tri(t / 60) / 8;

    /* STRUM: a scan line sweeping down, faster and brighter with more strum. */
    if (in->strum) {
        unsigned speed = 30U + in->strum;                 /* screen rows a second */
        scan_y = (unsigned)((uint32_t)in->ms * speed / 1000U % 300U);
        scan_h = 2U + in->strum / 50U;
        scan_gain = 8U + in->strum / 16U;
    } else scan_y = 999;

    /* OISEAUX: amber sparks in the upper two thirds. */
    spark_thr = in->birds * 48U / 255U;
    spark_t = (unsigned)(in->ms / 110U);
    spark = (uint16_t)rgb(150 * light >> 8, 92 * light >> 8, 16);
}

GLS_SMALL static unsigned tone(int x, int y)
{
    x %= (int)GLS_BACKDROP_N; if (x < 0) x += GLS_BACKDROP_N;            /* wraps sideways */
    y = y < 0 ? 0 : y >= (int)GLS_BACKDROP_N ? (int)GLS_BACKDROP_N - 1 : y;
    unsigned i = (unsigned)y * GLS_BACKDROP_N + (unsigned)x;
    return (gls_backdrop_tones[i >> 2] >> (6U - 2U * (i & 3U))) & 3U;
}

/* Bilinear, 0..48. */
GLS_SMALL static unsigned sample(int sx, int sy)
{
    int x = sx >> 4, y = sy >> 4;
    unsigned fx = (unsigned)sx & 15U, fy = (unsigned)sy & 15U;
    unsigned a = tone(x, y), b = tone(x + 1, y), c = tone(x, y + 1), d = tone(x + 1, y + 1);
    unsigned top = a * (16U - fx) + b * fx, bottom = c * (16U - fx) + d * fx;
    return (top * (16U - fy) + bottom * fy) >> 4;
}

__attribute__((noinline)) GLS_SMALL uint16_t gls_backdrop_pixel(unsigned x, unsigned y)
{
    if (x >= GLS_BACKDROP_SIZE || y >= GLS_BACKDROP_SIZE) return 0;
    if (spark_thr && y < 160U) {
        uint32_t n = ((x >> 2) * 73856093U) ^ ((y >> 2) * 19349663U) ^ (spark_t * 83492791U);
        n ^= n >> 13; n *= 0x5bd1e995U; n ^= n >> 15;
        if ((n & 1023U) < spark_thr) return spark;
    }
    int sx = (((int)x * 4 - UNITS / 2) * zoom >> 8) + UNITS / 2 + row_shift[y] - 8;
    int sy = (int)y * 4 + col_shift[x] - 8;
    unsigned v = sample(sx, sy);
    if (echo) {
        unsigned e = sample(sx + echo_dx, sy + echo_dy) * (unsigned)echo >> 9;
        if (e > v) v = e;
    }
    if (y - scan_y < scan_h) v += scan_gain;
    v = v * 15U / 48U;
    return palette[v > 15U ? 15U : v];
}
