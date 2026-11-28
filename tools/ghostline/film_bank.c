/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 *
 * GHOSTLINE FILM: a 32-voice DX7 bank for the FM-1 (gamelan, Messiaen,
 * tribal, haunted film textures). Load it in the workbench as a DX7 32-voice
 * bank (SysEx): no firmware update needed.
 *
 * Build and write the bank (any C compiler):
 *   cc -std=c99 -O2 tools/ghostline/film_bank.c -o /tmp/film_bank
 *   /tmp/film_bank ghostline_film.syx
 *
 * Audition and level-match with the FM-1 simulator's DX7 engine
 * (renders one WAV per voice and calibrates loudness on the factory bank):
 *   cc -std=gnu99 -O2 -w -DGLS_RENDER -DFM1_HOST_TEST -Iweb/synth -Iweb/engine \
 *      -Ithird_party/synth -Iapp/synth -Iapp -Isdk/include tools/ghostline/film_bank.c \
 *      web/synth/dx7*.c web/synth/fixed.c web/synth/adsr.c -o /tmp/film_bank
 *   /tmp/film_bank ghostline_film.syx wav-folder
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* One operator in DX7 VCED order (21 bytes):
 * R1-R4 L1-L4, break point, left/right depth, left/right curve,
 * rate scaling, AMS, key velocity, output level, mode, coarse, fine, detune. */
#define ENV(r1, r2, r3, r4, l1, l2, l3, l4) r1, r2, r3, r4, l1, l2, l3, l4
#define FLAT 39, 0, 0, 0, 0                 /* no keyboard level scaling       */
#define TAME 39, 0, 18, 0, 0                /* a little darker up the keyboard */
#define OP(env, ks, rs, ams, kvs, ol, fc, ff, det) {env, ks, rs, ams, kvs, ol, 0, fc, ff, det}
#define OFF {ENV(99, 99, 99, 99, 0, 0, 0, 0), FLAT, 0, 0, 0, 0, 0, 1, 0, 7}

/* Envelopes used across the bank. */
#define E_STRIKE   ENV(99, 34, 26, 42, 99, 72, 0, 0)   /* bronze: strike, ringing decay */
#define E_RING     ENV(95, 22, 18, 30, 99, 80, 0, 0)   /* long ring                     */
#define E_GONG     ENV(80, 16, 14, 22, 99, 86, 0, 0)   /* very long ring                */
#define E_MSTRIKE  ENV(99, 50, 35, 45, 99, 50, 0, 0)   /* modulator: brightness falls   */
#define E_MCLICK   ENV(99, 75, 50, 55, 99, 0, 0, 0)    /* modulator: short click        */
#define E_PLUCK    ENV(99, 42, 30, 50, 99, 45, 0, 0)
#define E_HIT      ENV(99, 45, 32, 45, 99, 0, 0, 0)    /* drum body                     */
#define E_NOISEHIT ENV(99, 72, 60, 70, 99, 0, 0, 0)
#define E_ORGAN    ENV(75, 20, 20, 60, 99, 99, 99, 0)
#define E_SWELL    ENV(45, 30, 25, 42, 99, 95, 92, 0)
#define E_PAD      ENV(32, 25, 20, 36, 99, 95, 94, 0)
#define E_MPAD     ENV(30, 20, 20, 40, 99, 90, 85, 0)  /* modulator opening slowly      */
#define E_SUSTAIN  ENV(60, 30, 25, 50, 99, 95, 90, 0)
#define E_BOW      ENV(28, 20, 16, 30, 99, 95, 90, 0)

/* Pitch envelope R1-R4 L1-L4 (50 = no shift). The DX7 starts at L4. */
#define PEG_FLAT   {99, 99, 99, 99, 50, 50, 50, 50}
#define PEG_DROP   {62, 99, 99, 99, 50, 50, 50, 58}     /* falls into pitch: drums      */
#define PEG_SAG    {28, 30, 99, 99, 50, 50, 50, 53}     /* gong: settles slowly         */
#define PEG_RISE   {40, 99, 99, 99, 50, 50, 50, 46}     /* ghost: slides up into pitch  */

/* LFO: speed, delay, PMD, AMD, key sync, wave (0 tri, 4 sine, 5 S/H), PMS. */
#define LFO_NONE   {35, 0, 0, 0, 1, 0, 0}
#define LFO_VIB    {33, 45, 7, 0, 0, 4, 3}               /* delayed singer's vibrato     */
#define LFO_ONDES  {34, 38, 12, 0, 0, 4, 4}              /* Martenot vibrato             */
#define LFO_OMBAK  {22, 0, 0, 14, 0, 4, 0}               /* gamelan beating (amp)        */
#define LFO_DRIFT  {18, 0, 6, 0, 0, 0, 3}                /* slow haunted drift           */
#define LFO_GUST   {12, 0, 0, 45, 0, 0, 0}               /* wind gusts (amp)             */
#define LFO_RATTLE {86, 0, 0, 60, 0, 5, 0}               /* random grains (amp)          */
#define LFO_BREATH {26, 0, 0, 40, 0, 4, 0}

