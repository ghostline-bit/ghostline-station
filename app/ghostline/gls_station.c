/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
#include "gls_station.h"
#include "gls_perc.h"
#include "instrument.h"
#include "fm1.h"
#include <stdlib.h>
#include <string.h>

/* Physical keys: bit 0 = F3 ... bit 26 = G5. */
static const uint8_t chord_keys[7]  = {0, 2, 4, 6, 7, 9, 11};               /* F3..E4 white  */
static const uint8_t melody_keys[9] = {12, 14, 16, 18, 19, 21, 23, 24, 26};  /* F4..G5 white  */
enum {
    K_SEVENTH = 1, K_SUS4 = 3, K_ADD9 = 5, K_FLIP = 8, K_INVERT = 10,        /* F#3 G#3 A#3 C#4 D#4 */
    K_HARP = 13, K_LATCH = 15, K_KEY_DOWN = 17, K_KEY_UP = 20,               /* F#4 G#4 A#4 C#5     */
    K_MODE_DOWN = 22, K_MODE_UP = 25                                         /* D#5 F#5             */
};
#define BIT(k) (1UL << (k))
#define CHORD_MASK  (BIT(0) | BIT(2) | BIT(4) | BIT(6) | BIT(7) | BIT(9) | BIT(11))
#define MOD_MASK    (BIT(K_SEVENTH) | BIT(K_SUS4) | BIT(K_ADD9) | BIT(K_FLIP) | BIT(K_INVERT))

/* Expanded DX7 voice offsets used by fm1_open (operator 6 at 0, globals
 * from 126, algorithm 134 as in screen.c). */
enum { DX_LFO_SPEED = 137, DX_LFO_DELAY = 138, DX_LFO_PMD = 139, DX_LFO_WAVE = 142, DX_LFO_PMS = 143 };

static gls_post_fn post;
static struct gls_state st;
static unsigned keys_on, lock = GLS_LOCK_CHORD;

/* Keyboard mode */
static uint32_t prev_keys, blocked;
static int chord_key = -1;
static unsigned latched, spread_acc, strum_ms;
static struct gls_chord sounding;              /* chord notes intended to sound */
static uint8_t bass_note = 0xff, melody_held[9];
/* LATCH also holds melody and harp notes after the key is let go, like a
 * sustain pedal lifted at each new chord. Oldest first; ours to release. */
#define GLS_RING 6
static uint8_t ring[GLS_RING], ring_count;
static uint8_t harp_held[GLS_HARP_NOTES], harp_count;
static struct gls_strum chord_strum, harp_strum;
static uint32_t on_bits[GLS_PITCHED][4];        /* which notes we have turned on */
static char last_name[12];
static unsigned last_degree;                   /* chord the percussion follows */
/* Birds: Messiaen-style ornaments on the melody track (K2). */
static unsigned birds;
static struct { uint8_t note[12], n, i, cur; uint16_t step; uint32_t start; } bird;
static uint32_t rng = 0x6b8b4567UL;

/* Gamelan tuning: 1 while Ghostline owns the T1..T3 tuning tables. */
static unsigned tuned;
/* HAUNT macro (ALGO knob in keyboard mode): 0 = the sound as it was. */
static unsigned haunt, haunt_saved;
static uint8_t haunt_fx[4], haunt_send[GLS_PITCHED][2], haunt_lfo[2][5];
static void apply_tuning(void);
static unsigned melody_holds(unsigned note);
static void soften_live(void);

/* Lock */
static int8_t snap_delta[12];
static uint8_t midi_held[GLS_PITCHED][128];     /* output note + 1, 0 = none */

static unsigned channel(unsigned track) { return groove_midi_input_channel(track); }

GLS_SMALL static void refresh_tables(void)
{
    int8_t d[12];
    gls_snap_table(&st, d);
    memcpy(snap_delta, d, sizeof d);           /* 12 single-byte stores: safe for the MIDI path */
    apply_tuning();
}

/* Pelog and slendro retune T1..T3 in cents; any other mode puts back
 * 12-TET, but only on tables Ghostline itself tuned. */
