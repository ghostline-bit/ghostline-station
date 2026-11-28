/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 * ALGO rebalance tests. Includes the simulator's DX7 core to read its
 * algorithm routing table directly.
 *   cc -std=gnu99 -w -DFM1_HOST_TEST -Iweb/synth -Iweb/engine -Ithird_party/synth -Iapp/synth \
 *      -Iapp -Isdk/include -Iapp/ghostline tests/test_algo.c app/ghostline/gls_core.c \
 *      web/synth/dx7math.c web/synth/fixed.c -o test_algo */
#include "../web/synth/dx7core.c"
#include "gls_core.h"
#include <stdio.h>

static int failures;
#define CHECK(c, ...) do { if (!(c)) { ++failures; printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

int main(void)
{
    /* 1. Carrier table matches the engine: entry 0 is OP6, a carrier writes bus 0. */
    for (unsigned a = 0; a < 32; ++a) {
        unsigned mask = 0;
        for (unsigned i = 0; i < 6; ++i) if ((algorithms[a][i] & 3U) == 0) mask |= 1U << (5U - i);
        CHECK(mask == gls_dx7_carriers[a], "algorithm %u: engine 0x%02x table 0x%02x", a + 1, mask, gls_dx7_carriers[a]);
    }

    /* 2. Rules, over every pair of algorithms and a few level sets. */
    static const uint8_t sets[4][6] = {
        {99, 70, 99, 60, 90, 55},   /* typical: carriers loud, modulators moderate */
        {99, 40, 0, 35, 0, 30},     /* operators switched off                      */
        {99, 99, 99, 99, 99, 99},
        {50, 20, 45, 10, 60, 5}};
    for (unsigned s = 0; s < 4; ++s)
        for (unsigned a = 0; a < 32; ++a)
            for (unsigned b = 0; b < 32; ++b) {
                uint8_t out[6];
                gls_algo_levels(sets[s], a, b, out);
                unsigned was = gls_dx7_carriers[a], now = gls_dx7_carriers[b];
                for (unsigned k = 0; k < 6; ++k) {
                    unsigned c0 = (was >> k) & 1U, c1 = (now >> k) & 1U;
                    CHECK(out[k] <= 99, "range");
                    if (!sets[s][k]) { CHECK(out[k] == 0, "off operator turned on"); continue; }
                    CHECK(out[k] >= 1, "operator silenced");
                    if (a == b) CHECK(out[k] == sets[s][k], "same algorithm changed a level");
                    if (!c1) {                                  /* modulators are never offset */
                        if (c0) CHECK(out[k] <= GLS_ALGO_MOD_CAP && out[k] <= sets[s][k], "ex-carrier too bright: %u", out[k]);
                        else CHECK(out[k] == sets[s][k], "modulator changed");
                    } else {                                    /* new carriers clearly audible */
                        CHECK(out[k] >= GLS_ALGO_CARRIER_FLOOR - 10 || c0, "new carrier too quiet: %u (alg %u->%u)", out[k], a + 1, b + 1);
                    }
                }
            }

    /* 3. Volume compensation: 2 carriers -> 6 carriers lowers each carrier. */
    uint8_t out[6];
    static const uint8_t two[6] = {99, 70, 99, 60, 70, 55};
    gls_algo_levels(two, 0, 31, out);                         /* alg 1 -> alg 32 */
    CHECK(out[0] == 93 && out[2] == 93, "alg32 compensation: %u %u", out[0], out[2]);
    CHECK(out[1] == 76 && out[3] == 76, "modulators raised to floor then offset: %u %u", out[1], out[3]);
    gls_algo_levels(two, 31, 0, out);                         /* back down: carriers rise */
    CHECK(out[0] == 99, "fewer carriers: louder, clamped");

    if (failures) { printf("%d FAILURES\n", failures); return 1; }
    printf("ALL ALGO TESTS PASSED\n");
    return 0;
}