struct voice {
    const char *name;                 /* 10 characters max                         */
    uint8_t alg, fb, key_sync, transpose; /* alg 1..32, transpose 24 = none          */
    uint8_t peg[8], lfo[7];
    uint8_t op[6][21];                /* OP1 .. OP6                                */
    uint8_t note;                     /* audition note                             */
    uint16_t hold_ms;                 /* audition: key held this long              */
};

static const struct voice bank[32] = {
    /* ---- Gamelan ---------------------------------------------------------- */
    {"SARON     ", 5, 0, 1, 24, PEG_FLAT, LFO_OMBAK, {  /* metallophone; OP5 beats against OP1 (ombak) */
        OP(E_STRIKE, FLAT, 2, 1, 3, 99, 1, 0, 7),  OP(E_MSTRIKE, TAME, 2, 0, 3, 70, 3, 50, 7),
        OP(E_PLUCK, FLAT, 3, 0, 2, 78, 4, 80, 7),  OP(E_MCLICK, TAME, 3, 0, 2, 58, 1, 41, 7),
        OP(E_STRIKE, FLAT, 2, 1, 3, 88, 1, 0, 10), OP(E_MSTRIKE, TAME, 2, 0, 3, 52, 3, 50, 7)}, 72, 1500},
    {"BONANG    ", 5, 0, 1, 24, PEG_FLAT, LFO_OMBAK, {  /* kettle gong: soft strike, nasal ring */
        OP(E_RING, FLAT, 2, 1, 3, 99, 1, 0, 7),    OP(E_MSTRIKE, TAME, 2, 0, 3, 62, 1, 41, 7),
        OP(E_PLUCK, FLAT, 3, 0, 2, 72, 2, 95, 7),  OP(E_MCLICK, TAME, 3, 0, 2, 50, 1, 0, 7),
        OP(E_RING, FLAT, 2, 1, 3, 86, 1, 0, 11),   OP(E_MSTRIKE, TAME, 2, 0, 3, 48, 1, 41, 7)}, 67, 1800},
    {"GENDER    ", 5, 0, 1, 24, PEG_FLAT, LFO_OMBAK, {  /* thin bronze keys, long and tender */
        OP(E_RING, FLAT, 1, 1, 4, 99, 1, 0, 7),    OP(E_MSTRIKE, TAME, 1, 0, 3, 50, 3, 0, 7),
        OP(E_RING, FLAT, 2, 1, 3, 70, 3, 0, 7),    OP(E_MCLICK, TAME, 2, 0, 2, 40, 1, 0, 7),
        OP(E_RING, FLAT, 1, 1, 4, 90, 1, 0, 9),    OP(E_MSTRIKE, TAME, 1, 0, 3, 44, 3, 0, 7)}, 72, 2200},
    {"GONG AGENG", 5, 0, 1, 12, PEG_SAG, LFO_OMBAK, {   /* the great gong, an octave down */
        OP(E_GONG, FLAT, 0, 1, 2, 99, 0, 0, 7),    OP(E_MPAD, FLAT, 0, 0, 2, 66, 0, 41, 7),
        OP(E_GONG, FLAT, 0, 1, 2, 88, 0, 0, 10),   OP(E_MSTRIKE, FLAT, 0, 0, 2, 56, 1, 41, 7),
        OP(E_RING, FLAT, 1, 0, 2, 60, 1, 37, 7),   OP(E_MCLICK, FLAT, 1, 0, 2, 45, 3, 50, 7)}, 48, 4000},
    {"KEMPUL    ", 5, 0, 1, 24, PEG_SAG, LFO_OMBAK, {
        OP(E_GONG, FLAT, 1, 1, 3, 99, 0, 0, 7),    OP(E_MSTRIKE, FLAT, 1, 0, 2, 64, 0, 41, 7),
        OP(E_GONG, FLAT, 1, 1, 3, 86, 0, 0, 10),   OP(E_MSTRIKE, FLAT, 1, 0, 2, 52, 1, 41, 7),
        OP(E_RING, FLAT, 2, 0, 2, 58, 1, 37, 7),   OP(E_MCLICK, FLAT, 2, 0, 2, 44, 3, 50, 7)}, 55, 3000},
    {"SLENTHEM  ", 5, 0, 1, 12, PEG_FLAT, LFO_OMBAK, {  /* low bronze with a soft hum */
        OP(E_RING, FLAT, 1, 1, 3, 99, 1, 0, 7),    OP(E_MSTRIKE, TAME, 1, 0, 2, 55, 1, 0, 7),
        OP(E_RING, FLAT, 1, 1, 3, 88, 1, 0, 10),   OP(E_MSTRIKE, TAME, 1, 0, 2, 45, 2, 0, 7),
        OP(E_RING, FLAT, 1, 0, 2, 70, 0, 0, 7),    OP(E_MCLICK, TAME, 1, 0, 2, 40, 1, 0, 7)}, 55, 2500},

    /* ---- Messiaen ---------------------------------------------------------- */
    {"CELESTA   ", 5, 0, 1, 36, PEG_FLAT, LFO_NONE, {
        OP(E_PLUCK, FLAT, 3, 0, 4, 99, 1, 0, 7),   OP(E_MCLICK, TAME, 3, 0, 3, 58, 14, 0, 7),
        OP(E_PLUCK, FLAT, 3, 0, 4, 82, 1, 0, 9),   OP(E_MSTRIKE, TAME, 3, 0, 3, 40, 1, 0, 7),
        OP(E_HIT, FLAT, 4, 0, 3, 62, 4, 0, 7),     OP(E_MCLICK, TAME, 4, 0, 2, 36, 1, 0, 7)}, 72, 1200},
    {"MESS ORGAN", 32, 2, 0, 24, PEG_FLAT, LFO_NONE, { /* drawbars 16' 8' 4' 2 2/3' 2' 1 1/3' */
        OP(E_ORGAN, FLAT, 0, 0, 0, 84, 0, 0, 7),   OP(E_ORGAN, FLAT, 0, 0, 0, 90, 1, 0, 7),
        OP(E_ORGAN, FLAT, 0, 0, 0, 82, 2, 0, 7),   OP(E_ORGAN, FLAT, 0, 0, 0, 76, 3, 0, 7),
        OP(E_ORGAN, FLAT, 0, 0, 0, 74, 4, 0, 7),   OP(E_ORGAN, TAME, 0, 0, 0, 66, 6, 0, 7)}, 60, 2500},
    {"ONDES     ", 1, 0, 0, 24, PEG_FLAT, LFO_ONDES, {  /* nearly pure, with Martenot vibrato */
        OP(E_SUSTAIN, FLAT, 1, 0, 2, 99, 1, 0, 7), OP(E_SUSTAIN, TAME, 1, 0, 3, 46, 1, 0, 7),
        OP(E_SUSTAIN, FLAT, 1, 0, 2, 58, 2, 0, 7), OP(E_SUSTAIN, TAME, 1, 0, 2, 30, 1, 0, 7),
        OFF, OFF}, 72, 2500},
    {"OISEAUX   ", 5, 4, 1, 36, PEG_FLAT, LFO_NONE, {  /* birdsong piano: bright attack */
        OP(E_PLUCK, FLAT, 3, 0, 5, 99, 1, 0, 7),   OP(E_MSTRIKE, TAME, 3, 0, 5, 70, 5, 0, 7),
        OP(E_PLUCK, FLAT, 3, 0, 4, 74, 3, 0, 7),   OP(E_MCLICK, TAME, 3, 0, 4, 58, 7, 0, 7),
        OP(E_PLUCK, FLAT, 3, 0, 5, 86, 1, 0, 8),   OP(E_MSTRIKE, TAME, 3, 0, 4, 72, 1, 0, 7)}, 72, 900},
    {"TURANGALIL", 22, 5, 0, 24, PEG_FLAT, LFO_VIB, {   /* glassy brass swell */
        OP(E_SWELL, FLAT, 1, 0, 2, 99, 1, 0, 7),   OP(E_MPAD, TAME, 1, 0, 3, 74, 1, 0, 7),
        OP(E_SWELL, FLAT, 1, 0, 2, 84, 1, 0, 5),   OP(E_SWELL, FLAT, 1, 0, 2, 76, 2, 0, 7),
        OP(E_SWELL, FLAT, 1, 0, 2, 84, 1, 0, 9),   OP(E_MPAD, TAME, 1, 0, 3, 68, 1, 0, 7)}, 60, 3000},

    /* ---- Haunted / film ----------------------------------------------------- */
    {"DARK CHOIR", 1, 0, 0, 24, PEG_FLAT, LFO_VIB, {
        OP(E_PAD, FLAT, 0, 0, 1, 99, 1, 0, 7),     OP(E_MPAD, TAME, 0, 0, 1, 58, 1, 0, 7),
        OP(E_PAD, FLAT, 0, 0, 1, 90, 1, 0, 10),    OP(E_MPAD, TAME, 0, 0, 1, 42, 3, 0, 7),
        OP(E_MPAD, TAME, 0, 0, 1, 36, 1, 0, 7),    OFF}, 57, 3500},
    {"HAUNT PAD ", 5, 0, 0, 24, PEG_FLAT, LFO_DRIFT, {   /* three detuned pairs, opening slowly */
        OP(E_PAD, FLAT, 0, 0, 1, 99, 1, 0, 4),     OP(E_MPAD, TAME, 0, 0, 1, 56, 1, 0, 7),
        OP(E_PAD, FLAT, 0, 0, 1, 94, 1, 0, 7),     OP(E_MPAD, TAME, 0, 0, 1, 50, 2, 0, 7),
        OP(E_PAD, FLAT, 0, 0, 1, 94, 1, 0, 11),    OP(E_MPAD, TAME, 0, 0, 1, 54, 1, 0, 7)}, 57, 4000},
    {"DRONE LOW ", 1, 6, 0, 12, PEG_FLAT, LFO_BREATH, { /* evolving low drone */
        OP(E_PAD, FLAT, 0, 0, 0, 99, 0, 0, 7),     OP(E_MPAD, FLAT, 0, 2, 0, 70, 1, 0, 7),
        OP(E_PAD, FLAT, 0, 0, 0, 86, 1, 0, 9),     OP(E_MPAD, FLAT, 0, 1, 0, 50, 2, 0, 7),
        OP(E_MPAD, FLAT, 0, 0, 0, 42, 3, 0, 7),    OP(E_MPAD, FLAT, 0, 0, 0, 46, 1, 0, 7)}, 43, 4000},
    {"GHOST VOX ", 1, 0, 0, 36, PEG_RISE, LFO_ONDES, {  /* eerie whistle, slides up */
        OP(E_SWELL, FLAT, 1, 0, 2, 99, 1, 0, 7),   OP(E_SWELL, TAME, 1, 0, 2, 30, 2, 0, 7),
        OP(E_SWELL, FLAT, 1, 0, 2, 82, 1, 0, 12),  OP(E_SWELL, TAME, 1, 0, 2, 20, 1, 0, 7),
        OFF, OFF}, 69, 3000},
    {"GLASS HARM", 5, 0, 0, 24, PEG_FLAT, LFO_OMBAK, {  /* glass harmonica */
        OP(E_BOW, FLAT, 1, 1, 2, 99, 1, 0, 7),     OP(E_BOW, TAME, 1, 0, 2, 32, 1, 0, 7),
        OP(E_BOW, FLAT, 1, 1, 2, 70, 2, 0, 7),     OP(E_BOW, TAME, 1, 0, 2, 26, 4, 0, 7),
        OP(E_BOW, FLAT, 1, 1, 2, 86, 1, 0, 9),     OP(E_BOW, TAME, 1, 0, 2, 26, 1, 0, 7)}, 72, 3000},
    {"MUSIC BOX ", 5, 0, 1, 36, PEG_FLAT, LFO_NONE, {
        OP(E_PLUCK, FLAT, 3, 0, 4, 99, 1, 0, 7),   OP(E_MSTRIKE, TAME, 3, 0, 4, 70, 3, 0, 7),
        OP(E_HIT, FLAT, 4, 0, 3, 68, 4, 0, 7),     OP(E_MCLICK, TAME, 4, 0, 3, 52, 7, 7, 7),
        OP(E_PLUCK, FLAT, 3, 0, 4, 82, 1, 0, 9),   OP(E_MCLICK, TAME, 3, 0, 3, 48, 5, 0, 7)}, 72, 1200},
    {"BOWED METL", 1, 0, 0, 24, PEG_FLAT, LFO_DRIFT, {  /* bowed cymbal / waterphone */
        OP(E_BOW, FLAT, 1, 0, 1, 99, 1, 0, 7),     OP(E_BOW, FLAT, 1, 0, 1, 68, 2, 76, 7),
        OP(E_BOW, FLAT, 1, 0, 1, 80, 3, 50, 7),    OP(E_BOW, FLAT, 1, 0, 1, 58, 1, 41, 7),
        OP(E_BOW, FLAT, 1, 0, 1, 44, 5, 40, 7),    OP(E_BOW, FLAT, 1, 0, 1, 36, 1, 0, 7)}, 60, 3500},
    {"SINGINGBWL", 32, 0, 1, 24, PEG_FLAT, LFO_NONE, { /* singing bowl partials, beating */
        OP(E_GONG, FLAT, 1, 0, 2, 92, 1, 0, 7),    OP(E_GONG, FLAT, 1, 0, 2, 80, 2, 71, 7),
        OP(E_GONG, FLAT, 2, 0, 2, 66, 5, 33, 7),   OP(E_GONG, FLAT, 1, 0, 2, 86, 1, 0, 11),
        OP(E_GONG, FLAT, 1, 0, 2, 74, 2, 71, 4),   OP(E_RING, FLAT, 2, 0, 2, 52, 8, 60, 7)}, 60, 4000},
    {"CATHEDRAL ", 5, 0, 0, 24, PEG_FLAT, LFO_DRIFT, {  /* bell + pad + sub in one */
        OP(E_GONG, FLAT, 1, 0, 3, 94, 1, 0, 7),    OP(E_MSTRIKE, TAME, 1, 0, 3, 66, 3, 50, 7),
        OP(E_PAD, FLAT, 0, 0, 1, 88, 1, 0, 9),     OP(E_MPAD, TAME, 0, 0, 1, 44, 1, 0, 7),
        OP(E_PAD, FLAT, 0, 0, 1, 84, 0, 0, 7),     OP(E_MPAD, TAME, 0, 0, 1, 30, 1, 0, 7)}, 60, 4000},
    {"FILM STRGS", 2, 6, 0, 24, PEG_FLAT, LFO_VIB, {
        OP(E_SWELL, FLAT, 1, 0, 2, 99, 1, 0, 7),   OP(E_SWELL, TAME, 1, 0, 2, 74, 1, 0, 7),
        OP(E_SWELL, FLAT, 1, 0, 2, 92, 1, 0, 10),  OP(E_SWELL, TAME, 1, 0, 2, 70, 1, 0, 7),
        OP(E_MPAD, TAME, 1, 0, 2, 40, 3, 0, 7),    OP(E_MPAD, TAME, 1, 0, 2, 30, 1, 0, 7)}, 60, 3000},
    {"LOW BRASS ", 1, 6, 0, 12, PEG_FLAT, LFO_VIB, {    /* dark horns swelling */
        OP(E_SWELL, FLAT, 1, 0, 3, 99, 1, 0, 7),   OP(E_MPAD, TAME, 1, 0, 4, 80, 1, 0, 7),
        OP(E_SWELL, FLAT, 1, 0, 3, 88, 1, 0, 9),   OP(E_MPAD, TAME, 1, 0, 4, 66, 1, 0, 7),
        OP(E_MPAD, TAME, 1, 0, 3, 50, 1, 0, 7),    OP(E_MPAD, TAME, 1, 0, 3, 50, 1, 0, 7)}, 48, 3000},

    /* ---- Tribal ------------------------------------------------------------- */
    /* Drums: two detuned bodies (OP1, OP3) with a click each, plus a skin
     * noise (OP5 carrier fed by the self-feedback noise of OP6). */
    {"TAIKO     ", 5, 7, 1, 12, PEG_DROP, LFO_NONE, {
        OP(E_HIT, FLAT, 2, 0, 2, 99, 0, 0, 7),     OP(E_MCLICK, FLAT, 2, 0, 2, 62, 0, 41, 7),
        OP(E_HIT, FLAT, 2, 0, 2, 96, 0, 0, 10),    OP(E_MCLICK, FLAT, 2, 0, 2, 52, 1, 0, 7),
        OP(E_NOISEHIT, FLAT, 3, 0, 2, 72, 3, 0, 7),OP(E_NOISEHIT, FLAT, 3, 0, 2, 92, 9, 30, 7)}, 48, 800},
    {"DJEMBE    ", 5, 7, 1, 24, PEG_DROP, LFO_NONE, {
        OP(E_HIT, FLAT, 3, 0, 2, 99, 1, 0, 7),     OP(E_MCLICK, FLAT, 3, 0, 2, 58, 1, 41, 7),
        OP(E_HIT, FLAT, 3, 0, 2, 92, 1, 0, 10),    OP(E_MCLICK, FLAT, 3, 0, 2, 50, 2, 0, 7),
        OP(E_NOISEHIT, FLAT, 3, 0, 2, 78, 5, 0, 7),OP(E_NOISEHIT, FLAT, 3, 0, 2, 92, 11, 0, 7)}, 55, 500},
    {"LOG DRUM  ", 5, 0, 1, 24, PEG_FLAT, LFO_NONE, {   /* hollow wood */
        OP(E_HIT, FLAT, 3, 0, 2, 99, 1, 0, 7),     OP(E_MCLICK, FLAT, 3, 0, 2, 52, 1, 0, 7),
        OP(E_NOISEHIT, FLAT, 3, 0, 2, 70, 2, 76, 7), OP(E_MCLICK, FLAT, 3, 0, 2, 40, 1, 0, 7),
        OP(E_NOISEHIT, FLAT, 4, 0, 2, 54, 5, 40, 7), OFF}, 60, 600},
    {"KALIMBA   ", 5, 0, 1, 24, PEG_FLAT, LFO_NONE, {
        OP(E_PLUCK, FLAT, 3, 0, 2, 99, 1, 0, 7),   OP(E_MCLICK, TAME, 3, 0, 2, 60, 6, 0, 7),
        OP(E_HIT, FLAT, 3, 0, 2, 60, 5, 80, 7),    OP(E_MCLICK, TAME, 3, 0, 3, 40, 1, 0, 7),
        OP(E_PLUCK, FLAT, 3, 0, 4, 80, 1, 0, 9),   OP(E_MCLICK, TAME, 3, 0, 3, 46, 3, 0, 7)}, 67, 1200},
    {"DIDGERIDOO", 1, 7, 0, 12, PEG_FLAT, LFO_BREATH, {
        OP(E_SUSTAIN, FLAT, 0, 0, 1, 99, 1, 0, 7), OP(E_SUSTAIN, FLAT, 0, 3, 1, 78, 1, 0, 7),
        OP(E_SUSTAIN, FLAT, 0, 0, 1, 80, 0, 0, 7), OP(E_SUSTAIN, FLAT, 0, 1, 1, 60, 1, 0, 7),
        OP(E_SUSTAIN, FLAT, 0, 0, 1, 50, 1, 0, 7), OP(E_SUSTAIN, FLAT, 0, 0, 1, 42, 1, 0, 7)}, 40, 3000},
    {"TRIBAL BAS", 1, 5, 1, 12, PEG_FLAT, LFO_NONE, {   /* two bass carriers, growl chain on OP3 */
        OP(ENV(99, 50, 35, 50, 99, 80, 60, 0), FLAT, 2, 0, 2, 99, 1, 0, 7),
        OP(E_MSTRIKE, FLAT, 2, 0, 2, 74, 1, 0, 7),
        OP(ENV(99, 50, 35, 50, 99, 80, 60, 0), FLAT, 2, 0, 2, 92, 0, 0, 7),
        OP(E_MCLICK, FLAT, 2, 0, 2, 56, 1, 0, 7),   OP(E_MSTRIKE, FLAT, 2, 0, 2, 46, 1, 0, 7),
        OP(E_MSTRIKE, FLAT, 2, 0, 2, 54, 1, 0, 7)}, 43, 1200},
    {"SUB BOOM  ", 31, 7, 1, 12, PEG_DROP, LFO_NONE, {  /* cinematic impact */
        OP(ENV(99, 28, 20, 30, 99, 70, 0, 0), FLAT, 0, 0, 2, 99, 0, 0, 7),
        OP(ENV(99, 30, 22, 30, 99, 66, 0, 0), FLAT, 0, 0, 4, 90, 0, 0, 9),
        OFF, OFF,
        OP(E_NOISEHIT, FLAT, 0, 0, 5, 64, 1, 0, 7), OP(E_NOISEHIT, FLAT, 0, 0, 5, 80, 12, 0, 7)}, 36, 2000},
    /* Noises: algorithm 22, the self-feedback noise of OP6 feeds three
     * carriers (OP3, OP4, OP5) at unrelated ratios. */
    {"SHAKER    ", 22, 7, 1, 36, PEG_FLAT, LFO_NONE, {  /* FM noise rattle */
        OFF, OFF,
        OP(ENV(99, 72, 60, 70, 99, 0, 0, 0), FLAT, 0, 0, 2, 99, 13, 0, 7),
        OP(ENV(99, 70, 60, 70, 99, 0, 0, 0), FLAT, 0, 0, 2, 96, 11, 0, 9),
        OP(ENV(99, 70, 60, 70, 99, 0, 0, 0), FLAT, 0, 0, 2, 96, 7, 0, 7),
        OP(ENV(99, 60, 50, 70, 99, 0, 0, 0), FLAT, 0, 0, 2, 99, 17, 0, 7)}, 60, 300},
    {"RAIN STICK", 22, 7, 0, 36, PEG_FLAT, LFO_RATTLE, { /* random grains of noise */
        OFF, OFF,
        OP(ENV(38, 32, 28, 40, 99, 70, 0, 0), FLAT, 0, 3, 2, 96, 13, 0, 7),
        OP(ENV(38, 32, 28, 40, 99, 70, 0, 0), FLAT, 0, 3, 2, 92, 11, 0, 9),
        OP(ENV(38, 32, 28, 40, 99, 70, 0, 0), FLAT, 0, 3, 2, 92, 7, 0, 7),
        OP(ENV(40, 30, 28, 40, 99, 80, 0, 0), FLAT, 0, 0, 2, 99, 17, 0, 7)}, 60, 2500},
    {"WIND      ", 22, 7, 0, 24, PEG_FLAT, LFO_GUST, {   /* air in a ruin */
        OFF, OFF,
        OP(ENV(25, 20, 15, 30, 99, 90, 85, 0), FLAT, 0, 3, 0, 92, 7, 0, 7),
        OP(ENV(22, 20, 15, 30, 99, 88, 85, 0), FLAT, 0, 2, 0, 86, 5, 0, 9),
        OP(ENV(28, 20, 15, 30, 99, 90, 85, 0), FLAT, 0, 3, 0, 86, 11, 0, 7),
        OP(ENV(25, 20, 15, 30, 99, 92, 90, 0), FLAT, 0, 0, 0, 92, 13, 0, 7)}, 60, 4000},
};

