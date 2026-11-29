/* SPDX-License-Identifier: GPL-3.0-only */
#include "gls_core.h"
#include <string.h>

/* Intervals from the tonic. Messiaen 2 is the octatonic scale (half, whole),
 * Messiaen 3 repeats (whole, half, half) three times. */
static const uint8_t scale_major[]  = {0, 2, 4, 5, 7, 9, 11};
static const uint8_t scale_minor[]  = {0, 2, 3, 5, 7, 8, 10};
static const uint8_t scale_dorian[] = {0, 2, 3, 5, 7, 9, 10};
static const uint8_t scale_phryg[]  = {0, 1, 3, 5, 7, 8, 10};
static const uint8_t scale_lydian[] = {0, 2, 4, 6, 7, 9, 11};
static const uint8_t scale_mixo[]   = {0, 2, 4, 5, 7, 9, 10};
static const uint8_t scale_harm[]   = {0, 2, 3, 5, 7, 8, 11};
static const uint8_t scale_mess2[]  = {0, 1, 3, 4, 6, 7, 9, 10};
static const uint8_t scale_mess3[]  = {0, 2, 3, 4, 6, 7, 8, 10, 11};
static const uint8_t scale_mess4[]  = {0, 1, 2, 5, 6, 7, 8, 11};
static const uint8_t scale_mess5[]  = {0, 1, 5, 6, 7, 11};
static const uint8_t scale_mess6[]  = {0, 2, 4, 5, 6, 8, 10, 11};
static const uint8_t scale_mess7[]  = {0, 1, 2, 3, 5, 6, 7, 8, 9, 11};
/* Gamelan on the nearest keys. Pelog (Javanese, approx. 0 120 270 540 670
 * 785 950 cents) sits on the phrygian keys; slendro (five near-equal steps
 * of about 240 cents) on C D F G Bb. */
static const uint8_t scale_pelog[]  = {0, 1, 3, 5, 7, 8, 10};
static const uint8_t scale_slendro[] = {0, 2, 5, 7, 10};
/* Cents to add per scale degree to reach the gamelan pitch. */
static const int8_t cents_pelog[]   = {0, 20, -30, 40, -30, -15, -50};
static const int8_t cents_slendro[] = {0, 40, -20, 20, -40};

static const struct { const uint8_t *s; uint8_t n; const char *name, *abbr; } modes[GLS_MODES] = {
    {scale_major, 7, "MAJOR", "MAJOR"},          {scale_minor, 7, "MINOR", "MINOR"},
    {scale_dorian, 7, "DORIAN", "DORIAN"},       {scale_phryg, 7, "PHRYGIAN", "PHRYG"},
    {scale_lydian, 7, "LYDIAN", "LYDIAN"},       {scale_mixo, 7, "MIXOLYDIAN", "MIXO"},
    {scale_harm, 7, "HARM MINOR", "HMIN"},       {scale_mess2, 8, "MESSIAEN 2", "MESS2"},
    {scale_mess3, 9, "MESSIAEN 3", "MESS3"},     {scale_mess4, 8, "MESSIAEN 4", "MESS4"},
    {scale_mess5, 6, "MESSIAEN 5", "MESS5"},     {scale_mess6, 8, "MESSIAEN 6", "MESS6"},
    {scale_mess7, 10, "MESSIAEN 7", "MESS7"},    {scale_pelog, 7, "PELOG", "PELOG"},
    {scale_slendro, 5, "SLENDRO", "SLNDRO"},
};
_Static_assert(sizeof scale_pelog == sizeof cents_pelog, "pelog cents");
_Static_assert(sizeof scale_slendro == sizeof cents_slendro, "slendro cents");

GLS_SMALL int gls_gamelan_cents(unsigned mode, unsigned key, unsigned pc)
{
    const int8_t *cents = mode == GLS_PELOG ? cents_pelog : mode == GLS_SLENDRO ? cents_slendro : 0;
    if (!cents) return 0;
    unsigned off = (pc + 12U - key % 12U) % 12U;
    for (unsigned i = 0; i < modes[mode].n; ++i)
        if (modes[mode].s[i] == off) return cents[i];
    return 0;
}

