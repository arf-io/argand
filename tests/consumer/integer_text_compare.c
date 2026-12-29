/* The integer core's text transitions against argand_text_transition and
 * argand_text_effect_paint, the definition: each transition run over the same
 * cells by both, compared cell by cell over seeds, texts, places, times and
 * parameters. */
#include <argand/paint_view.h>
#include <argand/surface.h>
#include <argand/text_layout.h>
#include <argand/text_transition.h>
#include <argand_integer.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The most a channel of a colour may differ; glyphs and places may not. */
#define TOLERANCE 2
/* A cell may differ by more only where Argand itself shows the core's cell at
 * most this many microseconds earlier or later: a glyph's start, end or next
 * scrambled letter falls between them. The core rounds those moments to 2^-16
 * microseconds from 2^-24 factors, Argand from doubles. Such cells are counted
 * and held under MOMENTS in a million of the cells the text changes. */
#define NEAR_US 2
#define MOMENTS_PER_MILLION 200

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
    fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } } while (0)

#define COLUMNS 64
#define ROWS 24
#define CELLS (COLUMNS * ROWS)
#define GLYPHS 64

static const struct Text { const char *words; uint32_t wrap; } texts[] = {
    {"Argand Ink 2030", 60},
    {"the quick brown fox\njumps over\n\nTHE LAZY DOG 0123456789", 24},
    {"\xe6\xbc\xa2\xe5\xad\x97 wide \xe3\x81\x82!? ab", 40},
};

/* One variant of the parameters, as each side takes it. */
typedef struct Variant { const char *name; uint32_t set; double duration, distance, scatter, variation, wind, overshoot, cycles,
                         scramble, hue, width; uint32_t trails, batch, easing; int hide, reverse, random, local, source, alphabet; } Variant;

#define ALL (ARGAND_TEXT_TRANSITION_SET_DURATION | ARGAND_TEXT_TRANSITION_SET_STAGGER | ARGAND_TEXT_TRANSITION_SET_JITTER |       \
             ARGAND_TEXT_TRANSITION_SET_DISTANCE | ARGAND_TEXT_TRANSITION_SET_SCATTER | ARGAND_TEXT_TRANSITION_SET_VARIATION |    \
             ARGAND_TEXT_TRANSITION_SET_WIND | ARGAND_TEXT_TRANSITION_SET_OVERSHOOT | ARGAND_TEXT_TRANSITION_SET_CYCLES |         \
             ARGAND_TEXT_TRANSITION_SET_SCRAMBLE | ARGAND_TEXT_TRANSITION_SET_HUE_SPREAD | ARGAND_TEXT_TRANSITION_SET_TRAILS)

