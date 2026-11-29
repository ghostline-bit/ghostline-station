/* Host tests for the Ghostline Station core: cc -std=c99 -Wall -Wextra -I../app/gamma ... */
#include "gls_core.h"
#include <stdio.h>
#include <string.h>

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { ++failures; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static int in_scale(const struct gls_state *s, unsigned note)
{
    unsigned n;
    const uint8_t *sc = gls_scale(s->mode, &n);
    unsigned pc = (note + 12U - s->key) % 12U;
    for (unsigned i = 0; i < n; ++i) if (sc[i] == pc) return 1;
    return 0;
}

static void print_chord(const char *label, const struct gls_chord *c)
{
    printf("%-10s bass %3u |", label, c->bass);
    for (unsigned i = 0; i < c->count; ++i) printf(" %3u", c->note[i]);
    printf("\n");
}

int main(void)
{
    struct gls_state s;
    struct gls_chord c;
    char name[12];

    /* 1. C minor names match the theory: Cm Ddim Eb Fm Gm Ab Bb. */
    gls_init(&s);
    const char *expect_minor[7] = {"Cm", "Ddim", "Eb", "Fm", "Gm", "Ab", "Bb"};
    for (unsigned d = 0; d < 7; ++d) {
        gls_chord_name(&s, d, 0, name);
        CHECK(!strcmp(name, expect_minor[d]), "degree %u: got %s want %s", d, name, expect_minor[d]);
    }
    gls_chord_name(&s, 0, GLS_SEVENTH, name);   CHECK(!strcmp(name, "Cm7"), "got %s", name);
    gls_chord_name(&s, 4, GLS_FLIP, name);      CHECK(!strcmp(name, "G"), "flip: got %s", name);
    gls_chord_name(&s, 4, GLS_FLIP | GLS_SEVENTH, name); CHECK(!strcmp(name, "G7"), "got %s", name);
    gls_chord_name(&s, 5, GLS_SEVENTH, name);   CHECK(!strcmp(name, "Abmaj7"), "got %s", name);
    gls_chord_name(&s, 0, GLS_SUS4, name);      CHECK(!strcmp(name, "Csus4"), "got %s", name);

    /* 2. Every chord in every mode and key stays inside the scale (no flip). */
    for (unsigned m = 0; m < GLS_MODES; ++m)
        for (unsigned k = 0; k < 12; ++k) {
            gls_init(&s); s.mode = (uint8_t)m; s.key = (uint8_t)k;
            for (unsigned d = 0; d < 7; ++d)
                for (unsigned mods = 0; mods < 8; ++mods) {  /* 7th, sus4, add9 */
                    gls_chord(&s, d, mods, &c);
                    for (unsigned i = 0; i < c.count; ++i)
                        CHECK(in_scale(&s, c.note[i]), "mode %u key %u deg %u mods %u note %u out of scale", m, k, d, mods, c.note[i]);
                    CHECK(in_scale(&s, c.bass), "bass out of scale");
                    CHECK(c.bass >= s.bass_low && c.bass < s.bass_low + 12, "bass range %u", c.bass);
                    for (unsigned i = 1; i < c.count; ++i) CHECK(c.note[i] > c.note[i - 1], "not ascending");
                }
            for (unsigned key = 0; key < GLS_MELODY_KEYS; ++key)
                CHECK(in_scale(&s, gls_melody_note(&s, key, 0)), "melody out of scale");
        }

    /* 3. Voice leading: the classic i-VI-III-VII loop moves by small steps. */
    gls_init(&s);
    unsigned prog[4] = {0, 5, 2, 6}, total = 0;
    uint8_t last[GLS_MAX_NOTES]; unsigned last_n = 0;
    printf("\nC minor, i - VI - III - VII with voice leading:\n");
    for (unsigned r = 0; r < 2; ++r)
        for (unsigned i = 0; i < 4; ++i) {
            gls_chord(&s, prog[i], 0, &c);
            gls_chord_name(&s, prog[i], 0, name);
            if (r == 0) print_chord(name, &c);
            if (last_n) {
                unsigned move = 0;
                for (unsigned j = 0; j < c.count && j < last_n; ++j)
                    move += (unsigned)(c.note[j] > last[j] ? c.note[j] - last[j] : last[j] - c.note[j]);
                total += move;
                CHECK(move <= 7, "jump of %u semitones into %s", move, name);
            }
            memcpy(last, c.note, c.count); last_n = c.count;
            CHECK(c.note[0] >= 48 && c.note[c.count - 1] <= 80, "voicing drifted: %u..%u", c.note[0], c.note[c.count - 1]);
        }
    printf("total movement over 8 changes: %u semitones\n", total);

    /* 4. Messiaen mode 2 builds diminished colours and stays symmetrical. */
    gls_init(&s); s.mode = GLS_MESSIAEN_2;
    printf("\nMessiaen mode 2 on C:\n");
    for (unsigned d = 0; d < 7; ++d) {
        gls_chord(&s, d, 0, &c);
        gls_chord_name(&s, d, 0, name);
        print_chord(name, &c);
    }

    /* 5. Economy mode keeps a whole session inside the 16-slot chord table. */
    gls_init(&s);
    unsigned new_shapes = 0;
    for (unsigned i = 0; i < 400; ++i) {
        unsigned d = (i * 5 + i / 7) % 7, mods = (i * 3) % 6;
        gls_chord(&s, d, mods & ~GLS_INVERT, &c);
        uint8_t sh[8];
        gls_shape_of(&c, sh);
        if (gls_shape_find(&s, sh) < 0) ++new_shapes;
        gls_shape_remember(&s, sh);
    }
    printf("\nshapes used after 400 random chords (economy on): %u of %u\n", s.shape_count, GLS_SHAPES);
    CHECK(s.shape_count <= GLS_SHAPES, "shape overflow");

    /* 6. Harp and strum timing, including a clock wrap. */
    gls_init(&s);
    gls_chord(&s, 0, 0, &c);
    uint8_t harp[GLS_HARP_NOTES];
    unsigned hn = gls_harp(&c, 55, harp);
    CHECK(hn == GLS_HARP_NOTES, "harp count %u", hn);
    for (unsigned i = 0; i < hn; ++i) CHECK(harp[i] % 12 == 0 || harp[i] % 12 == 3 || harp[i] % 12 == 7, "harp note %u", harp[i]);
    struct gls_strum q;
    uint32_t t0 = 0xffffffe0U;               /* 32 ms before the clock wraps */
    gls_strum_start(&q, harp, hn, t0, 20);
    unsigned got = 0;
    for (uint32_t t = t0; got < hn && t != t0 + 400; ++t) {
        int note = gls_strum_due(&q, t);
        if (note >= 0) { CHECK((uint32_t)(t - t0) == got * 20U, "strum note %u at %u ms", got, (unsigned)(t - t0)); ++got; }
    }
    CHECK(got == hn, "strum delivered %u of %u", got, hn);

    /* 7. Harmony lock: a 4-track pattern full of wrong notes gets conformed. */
    {
        static struct gls_cell cells[3][GLS_LOCK_STEPS];
        memset(cells, 0, sizeof cells);
        gls_init(&s);                                   /* C minor */
        unsigned prog4[4] = {0, 5, 2, 6};               /* Cm Ab Eb Bb, one per bar */
        for (unsigned b = 0; b < 4; ++b) {
            gls_chord(&s, prog4[b], 0, &c);
            struct gls_cell *cell = &cells[1][b * 16];
            cell->velocity = 100; cell->count = c.count;
            memcpy(cell->note, c.note, c.count);
        }
        cells[1][32].note[1] += 1;                      /* sabotage one chord note */
        for (unsigned st = 0; st < 64; st += 2) {       /* chromatic bass and melody */
            cells[0][st].velocity = 100; cells[0][st].count = 1; cells[0][st].note[0] = (uint8_t)(36 + st % 12);
            cells[2][st].velocity = 100; cells[2][st].count = 1; cells[2][st].note[0] = (uint8_t)(72 + (st * 7) % 12);
        }
        uint8_t len3[3] = {64, 64, 64};
        uint64_t changed[3];
        unsigned moved = gls_conform(&s, GLS_LOCK_CHORD, cells, len3, changed);
        printf("\nharmony lock moved %u cells\n", moved);
        uint16_t scale = gls_scale_mask(&s);
        static const uint8_t roots[4] = {0, 8, 3, 10}; /* C Ab Eb Bb */
        for (unsigned t = 0; t < 3; ++t)
            for (unsigned st = 0; st < 64; ++st) {
                const struct gls_cell *cl = &cells[t][st];
                if (!cl->velocity) continue;
                for (unsigned i = 0; i < cl->count; ++i)
                    CHECK(scale & (1U << (cl->note[i] % 12)), "track %u step %u note %u out of key", t, st, cl->note[i]);
                if (t == 0 && st % 4 == 0)
                    CHECK(cl->note[0] % 12 == roots[st / 16], "bass step %u is %u, want root pc %u", st, cl->note[0], roots[st / 16]);
                if (t == 2 && st % 4 == 0) {
                    gls_chord_peek(&s, prog4[st / 16], 0, &c);
                    unsigned ok = 0;
                    for (unsigned i = 0; i < c.count; ++i) ok |= (c.note[i] % 12) == (cl->note[0] % 12);
                    CHECK(ok, "melody step %u (%u) is not a chord tone", st, cl->note[0]);
                }
            }
        /* Running it again changes nothing: the lock is stable. */
        CHECK(gls_conform(&s, GLS_LOCK_CHORD, cells, len3, changed) == 0, "conform not idempotent");

        /* Key detection: an Eb major / C minor histogram keeps C minor. */
        uint16_t hist[12] = {0};
        hist[0] = 5; hist[3] = 4; hist[7] = 6; hist[10] = 2; hist[8] = 3;
        gls_init(&s); s.mode = GLS_MAJOR; s.key = 7;   /* start from G major */
        unsigned left = gls_detect_key(&s, hist);
        CHECK(left == 0 && s.mode == GLS_MAJOR, "detected %s %s, %u misses", gls_pc_name(s.key), gls_mode_name(s.mode), left);
        /* Knob step editing moves by scale degrees. */
        gls_init(&s);
        CHECK(gls_scale_step(&s, 60, 1) == 62 && gls_scale_step(&s, 62, 1) == 63 && gls_scale_step(&s, 61, 0) == 60, "scale step");
        int8_t delta[12];
        gls_snap_table(&s, delta);
        for (unsigned pc = 0; pc < 12; ++pc) CHECK(scale & (1U << ((pc + 12 + delta[pc]) % 12)), "snap table pc %u", pc);
    }

    /* Soft notes: carriers capped, modulators and sync handled, idempotent. */
    for (unsigned alg = 0; alg < 32; ++alg) {
        uint8_t p[156];
        memset(p, 99, sizeof p);
        p[134] = (uint8_t)alg; p[136] = 0;
        CHECK(gls_soften_patch(p, GLS_SOFT_ATTACK), "alg %u: soften must change a hard voice", alg);
        CHECK(p[136] == 1, "alg %u: key sync", alg);
        for (unsigned k = 0; k < 6; ++k) {
            const uint8_t *op = p + (5U - k) * 21U;
            unsigned carrier = (gls_dx7_carriers[alg] >> k) & 1U;
            CHECK(carrier ? op[0] == GLS_SOFT_ATTACK && op[3] == GLS_SOFT_RELEASE : op[0] == 99 && op[3] == 99,
                  "alg %u op %u rates %u %u", alg, k + 1, op[0], op[3]);
            CHECK(op[4] == 99 && op[16] == 99, "alg %u op %u levels untouched", alg, k + 1);
        }
        CHECK(!gls_soften_patch(p, GLS_SOFT_ATTACK), "alg %u: soften twice changes nothing", alg);
    }

    printf("\n%s (%d failure%s)\n", failures ? "FAILED" : "ALL TESTS PASSED", failures, failures == 1 ? "" : "s");
    return failures != 0;
}