static const char *const pc_names[12] = {
    "C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"
};

GLS_SMALL const uint8_t *gls_scale(unsigned mode, unsigned *length)
{
    if (mode >= GLS_MODES) mode = GLS_MAJOR;
    if (length) *length = modes[mode].n;
    return modes[mode].s;
}
/* Derived from web/synth/dx7core.c algorithms[] (a carrier writes bus 0);
 * tests/test_algo.c checks the two against each other. */
const uint8_t gls_dx7_carriers[32] = {
    0x05, 0x05, 0x09, 0x09, 0x15, 0x15, 0x05, 0x05, 0x05, 0x09, 0x09, 0x05, 0x05, 0x05, 0x05, 0x01,
    0x01, 0x01, 0x19, 0x0b, 0x1b, 0x1d, 0x1b, 0x1f, 0x1f, 0x0b, 0x0b, 0x25, 0x17, 0x27, 0x1f, 0x3f};


GLS_SMALL unsigned gls_soften_patch(uint8_t patch[156], unsigned attack_max)
{
    unsigned carriers = gls_dx7_carriers[patch[134] & 31U], changed = !patch[136];
    patch[136] = 1;
    for (unsigned k = 0; k < 6; ++k) {
        if (!(carriers & (1U << k))) continue;
        uint8_t *op = patch + (5U - k) * 21U;      /* OP k+1: R1..R4 at 0..3 */
        if (op[0] > attack_max) { op[0] = (uint8_t)attack_max; changed = 1; }
        if (op[3] > GLS_SOFT_RELEASE) { op[3] = GLS_SOFT_RELEASE; changed = 1; }
    }
    return changed;
}

GLS_SMALL void gls_algo_levels(const uint8_t base[6], unsigned base_alg, unsigned new_alg, uint8_t out[6])
{
    base_alg &= 31U; new_alg &= 31U;
    memcpy(out, base, 6);
    if (base_alg == new_alg) return;
    unsigned was = gls_dx7_carriers[base_alg], now = gls_dx7_carriers[new_alg];
    /* Uncorrelated carriers add about 10*log10(n) dB; a DX7 level step is
     * about 0.75 dB: steps = round(13.3 * log10(now / was)). [now-1][was-1] */
    static const int8_t comp[6][6] = {
        {0, -4, -6, -8, -9, -10}, {4, 0, -2, -4, -5, -6}, {6, 2, 0, -2, -3, -4},
        {8, 4, 2, 0, -1, -2},     {9, 5, 3, 1, 0, -1},     {10, 6, 4, 2, 1, 0}};
    unsigned on_was = 0, on_now = 0;
    for (unsigned k = 0; k < 6; ++k) if (base[k]) { on_was += (was >> k) & 1U; on_now += (now >> k) & 1U; }
    int offset = on_was && on_now ? comp[on_now - 1][on_was - 1] : 0;
    for (unsigned k = 0; k < 6; ++k) {
        if (!base[k]) continue;                            /* switched off: stays off */
        unsigned c0 = (was >> k) & 1U, c1 = (now >> k) & 1U;
        int v = base[k];
        if (!c0 && c1 && v < GLS_ALGO_CARRIER_FLOOR) v = GLS_ALGO_CARRIER_FLOOR;
        if (c0 && !c1 && v > GLS_ALGO_MOD_CAP) v = GLS_ALGO_MOD_CAP;
        if (c1) v -= offset;
        out[k] = (uint8_t)(v < 1 ? 1 : v > 99 ? 99 : v);
    }
}

const char *gls_mode_name(unsigned mode) { return modes[mode < GLS_MODES ? mode : 0].name; }
const char *gls_mode_short(unsigned mode) { return modes[mode < GLS_MODES ? mode : 0].abbr; }
const char *gls_pc_name(unsigned pc) { return pc_names[pc % 12U]; }

GLS_SMALL void gls_init(struct gls_state *s)
{
    memset(s, 0, sizeof *s);
    s->key = 0;
    s->mode = GLS_MINOR;
    s->center = 62;   /* around D4: warm, clear of the bass */
    s->bass_low = 28; /* E1..D#2: low enough for a Wendy Carlos growl */
    s->economy = 1;
}

