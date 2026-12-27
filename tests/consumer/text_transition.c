/* The stock text transitions: every name resolves and runs; each one changes
 * cells during its run and ends in its documented final state; parameters
 * change the result; unknown names and out-of-range options are refused;
 * the scene's text-effect "transition" field paints the same frames as the
 * C call; spans keep their colors where that is asked for; and help lists
 * every name. */
#include <argand/paint_view.h>
#include <argand/scene.h>
#include <argand/surface.h>
#include <argand/text_layout.h>
#include <argand/text_transition.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

#define CHECK(condition) do { if (!(condition)) { ++failures; fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); } } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)

static const ArgandCellSize screen = {120, 40};
static const ArgandRgba backdrop = {0x10, 0x13, 0x19, 255};
static const char *const words = "Argand Ink 2030";
/* The spans paint_at writes the words with, and the scene's; none but in the tests about them. */
static const ArgandTextPaintSpan *marks;
static size_t mark_count;
static const char *scene_marks = "";

/* One run painted over the backdrop at `time`, as the example paints it:
 * the text at (30, 18), 60 columns wide. NULL on failure, with *result set. */
static ArgandFrame *paint_at(const char *name, uint32_t seed, ArgandTextTransitionOptions options, ArgandTimeUs time,
                             ArgandMotionPolicy motion, ArgandResult *result)
{
    ArgandFrame *frame = NULL;
    ArgandSurfaceView root;
    ArgandTextLayout *layout = NULL;
    ArgandTextTransition *transition = NULL;
    ArgandTextEffect effect;
    options.position = (ArgandCellPoint){30, 18};
    options.width = 60;
    if (!options.screen.columns) options.screen = screen;
    const ArgandByteView text = {words, strlen(words)};
    const ArgandTextLayoutOptions lo = {
        .width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO},
        .bounds = {.columns = {.min = 0, .max = 60, .bounded = true}, .rows = {.min = 0, .max = UINT32_MAX, .bounded = false}},
        .wrap = ARGAND_WRAP_CLUSTER, .tab_stop = 8};
    ArgandResult r = argand_frame_create(NULL, screen, &frame);
    if (!r) r = argand_surface_root(frame, &root);
    if (!r) r = argand_surface_fill(&root, (ArgandCellRect){{0, 0}, screen}, backdrop, 0);
    if (!r) r = argand_text_layout_create_borrowed(NULL, text, &lo, &layout);
    if (!r) r = argand_text_transition_create(NULL, name, seed, text, &options, &transition);
    if (!r) r = argand_text_transition_effect(transition, &effect);
    if (!r) {
        const ArgandRgba ink = options.ink.alpha ? options.ink : (ArgandRgba){0x71, 0xc2, 0xbc, 255};
        const ArgandTextPaintOptions paint = {.base = {.color = {.foreground = ink, .background = {0}}}, .spans = marks, .count = mark_count,
                                             .elapsed_us = time, .motion = motion};
        r = argand_text_effect_paint(&root, options.position, layout, &paint, &effect);
    }
    argand_text_transition_destroy(transition);
    argand_text_layout_destroy(layout);
    *result = r;
    if (r) { argand_frame_destroy(frame); return NULL; }
    return frame;
}

static ArgandFrame *frame_at(const char *name, ArgandTextTransitionOptions options, ArgandTimeUs time)
{
    ArgandResult r;
    ArgandFrame *frame = paint_at(name, 2030, options, time, ARGAND_MOTION_FULL, &r);
    if (r) fprintf(stderr, "%s at %llu: paint failed (%d)\n", name, (unsigned long long)time, (int)r);
    return frame;
}

static bool same_cell(ArgandCellView a, ArgandCellView b)
{
    return a.glyph.count == b.glyph.count && (!a.glyph.count || !memcmp(a.glyph.data, b.glyph.data, a.glyph.count)) &&
           !memcmp(&a.style.foreground, &b.style.foreground, sizeof(ArgandRgba)) &&
           !memcmp(&a.style.background, &b.style.background, sizeof(ArgandRgba));
}

/* The number of cells two frames of the screen's size disagree on. */
static size_t differ(const ArgandFrame *a, const ArgandFrame *b)
{
    size_t n = 0;
    for (int32_t y = 0; y < (int32_t)screen.rows; ++y)
        for (int32_t x = 0; x < (int32_t)screen.columns; ++x) {
            ArgandCellView p, q;
            if (argand_frame_cell(a, (ArgandCellPoint){x, y}, &p) || argand_frame_cell(b, (ArgandCellPoint){x, y}, &q) || !same_cell(p, q)) ++n;
        }
    return n;
}

static bool is_blank(ArgandCellView c)
{
    return (c.glyph.count == 0 || (c.glyph.count == 1 && c.glyph.data[0] == ' ')) && !memcmp(&c.style.background, &backdrop, sizeof backdrop);
}

/* Settled: the text's glyphs on row 18 from column 30, every other cell the backdrop. */
static bool settled(const ArgandFrame *frame)
{
    const size_t n = strlen(words);
    for (int32_t y = 0; y < (int32_t)screen.rows; ++y)
        for (int32_t x = 0; x < (int32_t)screen.columns; ++x) {
            ArgandCellView c;
            if (argand_frame_cell(frame, (ArgandCellPoint){x, y}, &c)) return false;
            const bool in_text = y == 18 && x >= 30 && x < 30 + (int32_t)n;
            if (in_text && words[x - 30] != ' ') {
                if (c.glyph.count != 1 || c.glyph.data[0] != words[x - 30]) return false;
            } else if (!is_blank(c)) return false;
        }
    return true;
}

static bool empty(const ArgandFrame *frame)
{
    for (int32_t y = 0; y < (int32_t)screen.rows; ++y)
        for (int32_t x = 0; x < (int32_t)screen.columns; ++x) {
            ArgandCellView c;
            if (argand_frame_cell(frame, (ArgandCellPoint){x, y}, &c) || !is_blank(c)) return false;
        }
    return true;
}

#define LATE 12000000u   /* Long after every stock run has settled. */

