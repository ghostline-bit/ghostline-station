/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 *
 * GHOSTLINE PERCUSSION: generated world-percussion patterns (see gls_perc.h).
 * Every pattern comes from a fixed seed (style + variation), so turning a
 * knob back gives back the same groove; only the pitches move with the key,
 * the mode and the chord. Integer only, static buffers, control task only. */
#include "gls_perc.h"
#include "gls_station.h"
#include "instrument.h"
#include "fm_patch.h"
#include <string.h>

/* 808 pads. */
enum { BD, SD, LT, MT, HT, RIM, CLAP, COW, CYM, OH, CH };
#define PAD(d) (1U << (d))

static const char *const style_names[GLS_PERC_STYLES] = {"GAMELAN", "TAIKO", "TONNERRE", "MACHINE", "MARCHE", "RITUEL"};
static const uint8_t metal_voice[GLS_PERC_STYLES] = {GLS_V_SARON, GLS_V_LOG, GLS_V_LOG, GLS_V_GENDER, GLS_V_SARON, GLS_V_BOWL};
/* RITUEL is polymetric: drums cycle over 3 bars, the gong over 4, the bowls over 2. */
static const uint8_t drum_length[GLS_PERC_STYLES] = {64, 64, 64, 64, 64, 48};
static const uint8_t metal_length[GLS_PERC_STYLES] = {64, 64, 64, 64, 64, 32};

static unsigned style, density = 4, variation, armed, dirty = 1, voice_loaded = 0xff;
static unsigned seen_key = 0xff, seen_mode, seen_degree;
static uint32_t seed;
static struct groove_step cells[64], current[64];
static const struct gls_state *st;

const char *gls_perc_style_name(unsigned s) { return style_names[s % GLS_PERC_STYLES]; }
unsigned gls_perc_style(void) { return style; }
unsigned gls_perc_density(void) { return density; }
unsigned gls_perc_variation(void) { return variation; }

GLS_SMALL static unsigned rnd(void)
{
    seed = seed * 1103515245UL + 12345UL;
    return (unsigned)(seed >> 16) & 255U;
}

/* Each part has its own stream, so density on the drums never moves the melody. */
GLS_SMALL static void reseed(unsigned part)
{
    seed = (style + 1U) * 0x2545f491UL ^ (variation + 1U) * 0x9e3779b9UL ^ part * 0x85ebca6bUL;
    memset(cells, 0, sizeof cells);
}

/* `n` in density units: 0 never, 8 almost always. */
GLS_SMALL static unsigned chance(unsigned n) { return rnd() < n * 30U; }

GLS_SMALL static unsigned human(unsigned v)
{
    int x = (int)v + (int)(rnd() & 15U) - 8;
    return (unsigned)(x < 1 ? 1 : x > 127 ? 127 : x);
}

GLS_SMALL static void hit(unsigned s, unsigned pads, unsigned v)
{
    struct groove_step *c = &cells[s & 63U];
    c->drums = (uint16_t)(c->drums | pads);
    v = human(v);
    if (v > c->velocity) c->velocity = (uint8_t)v;
}

/* gate 0..15 (15 = the whole step). */
GLS_SMALL static void tone(unsigned s, unsigned note, unsigned v, unsigned gate)
{
    struct groove_step *c = &cells[s & 63U];
    while (note > 100) note -= 12;            /* octaves keep it in the mode */
    c->note = (uint8_t)note;
    c->velocity = (uint8_t)human(v);
    c->drums = (uint16_t)((gate & 15U) << 5);
}

/* One 16-step drum figure. Upper case strong, lower case soft:
 * B bass drum, S snare, L low tom, M mid tom, T high tom, R rim, C clap,
 * G bell (cowbell), H shaker (closed hat), O open hat,
 * '+' bass drum and low tom (don), '=' low tom and rim (dha), '#' low and high tom (dhin). */
GLS_SMALL static void figure(unsigned at, const char *f)
{
    for (unsigned i = 0; i < 16 && f[i]; ++i) {
        char c = f[i];
        if (c == '.' || c == ' ') continue;
        unsigned strong = (c >= 'A' && c <= 'Z') || c == '+' || c == '=' || c == '#';
        if (c >= 'a' && c <= 'z') c = (char)(c - 32);
        unsigned pads = c == 'B' ? PAD(BD) : c == 'S' ? PAD(SD) : c == 'L' ? PAD(LT) : c == 'M' ? PAD(MT)
            : c == 'T' ? PAD(HT) : c == 'R' ? PAD(RIM) : c == 'C' ? PAD(CLAP) : c == 'G' ? PAD(COW)
            : c == 'H' ? PAD(CH) : c == 'O' ? PAD(OH) : c == '+' ? PAD(BD) | PAD(LT)
            : c == '=' ? PAD(LT) | PAD(RIM) : c == '#' ? PAD(LT) | PAD(HT) : 0U;
        hit(at + i, pads, strong ? 124U : 84U);
    }
}

