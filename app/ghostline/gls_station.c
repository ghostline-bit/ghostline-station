/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
#include "gls_station.h"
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
static uint8_t harp_held[GLS_HARP_NOTES], harp_count;
static struct gls_strum chord_strum, harp_strum;
static uint32_t on_bits[GLS_PITCHED][4];        /* which notes we have turned on */
static char last_name[12];
static unsigned status_dirty = 1;

/* Lock */
static int8_t snap_delta[12];
static uint8_t midi_held[GLS_PITCHED][128];     /* output note + 1, 0 = none */
static unsigned conform_pending, was_recording;
static uint32_t conform_after;

static unsigned channel(unsigned track) { return groove_midi_input_channel(track); }

static void refresh_tables(void)
{
    int8_t d[12];
    gls_snap_table(&st, d);
    memcpy(snap_delta, d, sizeof d);           /* 12 single-byte stores: safe for the MIDI path */
    status_dirty = 1;
}

void gls_station_init(gls_post_fn p)
{
    post = p;
    gls_init(&st);
    memset(melody_held, 0xff, sizeof melody_held);
    memset(midi_held, 0, sizeof midi_held);
    strum_ms = 0;
    refresh_tables();
}

const struct gls_state *gls_state_get(void) { return &st; }

/* ---- Note bookkeeping ---------------------------------------------------- */

static int note_on(unsigned track, unsigned note, unsigned velocity)
{
    if (note > 127) return 1;
    if (on_bits[track][note >> 5] & (1UL << (note & 31))) return 1;
    if (!post((uint8_t)(0x90 | channel(track)), (uint8_t)note, (uint8_t)velocity, 3)) return 0;
    on_bits[track][note >> 5] |= 1UL << (note & 31);
    return 1;
}

static int note_off(unsigned track, unsigned note)
{
    if (note > 127 || !(on_bits[track][note >> 5] & (1UL << (note & 31)))) return 1;
    if (!post((uint8_t)(0x80 | channel(track)), (uint8_t)note, 0, 3)) return 0;
    on_bits[track][note >> 5] &= ~(1UL << (note & 31));
    return 1;
}

/* A failed post makes screen.c send a global reset next poll, which kills
 * every note. Forget ours and ignore held keys until they are released. */
static int lost(uint32_t keys)
{
    memset(on_bits, 0, sizeof on_bits);
    memset(melody_held, 0xff, sizeof melody_held);
    sounding.count = 0; bass_note = 0xff; harp_count = 0;
    chord_strum.count = harp_strum.count = 0;
    chord_key = -1; latched = 0;
    blocked |= keys;
    return 0;
}

int gls_keys_release_all(void)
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
    chord_key = -1;
    return 1;
}

unsigned gls_keys_active(void) { return keys_on; }

int gls_keys_set_active(unsigned on)
{
    if (!on && keys_on && !gls_keys_release_all()) return 0;
    keys_on = on != 0;
    blocked = 0xffffffffUL;                    /* wait for a clean keyboard */
    status_dirty = 1;
    return 1;
}

/* ---- Chords --------------------------------------------------------------- */

static unsigned held_mods(uint32_t keys)
{
    unsigned m = 0;
    if (keys & BIT(K_SEVENTH)) m |= GLS_SEVENTH;
    if (keys & BIT(K_SUS4))    m |= GLS_SUS4;
    if (keys & BIT(K_ADD9))    m |= GLS_ADD9;
    if (keys & BIT(K_FLIP))    m |= GLS_FLIP;
    if (keys & BIT(K_INVERT))  m |= GLS_INVERT;
    return m;
}

static int contains(const struct gls_chord *c, unsigned note)
{
    for (unsigned i = 0; i < c->count; ++i) if (c->note[i] == note) return 1;
    return 0;
}

static int release_chord(void)
{
    for (unsigned i = 0; i < sounding.count; ++i)
        if (!note_off(GLS_T_CHORDS, sounding.note[i])) return 0;
    if (bass_note != 0xff && !note_off(GLS_T_BASS, bass_note)) return 0;
    sounding.count = 0; bass_note = 0xff; chord_strum.count = 0;
    return 1;
}

/* Sound the chord on `degree`. Without strum only the notes that differ are
 * changed, so colour modifiers morph the chord smoothly while it is held. */