/* Semitones above the tonic for any degree, including negative ones. */
GLS_SMALL static int degree_offset(const struct gls_state *s, int degree)
{
    unsigned n;
    const uint8_t *sc = gls_scale(s->mode, &n);
    int oct = degree >= 0 ? degree / (int)n : -((-degree + (int)n - 1) / (int)n);
    int idx = degree - oct * (int)n;
    return oct * 12 + sc[idx];
}

GLS_SMALL unsigned gls_degree_note(const struct gls_state *s, int degree, unsigned octave_c)
{
    int base = (int)(octave_c - octave_c % 12U) + s->key;
    int note = base + degree_offset(s, degree);
    return note < 0 ? 0U : note > 127 ? 127U : (unsigned)note;
}

/* Chord tones as semitone offsets above the root, ascending, close position. */
GLS_SMALL static unsigned chord_offsets(const struct gls_state *s, unsigned degree, unsigned mods,
                              int out[GLS_MAX_NOTES], unsigned *root_pc)
{
    int d = (int)degree, root = degree_offset(s, d);
    unsigned n = 0;
    *root_pc = (unsigned)((s->key + root) % 12);
    out[n++] = 0;
    int third = degree_offset(s, d + 2) - root;
    if (mods & GLS_SUS4) third = degree_offset(s, d + 3) - root;
    else if (mods & GLS_FLIP) {
        if (third == 3) third = 4;
        else if (third == 4) third = 3;
    }
    out[n++] = third;
    out[n++] = degree_offset(s, d + 4) - root;
    if (mods & GLS_SEVENTH) out[n++] = degree_offset(s, d + 6) - root;
    /* The 9th is the scale step above the root, an octave up: this holds in
     * 7-note modes and in Messiaen modes, where d + 8 would land on the octave. */
    if (mods & GLS_ADD9) out[n++] = degree_offset(s, d + 1) + 12 - root;
    /* Keep strictly ascending (Messiaen stacks can collide after sus/flip). */
    for (unsigned i = 1; i < n; ++i)
        while (out[i] <= out[i - 1]) out[i] += 12;
    return n;
}

GLS_SMALL static void sort_notes(int *v, unsigned n)
{
    for (unsigned i = 1; i < n; ++i) {
        int x = v[i];
        unsigned j = i;
        while (j && v[j - 1] > x) { v[j] = v[j - 1]; --j; }
        v[j] = x;
    }
}

/* Drop doubled pitches after inversions; returns the new count. */
GLS_SMALL static unsigned dedupe(int *v, unsigned n)
{
    unsigned w = 0;
    for (unsigned i = 0; i < n; ++i)
        if (!w || v[i] != v[w - 1]) v[w++] = v[i];
    return w;
}

static int iabs(int x) { return x < 0 ? -x : x; }

/* Distance between two voicings: each new note to its nearest old note,
 * plus each old note to its nearest new note, so 3-to-4 note changes work. */
GLS_SMALL static int movement(const int *a, unsigned na, const uint8_t *b, unsigned nb)
{
    if (!nb) return 0;
    int cost = 0;
    for (unsigned i = 0; i < na; ++i) {
        int best = 127;
        for (unsigned j = 0; j < nb; ++j) if (iabs(a[i] - b[j]) < best) best = iabs(a[i] - b[j]);
        cost += best;
    }
    for (unsigned j = 0; j < nb; ++j) {
        int best = 127;
        for (unsigned i = 0; i < na; ++i) if (iabs(a[i] - b[j]) < best) best = iabs(a[i] - b[j]);
        cost += best;
    }
    return cost;
}

GLS_SMALL static void apply_spread(int *v, unsigned n, unsigned spread)
{
    if (spread >= 1 && n >= 3) v[1] += 12;           /* open: lift the 2nd voice */
    if (spread >= 2 && n >= 4) v[3] += 12;           /* wide: lift the 4th voice too */
    if (spread >= 2 && n == 3) v[0] -= 12;           /* wide triad: drop the bottom */
    sort_notes(v, n);
}