/* Carriers per algorithm (bit n = OP n+1), the standard DX7 table. */
static const uint8_t carriers[32] = {
    0x05, 0x05, 0x09, 0x09, 0x15, 0x15, 0x05, 0x05, 0x05, 0x09, 0x09, 0x05, 0x05, 0x05, 0x05, 0x01,
    0x01, 0x01, 0x19, 0x0b, 0x1b, 0x1d, 0x1b, 0x1f, 0x1f, 0x0b, 0x0b, 0x25, 0x17, 0x27, 0x1f, 0x3f};

/* Expanded 156-byte patch, the format the FM-1 firmware uses. */
static void expand(const struct voice *v, uint8_t p[156])
{
    memset(p, 0, 156);
    for (unsigned op = 0; op < 6; ++op) memcpy(p + (5 - op) * 21, v->op[op], 21);   /* OP6 first */
    memcpy(p + 126, v->peg, 8);
    p[134] = (uint8_t)(v->alg - 1); p[135] = v->fb; p[136] = v->key_sync;
    memcpy(p + 137, v->lfo, 6);                                /* speed delay pmd amd sync wave */
    p[143] = v->lfo[6]; p[144] = v->transpose;
    memcpy(p + 145, v->name, 10);
    p[155] = 63;                                               /* all operators on */
}