/* Scale notes: degree `d` of the mode from the octave at `c`, then `steps`
 * scale steps away. Always inside the mode. */
GLS_SMALL static unsigned note_at(unsigned d, unsigned c, int steps)
{
    return gls_scale_step(st, gls_degree_note(st, (int)d, c), steps);
}

/* ---- Drums (T4) ----------------------------------------------------------- */
GLS_SMALL static void drums(void)
{
    reseed(1);
    for (unsigned bar = 0; bar < 4; ++bar) {
        unsigned at = bar * 16U, last = bar == 3;
        switch (style) {
        case 0:   /* kendhang: dhung on the low tom, tak on the high tom */
            figure(at, last && chance(density) ? "L..t.L.tLttmtmlL" : "L..t.L.tL..tr.L.");
            break;
        case 1:   /* taiko: don don doko, ka on the rim */
            figure(at, last && chance(density + 2U) ? "+.r++.r+tmtmtm+T" : "+..+..+.+.r++.r.");
            if (density >= 6) figure(at, "..t...t...t...t.");
            break;
        case 2:   /* tonnerre: thunder drums, claps on 2 and 4, crash, tom rolls */
            figure(at, "+..+..+.+..+.L+.");
            figure(at, "....C.......C...");
            if (!bar) hit(at, PAD(CYM), 124);
            if (density >= 4) figure(at, "..t...t...t...t.");
            if (last && chance(density + 1U)) figure(at + 8U, "LLMMTT##");
            break;
        case 3:   /* machine (The Residents): a straight kick under rim and clap on 5- and 7-step cycles */
            figure(at, "B...B...B...B...");
            for (unsigned i = 0; i < 16; ++i) {
                if ((at + i) % 5U == 0) hit(at + i, PAD(RIM), 116);
                if ((at + i) % 7U == 3U) hit(at + i, PAD(CLAP), 104);
            }
            if (density >= 3) figure(at, "..g...g...g...g.");
            if (density >= 5) figure(at, "hhhhhhhhhhhhhhhh");
            break;
        case 4:   /* marche: a military snare with rolls, bass drum, crash */
            figure(at, "B.......B...B...");
            figure(at, bar & 1U ? "S..sS.ssS..sSsss" : "S..sS.s.S..sS.s.");
            if (!bar) hit(at, PAD(CYM), 120);
            if (density >= 3) figure(at, "O.......O.......");
            if (last && chance(density + 2U)) figure(at + 8U, "SsSsSSSS");
            break;
        default:  /* rituel: a palindrome (Messiaen's non-retrogradable rhythm) over 3 bars */
            break;
        }
        /* Ghost notes everywhere still empty. */
        if (style < 5)
            for (unsigned i = 0; i < 16; ++i)
                if (!cells[at + i].drums && rnd() < density * 6U) hit(at + i, style == 4 ? PAD(SD) : PAD(HT), 52);
    }
    if (style == 5) {
        static const uint8_t pool[6] = {LT, MT, RIM, CLAP, LT, CYM};
        for (unsigned s = 0; s < 24; ++s)
            if (s == 0 || chance(density / 2U + 1U) ) {
                unsigned p = PAD(pool[rnd() % (s ? 6U : 1U)]), v = s ? 60U + (rnd() & 63U) : 120U;
                hit(s, p, v); hit(47U - s, p, v);
            }
    }
}

/* ---- Gongs (T5) ----------------------------------------------------------- */
GLS_SMALL static void gongs(unsigned d)
{
    reseed(2);
    switch (style) {
    case 0:   /* gong ageng closes the cycle, kenong and kempul on the chord */
        tone(60, note_at(0, 36, 0), 120, 15);
        for (unsigned i = 0; i < 3; ++i) {
            tone(12U + 16U * i, note_at(d, 48, 0), 92, 12);
            tone(24U + 16U * i, note_at(d, 48, variation & 1U ? -2 : 2), 84, 12);
        }
        if (density >= 4) for (unsigned i = 0; i < 4; ++i) tone(6U + 16U * i, note_at(0, 60, 0), 52, 2);
        break;
    case 1:
        tone(0, note_at(0, 36, 0), 112, 15);
        if (density >= 4) tone(32, note_at(d, 36, 0), 90, 15);
        break;
    case 2:   /* tonnerre: the root, then the chord */
        tone(0, note_at(0, 36, 0), 124, 15);
        tone(32, note_at(d, 36, 0), 110, 15);
        break;
    case 3:   /* machine: a drone on the root, then the fifth */
        tone(0, note_at(0, 36, 0), 72, 15);
        tone(32, note_at(0, 36, 4), 60, 15);
        break;
    case 4:   /* marche: the chord on every bar 1 and 3 */
        tone(0, note_at(d, 36, 0), 112, 15);
        tone(32, note_at(d, 36, 0), 96, 15);
        break;
    default:
        tone(0, note_at(0, 36, 0), 124, 15);
        tone(40, note_at(0, 48, 3), 90, 15);
        if (chance(density)) tone(52, note_at(0, 48, -2), 70, 15);
        break;
    }
}