GLS_SMALL static void shape_from(const int *v, unsigned n, uint8_t shape[8])
{
    memset(shape, 0, 8);
    shape[0] = (uint8_t)n;
    for (unsigned i = 1; i < n && i < 8; ++i) shape[i] = (uint8_t)(v[i] - v[0]);
}

GLS_SMALL int gls_shape_find(const struct gls_state *s, const uint8_t shape[8])
{
    for (unsigned i = 0; i < s->shape_count; ++i)
        if (!memcmp(s->shape[i], shape, 8)) return (int)i;
    return -1;
}

GLS_SMALL int gls_shape_remember(struct gls_state *s, const uint8_t shape[8])
{
    int at = gls_shape_find(s, shape);
    if (at >= 0) return at;
    if (s->shape_count >= GLS_SHAPES) return -1;
    memcpy(s->shape[s->shape_count], shape, 8);
    return s->shape_count++;
}

void gls_shape_forget_all(struct gls_state *s) { s->shape_count = 0; }

GLS_SMALL void gls_shape_of(const struct gls_chord *c, uint8_t shape[8])
{
    int v[GLS_MAX_NOTES];
    for (unsigned i = 0; i < c->count; ++i) v[i] = c->note[i];
    shape_from(v, c->count, shape);
}

GLS_SMALL static unsigned build(const struct gls_state *s, unsigned degree, unsigned mods,
                      struct gls_chord *out)
{
    int off[GLS_MAX_NOTES], best[GLS_MAX_NOTES];
    unsigned root_pc, n = chord_offsets(s, degree, mods, off, &root_pc);
    int best_cost = 0x7fffffff, voice_led_cost = 0x7fffffff;
    int voice_led[GLS_MAX_NOTES] = {0};
    unsigned voice_led_n = n;

    /* Candidates: every inversion, in the octaves around the centre. */
    for (unsigned inv = 0; inv < n; ++inv) {
        int base[GLS_MAX_NOTES];
        for (unsigned i = 0; i < n; ++i) base[i] = off[i] + (i < inv ? 12 : 0);
        sort_notes(base, n);
        apply_spread(base, n, s->spread);
        unsigned m = dedupe(base, n);
        int sum = 0;
        for (unsigned i = 0; i < m; ++i) sum += base[i];
        int mean = sum / (int)m;
        int root_abs = (int)root_pc;
        int k0 = ((int)s->center - root_abs - mean) / 12;
        for (int k = k0 - 1; k <= k0 + 1; ++k) {
            int cand[GLS_MAX_NOTES] = {0}, ok = 1;
            for (unsigned i = 0; i < m; ++i) {
                cand[i] = root_abs + 12 * k + base[i];
                if (cand[i] < 24 || cand[i] > 108) ok = 0;
            }
            if (!ok) continue;
            int csum = 0;
            for (unsigned i = 0; i < m; ++i) csum += cand[i];
            int drift = iabs(csum / (int)m - (int)s->center);
            /* Without history, stay near the centre. With history, move as
             * little as possible, but never wander far from the centre. */
            int cost = movement(cand, m, s->prev, s->prev_count) * 4 + drift * 3;
            uint8_t sh[8];
            shape_from(cand, m, sh);
            if (s->economy && gls_shape_find(s, sh) < 0)
                cost += s->shape_count >= GLS_SHAPES - 4 ? 40 : 4;
            if (cost < voice_led_cost) {
                voice_led_cost = cost;
                voice_led_n = m;
                memcpy(voice_led, cand, sizeof cand);
            }
        }
    }
    memcpy(best, voice_led, sizeof best);
    best_cost = voice_led_cost;
    if (best_cost == 0x7fffffff) {           /* nothing fitted: plain root position */
        for (unsigned i = 0; i < n; ++i) best[i] = 48 + (int)root_pc + off[i];
    } else n = voice_led_n;
    if (mods & GLS_INVERT) {               /* manual override: one inversion up */
        best[0] += 12;
        sort_notes(best, n);
        n = dedupe(best, n);
        if (best[n - 1] > 108) for (unsigned i = 0; i < n; ++i) best[i] -= 12;
    }