/* Standard DX7 VMEM packing (same as groove_fm_pack in app/fm_library.c). */
static void pack(uint8_t b[128], const uint8_t p[156])
{
    for (unsigned op = 0; op < 6; ++op) {
        uint8_t *v = b + op * 17; const uint8_t *q = p + op * 21;
        memcpy(v, q, 11); v[11] = (uint8_t)(q[11] | (q[12] << 2)); v[12] = (uint8_t)(q[13] | (q[20] << 3));
        v[13] = (uint8_t)(q[14] | (q[15] << 2)); v[14] = q[16]; v[15] = (uint8_t)(q[17] | (q[18] << 1)); v[16] = q[19];
    }
    memcpy(b + 102, p + 126, 8); b[110] = p[134]; b[111] = (uint8_t)(p[135] | (p[136] << 3));
    memcpy(b + 112, p + 137, 4); b[116] = (uint8_t)(p[141] | (p[142] << 1) | (p[143] << 4));
    memcpy(b + 117, p + 144, 11);
}

/* Parameter limits in VCED order (operator, then global). */
static const uint8_t op_max[21] = {99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 3, 3, 7, 3, 7, 99, 1, 31, 99, 14};
static const uint8_t global_max[19] = {99, 99, 99, 99, 99, 99, 99, 99, 31, 7, 1, 99, 99, 99, 99, 1, 5, 7, 48};

