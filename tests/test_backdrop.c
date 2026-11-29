/* Backdrop: every pixel stays dim enough for the perform screen to read on
 * top, nothing goes out of range, and each effect changes the picture.
 *   cc -std=c99 -Wall -Wextra -Iapp/ghostline tests/test_backdrop.c app/ghostline/gls_backdrop.c \
 *      app/ghostline/gls_backdrop_image.c -o test_backdrop && ./test_backdrop [ppm-dir] */
#include "gls_backdrop.h"
#include <stdio.h>
#include <string.h>

static uint16_t frame[GLS_BACKDROP_SIZE * GLS_BACKDROP_SIZE];
static int failures;

static void render(const struct gls_backdrop_in *in)
{
    gls_backdrop_frame(in);
    for (unsigned y = 0; y < GLS_BACKDROP_SIZE; ++y)
        for (unsigned x = 0; x < GLS_BACKDROP_SIZE; ++x)
            frame[y * GLS_BACKDROP_SIZE + x] = gls_backdrop_pixel(x, y);
}

static unsigned luma(uint16_t c)
{
    unsigned r = (c >> 11) * 255U / 31U, g = ((c >> 5) & 63U) * 255U / 63U, b = (c & 31U) * 255U / 31U;
    return (r * 54U + g * 183U + b * 19U) >> 8;
}

static void save(const char *dir, const char *name)
{
    if (!dir) return;
    char path[512];
    snprintf(path, sizeof path, "%s/%s.ppm", dir, name);
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P6\n240 240\n255\n");
    for (unsigned i = 0; i < GLS_BACKDROP_SIZE * GLS_BACKDROP_SIZE; ++i) {
        uint16_t c = frame[i];
        fputc((c >> 11) * 255 / 31, f); fputc(((c >> 5) & 63) * 255 / 63, f); fputc((c & 31) * 255 / 31, f);
    }
    fclose(f);
}

static void check(const char *name, int ok)
{
    if (!ok) { printf("FAIL %s\n", name); ++failures; }
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : NULL;
    static uint16_t base[GLS_BACKDROP_SIZE * GLS_BACKDROP_SIZE];
    struct gls_backdrop_in in;

    /* Worst case for brightness: everything at the top, on the beat. */
    unsigned brightest = 0;
    for (uint32_t ms = 0; ms < 20000; ms += 1370) {
        memset(&in, 0, sizeof in);
        in.ms = ms; in.haunt = 255; in.birds = 0; in.strum = 255; in.spread = (unsigned)(ms / 1370) % 3; in.beat = 255; in.sounding = 1;
        render(&in);
        for (unsigned i = 0; i < GLS_BACKDROP_SIZE * GLS_BACKDROP_SIZE; ++i)
            if (luma(frame[i]) > brightest) brightest = luma(frame[i]);
    }
    printf("brightest backdrop pixel: %u / 255\n", brightest);
    check("backdrop stays dim under the text (<= 110/255)", brightest <= 110);

    memset(&in, 0, sizeof in); in.ms = 5000; render(&in); memcpy(base, frame, sizeof base); save(dir, "calm");
    unsigned avg = 0;
    for (unsigned i = 0; i < GLS_BACKDROP_SIZE * GLS_BACKDROP_SIZE; ++i) avg += luma(frame[i]);
    avg /= GLS_BACKDROP_SIZE * GLS_BACKDROP_SIZE;
    printf("calm average: %u / 255\n", avg);
    check("calm backdrop is visible (average >= 8)", avg >= 8);

    const char *names[] = {"haunt", "birds", "strum", "spread", "beat", "chord"};
    for (unsigned k = 0; k < 6; ++k) {
        memset(&in, 0, sizeof in); in.ms = 5000;
        if (k == 0) in.haunt = 255;
        if (k == 1) in.birds = 255;
        if (k == 2) { in.strum = 200; in.ms = 4600; }
        if (k == 3) in.spread = 2;
        if (k == 4) in.beat = 255;
        if (k == 5) in.sounding = 1;
        render(&in);
        unsigned changed = 0;
        for (unsigned i = 0; i < GLS_BACKDROP_SIZE * GLS_BACKDROP_SIZE; ++i) changed += frame[i] != base[i];
        printf("%-6s changes %u pixels\n", names[k], changed);
        check(names[k], changed > 500);
        save(dir, names[k]);
    }
    /* It moves on its own. */
    memset(&in, 0, sizeof in); in.ms = 5000 + 4 * GLS_BACKDROP_FRAME_MS; render(&in);
    unsigned moved = 0;
    for (unsigned i = 0; i < GLS_BACKDROP_SIZE * GLS_BACKDROP_SIZE; ++i) moved += frame[i] != base[i];
    printf("idle drift changes %u pixels in 0.6 s\n", moved);
    check("idle drift", moved > 500);
    /* Out of range asks are black, not a read past the image. */
    check("out of range", gls_backdrop_pixel(240, 0) == 0 && gls_backdrop_pixel(0, 240) == 0);

    if (failures) { printf("%d failure(s)\n", failures); return 1; }
    printf("backdrop: all checks passed\n");
    return 0;
}
