/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 *
 * GHOSTLINE STATION perform screen (v2). Included by screen.c, which owns the
 * banded LCD painter (text, paint_fill, cache). Layout, 240x240:
 *
 *     0..27   mode name               key
 *    30..66   the chord, large (dim when nothing sounds)
 *    72..184  oscilloscope  -- or, for 1.4 s after a change, that value large
 *             (the DX7 algorithm diagram for ALGO and voice changes)
 *   188..208  ALG nn  voice name             (or a system notice)
 *   214..239  four bars: what K1..K4 hold on the current layer
 *
 * Layers (v2.1): SON (HAUNT, OISEAUX, STRUM, SPREAD); GLO opens NIVEAUX
 * (bass, chords, melody, percussion levels); SEQ opens PERCUSSION (style,
 * density, tempo, variation). PLAY starts and stops the percussion.
 * ARP (v2.2) arpeggiates the chords; "ARP" shows on the voice line.
 *
 * Every field has its own damage signature, so a still screen costs nothing
 * and the scope only repaints its own bands. */

enum { BIG_NONE, BIG_MODE, BIG_KEY, BIG_VOICE, BIG_ALGO, BIG_HAUNT, BIG_BIRDS, BIG_STRUM, BIG_SPREAD, BIG_OCTAVE,
       BIG_LAYER, BIG_PLAY, BIG_STYLE, BIG_DENSITY, BIG_TEMPO, BIG_VARIATION, BIG_LEVEL };
enum { SCOPE_W = 120, SCOPE_TOP = 72, SCOPE_H = 112, SCOPE_MID = SCOPE_TOP + SCOPE_H / 2 };
#define GHOST 0x57f0   /* the green of the ghost */
#define VIOLET 0xb2bf

struct perform_frame {
    uint8_t mode, key, haunt, birds, strum, spread, program, alg, sounding;
    uint8_t layer, style, density, variation, playing, arp, level[4];
    uint16_t tempo;
    int8_t octave;
    char name[11], chord[12];
};
static struct perform_frame perf, perf_seen;
static int8_t frame_scope[SCOPE_W];
static unsigned big_kind, big_level, perf_primed;
static uint32_t big_until;

/* Note names keep their flats: "Eb" draws E and a flat sign (glyph 1),
 * not the capital B the font would make of it. */
static void flats(char *dst, const char *src, unsigned size)
{
    unsigned i = 0;
    for (; src[i] && i + 1 < size; ++i)
        dst[i] = src[i] == 'b' && i && src[i - 1] >= 'A' && src[i - 1] <= 'G' ? '\x01' : src[i];
    dst[i] = 0;
}

/* Width-centred text. */
static void centred(unsigned y, const char *s, unsigned scale, uint16_t color)
{
    unsigned w = (unsigned)strlen(s) * 6U * scale;
    text(w < 240U ? (240U - w) / 2U : 0U, y, s, scale, color, BACK);
}

/* Control task, once per frame: copy what the perform screen shows and pop
 * the value that just changed. Program wins over the algorithm it implies. */