static int check(const uint8_t p[156], const char *name)
{
    for (unsigned i = 0; i < 145; ++i) {
        unsigned lim = i < 126 ? op_max[i % 21] : global_max[i - 126];
        if (p[i] > lim) { fprintf(stderr, "%s: byte %u = %u > %u\n", name, i, p[i], lim); return 0; }
    }
    for (unsigned i = 145; i < 155; ++i)
        if (p[i] < 32 || p[i] > 126) { fprintf(stderr, "%s: bad name\n", name); return 0; }
    return 1;
}

#ifdef GLS_RENDER
#include "synth_dx7.h"
/* Factory voices for loudness calibration. */
#include "../../app/fm_factory.inc"
static void unpack(uint8_t p[156], const uint8_t b[128])
{
    for (unsigned op = 0; op < 6; ++op) {
        const uint8_t *v = b + op * 17; uint8_t *q = p + op * 21;
        memcpy(q, v, 11); q[11] = v[11] & 3U; q[12] = (v[11] >> 2) & 3U;
        q[13] = v[12] & 7U; q[20] = (v[12] >> 3) & 15U;
        q[14] = v[13] & 3U; q[15] = (v[13] >> 2) & 7U; q[16] = v[14];
        q[17] = v[15] & 1U; q[18] = (v[15] >> 1) & 31U; q[19] = v[16];
    }
    memcpy(p + 126, b + 102, 8); p[134] = b[110] & 31U; p[135] = b[111] & 7U; p[136] = (b[111] >> 3) & 1U;
    memcpy(p + 137, b + 112, 4); p[141] = b[116] & 1U; p[142] = (b[116] >> 1) & 7U; p[143] = (b[116] >> 4) & 7U;
    memcpy(p + 144, b + 117, 11); p[155] = 63;
    for (unsigned i = 0; i < 145; ++i) { unsigned lim = i < 126 ? op_max[i % 21] : global_max[i - 126]; if (p[i] > lim) p[i] = (uint8_t)lim; }
}

