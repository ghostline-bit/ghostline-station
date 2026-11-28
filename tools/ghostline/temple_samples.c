/* SPDX-License-Identifier: GPL-3.0-only
 *
 * GHOSTLINE TEMPLE: eight synthesized sample-bank sounds for the FM-1 sampler
 * (gamelan + tribal), written as 44.1 kHz mono 16-bit WAV files. Every sound
 * is additive / modal synthesis from published instrument partial ratios, so
 * the bank contains no recorded material.
 *
 *   cc -O2 -std=c99 tools/ghostline/temple_samples.c -lm -o temple_samples
 *   ./temple_samples <out-dir>
 *
 * Total length about 14.7 s, inside the FM-1's ~19.5 s sample space.
 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RATE 44100
#define PI 3.14159265358979323846

struct partial { double ratio, amp, decay, beat; };   /* decay: seconds to -60 dB; beat: Hz */

static float *buf;
static unsigned frames;
static uint32_t seed = 22222;

static double noise(void)
{
    seed = seed * 1664525u + 1013904223u;
    return (double)(int32_t)seed / 2147483648.0;
}

static void begin(double seconds)
{
    frames = (unsigned)(seconds * RATE);
    buf = calloc(frames, sizeof *buf);
}

/* Modal voice: each partial a decaying sine; `beat` splits it into a detuned
 * pair, the slow ombak shimmer of paired gamelan instruments. */
static void modes(double f0, const struct partial *p, unsigned n, double gain, double attack_ms)
{
    for (unsigned k = 0; k < n; ++k) {
        double f = f0 * p[k].ratio, a = p[k].amp * gain, d = log(1000.0) / p[k].decay;
        double ph1 = noise() * PI, ph2 = noise() * PI;
        for (unsigned i = 0; i < frames; ++i) {
            double t = (double)i / RATE, env = exp(-d * t);
            double att = attack_ms > 0 ? 1.0 - exp(-t * 1000.0 / attack_ms) : 1.0;
            double s = sin(2 * PI * f * t + ph1);
            if (p[k].beat > 0) s = 0.5 * (s + sin(2 * PI * (f + p[k].beat) * t + ph2));
            buf[i] += (float)(a * env * att * s);
        }
    }
}

/* Membrane: sine with a falling pitch (taiko, djembe bass). */
static void membrane(double f_start, double f_end, double glide, double decay, double gain)
{
    double phase = 0, d = log(1000.0) / decay;
    for (unsigned i = 0; i < frames; ++i) {
        double t = (double)i / RATE;
        double f = f_end + (f_start - f_end) * exp(-t / glide);
        phase += 2 * PI * f / RATE;
        buf[i] += (float)(gain * exp(-d * t) * sin(phase));
    }
}

/* Band-limited noise burst through a one-pole low-pass, for hits and slaps. */
static void burst(double decay, double gain, double lowpass)
{
    double y = 0, d = log(1000.0) / decay, c = exp(-2 * PI * lowpass / RATE);
    for (unsigned i = 0; i < frames; ++i) {
        y = (1 - c) * noise() + c * y;
        buf[i] += (float)(gain * exp(-d * (double)i / RATE) * y * 4.0);
    }
}