/* ---- Metal (T6) ----------------------------------------------------------- */
GLS_SMALL static void metal(unsigned d)
{
    reseed(3);
    switch (style) {
    case 0: {   /* saron balungan, one note a beat, landing (seleh) on the chord */
        int line[17], v = 0;
        for (unsigned i = 0; i < 16; ++i) {
            if (i == 15) v = 0;
            else if (i == 7) v = variation & 2U ? -1 : 2;
            else { static const int8_t walk[4] = {-2, -1, 1, 2}; v += walk[rnd() & 3U]; v = v < -3 ? -3 : v > 5 ? 5 : v; }
            line[i] = v;
        }
        line[16] = line[0];
        for (unsigned i = 0; i < 16; ++i) {
            tone(4U * i, note_at(d, 60, line[i]), i % 4U == 3U ? 104U : 86U, 8);
            /* bonang: the next note anticipated an octave up, then interlocking 16ths */
            if (density >= 3 && chance(density)) tone(4U * i + 2U, note_at(d, 72, line[i + 1]), 62, 4);
            if (density >= 6 && chance(density - 3U)) {
                tone(4U * i + 1U, note_at(d, 72, line[i]), 50, 3);
                tone(4U * i + 3U, note_at(d, 72, line[i + 1]), 50, 3);
            }
        }
        break;
    }
    case 1: {   /* log drum */
        static const int8_t off[5] = {0, 2, -1, 4, 1};
        for (unsigned bar = 0; bar < 4; ++bar) {
            unsigned at = bar * 16U, r = bar + variation;
            tone(at, note_at(d, 48, off[r % 5U]), 100, 4);
            tone(at + 6U, note_at(d, 48, off[(r + 1U) % 5U]), 84, 4);
            tone(at + 10U, note_at(d, 48, off[(r + 2U) % 5U]), 84, 4);
            if (chance(density)) tone(at + 3U, note_at(d, 48, off[(r + 3U) % 5U]), 60, 3);
            if (chance(density)) tone(at + 13U, note_at(d, 60, off[(r + 4U) % 5U]), 60, 3);
        }
        break;
    }
    case 2: case 4: {   /* low ostinato (tonnerre), stabs on the chord (marche) */
        static const uint8_t kuku_pos[6] = {0, 3, 6, 8, 11, 14};
        static const uint8_t samba_pos[9] = {0, 2, 3, 5, 7, 9, 11, 12, 14};
        static const int8_t shape[6] = {0, 4, 2, 7, 4, 2};
        const uint8_t *pos = style == 2 ? kuku_pos : samba_pos;
        unsigned n = style == 2 ? 6U : 9U;
        for (unsigned bar = 0; bar < 4; ++bar)
            for (unsigned i = 0; i < n; ++i) {
                int o = shape[(i + (bar & 1U ? variation % 3U : 0U)) % 6U];
                if (style == 4) o = i & 1U ? 4 : 2;
                if (bar == 3 && i == n - 1U) o = 0;
                tone(bar * 16U + pos[i], note_at(d, 60, o), i ? 76U : 98U, 5);
            }
        if (density >= 5)
            for (unsigned bar = 0; bar < 4; ++bar)
                if (chance(density)) { tone(bar * 16U + 13U, note_at(d, 72, 0), 56, 3); tone(bar * 16U + 15U, note_at(d, 60, 7), 56, 3); }
        break;
    }
    case 3: {   /* gender: a slow raga-like line around the chord */
        int v = 0;
        for (unsigned b = 0; b < 16; ++b) {
            if (b && !chance(density + 2U)) continue;
            v += (int)(rnd() % 3U) - 1;
            v = v < -3 ? -3 : v > 5 ? 5 : v;
            tone(4U * b, note_at(d, 60, b ? v : 0), b ? 72U : 96U, 12);
        }
        break;
    }
    default: {   /* singing bowls, palindromic */
        for (unsigned s = 0; s < 16; ++s)
            if (s == 0 || chance(density / 2U + 1U)) {
                unsigned n = note_at(d, rnd() & 1U ? 48U : 60U, (int)(rnd() % 7U));
                tone(s, n, 72, 15);
                tone(31U - s, n, 64, 15);
            }
        break;
    }
    }
}