static const Variant variants[] = {
    {.name = "stock"},
    {.name = "hide", .hide = 1},
    {.name = "random", .random = 1, .batch = 3},
    {.name = "reverse", .reverse = 1, .hide = 1},
    {.name = "set", ALL, 0.9, 7.5, 11.25, 1.3, -3.5, 0.7, 4.5, 41, 200, 0, 5, 2, 0, 0, 0, 0, 0, 0, 1},
    {.name = "zero", ALL, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {.name = "linear", .easing = 1}, {.name = "in", .easing = 2}, {.name = "out", .easing = 3, .hide = 1},
    {.name = "smoother", .easing = 4}, {.name = "sine", .easing = 5}, {.name = "step", .easing = 6}, {.name = "cubic", .easing = 7},
    {.name = "back", .easing = 8}, {.name = "bounce", .easing = 9},
    {.name = "local", .local = 1},
    {.name = "source", .source = 1}, {.name = "source-hide", .source = 1, .hide = 1},
};
#define VARIANTS (sizeof variants / sizeof *variants)

static const uint32_t letters[] = {'0', '1', '<', '>', ' ', '#'};

static uint32_t decode(ArgandByteView g)
{
    const unsigned char *s = (const unsigned char *)g.data;
    if (!g.count) return ' ';
    if (s[0] < 0x80) return s[0];
    if (s[0] < 0xe0) return (uint32_t)(s[0] & 31) << 6 | (s[1] & 63);
    if (s[0] < 0xf0) return (uint32_t)(s[0] & 15) << 12 | (uint32_t)(s[1] & 63) << 6 | (s[2] & 63);
    return (uint32_t)(s[0] & 7) << 18 | (uint32_t)(s[1] & 63) << 12 | (uint32_t)(s[2] & 63) << 6 | (s[3] & 63);
}

static uint32_t rgb(ArgandRgba c) { return (uint32_t)c.red << 16 | (uint32_t)c.green << 8 | c.blue; }

static int channel_difference(uint32_t a, uint32_t b)
{
    int worst = 0;
    for (int shift = 0; shift < 24; shift += 8) {
        const int d = abs((int)(a >> shift & 255) - (int)(b >> shift & 255));
        if (d > worst) worst = d;
    }
    return worst;
}

static void read_cells(const ArgandFrame *frame, ArgandIntCell *out)
{
    for (int32_t y = 0; y < ROWS; y++)
        for (int32_t x = 0; x < COLUMNS; x++) {
            ArgandCellView v;
            if (argand_frame_cell(frame, (ArgandCellPoint){x, y}, &v)) exit(2);
            out[y * COLUMNS + x] = (ArgandIntCell){v.lead.x != x ? 0 : decode(v.glyph), rgb(v.style.foreground), rgb(v.style.background)};
        }
}

/* A backdrop with things in it: plain cells of two colours, ink that flattens
 * (blocks, braille), ink that does not, and wide glyphs. */
static void backdrop(ArgandSurfaceView *root, ArgandCellSize size)
{
    static const char *const marks[] = {"\xe2\x96\x88", "\xe2\x96\x80", "\xe2\x96\x84", "\xe2\xa3\xbf", "\xe2\xa0\x85", "x", "\xc2\xb7"};
    for (int32_t y = 0; y < (int32_t)size.rows; y++)
        for (int32_t x = 0; x < (int32_t)size.columns; x++) {
            const ArgandRgba bg = {(uint8_t)(16 + x), (uint8_t)(19 + 3 * y), 25, 255}, fg = {200, (uint8_t)(90 + 2 * x), (uint8_t)(40 + y), 255};
            if (argand_surface_fill(root, (ArgandCellRect){{x, y}, {1, 1}}, bg, 0)) exit(2);
            const unsigned m = (unsigned)(x * 7 + y * 13) % 17;
            const char *mark = m < 7 ? marks[m] : (m == 7 && x + 1 < (int32_t)size.columns ? "\xe7\x95\x8c" : NULL);
            if (!mark) continue;
            const uint8_t wide = m == 7 ? 2 : 1;
            if (argand_surface_glyph(root, (ArgandCellPoint){x, y}, (ArgandByteView){mark, strlen(mark)}, wide,
                                     (ArgandCellStyle){.foreground = fg, .background = bg}, 0)) exit(2);
            x += wide - 1;
        }
}

typedef struct Totals { unsigned long frames, cells, inked, moments, glyph, over; int worst; } Totals;

typedef struct Run {
    const ArgandTextLayout *layout;
    const ArgandTextEffect *effect;
    ArgandCellPoint at;
    ArgandRgba ink;
} Run;

static int matches(const ArgandIntCell *a, const ArgandIntCell *b)
{
    return a->scalar == b->scalar && channel_difference(a->fg, b->fg) <= TOLERANCE && channel_difference(a->bg, b->bg) <= TOLERANCE;
}

static void argand_at(const Run *run, int64_t now, ArgandIntCell *out)
{
    const ArgandCellSize size = {COLUMNS, ROWS};
    const ArgandTextPaintOptions paint = {.base = {.color = {.foreground = run->ink, .background = {0}}},
                                          .elapsed_us = (ArgandTimeUs)now, .motion = ARGAND_MOTION_FULL};
    ArgandFrame *frame;
    ArgandSurfaceView root;
    if (argand_frame_create(NULL, size, &frame) || argand_surface_root(frame, &root)) exit(2);
    backdrop(&root, size);
    const ArgandResult r = argand_text_effect_paint(&root, run->at, run->layout, &paint, run->effect);
    CHECK(r == ARGAND_RESULT_OK, "paint %d", (int)r);
    read_cells(frame, out);
    argand_frame_destroy(frame);
}

static void run(const char *name, uint32_t index, const Variant *v, const struct Text *text, uint32_t seed, ArgandCellPoint at,
                Totals *t)
{
    const ArgandCellSize size = {COLUMNS, ROWS};
    const ArgandByteView words = {text->words, strlen(text->words)};
    ArgandTextTransitionOptions a = {.set = v->set, .hide = v->hide, .reverse_order = v->reverse, .random_order = v->random,
                                     .local = v->local, .batch = v->batch, .easing = (ArgandTextTransitionEasing)v->easing,
                                     .model = v->source ? ARGAND_TEXT_TRANSITION_SOURCE : ARGAND_TEXT_TRANSITION_CANONICAL,
                                     .position = at, .width = text->wrap, .screen = size};
    ArgandIntTextOptions b = {.set = v->set, .hide = (uint32_t)v->hide, .reverse_order = (uint32_t)v->reverse,
                              .random_order = (uint32_t)v->random, .local = (uint32_t)v->local, .batch = v->batch,
                              .easing = v->easing, .source = (uint32_t)v->source, .width = text->wrap};
    if (v->set) {
        a.duration_us = (ArgandTimeUs)(v->duration * 1e6); a.stagger_us = 9000; a.jitter_us = 150000; a.delay_us = 40000;
        a.distance = v->distance; a.scatter = v->scatter; a.variation = v->variation; a.wind = v->wind;
        a.overshoot = v->overshoot; a.cycles = v->cycles; a.scramble_hz = v->scramble; a.hue_spread = v->hue;
        a.trail_length = v->trails;
        a.ink = (ArgandRgba){0xf0, 0x40, 0x90, 255};
        b.duration_us = (uint32_t)a.duration_us; b.stagger_us = 9000; b.jitter_us = 150000; b.delay_us = 40000;
        b.distance = (int32_t)(v->distance * 1000); b.scatter = (int32_t)(v->scatter * 1000);
        b.variation = (int32_t)(v->variation * 1000000 + .5); b.wind = (int32_t)(v->wind * 1000);
        b.overshoot = (int32_t)(v->overshoot * 1000); b.cycles = (int32_t)(v->cycles * 1000);
        b.scramble_hz = (int32_t)(v->scramble * 1000); b.hue_spread = (int32_t)(v->hue * 1000);
        b.trail_length = v->trails;
        b.ink = 0xf04090;
    }
    if (v->alphabet) {
        a.alphabet = (ArgandByteView){"01<> #", 6};
        b.alphabet = letters; b.alphabet_count = 6;
    }

    const ArgandTextLayoutOptions lo = {
        .width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO},
        .bounds = {.columns = {.min = 0, .max = text->wrap, .bounded = true}, .rows = {.min = 0, .max = UINT32_MAX, .bounded = false}},
        .wrap = ARGAND_WRAP_CLUSTER, .tab_stop = 8};
    ArgandTextLayout *layout;
    ArgandTextTransition *transition;
    ArgandTextEffect effect;
    ArgandFrame *under;
    ArgandSurfaceView root;
    if (argand_text_layout_create_borrowed(NULL, words, &lo, &layout) ||
        argand_text_transition_create(NULL, name, seed, words, &a, &transition) ||
        argand_text_transition_effect(transition, &effect) || argand_frame_create(NULL, size, &under) ||
        argand_surface_root(under, &root)) {
        CHECK(0, "%s %s: Argand refused", name, v->name);
        exit(1);
    }
    backdrop(&root, size);

    /* The text as the console placed it: Argand's own layout. */
    static ArgandIntGlyph glyphs[GLYPHS];
    static uint32_t rank[GLYPHS];
    const size_t clusters = argand_text_layout_cluster_count(layout);
    uint32_t count = 0;
    size_t byte = 0;
    for (size_t i = 0; i < clusters; i++) {
        ArgandClusterView c;
        if (argand_text_layout_cluster(layout, i, &c) || count + 2 >= GLYPHS) exit(2);
        /* Argand's transition gives a line's end an index, as any code point. */
        for (; byte < c.source.begin; byte++)
            if (text->words[byte] == '\n') glyphs[count++] = (ArgandIntGlyph){'\n', 0, 0, 1};
        byte = c.source.end;
        if (c.glyph.count == 1 && c.glyph.data[0] == '\n') glyphs[count++] = (ArgandIntGlyph){'\n', 0, 0, 1};
        else
            glyphs[count++] = (ArgandIntGlyph){decode(c.glyph), (int16_t)c.position.x, (int16_t)c.position.y,
                                               (uint8_t)(c.columns == 2 ? 2 : 1)};
    }
    ArgandIntText core;
    CHECK(argand_int_text_init(&core, index, seed, glyphs, count, rank, &b) == ARGAND_INT_OK, "%s %s: the core refused", name, v->name);
    int64_t end;
    CHECK(argand_int_text_end(&core, &end) == ARGAND_INT_OK, "%s: end", name);

    static ArgandIntCell start[CELLS], mine[CELLS], theirs[CELLS];
    read_cells(under, start);
    /* Before, within, at and after the run; none on a round number. */
    const int64_t times[] = {0, 1, end / 13, end / 5 + 7, end * 3 / 10, end * 9 / 20 + 333, end / 2 + 11111, end * 5 / 8,
                             end * 3 / 4 + 1, end * 7 / 8, end - 1, end, end + 1000000};
    const Run r = {layout, &effect, at, v->set ? a.ink : (ArgandRgba){0x71, 0xc2, 0xbc, 255}};
    for (unsigned k = 0; k < sizeof times / sizeof *times; k++) {
        const int64_t now = times[k] < 0 ? 0 : times[k];
        static ArgandIntCell near[2 * NEAR_US + 1][CELLS];
        int looked = 0;
        argand_at(&r, now, theirs);
        memcpy(mine, start, sizeof mine);
        CHECK(argand_int_text_cells(&core, now, at.x, at.y, COLUMNS, ROWS, mine) == ARGAND_INT_OK, "%s: cells", name);
        t->frames++;
        for (int i = 0; i < CELLS; i++) {
            t->cells++;
            t->inked += theirs[i].scalar != start[i].scalar || theirs[i].fg != start[i].fg;
            const int fg = channel_difference(mine[i].fg, theirs[i].fg), bg = channel_difference(mine[i].bg, theirs[i].bg);
            const int d = fg > bg ? fg : bg;
            if (matches(&mine[i], &theirs[i])) {
                if (d > t->worst) t->worst = d;
                continue;
            }
            if (!looked) {
                for (int n = -NEAR_US; n <= NEAR_US; n++) {
                    if (n && now + n >= 0) argand_at(&r, now + n, near[n + NEAR_US]);
                    else memcpy(near[n + NEAR_US], theirs, sizeof theirs);
                }
            }
            looked = 1;
            int moment = 0;
            for (int n = 0; n <= 2 * NEAR_US; n++) moment |= matches(&mine[i], &near[n][i]);
            if (moment) t->moments++;
            else {
                if (mine[i].scalar != theirs[i].scalar) t->glyph++;
                else t->over++;
            }
            if (getenv("ARGAND_INTEGER_VERBOSE"))
                fprintf(stderr, "%s %s %s seed %u text %d at %d,%d t %lld/%lld cell %d,%d: U+%04X %06x %06x, Argand U+%04X %06x %06x\n",
                        moment ? "moment" : "DIFFERS", name, v->name, seed, (int)(text - texts), at.x, at.y, (long long)now,
                        (long long)end, i % COLUMNS, i / COLUMNS, mine[i].scalar, mine[i].fg, mine[i].bg, theirs[i].scalar,
                        theirs[i].fg, theirs[i].bg);
        }
    }
    argand_frame_destroy(under);
    argand_text_transition_destroy(transition);
    argand_text_layout_destroy(layout);
}