static void enumeration(void)
{
    const size_t count = argand_text_transition_count();
    CHECK(count == 52);
    size_t sequenced = 0, trails = 0, travel = 0, paths = 0;
    for (size_t i = 0; i < count; ++i) {
        ArgandTextTransitionInfo info, other;
        size_t found = 99;
        OK(argand_text_transition_info(i, &info));
        CHECK(info.name && info.name[0] && info.description && strlen(info.description) > 10);
        OK(argand_text_transition_find(info.name, &found));
        CHECK(found == i);
        for (size_t k = 0; k < i; ++k) {
            OK(argand_text_transition_info(k, &other));
            CHECK(strcmp(other.name, info.name) != 0);
        }
        sequenced += info.profile == ARGAND_TEXT_TRANSITION_SEQUENCED;
        trails += info.trails;
        travel += info.source_travel;
        paths += info.path;
        CHECK(!info.path || (i >= 36 && !info.trails && !info.source_travel));
    }
    CHECK(sequenced == 34 && trails == 8 && travel == 2 && paths == 16);
    ArgandTextTransitionInfo info;
    size_t index;
    CHECK(argand_text_transition_info(count, &info) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_text_transition_info(0, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_text_transition_find("no-such-transition", &index) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_text_transition_find("text/glyph-rain", &index) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_text_transition_find(NULL, &index) == ARGAND_RESULT_INVALID_ARGUMENT);
    puts("text transition: 52 names, 16 with a path, each found by name, described and unique");
}

/* Every transition, both directions and both placements. */
static void runs(void)
{
    const ArgandTimeUs times[] = {100000, 250000, 400000, 600000, 800000, 1000000, 1300000, 1700000, 2200000};
    size_t moving = 0;
    for (size_t i = 0; i < argand_text_transition_count(); ++i) {
        ArgandTextTransitionInfo info;
        OK(argand_text_transition_info(i, &info));
        const bool still = !strcmp(info.name, "direct-ink") || !strcmp(info.name, "instant-ink");
        for (int model = 0; model < 2; ++model) {
            ArgandTextTransitionOptions show = {0}, hide = {0};
            show.model = hide.model = model ? ARGAND_TEXT_TRANSITION_SOURCE_PAINT : ARGAND_TEXT_TRANSITION_CANONICAL;
            hide.hide = true;
            ArgandFrame *first = frame_at(info.name, show, 0), *last = frame_at(info.name, show, LATE);
            ArgandFrame *gone = frame_at(info.name, hide, LATE), *held = frame_at(info.name, hide, 0);
            if (!first || !last || !gone || !held) { ++failures; continue; }
            /* Reveal ends settled; hide ends with nothing drawn and starts settled. */
            if (!settled(last)) { ++failures; fprintf(stderr, "%s (%s): reveal does not end settled\n", info.name, model ? "paint" : "canonical"); }
            if (!empty(gone)) { ++failures; fprintf(stderr, "%s (%s): hide does not end empty\n", info.name, model ? "paint" : "canonical"); }
            if (still) {
                /* All at once: settled from the first frame, and gone from the first frame when hiding.
                 * Source paint's ink drifts in hue with the clock, so only the glyphs hold still there. */
                if ((model ? !settled(first) : differ(first, last) != 0) || !empty(held)) {
                    ++failures;
                    fprintf(stderr, "%s (%s): not all at once: %zu cells change, hide %s\n", info.name, model ? "paint" : "canonical",
                            differ(first, last), empty(held) ? "empty" : "not empty");
                }
            } else {
                /* The text that drops and springs back begins where it ends. */
                if (!differ(first, last) && strcmp(info.name, "fall-and-return")) { ++failures; fprintf(stderr, "%s: begins as it ends\n", info.name); }
                CHECK(settled(held) || differ(held, gone) > 0);
                bool between = false;
                for (size_t t = 0; t < sizeof times / sizeof *times && !between; ++t) {
                    ArgandFrame *mid = frame_at(info.name, show, times[t]);
                    between = mid && differ(mid, first) > 0 && differ(mid, last) > 0;
                    argand_frame_destroy(mid);
                }
                if (!between) { ++failures; fprintf(stderr, "%s (%s): no frame between start and end\n", info.name, model ? "paint" : "canonical"); }
                moving += between;
            }
            /* local holds the text settled and visible, even while hiding; canonical echo
             * trails still draw while a cluster runs, so they are turned off here. */
            ArgandTextTransitionOptions local = hide;
            local.local = true;
            local.set = ARGAND_TEXT_TRANSITION_SET_TRAILS;
            ArgandFrame *steady = frame_at(info.name, local, 300000);
            if (!steady || !settled(steady)) { ++failures; fprintf(stderr, "%s (%s): local is not settled\n", info.name, model ? "paint" : "canonical"); }
            argand_frame_destroy(steady);
            if (info.trails && info.profile == ARGAND_TEXT_TRANSITION_SEQUENCED && !model) {
                local.set = 0;
                ArgandFrame *echoes = frame_at(info.name, local, 300000);
                CHECK(echoes && !settled(echoes));
                argand_frame_destroy(echoes);
            }
            /* Reduced motion settles at once. */
            ArgandResult r;
            ArgandFrame *reduced = paint_at(info.name, 2030, show, 0, ARGAND_MOTION_REDUCED, &r);
            CHECK(reduced && settled(reduced));
            argand_frame_destroy(reduced);
            argand_frame_destroy(first);
            argand_frame_destroy(last);
            argand_frame_destroy(gone);
            argand_frame_destroy(held);
        }
    }
    CHECK(moving == 100);
    printf("text transition: all 52 reveal to settled text and hide to nothing, in both placements; %zu runs move between\n", moving);
}

/* A parameter that changes the frame at a mid time. */
static size_t changes(const char *name, ArgandTextTransitionOptions a, ArgandTextTransitionOptions b, ArgandTimeUs time)
{
    ArgandFrame *x = frame_at(name, a, time), *y = frame_at(name, b, time);
    const size_t n = x && y ? differ(x, y) : 0;
    argand_frame_destroy(x);
    argand_frame_destroy(y);
    return n;
}

static void parameters(void)
{
    const ArgandTextTransitionOptions stock = {0};
    /* Stagger moves every moving transition. */
    for (size_t i = 0; i < argand_text_transition_count(); ++i) {
        ArgandTextTransitionInfo info;
        OK(argand_text_transition_info(i, &info));
        if (!strcmp(info.name, "direct-ink") || !strcmp(info.name, "instant-ink")) continue;
        if (info.path) continue; /* paths() has those, on several lines. */
        ArgandTextTransitionOptions slow = stock;
        slow.set = ARGAND_TEXT_TRANSITION_SET_STAGGER;
        slow.stagger_us = 90000;
        if (!changes(info.name, stock, slow, 500000)) { ++failures; fprintf(stderr, "%s: stagger changes nothing\n", info.name); }
    }
    /* Seed. */
    ArgandResult r;
    ArgandFrame *a = paint_at("glyph-rain", 1, stock, 500000, ARGAND_MOTION_FULL, &r), *b = paint_at("glyph-rain", 2, stock, 500000, ARGAND_MOTION_FULL, &r);
    CHECK(a && b && differ(a, b) > 0);
    argand_frame_destroy(a);
    argand_frame_destroy(b);
    /* An explicit zero is a value: no jitter differs from the stock 360 ms. */
    ArgandTextTransitionOptions o = stock;
    o.set = ARGAND_TEXT_TRANSITION_SET_JITTER;
    CHECK(changes("ink-dissolve", stock, o, 400000) > 0);
    /* Distance, alphabet, trails, hue spread, ink, easing, order and delay. */
    o = stock; o.set = ARGAND_TEXT_TRANSITION_SET_DISTANCE; o.distance = 4;
    CHECK(changes("glyph-rain", stock, o, 500000) > 0);
    o = stock; o.alphabet = (ArgandByteView){"#*+", 3};
    CHECK(changes("cipher-resolve", stock, o, 500000) > 0);
    o = stock; o.set = ARGAND_TEXT_TRANSITION_SET_TRAILS; o.trail_length = 6;
    CHECK(changes("comet-stitch", stock, o, 500000) > 0);
    o = stock; o.set = ARGAND_TEXT_TRANSITION_SET_HUE_SPREAD; o.hue_spread = -200;
    CHECK(changes("comet-stitch", stock, o, 500000) > 0);
    o = stock; o.ink = (ArgandRgba){0xd9, 0xa4, 0x80, 255};
    CHECK(changes("velvet-dissolve", stock, o, 500000) > 0);
    o = stock; o.easing = ARGAND_TEXT_TRANSITION_EASE_BACK; o.set = ARGAND_TEXT_TRANSITION_SET_OVERSHOOT; o.overshoot = 2.5;
    CHECK(changes("rising-ink", stock, o, 600000) > 0);
    o = stock; o.random_order = true;
    CHECK(changes("keystep", stock, o, 200000) > 0);
    o = stock; o.reverse_order = true;
    CHECK(changes("keystep", stock, o, 200000) > 0);
    o = stock; o.delay_us = 300000;
    CHECK(changes("velvet-dissolve", stock, o, 400000) > 0);
    o = stock; o.model = ARGAND_TEXT_TRANSITION_SOURCE;
    CHECK(changes("glyph-fall", stock, o, 700000) > 0);
    CHECK(changes("glyph-rain", stock, o, 700000) == 0);
    puts("text transition: stagger moves all 34 moving formulas; seed, jitter 0, distance, alphabet, trails, hue, ink, easing, order, delay and model change frames");
}

/* ---- the sixteen with a path ---- */

static const char *const page = "Letters leave\ntheir place and\n\nfind it again";

/* The page over the backdrop, and how long its effect takes. */
static ArgandFrame *page_at(const char *name, const ArgandTextTransitionOptions *given, ArgandTimeUs time, ArgandWidthChoice ambiguous, ArgandTimeUs *length)
{
    ArgandFrame *frame = NULL;
    ArgandSurfaceView root;
    ArgandTextLayout *layout = NULL;
    ArgandTextTransition *transition = NULL;
    ArgandTextEffect effect;
    ArgandTextTransitionOptions options = *given;
    options.position = (ArgandCellPoint){40, 16};
    options.width = 40;
    options.screen = screen;
    const ArgandByteView text = {page, strlen(page)};
    const ArgandTextLayoutOptions lo = {
        .width = {.ambiguous = ambiguous, .emoji = ARGAND_WIDTH_TWO},
        .bounds = {.columns = {.min = 0, .max = 40, .bounded = true}, .rows = {.min = 0, .max = UINT32_MAX, .bounded = false}},
        .wrap = ARGAND_WRAP_WORD, .tab_stop = 8};
    ArgandResult r = argand_frame_create(NULL, screen, &frame);
    if (!r) r = argand_surface_root(frame, &root);
    if (!r) r = argand_surface_fill(&root, (ArgandCellRect){{0, 0}, screen}, backdrop, 0);
    if (!r) r = argand_text_layout_create_borrowed(NULL, text, &lo, &layout);
    if (!r && name) r = argand_text_transition_create(NULL, name, 2030, text, &options, &transition);
    if (!r && name) r = argand_text_transition_effect(transition, &effect);
    if (!r && name && length) r = argand_text_effect_measure(NULL, layout, &effect, length);
    const ArgandTextPaintOptions paint = {.base = {.color = {.foreground = {0x71, 0xc2, 0xbc, 255}}}, .elapsed_us = time, .motion = ARGAND_MOTION_FULL};
    if (!r) r = name ? argand_text_effect_paint(&root, options.position, layout, &paint, &effect)
                     : argand_text_paint(&root, options.position, layout, &paint);
    argand_text_transition_destroy(transition);
    argand_text_layout_destroy(layout);
    if (!r) return frame;
    ++failures;
    fprintf(stderr, "%s at %llu: result %d\n", name ? name : "the page", (unsigned long long)time, (int)r);
    argand_frame_destroy(frame);
    return NULL;
}

/* How many of twelve moments in the longer of two runs differ. */
static int apart(const char *name, const ArgandTextTransitionOptions *a, const ArgandTextTransitionOptions *b)
{
    ArgandTimeUs la = 0, lb = 0;
    argand_frame_destroy(page_at(name, a, 0, ARGAND_WIDTH_ONE, &la));
    argand_frame_destroy(page_at(name, b, 0, ARGAND_WIDTH_ONE, &lb));
    const ArgandTimeUs whole = la > lb ? la : lb;
    int n = 0;
    for (int k = 1; k <= 12; ++k) {
        ArgandFrame *x = page_at(name, a, whole * k / 13, ARGAND_WIDTH_ONE, NULL), *y = page_at(name, b, whole * k / 13, ARGAND_WIDTH_ONE, NULL);
        n += x && y && differ(x, y) > 0;
        argand_frame_destroy(x);
        argand_frame_destroy(y);
    }
    return n;
}

static void paths(void)
{
#define S(bit) ARGAND_TEXT_TRANSITION_SET_##bit
    enum { TURNS = 1, FAR_DOWN = 2, FAR_ACROSS = 4, LEGS = 8, MANY = 16, OWN = 32 };
    /* What an option has to reach: a way around, something down or across to stretch, legs, letters that go one by one. Where the way has
     * characters of its own these stay, whatever the alphabet. */
    static const struct { const char *name; int has; } kinds[16] = {
        {"gather", FAR_DOWN | FAR_ACROSS | LEGS | MANY}, {"burst", LEGS}, {"tumble", FAR_DOWN | FAR_ACROSS | LEGS | MANY}, {"orbit-in", TURNS | LEGS | MANY},
        {"trade-places", FAR_DOWN | FAR_ACROSS | LEGS | MANY}, {"comet", LEGS | MANY}, {"spread", LEGS | MANY | OWN}, {"line-jitter", FAR_ACROSS | LEGS | MANY},
        {"spotlights", 0}, {"rings", TURNS | LEGS}, {"rain-in", FAR_DOWN | LEGS | MANY | OWN}, {"storm", FAR_DOWN | FAR_ACROSS | LEGS | MANY},
        {"swarm", FAR_DOWN | FAR_ACROSS | LEGS | MANY}, {"row-shuffle", FAR_ACROSS | LEGS | MANY}, {"print-head", LEGS | MANY},
        {"fall-and-return", FAR_DOWN | FAR_ACROSS | LEGS | MANY}};
    static const struct { const char *what; int needs; ArgandTextTransitionOptions o; } options[] = {
        {"duration", LEGS, {.set = S(DURATION), .duration_us = 300000}},
        {"stagger", MANY, {.set = S(STAGGER), .stagger_us = 400000}},
        {"jitter", LEGS, {.set = S(JITTER), .jitter_us = 500000}},
        {"delay", LEGS, {.delay_us = 300000}},
        {"distance", FAR_DOWN, {.set = S(DISTANCE), .distance = 40}},
        {"scatter", FAR_ACROSS, {.set = S(SCATTER), .scatter = 60}},
        {"variation", LEGS, {.set = S(VARIATION), .variation = 1}},
        {"wind", LEGS, {.set = S(WIND), .wind = 20}},
        {"cycles", TURNS, {.set = S(CYCLES), .cycles = 3}},
        {"easing", LEGS, {.easing = ARGAND_TEXT_TRANSITION_EASE_STEP}},
        {"hue spread", LEGS, {.set = S(HUE_SPREAD), .hue_spread = 200}},
        {"trails", FAR_DOWN | FAR_ACROSS | TURNS, {.set = S(TRAILS), .trail_length = 5}},
        {"alphabet", LEGS, {.alphabet = {"#%&", 3}}},
        {"scramble", LEGS, {.set = S(SCRAMBLE), .scramble_hz = 30}},
        {"ink", 0, {.ink = {0xd9, 0xa4, 0x80, 255}}},
        {"reverse", MANY, {.reverse_order = true}},
    };
#undef S
    const ArgandTextTransitionOptions stock = {0};
    ArgandFrame *plain = page_at(NULL, &stock, 0, ARGAND_WIDTH_ONE, NULL);
    size_t shown = 0, tried = 0, mirrored = 0;
    for (size_t i = 0; i < 16; ++i) {
        const char *name = kinds[i].name;
        ArgandTextTransitionInfo info;
        OK(argand_text_transition_info(36 + i, &info));
        CHECK(info.path && !strcmp(info.name, name));
        /* The last picture is the plain text, under either width of an ambiguous character, and not a moment before measure says. */
        ArgandTimeUs length = 0, gone = 0;
        for (int wide = 0; wide < 2; ++wide) {
            argand_frame_destroy(page_at(name, &stock, 0, wide ? ARGAND_WIDTH_TWO : ARGAND_WIDTH_ONE, &length));
            CHECK(length > 500000 && length < 8000000);
            ArgandFrame *before = page_at(name, &stock, length * 3 / 4, wide ? ARGAND_WIDTH_TWO : ARGAND_WIDTH_ONE, NULL);
            ArgandFrame *last = page_at(name, &stock, length, wide ? ARGAND_WIDTH_TWO : ARGAND_WIDTH_ONE, NULL);
            if (!plain || !last || differ(last, plain)) { ++failures; fprintf(stderr, "%s: does not end as the plain text\n", name); }
            if (!before || !differ(before, plain)) { ++failures; fprintf(stderr, "%s: is over long before its length\n", name); }
            argand_frame_destroy(before);
            argand_frame_destroy(last);
        }
        /* Hiding is showing backwards, and ends with nothing. */
        ArgandTextTransitionOptions hide = {.hide = true};
        for (int k = 1; k < 8; ++k) {
            const ArgandTimeUs at = length * k / 8;
            ArgandFrame *there = page_at(name, &stock, length - at, ARGAND_WIDTH_ONE, NULL), *back = page_at(name, &hide, at, ARGAND_WIDTH_ONE, &gone);
            const bool same = there && back && !differ(there, back);
            if (!same) { ++failures; fprintf(stderr, "%s: hiding at %llu is not showing backwards\n", name, (unsigned long long)at); }
            mirrored += same;
            argand_frame_destroy(there);
            argand_frame_destroy(back);
        }
        CHECK(gone == length);
        ArgandFrame *end = page_at(name, &hide, length, ARGAND_WIDTH_ONE, NULL);
        CHECK(end && empty(end));
        argand_frame_destroy(end);
        /* All models are one, and local is the text at rest. */
        for (int model = 1; model < 4; ++model) {
            const ArgandTextTransitionOptions other = {.model = (ArgandTextTransitionModel)model};
            CHECK(!apart(name, &stock, &other));
        }
        ArgandFrame *local = page_at(name, &(ArgandTextTransitionOptions){.local = true}, 200000, ARGAND_WIDTH_ONE, NULL);
        CHECK(local && plain && !differ(local, plain));
        argand_frame_destroy(local);
        for (size_t k = 0; k < sizeof options / sizeof *options; ++k) {
            if (options[k].needs && !(options[k].needs & kinds[i].has)) continue;
            if (kinds[i].has & OWN && (options[k].o.alphabet.count || options[k].o.scramble_hz > 0)) {
                CHECK(!apart(name, &stock, &options[k].o));
                continue;
            }
            ++tried;
            const bool changed = apart(name, &stock, &options[k].o) > 0;
            if (!changed) { ++failures; fprintf(stderr, "%s: %s changes nothing\n", name, options[k].what); }
            shown += changed;
            /* Whatever the options say, it ends as text. */
            ArgandTextTransitionOptions o = options[k].o;
            ArgandTimeUs whole = 0;
            argand_frame_destroy(page_at(name, &o, 0, ARGAND_WIDTH_ONE, &whole));
            ArgandFrame *last = page_at(name, &o, whole, ARGAND_WIDTH_ONE, NULL);
            size_t letters = 0;
            for (int32_t y = 0; last && plain && y < (int32_t)screen.rows; ++y)
                for (int32_t x = 0; x < (int32_t)screen.columns; ++x) {
                    ArgandCellView p, q;
                    OK(argand_frame_cell(last, (ArgandCellPoint){x, y}, &p));
                    OK(argand_frame_cell(plain, (ArgandCellPoint){x, y}, &q));
                    letters += p.glyph.count != q.glyph.count || memcmp(p.glyph.data, q.glyph.data, p.glyph.count);
                    if (!o.ink.alpha) letters += !same_cell(p, q);
                }
            if (!last || letters) { ++failures; fprintf(stderr, "%s with %s: does not end as the text\n", name, options[k].what); }
            argand_frame_destroy(last);
        }
        /* No hook of its own hands out its times. */
        ArgandTextTransition *t = NULL;
        OK(argand_text_transition_create(NULL, name, 1, (ArgandByteView){"abc", 3}, NULL, &t));
        ArgandTextEffect effect;
        OK(argand_text_transition_effect(t, &effect));
        CHECK(!effect.schedule_hook && (effect.path.count || effect.light.count));
        CHECK(argand_text_transition_schedule(t, &(ArgandTextEffectSample){0}, &(ArgandTextSlot){0}) == ARGAND_RESULT_INVALID_ARGUMENT);
        argand_text_transition_destroy(t);
    }
    argand_frame_destroy(plain);
    printf("text transition: 16 paths end as the plain text and hide backwards (%zu of 112 moments); %zu of %zu options show\n", mirrored, shown, tried);
}

static unsigned ink_calls;
static ArgandResult red_ink(void *user, const ArgandTextTransitionInkSample *s, ArgandRgba *color, double *alpha)
{
    (void)user;
    (void)alpha;
    ++ink_calls;
    if (s->model != ARGAND_TEXT_TRANSITION_CANONICAL && s->model != ARGAND_TEXT_TRANSITION_SOURCE_PAINT) return ARGAND_RESULT_INVALID_ARGUMENT;
    *color = (ArgandRgba){255, 0, 0, 255};
    return ARGAND_RESULT_OK;
}

static void ink_hook(void)
{
    for (int model = 0; model < 2; ++model) {
        ArgandTextTransitionOptions o = {0};
        o.model = model ? ARGAND_TEXT_TRANSITION_SOURCE_PAINT : ARGAND_TEXT_TRANSITION_CANONICAL;
        o.ink_at = red_ink;
        ink_calls = 0;
        ArgandFrame *f = frame_at("velvet-dissolve", o, LATE);
        CHECK(f && ink_calls > 0);
        ArgandCellView c;
        CHECK(f && argand_frame_cell(f, (ArgandCellPoint){30, 18}, &c) == ARGAND_RESULT_OK && c.glyph.data[0] == (uint8_t)words[0] &&
              c.style.foreground.red == 255 && c.style.foreground.green == 0);
        argand_frame_destroy(f);
    }
    /* The public callbacks are the effect's own and can be wrapped. */
    ArgandTextTransition *t;
    ArgandTextEffect e;
    OK(argand_text_transition_create(NULL, "comet-stitch", 1, (ArgandByteView){"ab", 2}, NULL, &t));
    OK(argand_text_transition_effect(t, &e));
    CHECK(e.transform == argand_text_transition_transform && e.schedule_hook == argand_text_transition_schedule && e.context == t &&
          e.trails.count == 2 && e.visibility == ARGAND_TEXT_REVEAL && e.ink == ARGAND_TEXT_INK_FLATTEN && e.transform_all);
    argand_text_transition_destroy(t);
    ArgandRgba out;
    OK(argand_text_transition_hue((ArgandRgba){0x71, 0xc2, 0xbc, 255}, 0, &out));
    CHECK(out.red == 0x71 && out.green == 0xc2 && out.blue == 0xbc);
    OK(argand_text_transition_hue((ArgandRgba){0x71, 0xc2, 0xbc, 255}, 120, &out));
    CHECK(out.red != 0x71 || out.green != 0xc2);
    OK(argand_text_transition_wheel(.83, .1, 0, &out));
    ArgandRgba later;
    OK(argand_text_transition_wheel(.83, .1, 180.4, &later));
    CHECK(memcmp(&out, &later, sizeof out) != 0);
    OK(argand_text_transition_wheel(.83, .1, 359.6, &later));
    CHECK(!memcmp(&out, &later, sizeof out));   /* Whole degrees: 359.6 rounds to 360, which is 0. */
    CHECK(argand_text_transition_wheel(1.1, .1, 0, &out) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_text_transition_wheel(.5, .5, 0, &out) == ARGAND_RESULT_INVALID_ARGUMENT);
    puts("text transition: an ink hook recolors every pose in both placements; the callbacks, hue and wheel are public");
}

static ArgandResult made(const char *name, const ArgandTextTransitionOptions *o)
{
    ArgandTextTransition *t = NULL;
    const ArgandResult r = argand_text_transition_create(NULL, name, 1, (ArgandByteView){"abc", 3}, o, &t);
    argand_text_transition_destroy(t);
    return r;
}

static void refusals(void)
{
    ArgandTextTransitionOptions o = {0};
    CHECK(made("nope", NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(made(NULL, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    OK(made("glyph-rain", NULL));
    OK(made("glyph-rain", &o));
#define REFUSED(assign, expected) do { o = (ArgandTextTransitionOptions){0}; assign; CHECK(made("glyph-rain", &o) == (expected)); } while (0)
    REFUSED(o.distance = 101, ARGAND_RESULT_OUT_OF_RANGE);
    REFUSED(o.scatter = -1, ARGAND_RESULT_OUT_OF_RANGE);
    REFUSED(o.variation = 2.5, ARGAND_RESULT_OUT_OF_RANGE);
    REFUSED(o.wind = NAN, ARGAND_RESULT_OUT_OF_RANGE);
    REFUSED(o.overshoot = 4, ARGAND_RESULT_OUT_OF_RANGE);
    REFUSED(o.cycles = 51, ARGAND_RESULT_OUT_OF_RANGE);
    REFUSED(o.scramble_hz = 121, ARGAND_RESULT_OUT_OF_RANGE);
    REFUSED(o.hue_spread = 361, ARGAND_RESULT_OUT_OF_RANGE);
    REFUSED(o.duration_us = 60000001, ARGAND_RESULT_OUT_OF_RANGE);
    REFUSED(o.stagger_us = 10000001, ARGAND_RESULT_OUT_OF_RANGE);
    REFUSED(o.trail_length = 9, ARGAND_RESULT_OUT_OF_RANGE);
    REFUSED(o.batch = 129, ARGAND_RESULT_OUT_OF_RANGE);
    REFUSED(o.easing = (ArgandTextTransitionEasing)(ARGAND_TEXT_TRANSITION_EASE_SPRING + 1), ARGAND_RESULT_INVALID_ARGUMENT);
    REFUSED(o.model = (ArgandTextTransitionModel)4, ARGAND_RESULT_INVALID_ARGUMENT);
    REFUSED(o.set = 1u << 12, ARGAND_RESULT_INVALID_ARGUMENT);
    REFUSED(o.alphabet = ((ArgandByteView){NULL, 3}), ARGAND_RESULT_INVALID_ARGUMENT);
    REFUSED(o.ink_user = &o, ARGAND_RESULT_INVALID_ARGUMENT);
    char *letters = malloc(258);
    memset(letters, 'x', 257);
    letters[257] = 0;
    REFUSED(o.alphabet = ((ArgandByteView){letters, 257}), ARGAND_RESULT_OUT_OF_RANGE);
    REFUSED(o.alphabet = ((ArgandByteView){letters, 256}), ARGAND_RESULT_OK);
    free(letters);
#undef REFUSED
    const size_t long_text = 65537;
    char *text = malloc(long_text);
    memset(text, 'a', long_text);
    ArgandTextTransition *t = NULL;
    CHECK(argand_text_transition_create(NULL, "glyph-rain", 1, (ArgandByteView){text, long_text}, NULL, &t) == ARGAND_RESULT_OUT_OF_RANGE && !t);
    OK(argand_text_transition_create(NULL, "glyph-rain", 1, (ArgandByteView){text, long_text - 1}, NULL, &t));
    argand_text_transition_destroy(t);
    free(text);
    CHECK(argand_text_transition_create(NULL, "glyph-rain", 1, (ArgandByteView){"a", 1}, NULL, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_text_transition_effect(NULL, &(ArgandTextEffect){0}) == ARGAND_RESULT_INVALID_ARGUMENT);
    puts("text transition: unknown names, out-of-range and malformed options and oversized text are refused");
}

/* ---- the scene field ---- */

static ArgandResult command(ArgandScene *scene, const char *json) { return argand_scene_command(scene, (ArgandByteView){json, strlen(json)}); }

static ArgandScene *scene_with(const char *transition, const char *options)
{
    ArgandScene *scene;
    if (argand_scene_create(NULL, NULL, &scene) || argand_scene_register_stock(scene)) return NULL;
    char doc[2048];
    const bool own_screen = strstr(options, "\"screen\"") != NULL;
    snprintf(doc, sizeof doc,
             "[{\"op\":\"panel\",\"id\":\"screen\",\"fill\":\"#101319\"},"
             "{\"op\":\"text-effect\",\"id\":\"run\",\"parent\":\"screen\",\"text\":\"%s\","
             "\"layout\":{\"columns\":{\"min\":0,\"max\":60,\"bounded\":true},\"rows\":{\"min\":0,\"max\":4294967295},"
             "\"wrap\":\"cluster\",\"tabStop\":8},\"position\":{\"x\":30,\"y\":18},\"foreground\":\"#71c2bc\","
             "%s\"transition\":\"%s\",\"transitionOptions\":{%s%s%s}}]",
             words, scene_marks, transition, own_screen ? "" : "\"screen\":{\"columns\":120,\"rows\":40}",
             options[0] && !own_screen ? "," : "", options);
    if (command(scene, doc)) {
        fprintf(stderr, "scene refused %s: %s\n", transition, argand_scene_error(scene));
        argand_scene_destroy(scene);
        return NULL;
    }
    return scene;
}

static size_t scene_differs(ArgandScene *scene, const char *name, uint32_t seed, ArgandTextTransitionOptions options, ArgandTimeUs time)
{
    const ArgandFrame *view;
    ArgandResult r;
    if (argand_scene_advance(scene, time, ARGAND_MOTION_FULL) || argand_scene_render(scene, screen, &view)) return SIZE_MAX;
    ArgandFrame *c = paint_at(name, seed, options, time, ARGAND_MOTION_FULL, &r);
    const size_t n = c ? differ(view, c) : SIZE_MAX;
    argand_frame_destroy(c);
    return n;
}

#define S(bit) ARGAND_TEXT_TRANSITION_SET_##bit
static void scene_field(void)
{
    /* One case per member of transitionOptions, on a transition the member
     * shows on: the C frames with the member differ from stock at some time
     * (so the comparison is not vacuous), and the scene paints them exactly. */
    static const struct { const char *name, *json; uint32_t seed; ArgandTextTransitionOptions c; } cases[] = {
        {"glyph-rain", "", 2030, {0}},
        {"comet-stitch", "", 2030, {0}},
        {"glyph-rain", "\"seed\":77", 77, {0}},
        {"velvet-dissolve", "\"phase\":\"hide\"", 2030, {.hide = true}},
        {"comet-stitch", "\"model\":\"source-paint\"", 2030, {.model = ARGAND_TEXT_TRANSITION_SOURCE_PAINT}},
        {"glyph-fall", "\"model\":\"source\"", 2030, {.model = ARGAND_TEXT_TRANSITION_SOURCE}},
        {"velvet-dissolve", "\"durationUs\":500000", 2030, {.set = S(DURATION), .duration_us = 500000}},
        {"velvet-dissolve", "\"staggerUs\":80000", 2030, {.set = S(STAGGER), .stagger_us = 80000}},
        {"ink-dissolve", "\"jitterUs\":0", 2030, {.set = S(JITTER)}},
        {"velvet-dissolve", "\"delayUs\":200000", 2030, {.delay_us = 200000}},
        {"velvet-dissolve", "\"batchSize\":4", 2030, {.batch = 4}},
        {"glyph-rain", "\"distance\":3", 2030, {.set = S(DISTANCE), .distance = 3}},
        {"glyph-rain", "\"scatter\":30", 2030, {.set = S(SCATTER), .scatter = 30}},
        {"ink-dissolve", "\"variation\":1.5", 2030, {.set = S(VARIATION), .variation = 1.5}},
        {"glyph-fall", "\"wind\":-20", 2030, {.set = S(WIND), .wind = -20}},
        {"elastic-type", "\"overshoot\":2.5", 2030, {.set = S(OVERSHOOT), .overshoot = 2.5}},
        {"satellite-type", "\"cycles\":6", 2030, {.set = S(CYCLES), .cycles = 6}},
        {"cipher-resolve", "\"scrambleHz\":60", 2030, {.set = S(SCRAMBLE), .scramble_hz = 60}},
        {"comet-stitch", "\"hueSpread\":-200", 2030, {.set = S(HUE_SPREAD), .hue_spread = -200}},
        {"comet-stitch", "\"trailLength\":6", 2030, {.set = S(TRAILS), .trail_length = 6}},
        {"rising-ink", "\"easing\":\"bounce\"", 2030, {.easing = ARGAND_TEXT_TRANSITION_EASE_BOUNCE}},
        {"rising-ink", "\"easing\":\"spring\"", 2030, {.easing = ARGAND_TEXT_TRANSITION_EASE_SPRING}},
        {"cipher-resolve", "\"alphabet\":\"#*+\"", 2030, {.alphabet = {"#*+", 3}}},
        {"keystep", "\"reverseOrder\":true", 2030, {.reverse_order = true}},
        {"keystep", "\"randomOrder\":true", 2030, {.random_order = true}},
        {"velvet-dissolve", "\"phase\":\"hide\",\"local\":true", 2030, {.hide = true, .local = true}},
        {"comet-stitch", "\"model\":\"source-paint\",\"screen\":{\"columns\":20,\"rows\":30}", 2030,
         {.model = ARGAND_TEXT_TRANSITION_SOURCE_PAINT, .screen = {20, 30}}},
    };
    const size_t count = sizeof cases / sizeof *cases;
    const ArgandTimeUs times[] = {0, 150000, 400000, 750000, 1300000, 3000000};
    const size_t steps = sizeof times / sizeof *times;
    size_t frames = 0, shown = 0;
    for (size_t k = 0; k < count; ++k) {
        bool visible = !cases[k].json[0] || cases[k].seed != 2030;
        for (size_t t = 0; t < steps && !visible; ++t) {
            ArgandTextTransitionOptions stock = {0};
            stock.model = cases[k].c.model == ARGAND_TEXT_TRANSITION_SOURCE_PAINT && cases[k].c.screen.columns ? ARGAND_TEXT_TRANSITION_SOURCE_PAINT
                                                                                                              : ARGAND_TEXT_TRANSITION_CANONICAL;
            visible = changes(cases[k].name, stock, cases[k].c, times[t]) > 0;
        }
        if (!visible) { ++failures; fprintf(stderr, "scene case %s %s: the option changes nothing\n", cases[k].name, cases[k].json); }
        shown += visible;
        ArgandScene *scene = scene_with(cases[k].name, cases[k].json);
        CHECK(scene != NULL);
        if (!scene) continue;
        for (size_t t = 0; t < steps; ++t) {
            const size_t n = scene_differs(scene, cases[k].name, cases[k].seed, cases[k].c, times[t]);
            if (n) { ++failures; fprintf(stderr, "scene %s %s at %llu: %zu cells differ from the C call\n", cases[k].name, cases[k].json, (unsigned long long)times[t], n); }
            frames += !n;
        }
        argand_scene_destroy(scene);
    }
    CHECK(frames == count * steps && shown == count);
#undef S
    /* A realization that fails (an alphabet the field accepts but the
     * transition refuses) rolls back: the element keeps painting the
     * transition it had, from memory kept for that realization, and the
     * same update with a valid alphabet then takes effect. */
    ArgandScene *kept = scene_with("comet-stitch", "\"trailLength\":4");
    CHECK(kept != NULL);
    if (kept) {
        const ArgandTextTransitionOptions trails = {.set = ARGAND_TEXT_TRANSITION_SET_TRAILS, .trail_length = 4};
        CHECK(scene_differs(kept, "comet-stitch", 2030, trails, 400000) == 0);
        char update[512];
        snprintf(update, sizeof update, "{\"op\":\"text-effect\",\"id\":\"run\",\"transitionOptions\":{\"trailLength\":4,\"alphabet\":\"%0257d\"}}", 0);
        CHECK(command(kept, update) != ARGAND_RESULT_OK);
        CHECK(scene_differs(kept, "comet-stitch", 2030, trails, 400000) == 0);
        CHECK(scene_differs(kept, "comet-stitch", 2030, trails, 700000) == 0);
        OK(command(kept, "{\"op\":\"text-effect\",\"id\":\"run\",\"transition\":\"glyph-rain\",\"transitionOptions\":{\"seed\":5}}"));
        CHECK(scene_differs(kept, "glyph-rain", 5, (ArgandTextTransitionOptions){0}, 700000) == 0);
        CHECK(scene_differs(kept, "comet-stitch", 2030, trails, 700000) > 0);
        argand_scene_destroy(kept);
    }
    /* Refusals: an unknown name, an option out of range, transition with effect, options without transition. */
    ArgandScene *scene;
    OK(argand_scene_create(NULL, NULL, &scene));
    OK(argand_scene_register_stock(scene));
    CHECK(command(scene, "{\"op\":\"text-effect\",\"id\":\"a\",\"text\":\"x\",\"transition\":\"no-such\"}") != ARGAND_RESULT_OK);
    CHECK(command(scene, "{\"op\":\"text-effect\",\"id\":\"a\",\"text\":\"x\",\"transition\":\"glyph-rain\",\"transitionOptions\":{\"distance\":101}}") != ARGAND_RESULT_OK);
    CHECK(command(scene, "{\"op\":\"text-effect\",\"id\":\"a\",\"text\":\"x\",\"transition\":\"glyph-rain\",\"effect\":{\"seed\":1}}") != ARGAND_RESULT_OK);
    CHECK(strstr(argand_scene_error(scene), "transition") != NULL);
    CHECK(command(scene, "{\"op\":\"text-effect\",\"id\":\"a\",\"text\":\"x\",\"transitionOptions\":{\"seed\":1}}") != ARGAND_RESULT_OK);
    OK(command(scene, "{\"op\":\"text-effect\",\"id\":\"a\",\"text\":\"x\",\"transition\":\"glyph-rain\"}"));
    /* The help lists every name, in the SDK's order. */
    ArgandJsonWriter *writer;
    OK(argand_json_writer_create(NULL, 0, &writer));
    OK(argand_scene_help(scene, writer));
    const ArgandByteView help = argand_json_writer_view(writer);
    char *text = malloc(help.count + 1);
    memcpy(text, help.data, help.count);
    text[help.count] = 0;
    const char *choices = strstr(text, "\"direct-ink\",\"ink-dissolve\"");
    CHECK(choices != NULL);
    for (size_t i = 0; choices && i < argand_text_transition_count(); ++i) {
        ArgandTextTransitionInfo info;
        OK(argand_text_transition_info(i, &info));
        const size_t n = strlen(info.name);
        CHECK(choices[0] == '"' && !strncmp(choices + 1, info.name, n) && choices[n + 1] == '"');
        choices += n + 2 + (choices[n + 2] == ',');
    }
    free(text);
    argand_json_writer_destroy(writer);
    argand_scene_destroy(scene);
    printf("text transition: the scene field paints the C call's frames (%zu of %zu, %zu cases, each option shown), refuses bad input, "
           "and help lists all 52 names in order\n", frames, count * steps, count);
}

/* The endsUs the scene's info gives for the element "run", or -1. */
static double ends_of(ArgandScene *scene)
{
    ArgandJsonWriter *writer;
    ArgandJson *json = NULL;
    double ends = -1;
    if (argand_json_writer_create(NULL, 0, &writer)) return ends;
    if (!argand_scene_info(scene, writer) && !argand_json_parse(NULL, argand_json_writer_view(writer), NULL, &json, NULL)) {
        const uint32_t elements = argand_json_field(json, 0, "elements");
        for (uint32_t e = argand_json_first(json, elements); e != ARGAND_JSON_NONE; e = argand_json_after(json, elements, e)) {
            const uint32_t at = argand_json_field(json, e, "endsUs");
            const bool run = argand_json_string_equal(json, argand_json_field(json, e, "id"), "run");
            CHECK(run == (at != ARGAND_JSON_NONE));  /* Only a text run ends. */
            if (run && at != ARGAND_JSON_NONE) ends = argand_json_token(json, at)->number;
        }
    }
    argand_json_destroy(json);
    argand_json_writer_destroy(writer);
    return ends;
}

static bool ended_at(ArgandScene *scene, double time, bool hide)
{
    const ArgandFrame *frame;
    if (time < 0 || argand_scene_advance(scene, (ArgandTimeUs)time, ARGAND_MOTION_FULL) || argand_scene_render(scene, screen, &frame)) return false;
    return hide ? empty(frame) : settled(frame);
}

/* Every transition is over at the element's endsUs, which is not the
 * durationUs of one cluster, and not before its last cluster is. */
static ArgandResult drifting(void *context, const ArgandTextEffectSample *sample, ArgandTextPose *pose)
{
    (void)context;
    pose->offset.x = (double)(sample->elapsed_us / 500000 % 3);
    return ARGAND_RESULT_OK;
}

/* Text that is given no doneUs stops asking for frames when it has settled, and until then and after it every picture is
 * the one of a twin that never stops. */
static void scene_rest(void)
{
    static const char *const effects[] = {
        "", "\"spans\":[{\"begin\":2,\"end\":6,\"foreground\":\"#c080ff\"}]",
        "\"effect\":{\"delayUs\":90000,\"durationUs\":300000,\"schedule\":{\"staggerUs\":9000,\"jitterUs\":40000,\"durationVariationUs\":60000},\"visibility\":\"reveal\"}",
        "\"effect\":{\"durationUs\":300000,\"visibility\":\"hide\",\"schedule\":{\"staggerUs\":9000}}",
        "\"effect\":{\"durationUs\":300000,\"glyphs\":{\"kind\":\"scramble\",\"alphabet\":[\"#\",\"%\",\"&\"],\"intervalUs\":30000},\"schedule\":{\"staggerUs\":9000}}",
        "\"effect\":{\"durationUs\":300000,\"glyphs\":{\"kind\":\"flipboard\",\"alphabet\":[\"a\",\"b\",\"c\"],\"intervalUs\":30000,\"rotations\":2},\"schedule\":{\"staggerUs\":9000}}",
        /* No alphabet and no interval: the stock ones, and it draws (it was refused when drawn). */
        "\"effect\":{\"durationUs\":300000,\"glyphs\":{\"kind\":\"scramble\"},\"schedule\":{\"staggerUs\":9000}}",
        "\"effect\":{\"durationUs\":300000,\"glyphs\":{\"kind\":\"flipboard\",\"rotations\":2},\"schedule\":{\"staggerUs\":9000}}",
        "\"startUs\":400000,\"effect\":{\"durationUs\":300000,\"schedule\":{\"staggerUs\":9000},\"trails\":{\"count\":4,\"spacingUs\":20000,\"decay\":0.6}}",
    };
    const size_t stock = argand_text_transition_count(), own = sizeof effects / sizeof *effects;
    size_t pictures = 0, resting = 0;
    for (size_t i = 0; i < stock + own; ++i) {
        ArgandScene *twins[2] = {NULL, NULL};
        for (int k = 0; k < 2; ++k) {
            ArgandTextTransitionInfo info = {0};
            if (i < stock) {
                OK(argand_text_transition_info(i, &info));
                twins[k] = scene_with(info.name, i % 2 ? "\"phase\":\"hide\"" : "");
            } else {
                char doc[1024];
                const char *more = effects[i - stock];
                OK(argand_scene_create(NULL, NULL, &twins[k]));
                OK(argand_scene_register_stock(twins[k]));
                snprintf(doc, sizeof doc, "{\"op\":\"text-effect\",\"id\":\"run\",\"text\":\"still water, 12 lines\",\"foreground\":\"#71c2bc\"%s%s}", more[0] ? "," : "", more);
                OK(command(twins[k], doc));
            }
            CHECK(twins[k] != NULL);
        }
        if (!twins[0] || !twins[1]) continue;
        OK(command(twins[1], "{\"op\":\"text-effect\",\"id\":\"run\",\"doneUs\":86400000000}"));
        const double ends = ends_of(twins[0]);
        CHECK(ends >= 0 && (i >= stock + 2 || i < stock ? ends > 0 : ends == 0));
        bool same = true;
        for (ArgandTimeUs at = 0; at < (ArgandTimeUs)ends + 400000; at += 33000) {
            const ArgandFrame *a, *b;
            for (int k = 0; k < 2; ++k) OK(argand_scene_advance(twins[k], at, ARGAND_MOTION_FULL));
            OK(argand_scene_render(twins[0], screen, &a));
            OK(argand_scene_render(twins[1], screen, &b));
            same = same && !differ(a, b);
            ++pictures;
            const ArgandDeadline next = argand_tree_next_update(argand_scene_tree(twins[0]));
            if ((double)at >= ends) { CHECK(!next.scheduled); ++resting; }
            else CHECK(next.scheduled);
            CHECK(argand_tree_next_update(argand_scene_tree(twins[1])).scheduled);
        }
        if (!same) fprintf(stderr, "text %zu draws another picture than its twin\n", i);
        CHECK(same);
        /* Other text starts over. */
        OK(command(twins[0], "{\"op\":\"text-effect\",\"id\":\"run\",\"text\":\"other words\"}"));
        const ArgandFrame *after;
        OK(argand_scene_render(twins[0], screen, &after));
        for (int k = 0; k < 2; ++k) argand_scene_destroy(twins[k]);
    }
    /* Before its start it stands as it begins, and the next frame is due when it starts. */
    ArgandScene *scene = scene_with("station-board", "\"durationUs\":880000");
    CHECK(scene != NULL);
    if (scene) {
        OK(command(scene, "{\"op\":\"text-effect\",\"id\":\"run\",\"startUs\":2000000}"));
        OK(argand_scene_advance(scene, 100000, ARGAND_MOTION_FULL));
        const ArgandDeadline next = argand_tree_next_update(argand_scene_tree(scene));
        CHECK(next.scheduled && next.at == 2000000);
        argand_scene_destroy(scene);
    }
    /* A transform of settled clusters that is not a stock transition's can move for ever, so its text is never at rest. */
    for (int all = 0; all < 2; ++all) {
        ArgandTree *tree;
        ArgandNodeId node;
        OK(argand_tree_create(NULL, &tree));
        const ArgandTextEffectViewOptions options = {
            .text = {words, strlen(words)}, .layout = {.width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO}, .bounds = {.columns = {.max = 60, .bounded = true}, .rows = {.max = 4, .bounded = true}}},
            .effect = {.duration_us = 100000, .transform = drifting, .transform_all = all != 0}};
        OK(argand_text_effect_view_mount(tree, (ArgandNodeId){0}, (ArgandMountOptions){0}, &options, &node));
        for (ArgandTimeUs at = 0; at <= 5000000; at += 500000) OK(argand_tree_tick(tree, at, ARGAND_MOTION_FULL));
        CHECK(argand_tree_next_update(tree).scheduled == (all != 0));
        argand_tree_destroy(tree);
    }
    printf("text at rest: %zu texts draw the pictures of twins that never stop (%zu), and ask for no frame in %zu of them\n", stock + own, pictures, resting);
}

static void scene_end(void)
{
    size_t later = 0, open = 0, whole = 0;
    const size_t count = argand_text_transition_count();
    for (size_t i = 0; i < count; ++i)
        for (int hide = 0; hide < 2; ++hide) {
            ArgandTextTransitionInfo info;
            OK(argand_text_transition_info(i, &info));
            ArgandScene *scene = scene_with(info.name, hide ? "\"durationUs\":880000,\"phase\":\"hide\"" : "\"durationUs\":880000");
            CHECK(scene != NULL);
            if (!scene) continue;
            const double ends = ends_of(scene);
            later += ends > 880000;
            open += ends > 0 && !ended_at(scene, ends * .9, hide);
            if (ended_at(scene, ends, hide)) ++whole;
            else fprintf(stderr, "%s (%s) is not over at its endsUs, %.0f\n", info.name, hide ? "hide" : "show", ends);
            argand_scene_destroy(scene);
        }
    CHECK(whole == count * 2 && later > count && open > count);
    /* No stagger, jitter or variation: the run is one cluster long. Its start and delay count. */
    ArgandScene *scene = scene_with("station-board", "\"durationUs\":880000,\"staggerUs\":0,\"jitterUs\":0,\"variation\":0,\"delayUs\":50000");
    CHECK(scene != NULL);
    if (scene) {
        CHECK(ends_of(scene) == 930000);
        OK(command(scene, "{\"op\":\"text-effect\",\"id\":\"run\",\"startUs\":1000000}"));
        CHECK(ends_of(scene) == 1930000);
        argand_scene_destroy(scene);
    }
    /* An effect as data: its clusters, then the trail behind the last one. */
    OK(argand_scene_create(NULL, NULL, &scene));
    OK(argand_scene_register_stock(scene));
    OK(command(scene, "{\"op\":\"text-effect\",\"id\":\"run\",\"text\":\"abc\",\"effect\":{\"durationUs\":100000,\"schedule\":{\"staggerUs\":10000}}}"));
    CHECK(ends_of(scene) == 120000);
    OK(command(scene, "{\"op\":\"text-effect\",\"id\":\"run\",\"effect\":{\"durationUs\":100000,\"schedule\":{\"staggerUs\":10000},\"trails\":{\"count\":3,\"spacingUs\":5000,\"decay\":0.5}}}"));
    CHECK(ends_of(scene) == 135000);
    OK(command(scene, "{\"op\":\"text-effect\",\"id\":\"run\",\"text\":\"\"}"));
    CHECK(ends_of(scene) == 0);
    argand_scene_destroy(scene);
    printf("text transition: all %zu are over at endsUs, showing and hiding; %zu of %zu later than durationUs\n",
           count, later, count * 2);
}

/* ---- the colors of spans ---- */

static bool is(ArgandRgba a, ArgandRgba b) { return a.red == b.red && a.green == b.green && a.blue == b.blue && a.alpha == b.alpha; }

static size_t inked(const ArgandFrame *frame, ArgandRgba color)
{
    size_t n = 0;
    for (int32_t y = 0; y < (int32_t)screen.rows; ++y) {
        for (int32_t x = 0; x < (int32_t)screen.columns; ++x) {
            ArgandCellView c;
            if (argand_frame_cell(frame, (ArgandCellPoint){x, y}, &c) || !c.glyph.count || c.glyph.data[0] == ' ') continue;
            n += is(c.style.foreground, color);
        }
    }
    return n;
}

/* "Ink" has a color, "2030" a color and a ground, "Ar" only a ground. */
static void kept_spans(void)
{
    static const ArgandRgba red = {230, 40, 40, 255}, gold = {250, 210, 60, 255}, navy = {20, 30, 90, 255}, wine = {90, 10, 40, 255};
    static const ArgandTextPaintSpan spans[] = {
        {.source = {7, 10}, .style = {.color = {.foreground = {230, 40, 40, 255}}}},
        {.source = {11, 15}, .style = {.color = {.foreground = {250, 210, 60, 255}, .background = {20, 30, 90, 255}}}},
        {.source = {0, 2}, .style = {.color = {.background = {90, 10, 40, 255}}}},
    };
    static const char *const json = "\"spans\":[{\"begin\":7,\"end\":10,\"foreground\":\"#e62828\"},"
                                    "{\"begin\":11,\"end\":15,\"foreground\":\"#fad23c\",\"background\":\"#141e5a\"},"
                                    "{\"begin\":0,\"end\":2,\"background\":\"#5a0a28\"}],";
    static const ArgandTimeUs times[] = {0, 150000, 400000, 750000, 1300000};
    const size_t steps = sizeof times / sizeof *times, every = argand_text_transition_count();
    size_t seen = 0, replaced = 0;
    for (size_t k = 0; k < every; ++k) {
        ArgandTextTransitionInfo info;
        OK(argand_text_transition_info(k, &info));
        for (int m = 0; m < 2; ++m) {
            const ArgandTextTransitionModel model = m ? ARGAND_TEXT_TRANSITION_SOURCE_PAINT : ARGAND_TEXT_TRANSITION_CANONICAL;
            const ArgandTextTransitionOptions keep = {.model = model, .keep_spans = true}, plain = {.model = model};
            marks = spans; mark_count = 3;
            ArgandFrame *end = frame_at(info.name, keep, 30000000);
            marks = NULL; mark_count = 0;
            ArgandFrame *stock = frame_at(info.name, plain, 30000000);
            for (int32_t x = 0; end && stock && x < 15; ++x) {
                ArgandCellView was;
                OK(argand_frame_cell(stock, (ArgandCellPoint){30 + x, 18}, &was));
                const ArgandRgba front = x >= 11 ? gold : x >= 7 && x < 10 ? red : was.style.foreground;
                const ArgandRgba back = x >= 11 ? navy : x < 2 ? wine : backdrop;
                ArgandCellView c;
                OK(argand_frame_cell(end, (ArgandCellPoint){30 + x, 18}, &c));
                if (words[x] == ' ') continue;
                const bool same = c.glyph.count == 1 && c.glyph.data[0] == words[x] && is(c.style.foreground, front) && is(c.style.background, back);
                if (!same) { ++failures; fprintf(stderr, "%s model %d column %d: the span's colors are not there at the end\n", info.name, m, (int)x); }
            }
            CHECK(end && stock);
            argand_frame_destroy(end);
            argand_frame_destroy(stock);
            for (size_t t = 0; t < steps; ++t) {
                marks = spans; mark_count = 3;
                ArgandFrame *kept = frame_at(info.name, keep, times[t]), *over = frame_at(info.name, plain, times[t]);
                marks = NULL; mark_count = 0;
                ArgandFrame *none = frame_at(info.name, plain, times[t]), *same = frame_at(info.name, keep, times[t]);
                CHECK(kept && over && none && same);
                if (kept && over && none && same) {
                    /* Zero is as it was: the ink is over the spans. */
                    if (differ(over, none)) { ++failures; fprintf(stderr, "%s model %d at %llu: a span shows through\n", info.name, m, (unsigned long long)times[t]); }
                    CHECK(!differ(same, none));       /* A text without spans is as it was too. */
                    seen += inked(kept, red) > 0;     /* A span is itself while its letters travel. */
                    replaced += inked(over, red) > 0;
                }
                argand_frame_destroy(kept); argand_frame_destroy(over); argand_frame_destroy(none); argand_frame_destroy(same);
            }
        }
    }
    CHECK(seen > every && !replaced);

    /* A span also wins over ink_at, whose alpha still counts. */
    marks = spans; mark_count = 3;
    ArgandFrame *asked = frame_at("direct-ink", (ArgandTextTransitionOptions){.keep_spans = true, .ink_at = red_ink}, 3000000);
    ArgandCellView c;
    CHECK(asked != NULL);
    if (asked) {
        OK(argand_frame_cell(asked, (ArgandCellPoint){41, 18}, &c));
        CHECK(is(c.style.foreground, gold));
        argand_frame_destroy(asked);
    }

    /* The scene keeps the colors of spans, and gives them up when it is told to. */
    scene_marks = json;
    ArgandScene *keeps = scene_with("comet-stitch", ""), *gives = scene_with("comet-stitch", "\"inkOverSpans\":true");
    CHECK(keeps && gives);
    for (size_t t = 0; t < steps && keeps && gives; ++t) {
        CHECK(!scene_differs(keeps, "comet-stitch", 2030, (ArgandTextTransitionOptions){.keep_spans = true}, times[t]));
        CHECK(!scene_differs(gives, "comet-stitch", 2030, (ArgandTextTransitionOptions){0}, times[t]));
    }
    argand_scene_destroy(keeps); argand_scene_destroy(gives);
    scene_marks = "";
    marks = NULL; mark_count = 0;
    puts("text transition: spans keep their colors in all of them, and are inked over where that is asked for");
}

int main(void)
{
    enumeration();
    runs();
    parameters();
    paths();
    ink_hook();
    refusals();
    scene_field();
    scene_end();
    scene_rest();
    kept_spans();
    if (failures) fprintf(stderr, "%d failures\n", failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