GLS_SMALL static void apply_tuning(void)
{
    unsigned gamelan = gls_mode_gamelan(st.mode);
    if (!gamelan && !tuned) return;
    static const uint8_t tracks[5] = {GLS_T_BASS, GLS_T_CHORDS, GLS_T_MELODY, GLS_T_GONG, GLS_T_METAL};
    for (unsigned i = 0; i < 5; ++i) {
        unsigned t = tracks[i];
        struct groove_tuning table;
        groove_tuning_get(t, &table);
        for (unsigned pc = 0; pc < 12; ++pc)
            table.main[pc] = (int8_t)gls_gamelan_cents(st.mode, st.key, pc);
        (void)groove_tuning_set(t, &table);
    }
    tuned = gamelan;
}

GLS_SMALL void gls_station_init(gls_post_fn p)
{
    post = p;
    gls_init(&st);
    st.mode = GLS_MESSIAEN_3;                  /* the temple: Messiaen's third mode */
    st.spread = 2; spread_acc = 4;             /* wide voicings */
    bird.cur = 0xff;
    memset(melody_held, 0xff, sizeof melody_held);
    memset(midi_held, 0, sizeof midi_held);
    strum_ms = 0;
    refresh_tables();
}

const struct gls_state *gls_state_get(void) { return &st; }

/* ---- Note bookkeeping ---------------------------------------------------- */

GLS_SMALL static int note_on(unsigned track, unsigned note, unsigned velocity)
{
    if (note > 127) return 1;
    if (on_bits[track][note >> 5] & (1UL << (note & 31))) return 1;
    if (!post((uint8_t)(0x90 | channel(track)), (uint8_t)note, (uint8_t)velocity, 3)) return 0;
    on_bits[track][note >> 5] |= 1UL << (note & 31);
    return 1;
}

GLS_SMALL static int note_off(unsigned track, unsigned note)
{
    if (note > 127 || !(on_bits[track][note >> 5] & (1UL << (note & 31)))) return 1;
    if (!post((uint8_t)(0x80 | channel(track)), (uint8_t)note, 0, 3)) return 0;
    on_bits[track][note >> 5] &= ~(1UL << (note & 31));
    return 1;
}

/* A failed post makes screen.c send a global reset next poll, which kills
 * every note. Forget ours and ignore held keys until they are released. */
GLS_SMALL static int lost(uint32_t keys)
{
    memset(on_bits, 0, sizeof on_bits);
    memset(melody_held, 0xff, sizeof melody_held);
    sounding.count = 0; bass_note = 0xff; harp_count = 0;
    chord_strum.count = harp_strum.count = 0;
    chord_key = -1; latched = 0; ring_count = 0;
    bird.n = bird.i = 0; bird.cur = 0xff;
    blocked |= keys;
    return 0;
}

GLS_SMALL int gls_keys_release_all(void)
{
    for (unsigned t = 0; t < GLS_PITCHED; ++t)
        for (unsigned w = 0; w < 4; ++w)
            while (on_bits[t][w]) {
                unsigned b = 0;
                while (!(on_bits[t][w] & (1UL << b))) ++b;
                if (!note_off(t, w * 32 + b)) return 0;
            }
    memset(melody_held, 0xff, sizeof melody_held);
    sounding.count = 0; bass_note = 0xff; harp_count = 0;
    chord_strum.count = harp_strum.count = 0;
    chord_key = -1; ring_count = 0;
    bird.n = bird.i = 0; bird.cur = 0xff;
    return 1;
}

unsigned gls_keys_active(void) { return keys_on; }

GLS_SMALL int gls_keys_set_active(unsigned on)
{
    if (!on && keys_on && !gls_keys_release_all()) return 0;
    keys_on = on != 0;
    blocked = 0xffffffffUL;                    /* wait for a clean keyboard */
    return 1;
}

/* ---- Chords --------------------------------------------------------------- */

GLS_SMALL static unsigned held_mods(uint32_t keys)
{
    unsigned m = 0;
    if (keys & BIT(K_SEVENTH)) m |= GLS_SEVENTH;
    if (keys & BIT(K_SUS4))    m |= GLS_SUS4;
    if (keys & BIT(K_ADD9))    m |= GLS_ADD9;
    if (keys & BIT(K_FLIP))    m |= GLS_FLIP;
    if (keys & BIT(K_INVERT))  m |= GLS_INVERT;
    return m;
}

GLS_SMALL static int contains(const struct gls_chord *c, unsigned note)
{
    for (unsigned i = 0; i < c->count; ++i) if (c->note[i] == note) return 1;
    return 0;
}