    out->count = (uint8_t)n;
    for (unsigned i = 0; i < n; ++i) out->note[i] = (uint8_t)best[i];
    out->root_pc = (uint8_t)root_pc;
    unsigned bass = s->bass_low + ((root_pc + 12U - s->bass_low % 12U) % 12U);
    out->bass = (uint8_t)bass;
    return n;
}

GLS_SMALL unsigned gls_chord_peek(const struct gls_state *s, unsigned degree, unsigned mods, struct gls_chord *out)
{
    return build(s, degree % 7U, mods, out);
}

GLS_SMALL unsigned gls_chord(struct gls_state *s, unsigned degree, unsigned mods, struct gls_chord *out)
{
    unsigned n = build(s, degree % 7U, mods, out);
    s->prev_count = (uint8_t)n;
    memcpy(s->prev, out->note, n);
    return n;
}

GLS_SMALL void gls_chord_name(const struct gls_state *s, unsigned degree, unsigned mods, char out[12])
{
    int off[GLS_MAX_NOTES];
    unsigned root_pc, n = chord_offsets(s, degree % 7U, mods, off, &root_pc);
    const char *q;
    int third = off[1] % 12, fifth = off[2] % 12;
    int seventh = (mods & GLS_SEVENTH) ? off[3] % 12 : -1;
    if (mods & GLS_SUS4) q = seventh == 10 ? "7sus4" : seventh == 11 ? "maj7sus4" : "sus4";
    else if (third == 4 && fifth == 7) q = seventh == 11 ? "maj7" : seventh == 10 ? "7" : "";
    else if (third == 3 && fifth == 7) q = seventh == 10 ? "m7" : seventh == 11 ? "mMaj7" : "m";
    else if (third == 3 && fifth == 6) q = seventh == 9 ? "dim7" : seventh == 10 ? "m7b5" : "dim";
    else if (third == 4 && fifth == 8) q = seventh == 11 ? "+maj7" : seventh == 10 ? "+7" : "+";
    else if (third == 4 && fifth == 6) q = seventh >= 0 ? "7b5" : "b5";
    else q = "*";                            /* Messiaen colour with no common name */
    (void)n;
    size_t len = strlen(pc_names[root_pc]);
    memcpy(out, pc_names[root_pc], len);
    size_t ql = strlen(q);
    if (len + ql > 8) ql = 8 - len;
    memcpy(out + len, q, ql);
    len += ql;
    if ((mods & GLS_ADD9) && len + 3 < 12) { memcpy(out + len, "(9)", 3); len += 3; }
    out[len] = 0;
}

GLS_SMALL unsigned gls_melody_note(const struct gls_state *s, unsigned key, int octave)
{
    int c = 72 + 12 * octave;                /* melody starts at C5 by default */
    if (c < 0) c = 0;
    if (c > 120) c = 120;
    return gls_degree_note(s, (int)key, (unsigned)c);
}

GLS_SMALL unsigned gls_harp(const struct gls_chord *c, unsigned low, uint8_t out[GLS_HARP_NOTES])
{
    unsigned n = 0;
    uint16_t pcs = 0;
    for (unsigned i = 0; i < c->count; ++i) pcs |= (uint16_t)(1U << (c->note[i] % 12U));
    for (unsigned note = low; note < 128 && n < GLS_HARP_NOTES; ++note)
        if (pcs & (1U << (note % 12U))) out[n++] = (uint8_t)note;
    return n;
}

GLS_SMALL void gls_strum_start(struct gls_strum *q, const uint8_t *notes, unsigned count,
                       uint32_t now, unsigned interval_ms)
{
    if (count > GLS_HARP_NOTES) count = GLS_HARP_NOTES;
    memcpy(q->note, notes, count);
    q->count = (uint8_t)count;
    q->next = 0;
    q->interval_ms = (uint16_t)interval_ms;
    q->start = now;
}

GLS_SMALL int gls_strum_due(struct gls_strum *q, uint32_t now)
{
    if (q->next >= q->count) return -1;
    uint32_t elapsed = now - q->start;
    if (elapsed < (uint32_t)q->next * q->interval_ms) return -1;
    return q->note[q->next++];
}

/* ---- Harmony lock ---------------------------------------------------- */