enum { RATE = 44100, BLOCK = 128 };
static synth_dx7_t *dx;

/* Renders note on / hold / release. Returns peak; RMS over the held part. */
static double render(uint8_t p[156], unsigned note, unsigned hold_ms, int16_t *out, size_t max, size_t *len, double *rms)
{
    synth_dx7_reset(dx);
    size_t total = (size_t)RATE * (hold_ms + 2500U) / 1000U, held = (size_t)RATE * hold_ms / 1000U, n = 0;
    if (total > max) total = max;
    uint8_t on[3] = {0x90, (uint8_t)note, 100}, off[3] = {0x80, (uint8_t)note, 0};
    synth_dx7_midi(dx, p, on, 3);
    double peak = 0, sum = 0; size_t counted = 0;
    int32_t block[BLOCK];
    while (n < total) {
        if (n >= held && n < held + BLOCK) synth_dx7_midi(dx, p, off, 3);
        memset(block, 0, sizeof block);
        synth_dx7_render(dx, block, BLOCK);
        for (unsigned i = 0; i < BLOCK && n < total; ++i, ++n) {
            double s = block[i] / 8388608.0;               /* Q24 -> 1.0 */
            if (s < 0 ? -s > peak : s > peak) peak = s < 0 ? -s : s;
            if (n < held) { sum += s * s; ++counted; }
            if (out) { double v = s * 32767.0 * 0.5; out[n] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v); }
        }
    }
    *len = n;
    *rms = counted ? __builtin_sqrt(sum / (double)counted) : 0;
    return peak;
}