/* keep: let a released melody note ring (latched). !keep: stop it now (a
 * ringing note is restarted by its key, or released without the latch). */
GLS_SMALL static int ring_take(unsigned note, unsigned keep)
{
    unsigned j = 0;
    for (unsigned i = 0; i < ring_count; ++i) if (ring[i] != note) ring[j++] = ring[i];
    ring_count = (uint8_t)j;
    if (!keep) return note_off(GLS_T_MELODY, note);
    if (ring_count == GLS_RING) {
        if (!note_off(GLS_T_MELODY, ring[0])) return 0;
        memmove(ring, ring + 1, GLS_RING - 1); --ring_count;
    }
    ring[ring_count++] = (uint8_t)note;
    return 1;
}

GLS_SMALL static int ring_release(unsigned harp)
{
    for (; harp && harp_count; --harp_count)
        if (!note_off(GLS_T_MELODY, harp_held[harp_count - 1])) return 0;
    while (ring_count) {
        unsigned note = ring[ring_count - 1];
        if (!melody_holds(note) && !note_off(GLS_T_MELODY, note)) return 0;
        --ring_count;
    }
    return 1;
}

GLS_SMALL static int release_chord(void)
{
    for (unsigned i = 0; i < sounding.count; ++i)
        if (!note_off(GLS_T_CHORDS, sounding.note[i])) return 0;
    if (bass_note != 0xff && !note_off(GLS_T_BASS, bass_note)) return 0;
    sounding.count = 0; bass_note = 0xff; chord_strum.count = 0;
    return 1;
}

/* Sound the chord on `degree`. Without strum only the notes that differ are
 * changed, so colour modifiers morph the chord smoothly while it is held. */
GLS_SMALL static int play_chord(unsigned degree, unsigned mods, uint32_t now)
{
    struct gls_chord next;
    gls_chord(&st, degree, mods, &next);
    if (strum_ms) {
        if (!release_chord()) return 0;
        gls_strum_start(&chord_strum, next.note, next.count, now, strum_ms);
    } else {
        for (unsigned i = 0; i < sounding.count; ++i)
            if (!contains(&next, sounding.note[i]) && !note_off(GLS_T_CHORDS, sounding.note[i])) return 0;
        for (unsigned i = 0; i < next.count; ++i)
            if (!note_on(GLS_T_CHORDS, next.note[i], 100)) return 0;
    }
    if (bass_note != next.bass) {
        if (bass_note != 0xff && !note_off(GLS_T_BASS, bass_note)) return 0;
        if (!note_on(GLS_T_BASS, next.bass, 96)) return 0;
        bass_note = next.bass;
    }
    sounding = next;
    last_degree = degree;
    gls_chord_name(&st, degree, mods, last_name);
    return 1;
}

GLS_SMALL static int degree_of(int key)
{
    for (unsigned i = 0; i < 7; ++i) if (chord_keys[i] == key) return (int)i;
    return -1;
}

GLS_SMALL static int change_key(unsigned key, unsigned mode)
{
    if (!gls_keys_release_all()) return 0;
    gls_set_key(key, mode);
    return 1;
}

/* ---- Birds ----------------------------------------------------------------
 * Messiaen's oiseaux on the melody track: each melody key may set off a short
 * call in the current mode, an octave up. Motifs are scale-degree offsets
 * (trill, falling cascade, repeated call, rising arpeggio, "merle", grace +
 * repeats); BIRDS sets how often a call answers and how long it is. */
static const int8_t bird_motif[6][8] = {
    {1, 0, 1, 0, 1, 0, 1, 0}, {6, 5, 4, 3, 2, 1, 0, 0}, {4, 4, 4, 2, 4, 4, 4, 2},
    {0, 2, 4, 6, 8, 9, 11, 13}, {5, 3, 5, 3, 7, 1, 5, 3}, {1, 0, 5, 5, 5, 7, 5, 5}};
static const uint8_t bird_step[6] = {38, 30, 70, 34, 46, 40};

GLS_SMALL static unsigned random8(void)
{
    rng = rng * 1103515245UL + 12345UL;
    return (unsigned)(rng >> 16) & 255U;
}