static int play_chord(unsigned degree, unsigned mods, uint32_t now)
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
    gls_chord_name(&st, degree, mods, last_name);
    status_dirty = 1;
    /* Recording: remember the voicing so later chords reuse table slots. */
    uint8_t shape[8];
    gls_shape_of(&next, shape);
    if (groove_edit_recording()) gls_shape_remember(&st, shape);
    return 1;
}

static int degree_of(int key)
{
    for (unsigned i = 0; i < 7; ++i) if (chord_keys[i] == key) return (int)i;
    return -1;
}

static int change_key(unsigned key, unsigned mode)
{
    if (!gls_keys_release_all()) return 0;
    gls_set_key(key, mode);
    return 1;
}

/* ---- Keyboard poll --------------------------------------------------------- */

int gls_keys_poll(uint32_t keys, int octave, const int16_t knob[4], uint32_t now)
{
    if (!keys_on) return 1;
    blocked &= keys;                           /* a released key is usable again */
    keys &= ~blocked;
    uint32_t down = keys & ~prev_keys, up = prev_keys & ~keys;
    unsigned mods = held_mods(keys), old_mods = held_mods(prev_keys);
    prev_keys = keys;

    /* K1 spread, K2 strum, K3 brightness, K4 vibrato. */
    if (knob[0]) {
        int acc = (int)spread_acc + knob[0];
        spread_acc = (unsigned)(acc < 0 ? 0 : acc > 4 ? 4 : acc);
        if (st.spread != spread_acc / 2) {
            st.spread = (uint8_t)(spread_acc / 2);
            if (chord_key >= 0 && !play_chord((unsigned)degree_of(chord_key), mods, now)) return lost(keys);
        }
    }
    if (knob[1]) {
        int v = (int)strum_ms + 5 * knob[1];
        strum_ms = (unsigned)(v < 0 ? 0 : v > 150 ? 150 : v);
    }
    if (knob[2]) {
        groove_control_edit(GLS_T_CHORDS, 0, 0, knob[2]);
        groove_control_edit(GLS_T_MELODY, 0, 0, knob[2]);
    }
    if (knob[3]) groove_fm_edit(GLS_T_MELODY, DX_LFO_PMD, knob[3]);

    /* Key and mode changes release everything first. */
    if (down & BIT(K_KEY_DOWN)) return change_key((st.key + 11U) % 12U, st.mode) ? 1 : lost(keys);
    if (down & BIT(K_KEY_UP))   return change_key((st.key + 1U) % 12U, st.mode) ? 1 : lost(keys);
    if (down & BIT(K_MODE_DOWN)) return change_key(st.key, (st.mode + GLS_MODES - 1U) % GLS_MODES) ? 1 : lost(keys);
    if (down & BIT(K_MODE_UP))   return change_key(st.key, (st.mode + 1U) % GLS_MODES) ? 1 : lost(keys);

    if (down & BIT(K_LATCH)) {
        latched = !latched;
        status_dirty = 1;
        if (!latched && !(keys & CHORD_MASK) && !release_chord()) return lost(keys);
        if (!latched && !(keys & CHORD_MASK)) chord_key = -1;
    }

    /* Chords: the newest chord key wins; modifiers re-colour the held chord. */
    int pressed = -1;
    for (unsigned i = 0; i < 7; ++i) if (down & BIT(chord_keys[i])) pressed = chord_keys[i];
    if (pressed >= 0) {
        chord_key = pressed;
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
    if (up & BIT(K_HARP)) {
        for (unsigned i = 0; i < harp_count; ++i) if (!note_off(GLS_T_MELODY, harp_held[i])) return lost(keys);
        harp_count = 0; harp_strum.count = 0;
    }

    /* Melody: nine scale keys, one note each. */
    for (unsigned i = 0; i < 9; ++i) {
        uint32_t b = BIT(melody_keys[i]);
        if ((up & b) && melody_held[i] != 0xff) {
            if (!note_off(GLS_T_MELODY, melody_held[i])) return lost(keys);
            melody_held[i] = 0xff;
        }
        if (down & b) {
            unsigned note = gls_melody_note(&st, i, octave);
            if (!note_on(GLS_T_MELODY, note, 104)) return lost(keys);
            melody_held[i] = (uint8_t)note;
        }
    }
    return 1;
}

/* ---- Harmony lock ------------------------------------------------------------ */

unsigned gls_lock_level(void) { return lock; }

void gls_lock_set(unsigned level)
{
    if (level >= GLS_LOCKS) level = GLS_LOCK_OFF;
    if (level > lock) conform_pending = 1;
    lock = level;
    status_dirty = 1;
}

void gls_lock_cycle(void) { gls_lock_set((lock + 1U) % GLS_LOCKS); }

void gls_set_key(unsigned key, unsigned mode)
{
    st.key = (uint8_t)(key % 12U);
    st.mode = (uint8_t)(mode % GLS_MODES);
    gls_shape_forget_all(&st);
    refresh_tables();
    if (lock) conform_pending = 1;
}

static int pitched(unsigned track)
{
    return track < GLS_PITCHED && groove_track_role(track) != GROOVE_TRACK_OFF && !groove_pad_count(track);
}

unsigned gls_lock_note(unsigned track, unsigned note)
{
    if (!lock || !pitched(track) || note > 127) return note;
    int n = (int)note + snap_delta[note % 12U];
    return n < 0 ? note : n > 127 ? 127U : (unsigned)n;
}

unsigned gls_lock_step(unsigned track, unsigned note, int delta)
{
    if (!lock || !pitched(track)) {
        int n = (int)note + delta;
        return n < 0 ? 0U : n > 127 ? 127U : (unsigned)n;
    }
    return gls_scale_step(&st, note, delta);
}

void gls_station_midi_filter(uint8_t *m, size_t n)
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

/* Read T1..T3 out of a project snapshot into lock cells. */
static void load_cells(const struct groove_project *p, struct gls_cell cells[3][GLS_LOCK_STEPS],
                       uint8_t len[3], uint16_t *hist)
{
    memset(cells, 0, sizeof(struct gls_cell) * 3 * GLS_LOCK_STEPS);
    for (unsigned t = 0; t < GLS_PITCHED; ++t) {
        len[t] = (uint8_t)groove_sequence_length(t);
        if (!pitched(t) || groove_track_role(t) != GROOVE_TRACK_NORMAL) continue;
        for (unsigned s = 0; s < GLS_LOCK_STEPS; ++s) {
            const struct groove_step *v = &p->step[t][s];
            struct gls_cell *c = &cells[t][s];
            if (!v->velocity) continue;
            unsigned id = v->drums & 31U;
            const uint8_t *shape = id && id <= GROOVE_CHORDS ? p->sequence.chord[id - 1] : NULL;
            c->velocity = v->velocity;
            c->note[0] = v->note;
            c->count = 1;
            if (shape && shape[0] >= 2)
                for (unsigned i = 1; i < shape[0] && i < 8 && v->note + shape[i] <= 127; ++i)
                    c->note[c->count++] = (uint8_t)(v->note + shape[i]);
            if (hist) for (unsigned i = 0; i < c->count; ++i) ++hist[c->note[i] % 12U];
        }
    }
}

struct conform_work { struct groove_project project; struct gls_cell cells[3][GLS_LOCK_STEPS]; };

/* Returns cells changed, or -1 when memory or the snapshot failed. */
static int conform_now(int detect)
{
    struct conform_work *w = malloc(sizeof *w); /* ~6 KiB, control task only, freed below */
    if (!w) return -1;
    if (groove_arrangement_capture(&w->project)) { free(w); return -1; }
    uint8_t len[3];
    uint16_t hist[12] = {0};
    uint64_t changed[3];
    load_cells(&w->project, w->cells, len, detect ? hist : NULL);
    if (detect) { gls_detect_key(&st, hist); refresh_tables(); }
    int moved = (int)gls_conform(&st, lock, w->cells, len, changed);
    for (unsigned t = 0; t < GLS_PITCHED && moved; ++t)
        for (unsigned s = 0; s < GLS_LOCK_STEPS; ++s) {
            if (!(changed[t] & (1ULL << s))) continue;
            const struct gls_cell *c = &w->cells[t][s];
            const struct groove_step *v = &w->project.step[t][s];
            unsigned was_chord = (v->drums & 31U) != 0;
            if (c->count == 1 && !was_chord)
                groove_sequence_edit(t, s, c->note[0], c->velocity);
            else if (groove_sequence_chord(t, s, c->note, c->count, c->velocity) == -2)
                groove_sequence_edit(t, s, c->note[0], c->velocity);  /* chord table full: keep shape, fix root */
        }
    free(w);
    return moved;
}

void gls_station_project_loaded(void)
{
    conform_pending = 2;                       /* 2 = detect the key first */
}

void gls_station_tick(uint32_t now)
{
    unsigned recording = groove_edit_recording();
    if (was_recording && !recording && lock) { conform_pending = conform_pending ? conform_pending : 1; conform_after = now + 150U; }
    was_recording = recording;
    if (!conform_pending || recording) return;
    if ((int32_t)(now - conform_after) < 0) return;
    int detect = conform_pending == 2;
    if (!lock && !detect) { conform_pending = 0; return; }
    if (conform_now(detect) >= 0) conform_pending = 0;
    else conform_after = now + 500U;           /* retry later if memory was busy */
}

/* ---- Layout and status ------------------------------------------------------------ */

static void fm_set(unsigned track, unsigned parameter, unsigned value)
{
    uint8_t patch[156];
    struct groove_fm_controls controls;
    if (groove_fm_copy(track, patch, &controls)) return;
    int delta = (int)value - (int)patch[parameter];
    if (delta) groove_fm_edit(track, parameter, delta);
}

static void send_set(unsigned track, unsigned reverb)
{
    uint8_t sends[2];
    groove_sends_get(track, sends);
    if (reverb != sends[0]) groove_sends_edit(track, 0, (int)reverb - (int)sends[0]);
}

int gls_four_track_setup(void)
{
    static const uint8_t source[4] = {GROOVE_DX7, GROOVE_DX7, GROOVE_DX7, GROOVE_808};
    static const uint8_t length[4] = {64, 64, 64, 16};   /* 4 bars of 16ths; drums loop 1 bar */
    static const uint8_t reverb[4] = {2, 9, 12, 4};      /* dense reverb on chords/melody, dry bass */
    int r;
    if (!gls_keys_release_all()) return -1;
    for (unsigned t = 4; t < GROOVE_TRACKS; ++t) {
        int role = (int)groove_track_role(t);
        if (role != GROOVE_TRACK_OFF && (r = groove_settings_track(t, 0, GROOVE_TRACK_OFF - role))) return r;
    }
    for (unsigned t = 0; t < 4; ++t) {
        int role = (int)groove_track_role(t);
        if (role != GROOVE_TRACK_NORMAL && (r = groove_settings_track(t, 0, GROOVE_TRACK_NORMAL - role))) return r;
        if (groove_source_type(t) != source[t] && (r = groove_source_set(t, source[t]))) return r;
        groove_sequence_length_set(t, length[t]);
        send_set(t, reverb[t]);
    }
    groove_mono_set(GLS_T_BASS, 1);
    groove_mono_set(GLS_T_CHORDS, 0);
    groove_mono_set(GLS_T_MELODY, 0);
    /* Ondes Martenot feel on the melody: delayed sine vibrato, about 5 Hz. */
    fm_set(GLS_T_MELODY, DX_LFO_WAVE, 4);
    fm_set(GLS_T_MELODY, DX_LFO_SPEED, 34);
    fm_set(GLS_T_MELODY, DX_LFO_DELAY, 35);
    fm_set(GLS_T_MELODY, DX_LFO_PMD, 7);
    fm_set(GLS_T_MELODY, DX_LFO_PMS, 3);
    status_dirty = 1;
    return 0;
}

int gls_status(char out[24])
{
    static const char *const level[GLS_LOCKS] = {"FREE", "SCALE", "CHORD"};
    if (!status_dirty) return 0;
    status_dirty = 0;
    const char *k = gls_pc_name(st.key), *m = gls_mode_name(st.mode);
    size_t n = 0;
    #define PUT(str) do { const char *p_ = (str); while (*p_ && n < 23) out[n++] = *p_++; } while (0)
    PUT(k); PUT(" ");
    if (st.mode >= GLS_MESSIAEN_2) PUT(st.mode == GLS_MESSIAEN_2 ? "MESS2" : "MESS3"); else PUT(m);
    if (keys_on && last_name[0]) { PUT(" "); PUT(last_name); }
    PUT(" "); PUT(latched && keys_on ? "LATCH" : level[lock]);
    #undef PUT
    out[n] = 0;
    return 1;
}