GLS_SMALL uint16_t gls_scale_mask(const struct gls_state *s)
{
    unsigned n;
    const uint8_t *sc = gls_scale(s->mode, &n);
    uint16_t mask = 0;
    for (unsigned i = 0; i < n; ++i) mask |= (uint16_t)(1U << ((s->key + sc[i]) % 12U));
    return mask;
}

GLS_SMALL unsigned gls_snap(unsigned note, uint16_t mask)
{
    if (!(mask & 0xfffU) || note > 127) return note > 127 ? 127U : note;
    for (unsigned d = 0; d < 12; ++d) {
        if (note >= d && (mask & (1U << ((note - d) % 12U)))) return note - d;
        if (note + d <= 127 && (mask & (1U << ((note + d) % 12U)))) return note + d;
    }
    return note;
}

GLS_SMALL void gls_snap_table(const struct gls_state *s, int8_t delta[12])
{
    uint16_t mask = gls_scale_mask(s);
    for (unsigned pc = 0; pc < 12; ++pc) delta[pc] = (int8_t)((int)gls_snap(60 + pc, mask) - (int)(60 + pc));
}

GLS_SMALL unsigned gls_scale_step(const struct gls_state *s, unsigned note, int steps)
{
    uint16_t mask = gls_scale_mask(s);
    int n = (int)gls_snap(note, mask);
    while (steps) {
        int dir = steps > 0 ? 1 : -1, next = n;
        do next += dir; while (next >= 0 && next <= 127 && !(mask & (1U << (next % 12))));
        if (next < 0 || next > 127) break;
        n = next;
        steps -= dir;
    }
    return (unsigned)n;
}

GLS_SMALL uint16_t gls_triad_mask(const struct gls_state *s, unsigned note)
{
    unsigned n;
    const uint8_t *sc = gls_scale(s->mode, &n);
    unsigned snapped = gls_snap(note, gls_scale_mask(s));
    unsigned off = (snapped + 12U - s->key % 12U) % 12U, degree = 0;
    for (unsigned i = 0; i < n; ++i) if (sc[i] == off) degree = i;
    uint16_t mask = 0;
    for (unsigned k = 0; k < 3; ++k)
        mask |= (uint16_t)(1U << ((s->key + (unsigned)degree_offset(s, (int)(degree + 2 * k))) % 12U));
    return mask;
}

GLS_SMALL unsigned gls_mask_root(uint16_t mask, unsigned lowest_note)
{
    /* Prefer a perfect fifth, then diminished, then augmented, so an
     * inverted Ab major (C Eb Ab) is read as Ab, not as C augmented. */
    static const uint8_t fifths[3] = {7, 6, 8};
    unsigned low = lowest_note % 12U;
    for (unsigned f = 0; f < 3; ++f)
        for (unsigned i = 0; i < 12; ++i) {
            unsigned r = (low + i) % 12U;
            if (!(mask & (1U << r))) continue;
            unsigned m3 = (1U << ((r + 3) % 12)) | (1U << ((r + 4) % 12));
            if ((mask & m3) && (mask & (1U << ((r + fifths[f]) % 12)))) return r;
        }
    return low;
}

GLS_SMALL static uint16_t cell_mask(const struct gls_cell *c)
{
    uint16_t m = 0;
    for (unsigned i = 0; i < c->count; ++i) m |= (uint16_t)(1U << (c->note[i] % 12U));
    return m;
}

/* Snap every note of a cell into `mask`, keep it ascending and unique. */
GLS_SMALL static void snap_cell(struct gls_cell *c, uint16_t mask)
{
    int v[8];
    for (unsigned i = 0; i < c->count; ++i) v[i] = (int)gls_snap(c->note[i], mask);
    sort_notes(v, c->count);
    unsigned n = dedupe(v, c->count);
    for (unsigned i = 0; i < 8; ++i) c->note[i] = i < n ? (uint8_t)v[i] : 0;
    c->count = (uint8_t)n;
}