GLS_SMALL static unsigned melody_holds(unsigned note)
{
    for (unsigned i = 0; i < 9; ++i) if (melody_held[i] == note) return 1;
    return 0;
}

GLS_SMALL static int bird_stop(void)
{
    if (bird.cur != 0xff && !melody_holds(bird.cur) && !note_off(GLS_T_MELODY, bird.cur)) return 0;
    bird.cur = 0xff;
    return 1;
}

GLS_SMALL static int bird_call(unsigned note, uint32_t now)
{
    if (!birds || random8() >= 64U + birds * 12U) return 1;     /* 25% .. 100% */
    if (!bird_stop()) return 0;
    unsigned m = random8() % 6U, len = 3U + birds * 5U / GLS_BIRDS_MAX;
    unsigned base = note + (note < 84 ? 12U : 0U);
    bird.n = 0;
    for (unsigned k = 0; k < 8 && k < len; ++k) {
        unsigned n = gls_scale_step(&st, base, bird_motif[m][k]);
        if (n <= 108) bird.note[bird.n++] = (uint8_t)n;
    }
    /* Long settings answer twice: the call again, one scale step higher. */
    for (unsigned k = 0; birds > GLS_BIRDS_MAX / 2U && k < 4 && bird.n < 12; ++k)
        bird.note[bird.n++] = (uint8_t)gls_scale_step(&st, bird.note[k], 1);
    bird.i = 0;
    bird.step = bird_step[m];
    bird.start = now + 60U + random8();         /* a breath before it answers */
    return 1;
}

GLS_SMALL static int bird_run(uint32_t now)
{
    while (bird.i < bird.n && (int32_t)(now - (bird.start + (uint32_t)bird.i * bird.step)) >= 0) {
        if (!bird_stop()) return 0;
        unsigned n = bird.note[bird.i++];
        if (!melody_holds(n)) {
            if (!note_on(GLS_T_MELODY, n, 60U + (random8() & 31U))) return 0;
            bird.cur = (uint8_t)n;
        }
    }
    if (bird.cur != 0xff && bird.i >= bird.n &&
        (int32_t)(now - (bird.start + (uint32_t)bird.n * bird.step + bird.step)) >= 0)
        return bird_stop();
    return 1;
}

unsigned gls_birds_level(void) { return birds; }
unsigned gls_strum_level(void) { return strum_ms; }
unsigned gls_spread_level(void) { return st.spread; }
const char *gls_chord_text(void) { return last_name; }
unsigned gls_chord_degree(void) { return last_degree; }
unsigned gls_chord_sounding(void) { return sounding.count != 0 || chord_strum.count != 0; }

/* ---- Keyboard poll --------------------------------------------------------- */

