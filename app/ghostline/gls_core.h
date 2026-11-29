/* SPDX-License-Identifier: GPL-3.0-only
 *
 * Ghostline Station core: an always-in-key chord and melody engine.
 *
 * Pure C99, no SDK dependency, no heap, no floating point. Everything here
 * runs in the FM-1 control task, never in the audio callback, and every
 * table lives in flash (const). It can be unit tested on a desktop compiler.
 */
#ifndef GLS_CORE_H
#define GLS_CORE_H
#include <stdint.h>
#include "gls_attr.h"

enum { GLS_MAX_NOTES = 6, GLS_HARP_NOTES = 8, GLS_SHAPES = 16, GLS_MELODY_KEYS = 9 };

/* Modes. From GLS_MESSIAEN_2 on, the "colour" modes: Messiaen's modes of
 * limited transposition 2..7, then two Javanese gamelan scales. Pelog and
 * slendro are played on the nearest 12-TET keys and retuned in cents
 * (gls_gamelan_cents) so the instrument sounds the gamelan intervals. */
enum gls_mode {
    GLS_MAJOR, GLS_MINOR, GLS_DORIAN, GLS_PHRYGIAN, GLS_LYDIAN,
    GLS_MIXOLYDIAN, GLS_HARMONIC_MINOR, GLS_MESSIAEN_2, GLS_MESSIAEN_3,
    GLS_MESSIAEN_4, GLS_MESSIAEN_5, GLS_MESSIAEN_6, GLS_MESSIAEN_7,
    GLS_PELOG, GLS_SLENDRO,
    GLS_MODES
};

/* Chord colour modifiers, held on the black keys. Combine freely. */
enum gls_mod {
    GLS_SEVENTH = 1U << 0, /* add the scale's 7th above the root          */
    GLS_SUS4    = 1U << 1, /* replace the 3rd with the 4th                */
    GLS_ADD9    = 1U << 2, /* add the scale's 9th                         */
    GLS_FLIP    = 1U << 3, /* swap major/minor 3rd (borrowed chord)       */
    GLS_INVERT  = 1U << 4  /* override voice leading: next inversion up   */
};

struct gls_chord {
    uint8_t count;                  /* notes in `note`, ascending           */
    uint8_t note[GLS_MAX_NOTES];  /* MIDI notes for the chord track       */
    uint8_t bass;                   /* MIDI root for the bass track         */
    uint8_t root_pc;                /* 0..11, C = 0                         */
};

struct gls_state {
    uint8_t key;        /* tonic pitch class 0..11                          */
    uint8_t mode;       /* enum gls_mode                                  */
    uint8_t spread;     /* 0 close, 1 open, 2 wide                          */
    uint8_t center;     /* MIDI note the chord voicings gravitate to        */
    uint8_t bass_low;   /* lowest MIDI note for the bass root (default 28)  */
    uint8_t economy;    /* 1: prefer chord shapes already in the cache      */
    /* Voice leading memory: the last chord that sounded. */
    uint8_t prev_count;
    uint8_t prev[GLS_MAX_NOTES];
    /* Mirror of the firmware's 16-slot chord table: count, then offsets of
     * each note above the lowest note. A shape is reused by every root. */
    uint8_t shape_count;
    uint8_t shape[GLS_SHAPES][8];
};

void gls_init(struct gls_state *s);
const uint8_t *gls_scale(unsigned mode, unsigned *length);
const char *gls_mode_name(unsigned mode);
const char *gls_mode_short(unsigned mode);   /* at most 6 chars, for the status line */
const char *gls_pc_name(unsigned pc);
/* Gamelan retuning: cents to add to pitch class `pc` (0..11, absolute) for
 * `mode` in `key`. Zero for every 12-TET mode and every non-scale note. */
int gls_gamelan_cents(unsigned mode, unsigned key, unsigned pc);
static inline unsigned gls_mode_gamelan(unsigned mode) { return mode == GLS_PELOG || mode == GLS_SLENDRO; }

/* Scale degree (0 = tonic, may exceed the scale length) to MIDI, placed in
 * the octave that starts at the C at or below `octave_c`. */
unsigned gls_degree_note(const struct gls_state *s, int degree, unsigned octave_c);

/* Build the chord on scale degree 0..6 with modifiers. Applies voice leading
 * against the previous chord, the spread setting and (in economy mode) the
 * shape cache. Updates the voice-leading memory. Returns the note count. */
unsigned gls_chord(struct gls_state *s, unsigned degree, unsigned mods, struct gls_chord *out);

/* Same chord, but without touching state: for previews and names. */
unsigned gls_chord_peek(const struct gls_state *s, unsigned degree, unsigned mods, struct gls_chord *out);

/* Chord symbol such as "Cm7", "Ebsus4", "F#dim". `out` needs 12 bytes. */
void gls_chord_name(const struct gls_state *s, unsigned degree, unsigned mods, char out[12]);

/* Melody key 0..8 to MIDI. Keys run up the scale from the tonic, so a
 * 7-note mode gives degrees 1..7, the octave and the 9th. */
unsigned gls_melody_note(const struct gls_state *s, unsigned key, int octave);

