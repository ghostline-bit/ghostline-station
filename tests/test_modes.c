/* SPDX-License-Identifier: GPL-3.0-only
 * Desktop tests for the colour modes: Messiaen 4..7, pelog and slendro.
 *   cc -std=c99 -Wall -Wextra -Iapp/ghostline tests/test_modes.c app/ghostline/gls_core.c -o test_modes && ./test_modes */
#include "gls_core.h"
#include <stdio.h>
#include <string.h>

static int failures;
#define CHECK(c, ...) do { if (!(c)) { ++failures; printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint16_t mask_of(const uint8_t *s, unsigned n)
{
    uint16_t m = 0;
    for (unsigned i = 0; i < n; ++i) m |= (uint16_t)(1U << s[i]);
    return m;
}

int main(void)
{
    /* Messiaen's modes of limited transposition: exact pitch sets and the
     * property that names them (each repeats under a transposition < octave). */
    static const struct { unsigned mode, n, period; uint8_t pcs[10]; } mess[] = {
        {GLS_MESSIAEN_2, 8, 3, {0, 1, 3, 4, 6, 7, 9, 10}},
        {GLS_MESSIAEN_3, 9, 4, {0, 2, 3, 4, 6, 7, 8, 10, 11}},
        {GLS_MESSIAEN_4, 8, 6, {0, 1, 2, 5, 6, 7, 8, 11}},
        {GLS_MESSIAEN_5, 6, 6, {0, 1, 5, 6, 7, 11}},
        {GLS_MESSIAEN_6, 8, 6, {0, 2, 4, 5, 6, 8, 10, 11}},
        {GLS_MESSIAEN_7, 10, 6, {0, 1, 2, 3, 5, 6, 7, 8, 9, 11}},
    };
    for (unsigned i = 0; i < sizeof mess / sizeof mess[0]; ++i) {
        unsigned n;
        const uint8_t *s = gls_scale(mess[i].mode, &n);
        CHECK(n == mess[i].n && !memcmp(s, mess[i].pcs, n), "%s pitch set", gls_mode_name(mess[i].mode));
        uint16_t m = mask_of(s, n), r = (uint16_t)(((m << mess[i].period) | (m >> (12 - mess[i].period))) & 0xfff);
        CHECK(m == r, "%s not limited at period %u", gls_mode_name(mess[i].mode), mess[i].period);
    }

    /* Names: full and short; short ones fit the status line. */
    for (unsigned m = 0; m < GLS_MODES; ++m) {
        CHECK(strlen(gls_mode_short(m)) <= 6, "short name %s", gls_mode_short(m));
        CHECK(strlen(gls_mode_name(m)) > 0, "name %u", m);
    }
    CHECK(!strcmp(gls_mode_name(GLS_PELOG), "PELOG") && !strcmp(gls_mode_short(GLS_SLENDRO), "SLNDRO"), "gamelan names");

    /* Gamelan retuning: the sounding pitches (12-TET key + cents) match the
     * target gamelan intervals in every key; nothing else is retuned. */
    static const int pelog[7] = {0, 120, 270, 540, 670, 785, 950};
    static const int slendro[5] = {0, 240, 480, 720, 960};
    for (unsigned key = 0; key < 12; ++key)
        for (unsigned g = 0; g < 2; ++g) {
            unsigned mode = g ? GLS_SLENDRO : GLS_PELOG, n;
            const int *target = g ? slendro : pelog;
            const uint8_t *s = gls_scale(mode, &n);
            uint16_t m = mask_of(s, n);
            for (unsigned d = 0; d < n; ++d) {
                unsigned pc = (key + s[d]) % 12U;
                int sounding = (int)s[d] * 100 + gls_gamelan_cents(mode, key, pc);
                CHECK(sounding == target[d], "%s key %u degree %u sounds %d", gls_mode_name(mode), key, d, sounding);
            }
            for (unsigned off = 0; off < 12; ++off)
                if (!(m & (1U << off)))
                    CHECK(gls_gamelan_cents(mode, key, (key + off) % 12U) == 0, "non-scale note retuned");
            CHECK(gls_mode_gamelan(mode), "gamelan flag");
        }
    for (unsigned m = 0; m < GLS_PELOG; ++m)
        for (unsigned pc = 0; pc < 12; ++pc)
            CHECK(gls_gamelan_cents(m, 3, pc) == 0 && !gls_mode_gamelan(m), "%s retuned", gls_mode_name(m));
    for (unsigned key = 0; key < 12; ++key)                     /* fits the SDK's int8 cents */
        for (unsigned pc = 0; pc < 12; ++pc) {
            int c = gls_gamelan_cents(GLS_PELOG, key, pc), d = gls_gamelan_cents(GLS_SLENDRO, key, pc);
            CHECK(c >= -127 && c <= 127 && d >= -127 && d <= 127, "cents range");
        }

    /* Slendro on the chord keys: 5 notes, so keys 6 and 7 fold onto the next
     * octave's I and II; every chord is quartal-ish and stays in the scale. */
    struct gls_state s;
    struct gls_chord a, b;
    gls_init(&s); s.mode = GLS_SLENDRO;
    gls_chord_peek(&s, 0, 0, &a);
    gls_chord_peek(&s, 5, 0, &b);
    CHECK(a.root_pc == b.root_pc && a.count == b.count, "slendro key 6 folds onto I");
    CHECK(a.count == 3, "slendro triad has 3 notes");

    /* Key detection: from a diatonic mode it never jumps to a colour mode when
     * a diatonic key fits; from pelog it keeps pelog when the notes fit it
     * (C major notes = E pelog keys), as it keeps any current mode. */
    uint16_t hist[12] = {0};
    static const uint8_t cmaj[] = {0, 2, 4, 5, 7, 9, 11};
    for (unsigned i = 0; i < 7; ++i) hist[cmaj[i]] = 5;
    gls_init(&s); s.mode = GLS_DORIAN; s.key = 5;
    unsigned left = gls_detect_key(&s, hist);
    CHECK(left == 0 && s.mode < GLS_MESSIAEN_2, "detected %s", gls_mode_name(s.mode));
    gls_init(&s); s.mode = GLS_PELOG;
    left = gls_detect_key(&s, hist);
    CHECK(left == 0 && s.mode == GLS_PELOG && s.key == 4, "pelog kept: %s %s", gls_pc_name(s.key), gls_mode_name(s.mode));

    if (failures) { printf("%d FAILURES\n", failures); return 1; }
    printf("ALL MODE TESTS PASSED (%u modes)\n", (unsigned)GLS_MODES);
    return 0;
}