GLS_SMALL int gls_keys_poll(uint32_t keys, int octave, const int16_t knob[4], uint32_t now)
{
    if (!keys_on) return 1;
    blocked &= keys;                           /* a released key is usable again */
    keys &= ~blocked;
    uint32_t down = keys & ~prev_keys, up = prev_keys & ~keys;
    unsigned mods = held_mods(keys), old_mods = held_mods(prev_keys);
    prev_keys = keys;

    /* K1 HAUNT, K2 BIRDS, K3 STRUM, K4 SPREAD. */
    gls_haunt_turn(knob[0]);
    if (knob[1]) {
        int v = (int)birds + knob[1];
        birds = (unsigned)(v < 0 ? 0 : v > (int)GLS_BIRDS_MAX ? (int)GLS_BIRDS_MAX : v);
    }
    if (knob[2]) {
        int v = (int)strum_ms + 5 * knob[2];
        strum_ms = (unsigned)(v < 0 ? 0 : v > 150 ? 150 : v);
    }
    if (knob[3]) {
        int acc = (int)spread_acc + knob[3];
        spread_acc = (unsigned)(acc < 0 ? 0 : acc > 4 ? 4 : acc);
        if (st.spread != spread_acc / 2) {
            st.spread = (uint8_t)(spread_acc / 2);
            if (chord_key >= 0 && !play_chord((unsigned)degree_of(chord_key), mods, now)) return lost(keys);
        }
    }

    /* Key and mode changes release everything first. */
    if (down & BIT(K_KEY_DOWN)) return change_key((st.key + 11U) % 12U, st.mode) ? 1 : lost(keys);
    if (down & BIT(K_KEY_UP))   return change_key((st.key + 1U) % 12U, st.mode) ? 1 : lost(keys);
    if (down & BIT(K_MODE_DOWN)) return change_key(st.key, (st.mode + GLS_MODES - 1U) % GLS_MODES) ? 1 : lost(keys);
    if (down & BIT(K_MODE_UP))   return change_key(st.key, (st.mode + 1U) % GLS_MODES) ? 1 : lost(keys);

    if (down & BIT(K_LATCH)) {
        latched = !latched;
        if (!latched && !ring_release(!(keys & BIT(K_HARP)))) return lost(keys);
        if (!latched && !(keys & CHORD_MASK)) {
            if (!release_chord()) return lost(keys);
            chord_key = -1;
        }
    }

    /* Chords: the newest chord key wins; modifiers re-colour the held chord. */
    int pressed = -1;
    for (unsigned i = 0; i < 7; ++i) if (down & BIT(chord_keys[i])) pressed = chord_keys[i];
    if (pressed >= 0) {
        chord_key = pressed;
        if (!ring_release(latched && !(keys & BIT(K_HARP)))) return lost(keys); /* pedal lifted */
        if (!play_chord((unsigned)degree_of(pressed), mods, now)) return lost(keys);
    } else if (chord_key >= 0 && (up & BIT(chord_key))) {
        int other = -1;
        for (unsigned i = 0; i < 7; ++i) if (keys & BIT(chord_keys[i])) other = chord_keys[i];
        if (other >= 0) {
            chord_key = other;
            if (!play_chord((unsigned)degree_of(other), mods, now)) return lost(keys);
        } else if (!latched) {
            if (!release_chord()) return lost(keys);
            chord_key = -1;
        }
    } else if (chord_key >= 0 && mods != old_mods && (keys & BIT(chord_key))) {
        if (!play_chord((unsigned)degree_of(chord_key), mods, now)) return lost(keys);
    }
    for (int note; (note = gls_strum_due(&chord_strum, now)) >= 0;)
        if (!note_on(GLS_T_CHORDS, (unsigned)note, 100)) return lost(keys);

    /* Harp: chord tones swept upwards on the melody track. */
    if ((down & BIT(K_HARP)) && sounding.count) {
        for (unsigned i = 0; i < harp_count; ++i) if (!note_off(GLS_T_MELODY, harp_held[i])) return lost(keys);
        harp_count = (uint8_t)gls_harp(&sounding, sounding.note[0], harp_held);
        gls_strum_start(&harp_strum, harp_held, harp_count, now, strum_ms ? strum_ms : 45);
    }
    for (int note; (note = gls_strum_due(&harp_strum, now)) >= 0;)
        if (!note_on(GLS_T_MELODY, (unsigned)note, 90)) return lost(keys);
    if ((up & BIT(K_HARP)) && !latched) {
        for (unsigned i = 0; i < harp_count; ++i) if (!note_off(GLS_T_MELODY, harp_held[i])) return lost(keys);
        harp_count = 0; harp_strum.count = 0;
    }

    /* Melody: nine scale keys, one note each. With BIRDS up, a key can
     * also set off a bird call above it. */
    for (unsigned i = 0; i < 9; ++i) {
        uint32_t b = BIT(melody_keys[i]);
        if ((up & b) && melody_held[i] != 0xff) {
            unsigned note = melody_held[i];
            melody_held[i] = 0xff;
            if (!ring_take(note, latched)) return lost(keys);
        }
        if (down & b) {
            unsigned note = gls_melody_note(&st, i, octave);
            if (!ring_take(note, 0)) return lost(keys);  /* a ringing note restarts */
            if (!note_on(GLS_T_MELODY, note, 104)) return lost(keys);
            melody_held[i] = (uint8_t)note;
            if (!bird_call(note, now)) return lost(keys);
        }
    }
    if (!bird_run(now)) return lost(keys);
    return 1;
}

/* ---- Harmony lock ------------------------------------------------------------ */

unsigned gls_lock_level(void) { return lock; }

GLS_SMALL void gls_lock_set(unsigned level)
{
    if (level >= GLS_LOCKS) level = GLS_LOCK_OFF;
    lock = level;
}

void gls_lock_cycle(void) { gls_lock_set((lock + 1U) % GLS_LOCKS); }