/* Omnichord-style harp: chord tones only, ascending over about two octaves
 * from `low`. Returns the note count (at most GLS_HARP_NOTES). */
unsigned gls_harp(const struct gls_chord *c, unsigned low, uint8_t out[GLS_HARP_NOTES]);

/* Shape cache, matching the firmware's chord table format. */
void gls_shape_of(const struct gls_chord *c, uint8_t shape[8]);
int gls_shape_find(const struct gls_state *s, const uint8_t shape[8]);
int gls_shape_remember(struct gls_state *s, const uint8_t shape[8]); /* slot or -1 when full */
void gls_shape_forget_all(struct gls_state *s);

/* Small fixed strum queue: notes leave one by one, `interval_ms` apart. */
struct gls_strum {
    uint8_t count, next;
    uint8_t note[GLS_HARP_NOTES];
    uint16_t interval_ms;
    uint32_t start;
};
void gls_strum_start(struct gls_strum *q, const uint8_t *notes, unsigned count,
                       uint32_t now, unsigned interval_ms);
/* Returns the next due note, or -1 when nothing is due yet or the queue is empty.
 * Uses unsigned subtraction so it survives the millisecond clock wrapping. */
int gls_strum_due(struct gls_strum *q, uint32_t now);
static inline int gls_strum_busy(const struct gls_strum *q) { return q->next < q->count; }

/* ---- ALGO rebalance ----------------------------------------------------
 * Carriers per DX7 algorithm 0..31, bit n = OP n+1 (same routing as the
 * FM-1 engine's algorithm table). */
extern const uint8_t gls_dx7_carriers[32];
/* Output levels (OP1..OP6, 0..99) for `new_alg`, from levels that were set
 * for `base_alg`: operators that become carriers are raised so they are
 * heard, ex-carriers that become modulators are capped so they do not turn
 * harsh, level-0 operators stay off, and every carrier is offset by the
 * loudness change of the carrier count. new_alg == base_alg returns `base`. */
void gls_algo_levels(const uint8_t base[6], unsigned base_alg, unsigned new_alg, uint8_t out[6]);
enum { GLS_ALGO_CARRIER_FLOOR = 82, GLS_ALGO_MOD_CAP = 78 };

/* ---- Soft notes (anti-click) -------------------------------------------
 * On an expanded 156-byte DX7 voice: caps the carriers' attack rate (R1) at
 * `attack_max` and release rate (R4) at GLS_SOFT_RELEASE, and turns
 * oscillator key sync on, so a note neither starts nor stops with a click.
 * The ADSR overlay (ENV page) then shapes the note inside that envelope.
 * Returns 1 if the voice changed. */
enum { GLS_SOFT_ATTACK = 85, GLS_SOFT_RELEASE = 60 };
unsigned gls_soften_patch(uint8_t patch[156], unsigned attack_max);

/* ---- Harmony lock ------------------------------------------------------
 * Pitch-class masks: bit n set = pitch class n (C = bit 0) is allowed. */
enum gls_lock { GLS_LOCK_OFF, GLS_LOCK_SCALE, GLS_LOCK_CHORD, GLS_LOCKS };

uint16_t gls_scale_mask(const struct gls_state *s);
/* Nearest note whose pitch class is in `mask`; ties go down. */
unsigned gls_snap(unsigned note, uint16_t mask);
/* Per pitch class signed correction, so an interrupt-time MIDI filter can
 * quantize with one table lookup: out = note + delta[note % 12]. */
void gls_snap_table(const struct gls_state *s, int8_t delta[12]);
/* Move `note` by `steps` scale degrees (for step editing with a knob). */
unsigned gls_scale_step(const struct gls_state *s, unsigned note, int steps);
/* Diatonic triad mask on the scale degree nearest to `note`. */
uint16_t gls_triad_mask(const struct gls_state *s, unsigned note);
/* Root of a chord mask: the pitch class with a third and a fifth above it
 * inside the mask, else the lowest note's pitch class. */
unsigned gls_mask_root(uint16_t mask, unsigned lowest_note);

/* One sequencer cell as seen by the lock. count 0 or velocity 0 = empty. */
struct gls_cell { uint8_t velocity, count, note[8]; };
enum { GLS_LOCK_STEPS = 64 };

/* Conform the three pitched tracks so every step works with every other:
 *   SCALE: every note on T1..T3 is snapped into the key.
 *   CHORD: also, T2 defines the harmony; on each beat (every 4th step) the
 *          bass plays the governing chord's root and the melody a chord tone,
 *          between beats the bass stays on chord tones, the melody on scale tones.
 * `len` are the loop lengths (16..64). Returns the number of cells changed;
 * `changed` (64-bit per track, may be NULL) marks which. */
unsigned gls_conform(const struct gls_state *s, unsigned level,
                     struct gls_cell cells[3][GLS_LOCK_STEPS], const uint8_t len[3],
                     uint64_t changed[3]);

/* Pick the key that fits existing notes: keeps the current mode when it can
 * fit with zero wrong notes, otherwise searches every key and mode. Returns
 * the number of notes that still fall outside the chosen scale. */
unsigned gls_detect_key(struct gls_state *s, const uint16_t pc_histogram[12]);

#endif