GLS_SMALL unsigned gls_conform(const struct gls_state *s, unsigned level,
                     struct gls_cell cells[3][GLS_LOCK_STEPS], const uint8_t len[3],
                     uint64_t changed[3])
{
    unsigned count = 0;
    if (changed) changed[0] = changed[1] = changed[2] = 0;
    if (level == GLS_LOCK_OFF || level >= GLS_LOCKS) return 0;
    uint16_t scale = gls_scale_mask(s);
    uint16_t gov[GLS_LOCK_STEPS];
    uint8_t gov_root[GLS_LOCK_STEPS];
    unsigned chord_len = len[1] && len[1] <= GLS_LOCK_STEPS ? len[1] : GLS_LOCK_STEPS;
    int have_chords = 0;

    for (unsigned t = 0; t < 3; ++t) {
        unsigned L = len[t] && len[t] <= GLS_LOCK_STEPS ? len[t] : GLS_LOCK_STEPS;
        for (unsigned st = 0; st < L; ++st) {
            struct gls_cell *c = &cells[t][st], before = *c;
            if (!c->velocity || !c->count) continue;
            snap_cell(c, scale);
            if (level == GLS_LOCK_CHORD && t == 1) have_chords = 1;
            if (memcmp(&before, c, sizeof before)) {
                ++count;
                if (changed) changed[t] |= 1ULL << st;
            }
        }
    }
    if (level != GLS_LOCK_CHORD || !have_chords) return count;

    /* The governing chord at each step is the last chord cell at or before
     * it, wrapping around the loop. A single note on T2 implies its triad. */
    uint16_t cur = 0;
    unsigned cur_root = 0;
    for (unsigned pass = 0; pass < 2; ++pass)
        for (unsigned st = 0; st < chord_len; ++st) {
            const struct gls_cell *c = &cells[1][st];
            if (c->velocity && c->count) {
                cur = c->count >= 2 ? cell_mask(c) : gls_triad_mask(s, c->note[0]);
                cur_root = gls_mask_root(cur, c->note[0]);
            }
            if (pass) { gov[st] = cur; gov_root[st] = (uint8_t)cur_root; }
        }

    static const uint8_t follow[2] = {0, 2};  /* bass, melody */
    for (unsigned k = 0; k < 2; ++k) {
        unsigned t = follow[k];
        unsigned L = len[t] && len[t] <= GLS_LOCK_STEPS ? len[t] : GLS_LOCK_STEPS;
        for (unsigned st = 0; st < L; ++st) {
            struct gls_cell *c = &cells[t][st], before = *c;
            if (!c->velocity || !c->count) continue;
            unsigned g = st % chord_len, strong = (st % 4U) == 0;
            uint16_t target = t == 0 ? (strong ? (uint16_t)(1U << gov_root[g]) : gov[g])
                                     : (strong ? gov[g] : scale);
            snap_cell(c, target);
            if (memcmp(&before, c, sizeof before)) {
                if (!changed || !(changed[t] & (1ULL << st))) ++count;
                if (changed) changed[t] |= 1ULL << st;
            }
        }
    }
    return count;
}

GLS_SMALL static unsigned misses(const struct gls_state *s, const uint16_t h[12])
{
    uint16_t m = gls_scale_mask(s);
    unsigned miss = 0;
    for (unsigned pc = 0; pc < 12; ++pc) if (!(m & (1U << pc))) miss += h[pc];
    return miss;
}

GLS_SMALL unsigned gls_detect_key(struct gls_state *s, const uint16_t h[12])
{
    unsigned best = misses(s, h);
    if (!best) return 0;
    struct gls_state t = *s;
    uint8_t best_key = s->key, best_mode = s->mode;
    /* Same mode first, then the 7-note modes, then Messiaen if strictly better. */
    for (unsigned pass = 0; pass < 3 && best; ++pass)
        for (unsigned m = 0; m < GLS_MODES; ++m) {
            if (pass == 0 && m != s->mode) continue;
            if (pass == 1 && m >= GLS_MESSIAEN_2) continue;
            if (pass == 2 && m < GLS_MESSIAEN_2) continue;
            for (unsigned i = 0; i < 12; ++i) {
                t.mode = (uint8_t)m;
                t.key = (uint8_t)((s->key + i) % 12U);
                unsigned miss = misses(&t, h);
                if (miss < best) { best = miss; best_key = t.key; best_mode = t.mode; }
            }
        }
    s->key = best_key;
    s->mode = best_mode;
    return best;
}