GLS_SMALL void gls_set_key(unsigned key, unsigned mode)
{
    st.key = (uint8_t)(key % 12U);
    st.mode = (uint8_t)(mode % GLS_MODES);
    gls_shape_forget_all(&st);
    refresh_tables();
}

GLS_SMALL static int pitched(unsigned track)
{
    return track < GLS_PITCHED && groove_track_role(track) != GROOVE_TRACK_OFF && !groove_pad_count(track);
}

GLS_SMALL unsigned gls_lock_note(unsigned track, unsigned note)
{
    if (!lock || !pitched(track) || note > 127) return note;
    int n = (int)note + snap_delta[note % 12U];
    return n < 0 ? note : n > 127 ? 127U : (unsigned)n;
}

GLS_SMALL unsigned gls_lock_step(unsigned track, unsigned note, int delta)
{
    if (!lock || !pitched(track)) {
        int n = (int)note + delta;
        return n < 0 ? 0U : n > 127 ? 127U : (unsigned)n;
    }
    return gls_scale_step(&st, note, delta);
}

GLS_SMALL void gls_station_midi_filter(uint8_t *m, size_t n)
{
    if (n != 3 || (m[0] & 0xe0U) != 0x80U) return;       /* note on/off only */
    unsigned ch = m[0] & 15U, track = GLS_PITCHED;
    for (unsigned t = 0; t < GLS_PITCHED; ++t)
        if (groove_track_role(t) != GROOVE_TRACK_OFF && channel(t) == ch && !groove_pad_count(t)) { track = t; break; }
    if (track >= GLS_PITCHED || m[1] > 127) return;
    unsigned off = (m[0] & 0xf0U) == 0x80U || m[2] == 0;
    if (off) {
        unsigned in = m[1];
        if (midi_held[track][in]) { m[1] = (uint8_t)(midi_held[track][in] - 1U); midi_held[track][in] = 0; }
        return;
    }
    if (!lock) return;
    unsigned out = gls_lock_note(track, m[1]);
    midi_held[track][m[1]] = (uint8_t)(out + 1U);
    m[1] = (uint8_t)out;
}

GLS_SMALL void gls_station_project_loaded(void)
{
    /* The loaded project owns its tuning and effects now: forget what
     * gamelan and HAUNT would otherwise restore over it. */
    tuned = 0;
    haunt = haunt_saved = 0;
    soften_live();
    apply_tuning();
}

void gls_station_tick(uint32_t now) { (void)now; }

/* ---- Layout and status ------------------------------------------------------------ */

GLS_SMALL static void fm_set(unsigned track, unsigned parameter, unsigned value)
{
    uint8_t patch[156];
    struct groove_fm_controls controls;
    if (groove_fm_copy(track, patch, &controls)) return;
    int delta = (int)value - (int)patch[parameter];
    if (delta) groove_fm_edit(track, parameter, delta);
}

GLS_SMALL static void send_set(unsigned track, unsigned reverb)
{
    uint8_t sends[2];
    groove_sends_get(track, sends);
    if (reverb != sends[0]) groove_sends_edit(track, 0, (int)reverb - (int)sends[0]);
}

/* ---- HAUNT ---------------------------------------------------------------------
 * One knob towards a haunted, cavernous scene, using only the built-in effects:
 * reverb time, return and sends up, delay feedback and sends up, and a slow
 * pitch drift on the DX7 chords and melody. Every value is interpolated from
 * the sound as it was when HAUNT left zero, and HAUNT 0 puts all of it back. */
static const uint8_t lfo_param[5] = {DX_LFO_WAVE, DX_LFO_SPEED, DX_LFO_DELAY, DX_LFO_PMD, DX_LFO_PMS};

GLS_SMALL static int lerp(unsigned from, unsigned to)
{
    return (int)from + ((int)to - (int)from) * (int)haunt / (int)GLS_HAUNT_MAX;
}

GLS_SMALL static void effect_set(unsigned parameter, int value)
{
    uint8_t now[4];
    groove_effects_get(now);
    if (value != now[parameter]) groove_effects_edit(parameter, value - (int)now[parameter]);
}

GLS_SMALL static void sends_set(unsigned track, unsigned parameter, int value)
{
    uint8_t now[2];
    groove_sends_get(track, now);
    if (value != now[parameter]) groove_sends_edit(track, parameter, value - (int)now[parameter]);
}