/* ---- Writing the patterns ------------------------------------------------- */
GLS_SMALL static void commit(unsigned track, unsigned length)
{
    groove_sequence_read(track, 0, current, 64);
    if (memcmp(current, cells, sizeof cells)) groove_sequence_replace(track, 0, cells, 64);
    if (groove_sequence_length(track) != length) groove_sequence_length_set(track, length);
}

GLS_SMALL static void setting(unsigned which, unsigned value)
{
    int now = (int)groove_sequence_setting(which);
    if (now != (int)value) groove_sequence_setting_edit(which, (int)value - now);
}

GLS_SMALL static void load_voice(unsigned track, unsigned voice)
{
    uint8_t patch[156];
    groove_fm_unpack(patch, gls_perc_voices[voice]);
    (void)gls_soften_patch(patch, 99);           /* keep the strike, soften the cut */
    (void)groove_fm_import(track, patch);
}

GLS_SMALL static void generate(void)
{
    st = gls_state_get();
    unsigned d = gls_chord_degree();
    if (voice_loaded != metal_voice[style] && groove_source_type(GLS_T_METAL) == GROOVE_DX7) {
        load_voice(GLS_T_METAL, metal_voice[style]);
        voice_loaded = metal_voice[style];
    }
    setting(0, 0);                                   /* straight: no swing */
    drums();  commit(GLS_T_DRUMS, drum_length[style]);
    gongs(d); commit(GLS_T_GONG, 64);
    metal(d); commit(GLS_T_METAL, metal_length[style]);
}

GLS_SMALL void gls_perc_tick(void)
{
    if (!armed) return;
    const struct gls_state *s = gls_state_get();
    unsigned d = gls_chord_degree();
    if (!dirty && s->key == seen_key && s->mode == seen_mode && d == seen_degree) return;
    seen_key = s->key; seen_mode = s->mode; seen_degree = d; dirty = 0;
    generate();
}

GLS_SMALL unsigned gls_perc_playing(void)
{
    struct groove_view v = {0};
    groove_get_view(GLS_T_DRUMS, 0, &v);
    return v.playing != 0;
}

GLS_SMALL unsigned gls_perc_play(void)
{
    if (gls_perc_playing()) return 0xfc;
    /* Only the percussion plays from the step clock: the live tracks stay empty. */
    memset(cells, 0, sizeof cells);
    for (unsigned t = 0; t < 3; ++t) commit(t, groove_sequence_length(t));
    setting(1, 0);                                   /* no metronome */
    setting(2, 0);                                   /* no count-in  */
    armed = dirty = 1;
    gls_perc_tick();
    return 0xfa;
}

GLS_SMALL void gls_perc_knob(unsigned knob, int delta)
{
    if (!delta) return;
    if (knob == 2) { groove_tempo_edit(delta); return; }
    unsigned *v = knob == 0 ? &style : knob == 1 ? &density : &variation;
    int max = knob == 0 ? GLS_PERC_STYLES - 1 : knob == 1 ? GLS_PERC_DENSITY_MAX : GLS_PERC_VARIATIONS - 1;
    int n = (int)*v + delta;
    n = n < 0 ? 0 : n > max ? max : n;
    if ((unsigned)n != *v) { *v = (unsigned)n; dirty = 1; }
}

GLS_SMALL int gls_perc_setup(void)
{
    if (groove_source_type(GLS_T_GONG) == GROOVE_DX7) load_voice(GLS_T_GONG, GLS_V_GONG);
    if (groove_source_type(GLS_T_METAL) == GROOVE_DX7) {
        load_voice(GLS_T_METAL, metal_voice[style]);
        voice_loaded = metal_voice[style];
    }
    dirty = 1;
    return 0;
}

/* ---- Levels --------------------------------------------------------------- */
GLS_SMALL void gls_level_turn(unsigned knob, int delta)
{
    if (!delta || knob > 3) return;
    delta *= 3;
    groove_control_edit(knob, 0, delta, 0);
    if (knob == 3) {
        groove_control_edit(GLS_T_GONG, 0, delta, 0);
        groove_control_edit(GLS_T_METAL, 0, delta, 0);
    }
}

GLS_SMALL unsigned gls_level(unsigned knob)
{
    struct groove_view v = {0};
    groove_get_view(knob & 3U, 0, &v);
    return v.volume;
}