static void wav(const char *path, const int16_t *s, size_t n)
{
    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); exit(1); }
    uint32_t data = (uint32_t)(n * 2), riff = 36 + data, rate = RATE, byte_rate = RATE * 2, fmt = 16;
    uint16_t pcm = 1, ch = 1, align = 2, bits = 16;
    fwrite("RIFF", 1, 4, f); fwrite(&riff, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f);
    fwrite(&fmt, 4, 1, f); fwrite(&pcm, 2, 1, f); fwrite(&ch, 2, 1, f); fwrite(&rate, 4, 1, f);
    fwrite(&byte_rate, 4, 1, f); fwrite(&align, 2, 1, f); fwrite(&bits, 2, 1, f);
    fwrite("data", 1, 4, f); fwrite(&data, 4, 1, f); fwrite(s, 2, n, f); fclose(f);
}
#endif

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: film_bank out.syx [wav-dir]\n"); return 2; }
    static struct voice v[32];
    memcpy(v, bank, sizeof v);
    (void)carriers;                            /* used by the audition build */
#ifdef GLS_RENDER
    dx = synth_dx7_create(16, RATE, BLOCK);
    if (!dx) { fprintf(stderr, "cannot create DX7\n"); return 1; }
    static int16_t pcm[RATE * 8];
    size_t len; double rms;
    /* Loudness reference: median held RMS of the 128 V15 factory voices at
     * C4. factory_packed is LZ-coded VMEM, decoded as in app/fm_factory.c. */
    static uint8_t all[128 * 128];
    uint8_t *out = all;
    for (unsigned at = 0; at < sizeof factory_packed;) {
        unsigned token = factory_packed[at++];
        if (token < 128) *out++ = (uint8_t)token;
        else {
            unsigned low = factory_packed[at++], distance = low & 127U;
            if (low & 128U) distance |= (unsigned)factory_packed[at++] << 7;
            for (unsigned n = token - 128 + 3; n; --n) { *out = out[-(int)distance]; ++out; }
        }
    }
    if (out != all + sizeof all) { fprintf(stderr, "factory decode: %ld bytes\n", (long)(out - all)); return 1; }
    static double ref[128];
    for (unsigned i = 0; i < 128; ++i) {
        uint8_t p[156];
        unpack(p, all + i * 128);
        render(p, 60, 1500, NULL, sizeof pcm / 2, &len, &rms);
        ref[i] = rms;
    }
    for (unsigned i = 1; i < 128; ++i) for (unsigned j = i; j && ref[j - 1] > ref[j]; --j) { double t = ref[j]; ref[j] = ref[j - 1]; ref[j - 1] = t; }
    double target = (ref[63] + ref[64]) / 2;
    printf("factory median RMS %.4f\n", target);