GLS_SMALL static void haunt_lfo_snapshot(void)
{
    uint8_t patch[156];
    struct groove_fm_controls controls;
    for (unsigned i = 0; i < 2; ++i) {
        if (groove_fm_copy(GLS_T_CHORDS + i, patch, &controls)) { memset(haunt_lfo[i], 0xff, 5); continue; }
        for (unsigned p = 0; p < 5; ++p) haunt_lfo[i][p] = patch[lfo_param[p]];
    }
}

GLS_SMALL static void haunt_snapshot(void)
{
    groove_effects_get(haunt_fx);
    for (unsigned t = 0; t < GLS_PITCHED; ++t) groove_sends_get(t, haunt_send[t]);
    haunt_lfo_snapshot();
    haunt_saved = 1;
}

GLS_SMALL static void haunt_apply(void)
{
    if (!haunt && !haunt_saved) return;
    if (!haunt_saved) haunt_snapshot();
    const uint8_t *fx = haunt_fx;
    effect_set(0, lerp(fx[0], 127));                         /* reverb time: longest */
    effect_set(2, lerp(fx[2], fx[2] > 90 ? fx[2] : 90));     /* delay feedback ~0.57 */
    effect_set(3, lerp(fx[3], fx[3] > 110 ? fx[3] : 110));   /* effect return       */
    for (unsigned t = 0; t < GLS_PITCHED; ++t) {
        if (groove_track_role(t) == GROOVE_TRACK_OFF) continue;
        sends_set(t, 0, lerp(haunt_send[t][0], t == GLS_T_BASS ? 9 : 15));
        if (t != GLS_T_BASS) sends_set(t, 1, lerp(haunt_send[t][1], 10));
    }
    for (unsigned i = 0; i < 2; ++i) {
        const uint8_t *l = haunt_lfo[i];
        if (l[0] == 0xff) continue;                          /* not a DX7 at snapshot */
        unsigned track = GLS_T_CHORDS + i, drift = haunt != 0;
        fm_set(track, DX_LFO_WAVE, drift && !l[3] ? 0U : l[0]);   /* triangle if no vibrato yet */
        fm_set(track, DX_LFO_SPEED, (unsigned)lerp(l[1], 8));     /* slow */
        fm_set(track, DX_LFO_DELAY, (unsigned)lerp(l[2], 0));
        fm_set(track, DX_LFO_PMD, (unsigned)lerp(l[3], 45));
        fm_set(track, DX_LFO_PMS, drift && l[4] < 3 ? 3U : l[4]);
    }
    if (!haunt) haunt_saved = 0;                             /* back to the original */
}

GLS_SMALL void gls_haunt_turn(int delta)
{
    if (!delta) return;
    int v = (int)haunt + delta;
    v = v < 0 ? 0 : v > (int)GLS_HAUNT_MAX ? (int)GLS_HAUNT_MAX : v;
    if ((unsigned)v == haunt) return;
    haunt = (unsigned)v;
    haunt_apply();
}

unsigned gls_haunt_level(void) { return haunt; }

/* Soft notes on a loaded DX7 track (gls_soften_patch). */
GLS_SMALL void gls_soften(unsigned track)
{
    uint8_t was[156], soft[156];
    struct groove_fm_controls controls;
    if (groove_fm_copy(track, was, &controls)) return;
    memcpy(soft, was, sizeof soft);
    if (!gls_soften_patch(soft, track < GLS_PITCHED ? GLS_SOFT_ATTACK : 99U)) return;
    for (unsigned i = 0; i < sizeof soft; ++i)
        if (soft[i] != was[i]) groove_fm_edit(track, i, (int)soft[i] - (int)was[i]);
}

GLS_SMALL static void soften_live(void)
{
    for (unsigned t = 0; t < GLS_PITCHED; ++t) gls_soften(t);
}

/* ---- ALGO rebalance -------------------------------------------------------------
 * Levels are always computed from a snapshot taken on the algorithm the
 * sound was made for, so going back there restores it exactly. A level
 * changed by hand (anything other than what we last wrote) or another track
 * takes a fresh snapshot. */
static uint8_t algo_base_alg[GLS_PITCHED], algo_base[GLS_PITCHED][6], algo_written[GLS_PITCHED][6];