static __attribute__((noinline)) void perform_capture(void)
{
    const struct gls_state *g = gls_state_get();
    perf.mode = g->mode; perf.key = g->key;
    perf.haunt = (uint8_t)gls_haunt_level(); perf.birds = (uint8_t)gls_birds_level();
    perf.strum = (uint8_t)gls_strum_level(); perf.spread = (uint8_t)gls_spread_level();
    perf.octave = (int8_t)octave;
    perf.sounding = (uint8_t)gls_chord_sounding();
    perf.layer = (uint8_t)perf_layer;
    perf.style = (uint8_t)gls_perc_style(); perf.density = (uint8_t)gls_perc_density();
    perf.variation = (uint8_t)gls_perc_variation();
    perf.playing = frame_views[GLS_T_DRUMS].playing != 0;
    perf.arp = (uint8_t)groove_arp_enabled(GLS_T_CHORDS);
    perf.tempo = frame_views[GLS_T_DRUMS].tempo;
    for (unsigned i = 0; i < 4; ++i) perf.level[i] = frame_views[i].volume;
    flats(perf.chord, gls_chord_text(), sizeof perf.chord);
    perf.program = frame_views[GLS_T_CHORDS].program;
    perf.alg = frame_patch[134] & 31U;
    for (unsigned i = 0; i < 10; ++i) {
        uint8_t c = frame_patch[145 + i];
        perf.name[i] = c >= 32 && c <= 126 ? (char)c : ' ';
    }
    perf.name[10] = 0;
    if (perf_primed) {
        unsigned kind = perf.mode != perf_seen.mode ? BIG_MODE
            : perf.key != perf_seen.key ? BIG_KEY
            : perf.program != perf_seen.program ? BIG_VOICE
            : perf.alg != perf_seen.alg ? BIG_ALGO
            : perf.haunt != perf_seen.haunt ? BIG_HAUNT
            : perf.birds != perf_seen.birds ? BIG_BIRDS
            : perf.strum != perf_seen.strum ? BIG_STRUM
            : perf.spread != perf_seen.spread ? BIG_SPREAD
            : perf.octave != perf_seen.octave ? BIG_OCTAVE
            : perf.layer != perf_seen.layer ? BIG_LAYER
            : perf.playing != perf_seen.playing ? BIG_PLAY
            : perf.style != perf_seen.style ? BIG_STYLE
            : perf.density != perf_seen.density ? BIG_DENSITY
            : perf.tempo != perf_seen.tempo && !frame_views[GLS_T_DRUMS].clock_mode ? BIG_TEMPO
            : perf.variation != perf_seen.variation ? BIG_VARIATION : BIG_NONE;
        for (unsigned i = 0; !kind && i < 4; ++i)
            if (perf.level[i] != perf_seen.level[i]) { kind = BIG_LEVEL; big_level = i; }
        if (kind) { big_kind = kind; big_until = frame_time + (kind == BIG_VOICE || kind == BIG_ALGO ? 2200U : 1400U); }
    }
    perf_seen = perf; perf_primed = 1;
    if (big_kind && (int32_t)(frame_time - big_until) >= 0) big_kind = BIG_NONE;
    /* Triggered trace: the newest rising zero crossing that still leaves a
     * full screen of samples after it. */
    uint32_t head = gls_scope_head, start = head - SCOPE_W;
    for (uint32_t i = head - SCOPE_W; i != head - GLS_SCOPE_LEN + 1U; --i)
        if (gls_scope_buf[(i - 1U) & (GLS_SCOPE_LEN - 1U)] < 0 && gls_scope_buf[i & (GLS_SCOPE_LEN - 1U)] >= 0) { start = i; break; }
    for (unsigned i = 0; i < SCOPE_W; ++i) frame_scope[i] = gls_scope_buf[(start + i) & (GLS_SCOPE_LEN - 1U)];
}

static void percent(char out[12], unsigned value, unsigned max)
{
    decimal(out, (int)((value * 100U + max / 2U) / max), 1);
    strcat(out, "%");
}

static void big_value(unsigned kind, char label[16], char value[12], unsigned *level)
{
    static const char *const spreads[3] = {"CLOSE", "OPEN", "WIDE"};
    static const char *const layers[3] = {"SON", "NIVEAUX", "PERCUSSION"};
    static const char *const voices[4] = {"BASSE", "ACCORDS", "MELODIE", "PERCU"};
    *level = 255U;
    value[0] = 0;
    switch (kind) {
    case BIG_MODE:   strcpy(label, "MODE"); strcpy(value, gls_mode_name(perf.mode)); break;
    case BIG_KEY:    strcpy(label, "KEY"); flats(value, gls_pc_name(perf.key), 12); break;
    case BIG_HAUNT:  strcpy(label, "HAUNT"); percent(value, perf.haunt, GLS_HAUNT_MAX); *level = perf.haunt * 255U / GLS_HAUNT_MAX; break;
    case BIG_BIRDS:  strcpy(label, "OISEAUX"); percent(value, perf.birds, GLS_BIRDS_MAX); *level = perf.birds * 255U / GLS_BIRDS_MAX; break;
    case BIG_STRUM:  strcpy(label, "STRUM MS"); decimal(value, perf.strum, 1); *level = perf.strum * 255U / 150U; break;
    case BIG_SPREAD: strcpy(label, "SPREAD"); strcpy(value, spreads[perf.spread % 3U]); break;
    case BIG_LAYER:  strcpy(label, "PAGE"); strcpy(value, layers[perf.layer % 3U]); break;
    case BIG_PLAY:   strcpy(label, perf.playing ? "PERCUSSION PLAY" : "PERCUSSION STOP"); strcpy(value, gls_perc_style_name(perf.style)); break;
    case BIG_STYLE:  strcpy(label, "STYLE"); strcpy(value, gls_perc_style_name(perf.style)); break;
    case BIG_DENSITY: strcpy(label, "DENSITE"); percent(value, perf.density, GLS_PERC_DENSITY_MAX); *level = perf.density * 255U / GLS_PERC_DENSITY_MAX; break;
    case BIG_TEMPO:  strcpy(label, "TEMPO BPM"); decimal(value, perf.tempo, 1); break;
    case BIG_VARIATION: strcpy(label, "VARIANTE"); decimal(value, perf.variation + 1, 1); break;
    case BIG_LEVEL:  strcpy(label, voices[big_level & 3U]); percent(value, perf.level[big_level & 3U], 127); *level = perf.level[big_level & 3U] * 255U / 127U; break;
    default:         strcpy(label, "OCTAVE"); decimal(value, perf.octave, 1); if (perf.octave > 0) { memmove(value + 1, value, 11); value[0] = '+'; } break;
    }
}