#endif
    FILE *f = fopen(argv[1], "wb");
    if (!f) { perror(argv[1]); return 1; }
    static uint8_t data[4096];
    for (unsigned i = 0; i < 32; ++i) {
        uint8_t p[156];
        expand(&v[i], p);
#ifdef GLS_RENDER
        /* Match loudness: move all carrier levels together, ~0.75 dB per step. */
        for (unsigned pass = 0; pass < 4; ++pass) {
            double peak = render(p, v[i].note, v[i].hold_ms, NULL, sizeof pcm / 2, &len, &rms);
            if (rms <= 0) break;
            /* Sustained sounds match the factory median RMS; short hits
             * (mostly decay) are matched by peak instead, at 0.5. */
            double db = v[i].hold_ms < 1300 ? 20.0 * __builtin_log10(0.5 / peak)
                                             : 20.0 * __builtin_log10(target / rms);
            if (peak * __builtin_pow(10, db / 20) > 0.95) db = 20.0 * __builtin_log10(0.95 / peak);
            int steps = (int)(db / 0.75 + (db < 0 ? -0.5 : 0.5));
            if (!steps) break;
            for (unsigned op = 0; op < 6; ++op)
                if (carriers[v[i].alg - 1] & (1U << op)) {
                    uint8_t *ol = &p[(5 - op) * 21 + 16];
                    if (!*ol) continue;
                    int lv = *ol + steps;
                    *ol = (uint8_t)(lv < 1 ? 1 : lv > 99 ? 99 : lv);
                }
        }
        double peak = render(p, v[i].note, v[i].hold_ms, pcm, sizeof pcm / 2, &len, &rms);
        printf("%2u %-10.10s peak %.3f rms %.4f (%+.1f dB vs factory)\n", i + 1, v[i].name, peak, rms, 20 * __builtin_log10(rms / target));
        if (argc > 2) {
            char path[512];
            char label[11];
            unsigned end = 10;
            memcpy(label, v[i].name, 10);
            while (end && label[end - 1] == ' ') --end;          /* trim, keep inner spaces */
            label[end] = 0;
            snprintf(path, sizeof path, "%s/%02u %s.wav", argv[2], i + 1, label);
            wav(path, pcm, len);
        }
#endif
        if (!check(p, v[i].name)) return 1;
        pack(data + i * 128, p);
    }
    unsigned sum = 0;
    for (unsigned i = 0; i < 4096; ++i) { if (data[i] > 127) { fprintf(stderr, "byte %u > 127\n", i); return 1; } sum += data[i]; }
    static const uint8_t head[6] = {0xF0, 0x43, 0x00, 0x09, 0x20, 0x00};
    uint8_t tail[2] = {(uint8_t)((128 - (sum & 127)) & 127), 0xF7};
    fwrite(head, 1, 6, f); fwrite(data, 1, 4096, f); fwrite(tail, 1, 2, f);
    fclose(f);
    printf("wrote %s (4104 bytes, 32 voices)\n", argv[1]);
    return 0;
}