GLS_SMALL int gls_algo_turn(unsigned track, int delta)
{
    uint8_t patch[156];
    struct groove_fm_controls controls;
    if (!delta || track >= GLS_PITCHED) return 0;
    if (groove_fm_copy(track, patch, &controls)) return -1;    /* not a DX7 track */
    uint8_t now[6];
    for (unsigned k = 0; k < 6; ++k) now[k] = patch[(5U - k) * 21U + 16U];   /* OP1..OP6 output level */
    unsigned alg = patch[134] & 31U;
    if (memcmp(now, algo_written[track], 6)) {     /* new voice or hand edit: new reference */
        algo_base_alg[track] = (uint8_t)alg;
        memcpy(algo_base[track], now, 6);
    }
    int next = (int)alg + delta;
    next = next < 0 ? 0 : next > 31 ? 31 : next;
    if ((unsigned)next == alg) return 0;
    groove_fm_edit(track, 134, next - (int)alg);
    uint8_t out[6];
    gls_algo_levels(algo_base[track], algo_base_alg[track], (unsigned)next, out);
    for (unsigned k = 0; k < 6; ++k)
        if (out[k] != now[k]) groove_fm_edit(track, (5U - k) * 21U + 16U, (int)out[k] - (int)now[k]);
    memcpy(algo_written[track], out, 6);
    return 0;
}

/* ---- Perform controls --------------------------------------------------------- */
GLS_SMALL int gls_mode_turn(int delta)
{
    if (!delta) return 1;
    int m = ((int)st.mode + delta) % (int)GLS_MODES;
    return change_key(st.key, (unsigned)(m < 0 ? m + (int)GLS_MODES : m));
}

/* Chords and melody share one DX7 voice: PRESETS steps both. HAUNT's drift
 * is taken again from the new voice so it keeps haunting. */
GLS_SMALL int gls_voice_turn(int delta)
{
    if (!delta) return 1;
    if (!gls_keys_release_all()) return 0;
    groove_control_edit(GLS_T_CHORDS, delta, 0, 0);
    groove_control_edit(GLS_T_MELODY, delta, 0, 0);
    gls_soften(GLS_T_CHORDS); gls_soften(GLS_T_MELODY);
    if (haunt) { haunt_lfo_snapshot(); haunt_apply(); }
    return 1;
}

GLS_SMALL int gls_four_track_setup(void)
{
    static const uint8_t source[6] = {GROOVE_DX7, GROOVE_DX7, GROOVE_DX7, GROOVE_808, GROOVE_DX7, GROOVE_DX7};
    static const uint8_t reverb[6] = {2, 9, 12, 4, 10, 8};   /* dense reverb on chords/melody/gongs, dry bass */
    int r;
    if (!gls_keys_release_all()) return -1;
    for (unsigned t = 6; t < GROOVE_TRACKS; ++t) {
        int role = (int)groove_track_role(t);
        if (role != GROOVE_TRACK_OFF && (r = groove_settings_track(t, 0, GROOVE_TRACK_OFF - role))) return r;
    }
    for (unsigned t = 0; t < 6; ++t) {
        int role = (int)groove_track_role(t);
        if (role != GROOVE_TRACK_NORMAL && (r = groove_settings_track(t, 0, GROOVE_TRACK_NORMAL - role))) return r;
        if (groove_source_type(t) != source[t] && (r = groove_source_set(t, source[t]))) return r;
        send_set(t, reverb[t]);
    }
    groove_mono_set(GLS_T_BASS, 1);
    groove_mono_set(GLS_T_CHORDS, 0);
    groove_mono_set(GLS_T_MELODY, 0);
    groove_mono_set(GLS_T_GONG, 0);
    groove_mono_set(GLS_T_METAL, 0);
    /* Ondes Martenot feel on the melody: delayed sine vibrato, about 5 Hz. */
    fm_set(GLS_T_MELODY, DX_LFO_WAVE, 4);
    fm_set(GLS_T_MELODY, DX_LFO_SPEED, 34);
    fm_set(GLS_T_MELODY, DX_LFO_DELAY, 35);
    fm_set(GLS_T_MELODY, DX_LFO_PMD, 7);
    fm_set(GLS_T_MELODY, DX_LFO_PMS, 3);
    soften_live();
    apply_tuning();
    return gls_perc_setup();
}

