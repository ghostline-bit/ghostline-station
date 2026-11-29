/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 *
 * GHOSTLINE PERCUSSION host test: every generated gong / metal note is in the
 * mode, for every style, density, variation, key, mode and chord; drum cells
 * only use 808 pads; lengths are ones the engine accepts.
 *
 *   clang -std=gnu99 -Wall -Wextra -DFM1_HOST_TEST -Iweb/synth -Iweb/engine -Ithird_party/synth -Iapp/synth -Iapp -Isdk/include -Iapp/ghostline tests/test_perc.c \
 *      app/ghostline/gls_perc.c app/ghostline/gls_perc_voices.c app/ghostline/gls_core.c -o test_perc
 */
#include <stdio.h>
#include <string.h>
#include "gls_perc.h"
#include "gls_station.h"
#include "instrument.h"
#include "fm_patch.h"

/* ---- Stubs for the engine API gls_perc.c uses ---- */
static struct groove_step pattern[8][64];
static unsigned lengths[8] = {64, 64, 64, 64, 64, 64, 64, 64}, swing, playing, imports, tempo = 90;
void groove_sequence_read(unsigned t, unsigned first, struct groove_step *c, unsigned n) { memcpy(c, pattern[t] + first, n * sizeof *c); }
void groove_sequence_replace(unsigned t, unsigned first, const struct groove_step *c, unsigned n) { memcpy(pattern[t] + first, c, n * sizeof *c); }
unsigned groove_sequence_length(unsigned t) { return lengths[t]; }
void groove_sequence_length_set(unsigned t, unsigned n) { lengths[t] = n; }
unsigned groove_sequence_setting(unsigned s) { return s == 0 ? swing : 0; }
void groove_sequence_setting_edit(unsigned s, int d) { if (s == 0) swing = (unsigned)((int)swing + d); }
void groove_get_view(unsigned t, unsigned s, struct groove_view *v) { (void)t; (void)s; memset(v, 0, sizeof *v); v->playing = (uint8_t)playing; }
void groove_tempo_edit(int d) { tempo = (unsigned)((int)tempo + d); }
unsigned groove_source_type(unsigned t) { return t == 3 ? GROOVE_808 : GROOVE_DX7; }
void groove_fm_unpack(uint8_t p[156], const uint8_t v[128]) { memcpy(p, v, 128); }
int groove_fm_import(unsigned t, const uint8_t p[156]) { (void)t; (void)p; ++imports; return 0; }
void groove_control_edit(unsigned t, int a, int b, int c) { (void)t; (void)a; (void)b; (void)c; }

static struct gls_state state;
static unsigned degree;
const struct gls_state *gls_state_get(void) { return &state; }
unsigned gls_chord_degree(void) { return degree; }

static int failures;
#define CHECK(c, ...) do { if (!(c)) { if (failures++ < 10) { printf("FAIL: " __VA_ARGS__); printf("\n"); } } } while (0)

int main(void)
{
    gls_init(&state);
    CHECK(gls_perc_play() == 0xfa, "play from stopped must start");
    unsigned notes = 0, hits = 0;
    for (unsigned style = 0; style < GLS_PERC_STYLES; ++style) {
        gls_perc_knob(0, -99); gls_perc_knob(0, (int)style);
        CHECK(gls_perc_style() == style, "style %u", style);
        CHECK(swing <= 50, "swing %u", swing);
        for (unsigned density = 0; density <= GLS_PERC_DENSITY_MAX; density += 2) {
            gls_perc_knob(1, -99); gls_perc_knob(1, (int)density);
            for (unsigned var = 0; var < GLS_PERC_VARIATIONS; var += 5) {
                gls_perc_knob(3, -99); gls_perc_knob(3, (int)var);
                for (unsigned mode = 0; mode < GLS_MODES; ++mode)
                    for (unsigned key = 0; key < 12; key += 5)
                        for (degree = 0; degree < 7; degree += 3) {
                            state.mode = (uint8_t)mode; state.key = (uint8_t)key;
                            gls_perc_tick();
                            uint16_t mask = gls_scale_mask(&state);
                            for (unsigned t = GLS_T_GONG; t <= GLS_T_METAL; ++t)
                                for (unsigned s = 0; s < 64; ++s) {
                                    const struct groove_step *c = &pattern[t][s];
                                    if (!c->velocity) continue;
                                    ++notes;
                                    CHECK(c->note >= 24 && c->note <= 108, "style %u track %u note %u out of range", style, t, c->note);
                                    CHECK(mask & (1U << (c->note % 12U)), "style %u mode %u key %u: note %u not in mode", style, mode, key, c->note);
                                    CHECK(!(c->drums & ~0x1e0U), "melodic cell flags %x", c->drums);
                                }
                            for (unsigned s = 0; s < 64; ++s) {
                                const struct groove_step *c = &pattern[GLS_T_DRUMS][s];
                                CHECK(c->drums < (1U << 11), "drum pads %x", c->drums);
                                CHECK(!c->drums == !c->velocity, "drum velocity %u pads %x", c->velocity, c->drums);
                                hits += c->drums != 0;
                            }
                            for (unsigned t = 0; t < 6; ++t)
                                CHECK(lengths[t] && lengths[t] % 16U == 0 && lengths[t] <= 64, "length %u", lengths[t]);
                        }
            }
        }
        /* Every style plays something on the drums at the default density. */
        gls_perc_knob(1, -99); gls_perc_knob(1, 4); gls_perc_tick();
        unsigned any = 0;
        for (unsigned s = 0; s < 64; ++s) any |= pattern[GLS_T_DRUMS][s].drums;
        CHECK(any, "style %u has no drums", style);
    }
    /* The live tracks are left empty. */
    for (unsigned t = 0; t < 3; ++t)
        for (unsigned s = 0; s < 64; ++s) CHECK(!pattern[t][s].velocity, "live track %u step %u not empty", t, s);
    playing = 1;
    CHECK(gls_perc_play() == 0xfc, "play while playing must stop");
    CHECK(imports > 0, "voices imported");
    gls_perc_knob(2, 4);
    CHECK(tempo == 94, "tempo knob");
    printf("%u notes, %u drum steps checked\n", notes, hits);
    if (failures) { printf("%d FAILURES\n", failures); return 1; }
    printf("ALL PERC TESTS PASSED\n");
    return 0;
}
