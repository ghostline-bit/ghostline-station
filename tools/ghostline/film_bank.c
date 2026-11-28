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

static const struct voice film[] = {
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

/* Carriers per algorithm (bit n = OP n+1), the standard DX7 table; matches
 * gls_dx7_carriers and the engine's routing (see tests/test_algo.c). */
static const uint8_t gls_carriers_local[32] = {
    0x05, 0x05, 0x09, 0x09, 0x15, 0x15, 0x05, 0x05, 0x05, 0x09, 0x09, 0x05, 0x05, 0x05, 0x05, 0x01,
    0x01, 0x01, 0x19, 0x0b, 0x1b, 0x1d, 0x1b, 0x1f, 0x1f, 0x0b, 0x0b, 0x25, 0x17, 0x27, 0x1f, 0x3f};
#define carriers gls_carriers_local

/* ==== NATURE ===================================================================
 * Forest, water, insects, birds and weather, made the FM way: OP6 in full
 * self-feedback is a noise source, square LFOs pulse insects and frogs,
 * sample-and-hold LFOs scatter rain and leaves, pitch envelopes make calls. */
#define NOISE(env, ol, fc)   {env, FLAT, 0, 0, 0, ol, 0, fc, 0, 7}       /* not via OP: env is already expanded */
#define AIRY(env, ol, fc, d) {env, FLAT, 0, 3, 0, ol, 0, fc, 0, d}       /* noise carrier, AM by the LFO */
#define E_BED    ENV(24, 20, 15, 28, 99, 92, 90, 0)   /* ambience: fades in, sustains */
#define E_SLOWBED ENV(30, 14, 10, 22, 99, 94, 92, 0)   /* ~2 s fade-in */
#define E_CALL   ENV(80, 45, 35, 60, 99, 70, 0, 0)    /* animal call                  */
#define E_CHIRP  ENV(99, 70, 50, 70, 99, 30, 0, 0)
#define E_DROP   ENV(99, 52, 40, 50, 99, 30, 0, 0)
#define E_RUMBLE ENV(40, 18, 14, 22, 99, 80, 0, 0)
#define PEG_CHIRP   {88, 70, 99, 99, 68, 55, 50, 42}  /* rises fast, settles          */
#define PEG_HOOT    {50, 40, 99, 99, 53, 48, 48, 50}
#define PEG_CRY     {70, 22, 99, 99, 63, 40, 45, 50}  /* up, then a long fall         */
#define PEG_DRIP    {60, 99, 99, 99, 50, 50, 50, 63}  /* falls into pitch from above  */
#define PEG_WHALE   {18, 14, 99, 99, 58, 45, 50, 50}
#define PEG_THUNDER {30, 18, 99, 99, 46, 44, 50, 52}
#define LFO_CRICKET {80, 0, 0, 99, 0, 3, 0}
#define LFO_CICADA  {94, 0, 0, 75, 0, 1, 0}
#define LFO_FROG    {52, 0, 0, 99, 0, 3, 0}
#define LFO_TREEFRG {66, 0, 0, 99, 0, 3, 0}
#define LFO_TRILL   {74, 0, 28, 0, 0, 3, 7}
#define LFO_SONG    {62, 0, 24, 0, 0, 4, 6}
#define LFO_SURF    {7, 0, 0, 75, 0, 0, 0}
#define LFO_LEAVES  {82, 0, 0, 85, 0, 5, 0}
#define LFO_CREEK   {72, 0, 30, 35, 0, 5, 4}
#define LFO_WHALE   {12, 0, 25, 0, 0, 4, 5}
#define LFO_BEES    {42, 0, 10, 25, 0, 4, 3}
#define LFO_KNOCK   {84, 0, 0, 99, 0, 3, 0}
#define LFO_MIST    {9, 0, 4, 30, 0, 0, 3}

static const struct voice nature[] = {
    /* ---- Forest beds ---- */
    {"DEEP FORST", 22, 7, 0, 12, PEG_FLAT, LFO_MIST, {        /* low air and a far hum */
        OP(E_SLOWBED, FLAT, 0, 0, 0, 60, 0, 0, 7), OP(E_SLOWBED, FLAT, 0, 0, 0, 30, 1, 0, 7),
        AIRY(E_SLOWBED, 90, 2, 7), AIRY(E_SLOWBED, 84, 3, 9), AIRY(E_SLOWBED, 84, 1, 5), NOISE(E_SLOWBED, 92, 11)}, 48, 4000},
    {"HUMID FRST", 22, 7, 0, 24, PEG_FLAT, LFO_LEAVES, {       /* warm wet air, dripping */
        OP(E_DROP, FLAT, 2, 0, 2, 70, 4, 0, 7),    OP(E_MCLICK, FLAT, 2, 0, 2, 40, 1, 0, 7),
        AIRY(E_BED, 86, 5, 7), AIRY(E_BED, 80, 7, 9), AIRY(E_BED, 80, 3, 5), NOISE(E_BED, 92, 13)}, 60, 4000},
    {"RAINFOREST", 22, 7, 0, 36, PEG_FLAT, LFO_LEAVES, {
        OFF, OFF, AIRY(E_BED, 96, 9, 7), AIRY(E_BED, 92, 13, 9), AIRY(E_BED, 90, 5, 5), NOISE(E_BED, 99, 17)}, 60, 4000},
    {"LIGHT RAIN", 22, 7, 0, 36, PEG_FLAT, LFO_LEAVES, {
        OFF, OFF, AIRY(E_BED, 92, 15, 7), AIRY(E_BED, 86, 19, 9), AIRY(E_BED, 84, 11, 5), NOISE(E_BED, 94, 23)}, 72, 4000},
    {"STORM     ", 22, 7, 0, 24, PEG_FLAT, LFO_GUST, {         /* heavy rain driven by gusts */
        OP(E_BED, FLAT, 0, 0, 0, 56, 0, 0, 7), OFF,
        AIRY(E_BED, 99, 7, 7), AIRY(E_BED, 96, 11, 9), AIRY(E_BED, 94, 3, 5), NOISE(E_BED, 99, 15)}, 55, 4000},
    {"THUNDER   ", 22, 7, 0, 0, PEG_THUNDER, LFO_SURF, {       /* far rolling thunder */
        OP(E_RUMBLE, FLAT, 0, 0, 0, 80, 0, 0, 7),  OP(E_RUMBLE, FLAT, 0, 0, 0, 50, 0, 50, 7),
        AIRY(E_RUMBLE, 96, 1, 7), AIRY(E_RUMBLE, 92, 0, 9), AIRY(E_RUMBLE, 90, 2, 5), NOISE(E_RUMBLE, 99, 3)}, 36, 4000},
    {"CREEK     ", 22, 7, 0, 36, PEG_FLAT, LFO_CREEK, {        /* babbling stream */
        OFF, OFF, AIRY(E_BED, 92, 6, 7), AIRY(E_BED, 88, 9, 10), AIRY(E_BED, 86, 4, 4), NOISE(E_BED, 90, 11)}, 60, 4000},
    {"WATERFALL ", 22, 7, 0, 24, PEG_FLAT, LFO_MIST, {
        OP(E_BED, FLAT, 0, 0, 0, 60, 0, 0, 7), OFF,
        AIRY(E_BED, 96, 3, 7), AIRY(E_BED, 94, 5, 9), AIRY(E_BED, 92, 2, 5), NOISE(E_BED, 99, 7)}, 48, 4000},
    {"OCEAN SURF", 22, 7, 0, 24, PEG_FLAT, LFO_SURF, {
        OFF, OFF, AIRY(E_SLOWBED, 96, 4, 7), AIRY(E_SLOWBED, 92, 7, 9), AIRY(E_SLOWBED, 90, 2, 5), NOISE(E_SLOWBED, 99, 9)}, 48, 4000},
    {"WIND HIGH ", 22, 7, 0, 36, PEG_FLAT, LFO_GUST, {
        OFF, OFF, AIRY(E_SLOWBED, 92, 8, 7), AIRY(E_SLOWBED, 86, 11, 10), AIRY(E_SLOWBED, 84, 6, 4), NOISE(E_SLOWBED, 92, 13)}, 60, 4000},
    {"LEAVES    ", 22, 7, 0, 36, PEG_FLAT, LFO_LEAVES, {       /* rustling canopy */
        OFF, OFF, AIRY(E_BED, 90, 11, 7), AIRY(E_BED, 86, 14, 9), AIRY(E_BED, 84, 9, 5), NOISE(E_BED, 96, 19)}, 60, 3000},
    {"NIGHT AIR ", 31, 7, 0, 24, PEG_FLAT, LFO_MIST, {         /* hush with a soft tone */
        OP(E_SLOWBED, FLAT, 0, 0, 0, 62, 1, 0, 7), OP(E_SLOWBED, FLAT, 0, 0, 0, 52, 2, 0, 9),
        OP(E_SLOWBED, FLAT, 0, 0, 0, 40, 3, 0, 7), OFF, AIRY(E_SLOWBED, 90, 5, 7), NOISE(E_SLOWBED, 92, 11)}, 60, 4000},
    {"EARTH RMBL", 31, 6, 0, 0, PEG_FLAT, LFO_SURF, {          /* sub rumble from the ground */
        OP(E_RUMBLE, FLAT, 0, 0, 0, 92, 0, 0, 7),  OP(E_RUMBLE, FLAT, 0, 0, 0, 86, 0, 0, 10),
        OFF, OFF, AIRY(E_RUMBLE, 80, 1, 7), NOISE(E_RUMBLE, 90, 2)}, 36, 4000},

    /* ---- Insects and frogs ---- */
    {"CICADAS   ", 22, 7, 0, 48, PEG_FLAT, LFO_CICADA, {
        OFF, OFF, AIRY(E_BED, 92, 3, 7), AIRY(E_BED, 88, 4, 9), AIRY(E_BED, 86, 5, 5), NOISE(E_BED, 70, 7)}, 72, 3000},
    {"CRICKETS  ", 5, 0, 0, 48, PEG_FLAT, LFO_CRICKET, {       /* pulsed high tones */
        OP(E_BED, FLAT, 0, 3, 0, 99, 1, 0, 7),     OP(E_BED, FLAT, 0, 0, 0, 40, 2, 0, 7),
        OP(E_BED, FLAT, 0, 3, 0, 90, 1, 0, 11),    OP(E_BED, FLAT, 0, 0, 0, 36, 2, 0, 7),
        OP(E_BED, FLAT, 0, 3, 0, 80, 2, 0, 7),     OP(E_BED, FLAT, 0, 0, 0, 30, 3, 0, 7)}, 79, 3000},
    {"FROGS     ", 5, 5, 0, 12, PEG_FLAT, LFO_FROG, {          /* low croaking pulses */
        OP(E_BED, FLAT, 0, 3, 0, 99, 1, 0, 7),     OP(E_BED, FLAT, 0, 0, 0, 78, 1, 0, 7),
        OP(E_BED, FLAT, 0, 3, 0, 88, 2, 0, 9),     OP(E_BED, FLAT, 0, 0, 0, 66, 3, 0, 7),
        OP(E_BED, FLAT, 0, 3, 0, 70, 1, 0, 5),     OP(E_BED, FLAT, 0, 0, 0, 70, 1, 0, 7)}, 48, 2500},
    {"TREE FROG ", 5, 4, 0, 24, PEG_FLAT, LFO_TREEFRG, {
        OP(E_BED, FLAT, 0, 3, 0, 99, 1, 0, 7),     OP(E_BED, FLAT, 0, 0, 0, 72, 2, 0, 7),
        OP(E_BED, FLAT, 0, 3, 0, 86, 2, 0, 10),    OP(E_BED, FLAT, 0, 0, 0, 60, 3, 0, 7),
        OP(E_BED, FLAT, 0, 3, 0, 70, 3, 0, 7),     OP(E_BED, FLAT, 0, 0, 0, 58, 1, 0, 7)}, 67, 2500},
    {"BEES      ", 1, 6, 0, 24, PEG_FLAT, LFO_BEES, {           /* buzzing swarm */
        OP(E_BED, FLAT, 0, 1, 0, 99, 1, 0, 7),     OP(E_BED, FLAT, 0, 0, 0, 80, 1, 0, 7),
        OP(E_BED, FLAT, 0, 1, 0, 92, 1, 0, 11),    OP(E_BED, FLAT, 0, 0, 0, 74, 2, 0, 7),
        OP(E_BED, FLAT, 0, 0, 0, 60, 1, 0, 4),     OP(E_BED, FLAT, 0, 0, 0, 66, 3, 0, 7)}, 55, 3000},
    {"MOSQUITO  ", 1, 5, 0, 48, PEG_FLAT, LFO_SONG, {
        OP(E_BED, FLAT, 0, 0, 0, 92, 1, 0, 7),     OP(E_BED, FLAT, 0, 0, 0, 70, 1, 0, 7),
        OP(E_BED, FLAT, 0, 0, 0, 84, 1, 0, 12),    OP(E_BED, FLAT, 0, 0, 0, 62, 2, 0, 7), OFF, OFF}, 72, 2500},

    /* ---- Birds and animals ---- */
    {"BIRD CHIRP", 5, 0, 1, 48, PEG_CHIRP, LFO_NONE, {
        OP(E_CHIRP, FLAT, 3, 0, 3, 99, 1, 0, 7),   OP(E_CHIRP, FLAT, 3, 0, 3, 36, 2, 0, 7),
        OP(E_CHIRP, FLAT, 3, 0, 3, 74, 2, 0, 7),   OP(E_CHIRP, FLAT, 3, 0, 3, 24, 1, 0, 7), OFF, OFF}, 72, 300},
    {"BIRD TRILL", 5, 0, 0, 48, PEG_FLAT, LFO_TRILL, {
        OP(E_CALL, FLAT, 3, 0, 2, 99, 1, 0, 7),    OP(E_CALL, FLAT, 3, 0, 2, 30, 2, 0, 7),
        OP(E_CALL, FLAT, 3, 0, 2, 70, 2, 0, 9),    OP(E_CALL, FLAT, 3, 0, 2, 22, 1, 0, 7), OFF, OFF}, 72, 1200},
    {"SONGBIRD  ", 5, 0, 0, 48, PEG_CHIRP, LFO_SONG, {
        OP(E_CALL, FLAT, 3, 0, 2, 99, 1, 0, 7),    OP(E_CALL, FLAT, 3, 0, 2, 34, 1, 0, 7),
        OP(E_CALL, FLAT, 3, 0, 2, 64, 2, 0, 7),    OP(E_CALL, FLAT, 3, 0, 2, 20, 3, 0, 7), OFF, OFF}, 74, 1200},
    {"OWL       ", 1, 0, 0, 24, PEG_HOOT, LFO_NONE, {           /* hoo... hooo */
        OP(E_CALL, FLAT, 1, 0, 1, 99, 1, 0, 7),    OP(E_CALL, FLAT, 1, 0, 1, 40, 1, 0, 7),
        OP(E_CALL, FLAT, 1, 0, 1, 70, 1, 0, 9),    OP(E_CALL, FLAT, 1, 0, 1, 30, 2, 0, 7),
        OP(E_CALL, FLAT, 1, 0, 1, 26, 1, 0, 7),    NOISE(E_CALL, 40, 5)}, 62, 1200},
    {"DOVE COO  ", 1, 0, 0, 24, PEG_HOOT, LFO_SONG, {
        OP(E_CALL, FLAT, 1, 0, 1, 99, 1, 0, 7),    OP(E_CALL, FLAT, 1, 0, 1, 46, 2, 0, 7),
        OP(E_CALL, FLAT, 1, 0, 1, 66, 1, 0, 10),   OP(E_CALL, FLAT, 1, 0, 1, 30, 1, 0, 7), OFF, OFF}, 60, 1000},
    {"HAWK CRY  ", 1, 5, 0, 36, PEG_CRY, LFO_SONG, {
        OP(E_CALL, FLAT, 2, 0, 2, 99, 1, 0, 7),    OP(E_CALL, FLAT, 2, 0, 2, 66, 2, 0, 7),
        OP(E_CALL, FLAT, 2, 0, 2, 80, 1, 0, 10),   OP(E_CALL, FLAT, 2, 0, 2, 54, 3, 0, 7),
        OP(E_CALL, FLAT, 2, 0, 2, 40, 1, 0, 7),    OP(E_CALL, FLAT, 2, 0, 2, 50, 5, 0, 7)}, 72, 1500},
    {"WOODPECKER", 5, 0, 0, 24, PEG_FLAT, LFO_KNOCK, {          /* drumming on hollow wood */
        OP(E_HIT, FLAT, 3, 3, 0, 99, 1, 0, 7),     OP(E_MCLICK, FLAT, 3, 0, 0, 56, 2, 76, 7),
        OP(E_HIT, FLAT, 3, 3, 0, 86, 2, 76, 7),    OP(E_MCLICK, FLAT, 3, 0, 0, 44, 1, 0, 7),
        OP(E_HIT, FLAT, 3, 3, 0, 70, 5, 40, 7),    OFF}, 67, 900},
    {"WHALE     ", 1, 0, 0, 12, PEG_WHALE, LFO_WHALE, {          /* deep gliding song */
        OP(E_SLOWBED, FLAT, 0, 0, 0, 99, 1, 0, 7), OP(E_SLOWBED, FLAT, 0, 0, 0, 52, 1, 0, 7),
        OP(E_SLOWBED, FLAT, 0, 0, 0, 82, 1, 0, 10), OP(E_SLOWBED, FLAT, 0, 0, 0, 40, 2, 0, 7), OFF, OFF}, 55, 4000},

    /* ---- Water and wood tones ---- */
    {"DRIPS     ", 5, 0, 1, 36, PEG_DRIP, LFO_NONE, {
        OP(E_DROP, FLAT, 3, 0, 3, 99, 1, 0, 7),    OP(E_MCLICK, FLAT, 3, 0, 3, 40, 1, 0, 7),
        OP(E_DROP, FLAT, 3, 0, 3, 70, 2, 0, 9),    OP(E_MCLICK, FLAT, 3, 0, 3, 30, 1, 0, 7), OFF, OFF}, 67, 500},
    {"CAVE DROP ", 5, 0, 1, 24, PEG_DRIP, LFO_NONE, {          /* resonant drop in a cave */
        OP(E_RING, FLAT, 2, 0, 3, 99, 1, 0, 7),    OP(E_MCLICK, FLAT, 2, 0, 3, 46, 1, 0, 7),
        OP(E_RING, FLAT, 2, 0, 3, 80, 2, 0, 9),    OP(E_MCLICK, FLAT, 2, 0, 3, 34, 3, 0, 7),
        OP(E_RING, FLAT, 2, 0, 3, 70, 1, 0, 11),   OP(E_MCLICK, FLAT, 2, 0, 3, 30, 1, 0, 7)}, 67, 2500},
    {"BAMBOO    ", 5, 0, 1, 24, PEG_FLAT, LFO_NONE, {           /* hollow bamboo knocks */
        OP(E_HIT, FLAT, 3, 0, 3, 99, 1, 0, 7),     OP(E_MCLICK, FLAT, 3, 0, 3, 50, 1, 0, 7),
        OP(E_HIT, FLAT, 3, 0, 3, 80, 3, 0, 7),     OP(E_MCLICK, FLAT, 3, 0, 3, 36, 1, 0, 7),
        OP(E_NOISEHIT, FLAT, 4, 0, 3, 54, 5, 0, 7), OFF}, 62, 700},
    {"WIND CHIME", 5, 0, 1, 48, PEG_FLAT, LFO_OMBAK, {
        OP(E_RING, FLAT, 3, 1, 3, 99, 1, 0, 7),    OP(E_MSTRIKE, TAME, 3, 0, 3, 56, 3, 50, 7),
        OP(E_RING, FLAT, 3, 1, 3, 80, 2, 76, 7),   OP(E_MCLICK, TAME, 3, 0, 3, 40, 1, 0, 7),
        OP(E_RING, FLAT, 3, 1, 3, 72, 5, 40, 9),   OP(E_MCLICK, TAME, 3, 0, 3, 30, 1, 0, 7)}, 72, 2500},
    {"MIST PAD  ", 5, 0, 0, 24, PEG_FLAT, LFO_MIST, {           /* airy tonal pad over the forest */
        OP(E_SLOWBED, FLAT, 0, 0, 0, 92, 1, 0, 5), OP(E_SLOWBED, FLAT, 0, 0, 0, 40, 1, 0, 7),
        OP(E_SLOWBED, FLAT, 0, 0, 0, 88, 2, 0, 9), OP(E_SLOWBED, FLAT, 0, 0, 0, 30, 1, 0, 7),
        AIRY(E_SLOWBED, 70, 4, 7), NOISE(E_SLOWBED, 70, 11)}, 60, 4000},
};

/* ==== ALGO LAB =================================================================
 * Voice n uses algorithm n. All six operators play, with distinct ratios and
 * balanced levels, so every position of the ALGO knob sounds different even
 * without Ghostline's rebalance (stock firmware). Four families rotate:
 * HARM (harmonic), BELL (inharmonic), GLAS (high, glassy), DARK (low). */
static void build_lab(struct voice v[32])
{
    static const struct { const char *tag; uint8_t fc[6], ff[6]; } fam[4] = {
        {"HARM", {1, 2, 3, 1, 4, 5}, {0, 0, 0, 0, 0, 0}},
        {"BELL", {1, 3, 1, 2, 5, 1}, {0, 50, 41, 76, 40, 0}},
        {"GLAS", {2, 4, 3, 7, 1, 9}, {0, 0, 0, 0, 0, 0}},
        {"DARK", {0, 1, 0, 1, 2, 0}, {0, 0, 50, 41, 0, 71}}};
    static const uint8_t car_env[8] = {ENV(70, 30, 25, 45, 99, 92, 85, 0)};
    static const uint8_t mod_env[8] = {ENV(60, 22, 18, 45, 99, 85, 72, 0)};
    memset(v, 0, sizeof(struct voice) * 32);
    for (unsigned i = 0; i < 32; ++i) {
        struct voice *x = &v[i];
        const unsigned f = i % 4U, car = gls_carriers_local[i];
        static char names[32][11];
        snprintf(names[i], sizeof names[i], "LAB%02u %-4s", i + 1, fam[f].tag);
        x->name = names[i];
        x->alg = (uint8_t)(i + 1); x->fb = 4; x->key_sync = 1; x->transpose = 24;
        static const uint8_t peg[8] = PEG_FLAT, lfo[7] = {30, 40, 4, 0, 0, 4, 2};
        memcpy(x->peg, peg, 8); memcpy(x->lfo, lfo, 7);
        for (unsigned k = 0; k < 6; ++k) {
            uint8_t *o = x->op[k];
            const unsigned c = (car >> k) & 1U;
            memcpy(o, c ? car_env : mod_env, 8);
            o[8] = 39; o[11] = 0; o[12] = 0; o[9] = 0; o[10] = c ? 0 : 18;  /* modulators a bit darker up high */
            o[13] = 1; o[14] = 0; o[15] = 2;
            o[16] = c ? 88 : 74;                           /* balanced: any operator works in any role */
            o[17] = 0; o[18] = fam[f].fc[k]; o[19] = fam[f].ff[k]; o[20] = (uint8_t)(k & 1 ? 8 : 7);
        }
        x->note = 60; x->hold_ms = 2000;
    }
}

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

_Static_assert(sizeof film / sizeof film[0] == 32, "FILM bank needs 32 voices");
_Static_assert(sizeof nature / sizeof nature[0] == 32, "NATURE bank needs 32 voices");

int main(int argc, char **argv)
{
    /* film_bank [film|lab|nature] out.syx [wav-dir]   (default: film) */
    static struct voice v[32];
    const char *which = "film";
    if (argc > 1 && (!strcmp(argv[1], "film") || !strcmp(argv[1], "lab") || !strcmp(argv[1], "nature"))) {
        which = argv[1]; ++argv; --argc;
    }
    if (argc < 2) { fprintf(stderr, "usage: film_bank [film|lab|nature] out.syx [wav-dir]\n"); return 2; }
    if (!strcmp(which, "lab")) build_lab(v);
    else memcpy(v, !strcmp(which, "nature") ? nature : film, sizeof v);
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
#ifdef GLS_RENDER
    /* GLS_ALGOSCAN=1: how much does the ALGO knob change each voice on stock
     * firmware (no rebalance)? For every algorithm: brightness (zero-crossing
     * rate) and level. "distinct" = algorithms whose brightness differs from
     * the voice's own by more than 15%; "silent" = level 12 dB under it. */
    if (getenv("GLS_ALGOSCAN")) {
        double tot_distinct = 0, tot_silent = 0;
        for (unsigned i = 0; i < 32; ++i) {
            uint8_t p[156];
            expand(&v[i], p);
            double zc[32], lv[32];
            for (unsigned a = 0; a < 32; ++a) {
                p[134] = (uint8_t)a;
                render(p, v[i].note, 1200, pcm, sizeof pcm / 2, &len, &rms);
                size_t held = (size_t)RATE * 1200 / 1000, z = 0;
                for (size_t n = 1; n < held; ++n) z += (pcm[n - 1] < 0) != (pcm[n] < 0);
                zc[a] = (double)z / (double)held; lv[a] = rms;
            }
            unsigned own = v[i].alg - 1U, distinct = 0, silent = 0;
            for (unsigned a = 0; a < 32; ++a) {
                if (a == own) continue;
                double r = zc[a] > zc[own] ? zc[a] / (zc[own] + 1e-9) : zc[own] / (zc[a] + 1e-9);
                if (r > 1.15) ++distinct;
                if (lv[a] < lv[own] * 0.25) ++silent;
            }
            tot_distinct += distinct; tot_silent += silent;
            printf("%2u %-10.10s  distinct %2u/31  near-silent %2u/31\n", i + 1, v[i].name, distinct, silent);
        }
        printf("average: distinct %.1f/31, near-silent %.1f/31\n", tot_distinct / 32, tot_silent / 32);
        return 0;
    }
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