static __attribute__((noinline)) void perform_draw(void)
{
    /* Mode and key. */
    uint32_t sig = perf.mode | (perf.key << 4) | 0x55000000U;
    if (cache->header_cache != sig) {
        cache->header_cache = sig;
        paint_fill(0, 0, 240, 29, BACK);
        text(8, 7, gls_mode_name(perf.mode), 2, gls_mode_gamelan(perf.mode) ? AMBER : VIOLET, BACK);
        char k[4];
        flats(k, gls_pc_name(perf.key), sizeof k);
        text(232U - 12U * (unsigned)strlen(k), 7, k, 2, TEXT, BACK);
        text(196U - 12U * (unsigned)strlen(k), 14, "KEY", 1, DIM, BACK);
    }
    /* The chord. */
    sig = signature(perf.sounding, perf.chord, (unsigned)strlen(perf.chord));
    if (cache->title_cache != sig) {
        cache->title_cache = sig;
        paint_fill(0, 30, 240, 38, BACK);
        unsigned n = (unsigned)strlen(perf.chord);
        if (n) centred(34, perf.chord, n > 9 ? 3 : 4, perf.sounding ? TEXT : DIM);
        else centred(44, "PLAY A CHORD", 2, DIM);
    }
    /* Centre: the value that just changed, large, or the scope. */
    if (big_kind == BIG_VOICE || big_kind == BIG_ALGO) {
        sig = 0x41000000U | perf.alg | (frame_controls.operators << 5);
        if (cache->middle_cache != sig) {
            cache->middle_cache = sig;
            paint_fill(0, SCOPE_TOP, 240, SCOPE_H + 2, BACK);
            algorithm_draw(perf.alg, frame_controls.operators);
        }
    } else if (big_kind) {
        char label[16], value[12];
        unsigned level;
        big_value(big_kind, label, value, &level);
        sig = signature(big_kind | (big_level << 5) | (level << 8) | 0x42000000U, value, (unsigned)strlen(value));
        if (cache->middle_cache != sig) {
            cache->middle_cache = sig;
            paint_fill(0, SCOPE_TOP, 240, SCOPE_H + 2, BACK);
            centred(SCOPE_TOP + 10, label, 2, DIM);
            unsigned n = (unsigned)strlen(value);
            centred(SCOPE_TOP + 40, value, n > 10 ? 2 : n > 8 ? 3 : 4, big_kind == BIG_HAUNT ? VIOLET : big_kind == BIG_BIRDS ? GHOST
                : big_kind >= BIG_PLAY && big_kind <= BIG_VARIATION ? AMBER : TEXT);
            if (level != 255U) {
                paint_fill(20, SCOPE_TOP + 86, 200, 8, PANEL);
                paint_fill(20, SCOPE_TOP + 86, level * 200U / 255U, 8, big_kind == BIG_HAUNT ? VIOLET : GHOST);
            }
        }
    } else {
        unsigned peak = 12;
        for (unsigned i = 0; i < SCOPE_W; ++i) {
            unsigned a = (unsigned)(frame_scope[i] < 0 ? -frame_scope[i] : frame_scope[i]);
            if (a > peak) peak = a;
        }
        sig = signature(0x43000000U, frame_scope, SCOPE_W);
        if (cache->middle_cache != sig) {
            cache->middle_cache = sig;
            paint_fill(0, SCOPE_TOP, 240, SCOPE_H + 2, BACK);
            paint_fill(0, SCOPE_MID, 240, 1, PANEL);
            int last = SCOPE_MID - frame_scope[0] * 50 / (int)peak;
            for (unsigned i = 1; i < SCOPE_W; ++i) {
                int y = SCOPE_MID - frame_scope[i] * 50 / (int)peak;
                int top = y < last ? y : last, h = (y < last ? last - y : y - last) + 2;
                paint_fill(2U * (i - 1U), (unsigned)top, 2, (unsigned)h, GHOST);
                last = y;
            }
        }
    }
    /* Voice line, or a system notice. */
    sig = notice ? signature(0x44000000U, notice, (unsigned)strlen(notice))
                 : signature(perf.alg | (perf.program << 5) | ((uint32_t)perf.playing << 12) | ((uint32_t)perf.tempo << 13) |
                             ((uint32_t)perf.arp << 31), perf.name, 10);
    if (cache->hint_cache != sig) {
        cache->hint_cache = sig;
        paint_fill(0, 188, 240, 22, BACK);
        if (notice) text(8, 196, notice, 1, AMBER, BACK);
        else {
            text(8, 190, "ALG", 1, DIM, BACK);
            number(8, 199, perf.alg + 1, 2, 1, ACCENT, BACK);
            number(206, 190, perf.program + 1, 3, 1, DIM, BACK);
            if (perf.playing) {
                char bpm[12];
                decimal(bpm, perf.tempo, 1);
                strcat(bpm, " BPM");
                text(236U - 6U * (unsigned)strlen(bpm), 200, bpm, 1, GHOST, BACK);
            }
            text(40, 192, perf.name, 2, TEXT, BACK);
            if (perf.arp) text(166, 190, "ARP", 1, GHOST, BACK);
        }
    }
    /* Four bars: what K1..K4 hold. */
    static const char *const labels[3][4] = {{"HAUNT", "OISEAUX", "STRUM", "SPREAD"},
        {"BASSE", "ACCORDS", "MELODIE", "PERCU"}, {"STYLE", "DENSITE", "TEMPO", "VARIANTE"}};
    unsigned levels[4];
    if (perf.layer == LAYER_LEVELS)
        for (unsigned i = 0; i < 4; ++i) levels[i] = perf.level[i] * 52U / 127U;
    else if (perf.layer == LAYER_PERC) {
        unsigned t = perf.tempo < 40 ? 0U : perf.tempo > 200 ? 160U : perf.tempo - 40U;
        levels[0] = perf.style * 52U / (GLS_PERC_STYLES - 1U); levels[1] = perf.density * 52U / GLS_PERC_DENSITY_MAX;
        levels[2] = t * 52U / 160U; levels[3] = perf.variation * 52U / (GLS_PERC_VARIATIONS - 1U);
    } else {
        levels[0] = perf.haunt * 52U / GLS_HAUNT_MAX; levels[1] = perf.birds * 52U / GLS_BIRDS_MAX;
        levels[2] = perf.strum * 52U / 150U; levels[3] = perf.spread * 26U;
    }
    for (unsigned col = 0; col < 4; ++col) {
        uint32_t sig = levels[col] | (perf.layer << 8);
        if (cache->foot_cache[col] == sig) continue;
        cache->foot_cache[col] = sig;
        unsigned x = 6 + 59 * col;
        paint_fill(x, 214, 54, 26, BACK);
        text(x, 216, labels[perf.layer % 3U][col], 1, perf.layer ? TEXT : DIM, BACK);
        paint_fill(x, 228, 52, 6, PANEL);
        if (levels[col]) paint_fill(x, 228, levels[col], 6, perf.layer == LAYER_PERC ? AMBER
            : perf.layer == LAYER_LEVELS ? colors[col] : col == 0 ? VIOLET : col == 1 ? GHOST : colors[col]);
    }
}