int main(void)
{
    static const uint32_t seeds[] = {0, 2030, 0xfffffffeu};
    static const ArgandCellPoint places[] = {{12, 9}, {-5, -1}, {49, 22}};
    Totals all = {0};
    /* The integer core has all but the letters that leave their place, which come after the others. */
    for (uint32_t i = 0; i < argand_text_transition_count(); i++) {
        ArgandTextTransitionInfo info;
        uint32_t found = 0;
        if (argand_text_transition_info(i, &info)) exit(2);
        CHECK(info.path == (i >= argand_int_text_count()), "%s is number %u of %u", info.name, i, argand_int_text_count());
        CHECK(!info.path || argand_int_text_find(info.name, &found) != ARGAND_INT_OK, "%s is found", info.name);
    }
    unsigned turn = 0;
    for (uint32_t i = 0; i < argand_int_text_count() && i < argand_text_transition_count(); i++) {
        ArgandTextTransitionInfo info;
        uint32_t found = ~0u;
        if (argand_text_transition_info(i, &info)) exit(2);
        CHECK(!strcmp(info.name, argand_int_text_name(i)), "%u: %s, not %s", i, argand_int_text_name(i), info.name);
        CHECK(argand_int_text_find(info.name, &found) == ARGAND_INT_OK && found == i, "find %s", info.name);
        Totals mine = {0};
        for (size_t k = 0; k < VARIANTS; k++, turn++)
            run(info.name, i, &variants[k], &texts[turn % 3], seeds[turn / 3 % 3], places[turn / 5 % 3], &mine);
        CHECK(!mine.glyph && !mine.over, "%s: %lu glyphs differ, %lu colours over %d", info.name, mine.glyph, mine.over, TOLERANCE);
        all.moments += mine.moments;
        CHECK(mine.inked, "%s draws nothing", info.name);
        all.frames += mine.frames; all.cells += mine.cells; all.inked += mine.inked;
        all.glyph += mine.glyph; all.over += mine.over;
        if (mine.worst > all.worst) all.worst = mine.worst;
    }
    CHECK(all.moments * 1000000 <= all.inked * MOMENTS_PER_MILLION, "%lu cells at a moment", all.moments);
    printf("text cells all: %lu frames, %lu cells (%lu changed by the text), glyph differs %lu, over %d: %lu, worst %d, "
           "at a moment within %d us %lu\n",
           all.frames, all.cells, all.inked, all.glyph, TOLERANCE, all.over, all.worst, NEAR_US, all.moments);
    printf("integer_text_compare: %d failed\n", failures);
    return failures != 0;
}