static void write_wav(const char *dir, const char *name)
{
    /* Normalize to -1 dBFS and fade the last 20 ms. */
    float peak = 1e-9f;
    for (unsigned i = 0; i < frames; ++i) if (fabsf(buf[i]) > peak) peak = fabsf(buf[i]);
    unsigned fade = RATE / 50;
    char path[1024];
    snprintf(path, sizeof path, "%s/%s.wav", dir, name);
    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); exit(1); }
    uint32_t data = frames * 2, riff = 36 + data, rate = RATE, byte_rate = RATE * 2, fmt = 16;
    uint16_t pcm = 1, ch = 1, align = 2, bits = 16;
    fwrite("RIFF", 1, 4, f); fwrite(&riff, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f);
    fwrite(&fmt, 4, 1, f); fwrite(&pcm, 2, 1, f); fwrite(&ch, 2, 1, f); fwrite(&rate, 4, 1, f);
    fwrite(&byte_rate, 4, 1, f); fwrite(&align, 2, 1, f); fwrite(&bits, 2, 1, f);
    fwrite("data", 1, 4, f); fwrite(&data, 4, 1, f);
    for (unsigned i = 0; i < frames; ++i) {
        double g = 0.891 / peak;
        if (i + fade > frames) g *= (double)(frames - i) / fade;
        int16_t s = (int16_t)lrint(buf[i] * g * 32767.0);
        fwrite(&s, 2, 1, f);
    }
    fclose(f);
    printf("%-10s %.2f s\n", name, (double)frames / RATE);
    free(buf);
}

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: %s <out-dir>\n", argv[0]); return 2; }
    const char *dir = argv[1];

    /* 1 GONG AGENG: the great gong, low hum and slow ombak beating. */
    static const struct partial gong[] = {{1, 1, 4.0, 2.6}, {2.0, .45, 3.0, 1.9}, {2.94, .35, 2.2, 0},
        {4.16, .22, 1.4, 3.1}, {5.4, .14, 0.9, 0}, {0.5, .25, 3.6, 0.8}};
    begin(4.0); modes(68, gong, 6, 1, 12); burst(0.08, 0.06, 900); write_wav(dir, "GONG AGENG");

    /* 2 KEMPUL: hanging gong, an octave up, shorter. */
    begin(2.2); modes(138, gong, 5, 1, 6); burst(0.05, 0.05, 1500); write_wav(dir, "KEMPUL");

    /* 3 SARON: struck metal bar (bar partials 1, 2.76, 5.40). */
    static const struct partial bar[] = {{1, 1, 1.1, 1.4}, {2.76, .5, 0.5, 0}, {5.40, .25, 0.22, 0}, {8.93, .1, 0.1, 0}};
    begin(1.2); modes(523, bar, 4, 1, 0.5); burst(0.01, 0.12, 6000); write_wav(dir, "SARON");

    /* 4 BONANG: small kettle gong, bright and singing. */
    static const struct partial kettle[] = {{1, 1, 1.3, 2.2}, {1.52, .55, 0.9, 0}, {2.31, .35, 0.6, 1.5}, {3.1, .18, 0.35, 0}};
    begin(1.4); modes(392, kettle, 4, 1, 1); burst(0.012, 0.1, 4000); write_wav(dir, "BONANG");

    /* 5 TEMPLE BOWL: singing bowl, long and beating (bowl partials 1, 2.71, 5.12, 8.5). */
    static const struct partial bowl[] = {{1, 1, 3.0, 1.1}, {2.71, .6, 2.4, 2.3}, {5.12, .3, 1.6, 0}, {8.5, .12, 0.8, 0}};
    begin(3.0); modes(220, bowl, 4, 1, 25); write_wav(dir, "TEMPLE BOWL");

    /* 6 TAIKO: big drum, pitch falling 92 -> 52 Hz, skin noise. */
    begin(1.5); membrane(92, 52, 0.08, 1.3, 1); burst(0.06, 0.35, 700); write_wav(dir, "TAIKO");

    /* 7 DJEMBE: open tone with a slap on top. */
    static const struct partial skin[] = {{1, 1, 0.35, 0}, {1.59, .5, 0.2, 0}, {2.14, .3, 0.12, 0}};
    begin(0.6); modes(210, skin, 3, 0.8, 0); membrane(95, 80, 0.03, 0.4, 0.5); burst(0.03, 0.5, 5000); write_wav(dir, "DJEMBE");

    /* 8 LOG DRUM: hollow wooden slit drum. */
    static const struct partial wood[] = {{1, 1, 0.5, 0}, {2.43, .45, 0.25, 0}, {3.9, .2, 0.12, 0}};
    begin(0.8); modes(176, wood, 3, 1, 0.3); burst(0.008, 0.2, 2500); write_wav(dir, "LOG DRUM");
    return 0;
}
