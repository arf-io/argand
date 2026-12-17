/* A sky that moves by itself: twinkle on the stock star look and on custom
 * looks, the stock look as data (color, palette, peak, glyph, trail),
 * stock twinkling cells, and a view whose camera flies a plan at every
 * render. The same through a mounted backdrop and through a scene
 * document, with no per-frame work by the application. */
#include <argand/backdrop.h>
#include <argand/scene.h>
#include <argand/scene_spatial.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "sky motion consumer line %d: %s\n", __LINE__, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)
#define NEAR(a, b) (fabs((a) - (b)) < 1e-9)

enum { W = 48, H = 16 };
static const ArgandCellSize SIZE = {W, H};
static const ArgandMountOptions display = {.enabled = true, .focusable = false, .hit_testable = false};

static ArgandFrame *render(const ArgandBackdropLayer *layers, size_t count, const ArgandBackdropView *view)
{
    ArgandFrame *frame;
    OK(argand_frame_create(NULL, SIZE, &frame));
    OK(argand_backdrop_render(layers, count, view, frame));
    return frame;
}

static ArgandCellView at(const ArgandFrame *frame, int32_t x, int32_t y)
{
    ArgandCellView cell;
    OK(argand_frame_cell(frame, (ArgandCellPoint){x, y}, &cell));
    return cell;
}

/* An empty sky cell is a space, or a block the sampler wrote in the
 * background's own color. */
static bool drawn(ArgandCellView c)
{
    return c.glyph.count && !(c.glyph.count == 1 && c.glyph.data[0] == ' ') &&
           memcmp(&c.style.foreground, &c.style.background, sizeof(ArgandRgba));
}

static bool same_glyph(ArgandCellView a, ArgandCellView b)
{
    return a.glyph.count == b.glyph.count && (!a.glyph.count || !memcmp(a.glyph.data, b.glyph.data, a.glyph.count));
}

static bool same_ink(ArgandCellView a, ArgandCellView b) { return !memcmp(&a.style.foreground, &b.style.foreground, sizeof(ArgandRgba)); }

/* Cells that differ between two frames, by glyph and by foreground. */
static void compare(const ArgandFrame *a, const ArgandFrame *b, unsigned *glyphs, unsigned *inks, unsigned *stars)
{
    *glyphs = *inks = *stars = 0;
    for (int32_t y = 0; y < H; ++y) for (int32_t x = 0; x < W; ++x) {
        const ArgandCellView p = at(a, x, y), q = at(b, x, y);
        *stars += drawn(p);
        if (!same_glyph(p, q)) ++*glyphs;
        else if (drawn(p) && !same_ink(p, q)) ++*inks;
    }
}

static void twinkle_levels(void)
{
    double rise = -1;
    CHECK(argand_twinkle_level(NULL, 5, .3, .3, &rise) == 1 && rise == 0);
    const ArgandTwinkle none = {.shape = ARGAND_TWINKLE_NONE, .period_us = 1000000, .floor = .2};
    CHECK(argand_twinkle_valid(&none) && argand_twinkle_level(&none, 250000, 0, 0, NULL) == 1);
    const ArgandTwinkle steady = {.shape = ARGAND_TWINKLE_SINE, .floor = .2};
    CHECK(argand_twinkle_level(&steady, 250000, 0, 0, NULL) == 1);  /* no period: a steady light */

    /* Sine: floor at three quarters of the period, peak at one quarter. */
    const ArgandTwinkle sine = {.shape = ARGAND_TWINKLE_SINE, .period_us = 1000000, .floor = .66, .peak = 1};
    CHECK(NEAR(argand_twinkle_level(&sine, 250000, 0, 0, &rise), 1) && NEAR(rise, 1));
    CHECK(NEAR(argand_twinkle_level(&sine, 750000, 0, 0, &rise), .66) && NEAR(rise, 0));
    CHECK(NEAR(argand_twinkle_level(&sine, 0, 0, 0, NULL), .83));
    CHECK(NEAR(argand_twinkle_level(&sine, 0, .25, 0, NULL), 1));      /* a light's own phase */
    CHECK(NEAR(argand_twinkle_level(&sine, 1250000, 0, 0, NULL), 1));  /* periodic */

    /* Pulse: one flare a period, sharper with the exponent. */
    const ArgandTwinkle pulse = {.shape = ARGAND_TWINKLE_PULSE, .period_us = 2000000, .peak = .7};
    CHECK(NEAR(argand_twinkle_level(&pulse, 1000000, 0, 0, NULL), .7) && argand_twinkle_level(&pulse, 0, 0, 0, NULL) == 0);
    CHECK(NEAR(argand_twinkle_level(&pulse, 500000, 0, 0, NULL), .7 * pow(sin(3.14159265358979323846 / 4), 8)));
    ArgandTwinkle soft = pulse;
    soft.exponent = 1;
    CHECK(argand_twinkle_level(&soft, 500000, 0, 0, NULL) > argand_twinkle_level(&pulse, 500000, 0, 0, NULL));

    /* Envelope: dark outside the duty, rising for the attack, then falling. */
    const ArgandTwinkle envelope = {.shape = ARGAND_TWINKLE_ENVELOPE, .period_us = 1000000, .floor = .025, .peak = 1, .duty = .5, .attack = .35};
    CHECK(NEAR(argand_twinkle_level(&envelope, 600000, 0, 0, NULL), .025));
    CHECK(NEAR(argand_twinkle_level(&envelope, 175000, 0, 0, &rise), 1) && NEAR(rise, 1));
    CHECK(NEAR(argand_twinkle_level(&envelope, 87500, 0, 0, &rise), .025 + .975 * .5) && NEAR(rise, .5));
    CHECK(argand_twinkle_level(&envelope, 400000, 0, 0, NULL) < argand_twinkle_level(&envelope, 300000, 0, 0, NULL));

    /* A light's variation lengthens its period by its share of the range. */
    const ArgandTwinkle ranged = {.shape = ARGAND_TWINKLE_SINE, .period_us = 1000000, .period_range_us = 1000000, .floor = 0, .peak = 1};
    CHECK(NEAR(argand_twinkle_level(&ranged, 500000, 0, .999999999, NULL), argand_twinkle_level(&sine, 250000, 0, 0, NULL)) ||
          argand_twinkle_level(&ranged, 500000, 0, .5, NULL) != argand_twinkle_level(&ranged, 500000, 0, 0, NULL));
    CHECK(NEAR(argand_twinkle_level(&ranged, 375000, 0, .5, NULL), 1)); /* period 1.5 s: a quarter is 0.375 s */

    const ArgandTwinkle bad[] = {{.shape = (ArgandTwinkleShape)9}, {.shape = ARGAND_TWINKLE_SINE, .floor = 1.5}, {.shape = ARGAND_TWINKLE_SINE, .peak = -1},
                                 {.shape = ARGAND_TWINKLE_PULSE, .exponent = -2}, {.shape = ARGAND_TWINKLE_ENVELOPE, .duty = 2}};
    for (size_t i = 0; i < sizeof bad / sizeof *bad; ++i)
        CHECK(!argand_twinkle_valid(&bad[i]) && argand_twinkle_level(&bad[i], 1, 0, 0, NULL) == 1);
    puts("twinkle: sine, pulse and envelope levels, per-light phase and period, steady when unset");
}

static const ArgandRgba SKY = {4, 6, 14, 255};
static const ArgandRgba WARM[] = {{255, 190, 120, 255}, {250, 120, 90, 255}, {255, 235, 170, 255}};

/* A star's ink is one palette entry over the sky at the star's alpha. */
static bool in_palette(ArgandRgba c, const ArgandRgba *palette, size_t count)
{
    for (size_t i = 0; i < count; ++i) {
        const ArgandRgba p = palette[i];
        const double alpha = (c.red - SKY.red) / (double)(p.red - SKY.red);
        if (alpha > 0 && alpha <= 1.01 && fabs(SKY.green + alpha * (p.green - SKY.green) - c.green) <= 2.5 &&
            fabs(SKY.blue + alpha * (p.blue - SKY.blue) - c.blue) <= 2.5) return true;
    }
    return false;
}

static void stock_stars(void)
{
    ArgandBackdropLayer layer = {.kind = ARGAND_BACKDROP_LAYER_STARS};
    layer.stars = (ArgandStarfield){.source = ARGAND_STARS_LATTICE, .cell_size = 12, .radius = 80, .per_cell = 2};
    ArgandBackdropView view = {.size = SIZE, .background = SKY, .fov_degrees = 70};
    unsigned glyphs, inks, stars;

    /* Without a style the stock sky is still: time changes nothing. */
    CHECK(!argand_backdrop_animates(&layer, 1, &view));
    ArgandFrame *still0 = render(&layer, 1, &view);
    view.time = 3300000;
    ArgandFrame *still1 = render(&layer, 1, &view);
    compare(still0, still1, &glyphs, &inks, &stars);
    CHECK(stars > 20 && !glyphs && !inks);

    /* With a twinkle the same stars stay where they are and change brightness. */
    layer.stars.style.twinkle = (ArgandTwinkle){.shape = ARGAND_TWINKLE_SINE, .period_us = 4000000, .period_range_us = 5000000, .floor = .3, .peak = 1};
    CHECK(argand_backdrop_animates(&layer, 1, &view));
    view.time = 0;
    ArgandFrame *lit0 = render(&layer, 1, &view);
    view.time = 1700000;
    ArgandFrame *lit1 = render(&layer, 1, &view);
    compare(lit0, lit1, &glyphs, &inks, &stars);
    CHECK(!glyphs && inks > stars / 2);
    /* Never brighter than the steady star, since the level is at most 1. */
    for (int32_t y = 0; y < H; ++y) for (int32_t x = 0; x < W; ++x)
        if (drawn(at(still0, x, y)))
            CHECK(at(lit1, x, y).style.foreground.red <= at(still0, x, y).style.foreground.red);
    argand_frame_destroy(lit0);
    argand_frame_destroy(lit1);

    /* The look as data: a glyph, and a palette picked by each star's hue. */
    layer.stars.style = (ArgandStarStyle){.palette = WARM, .palette_count = 3, .glyph = '*'};
    view.time = 0;
    ArgandFrame *warm = render(&layer, 1, &view);
    unsigned seen = 0;
    for (int32_t y = 0; y < H; ++y) for (int32_t x = 0; x < W; ++x) {
        const ArgandCellView c = at(warm, x, y);
        CHECK(drawn(c) == drawn(at(still0, x, y)));
        if (!drawn(c)) continue;
        CHECK(c.glyph.count == 1 && c.glyph.data[0] == '*' && in_palette(c.style.foreground, WARM, 3));
        ++seen;
    }
    unsigned steady = 0;
    for (int32_t y = 0; y < H; ++y) for (int32_t x = 0; x < W; ++x) steady += drawn(at(still0, x, y));
    CHECK(seen == steady && steady > 20);
    argand_frame_destroy(warm);

    /* A single color, scaled by alpha. */
    layer.stars.style = (ArgandStarStyle){.color = {90, 200, 255, 255}, .alpha = .5};
    ArgandFrame *blue = render(&layer, 1, &view);
    for (int32_t y = 0; y < H; ++y) for (int32_t x = 0; x < W; ++x) {
        const ArgandCellView c = at(blue, x, y);
        if (drawn(c)) CHECK(c.style.foreground.blue > c.style.foreground.red && c.style.foreground.blue <= 14 + (255 - 14) / 2 + 1);
    }
    argand_frame_destroy(blue);

    /* Peak: at the top of its twinkle a star takes the peak color. */
    layer.stars.style = (ArgandStarStyle){.color = {40, 40, 255, 255}, .peak = {255, 40, 40, 255},
                                          .twinkle = {.shape = ARGAND_TWINKLE_SINE, .period_us = 1000000, .floor = 1, .peak = 1}};
    /* floor == peak keeps the level at 1; only the color moves with the wave. */
    unsigned reddish = 0, bluish = 0;
    view.time = 250000;
    ArgandFrame *peaks = render(&layer, 1, &view);
    for (int32_t y = 0; y < H; ++y) for (int32_t x = 0; x < W; ++x) {
        const ArgandCellView c = at(peaks, x, y);
        if (!drawn(c)) continue;
        if (c.style.foreground.red > c.style.foreground.blue) ++reddish; else ++bluish;
    }
    CHECK(reddish > 3 && bluish > 3);     /* each star is at its own phase */
    argand_frame_destroy(peaks);

    /* Brighter glyphs for brighter stars: the light picks the glyph, so the
     * stars drawn as '#' are brighter in the steady sky than those drawn '.'. */
    layer.stars.style = (ArgandStarStyle){.glyph = '.', .glyphs = {'+', '*', '#'}};
    view.time = 0;
    ArgandFrame *ramp = render(&layer, 1, &view);
    unsigned kinds[4] = {0};
    double light[4] = {0};
    for (int32_t y = 0; y < H; ++y) for (int32_t x = 0; x < W; ++x) {
        const ArgandCellView c = at(ramp, x, y);
        if (!drawn(c) || c.glyph.count != 1) continue;
        const int k = c.glyph.data[0] == '.' ? 0 : c.glyph.data[0] == '+' ? 1 : c.glyph.data[0] == '*' ? 2 : c.glyph.data[0] == '#' ? 3 : -1;
        CHECK(k >= 0);
        if (k < 0) continue;
        ++kinds[k];
        light[k] += at(still0, x, y).style.foreground.red;
    }
    CHECK(kinds[0] > 5 && kinds[1] + kinds[2] + kinds[3] > 2);
    for (int k = 1; k < 4; ++k)
        if (kinds[k] && kinds[k - 1]) CHECK(light[k] / kinds[k] > light[k - 1] / kinds[k - 1]);
    argand_frame_destroy(ramp);
    /* Trails scaled by light: drifting stars streak less where they are far. */
    layer.stars.drift = (ArgandStarDrift){.velocity = {6, -2, -14}, .trail_us = 900000};
    layer.stars.style = (ArgandStarStyle){.trail_alpha = 1};
    view.time = 2000000;
    ArgandFrame *full = render(&layer, 1, &view);
    layer.stars.style.trail_by_light = true;
    ArgandFrame *lit = render(&layer, 1, &view);
    double full_ink = 0, lit_ink = 0;
    for (int32_t y = 0; y < H; ++y) for (int32_t x = 0; x < W; ++x) {
        full_ink += at(full, x, y).style.foreground.red;
        lit_ink += at(lit, x, y).style.foreground.red;
    }
    CHECK(lit_ink < full_ink);
    layer.stars.drift = (ArgandStarDrift){0};
    argand_frame_destroy(full);
    argand_frame_destroy(lit);

    const ArgandBackdropLayer invalid[] = {
        {.kind = ARGAND_BACKDROP_LAYER_STARS, .stars = {.style = {.alpha = 2}}},
        {.kind = ARGAND_BACKDROP_LAYER_STARS, .stars = {.style = {.palette_count = 2}}},
        {.kind = ARGAND_BACKDROP_LAYER_STARS, .stars = {.style = {.glyph = 7}}},
        {.kind = ARGAND_BACKDROP_LAYER_STARS, .stars = {.style = {.glyphs = {0, 7, 0}}}},
        {.kind = ARGAND_BACKDROP_LAYER_STARS, .stars = {.style = {.twinkle = {.shape = ARGAND_TWINKLE_SINE, .floor = 3}}}},
    };
    for (size_t i = 0; i < sizeof invalid / sizeof *invalid; ++i) {
        ArgandFrame *frame;
        OK(argand_frame_create(NULL, SIZE, &frame));
        CHECK(argand_backdrop_render(&invalid[i], 1, &view, frame) == ARGAND_RESULT_INVALID_ARGUMENT);
        argand_frame_destroy(frame);
    }
    argand_frame_destroy(still0);
    argand_frame_destroy(still1);
    puts("stock stars: still without a style; twinkle, palette, glyph, brighter glyphs, alpha, peak and light-scaled trails as data");
}

/* A drifting lattice is as full after any time, at any heading and speed, as it is at rest, for a camera that stands or
 * flies; a star keeps its place in the field, so between two close times the sky moves and does not change. */
static unsigned count_stars(const ArgandBackdropLayer *layer, ArgandBackdropView view, double seconds)
{
    view.time = (ArgandTimeUs)(seconds * 1e6);
    ArgandFrame *frame = render(layer, 1, &view);
    unsigned stars = 0;
    for (int32_t y = 0; y < H; ++y) for (int32_t x = 0; x < W; ++x) stars += drawn(at(frame, x, y));
    argand_frame_destroy(frame);
    return stars;
}

static void drift_never_runs_out(void)
{
    static const double speeds[] = {1.7, 9, 30};
    ArgandBackdropLayer layer = {.kind = ARGAND_BACKDROP_LAYER_STARS};
    layer.stars = (ArgandStarfield){.source = ARGAND_STARS_LATTICE, .cell_size = 12, .radius = 72, .per_cell = 3};
    ArgandBackdropView view = {.size = SIZE, .background = SKY, .fov_degrees = 70, .camera = {.position = {31, -8, 150}, .yaw = 20}};
    for (int mirrored = 0; mirrored < 2; ++mirrored) {
        layer.stars.mirror_z = mirrored;
        layer.stars.drift = (ArgandStarDrift){0};
        double rest = 0;
        for (int i = 0; i < 16; ++i) {
            ArgandBackdropView there = view;
            there.camera.position.z += i * 40;
            rest += count_stars(&layer, there, 0) / 16.0;
        }
        unsigned fewest = UINT32_MAX;
        for (int dx = -1; dx <= 1; ++dx) for (int dy = -1; dy <= 1; ++dy) for (int dz = -1; dz <= 1; ++dz) {
            if (!dx && !dy && !dz) continue;
            for (size_t s = 0; s < 3; ++s) for (int k = 0; k < 8; ++k) {
                layer.stars.drift.velocity = (ArgandVec3){dx * speeds[s], dy * speeds[s], dz * speeds[s]};
                /* Eighths of the way through a box twice the radius, where the sky used to empty, and an hour later. */
                const double seconds = k * 18 / speeds[s] + (k % 2 ? 3600 : 0);
                const unsigned stars = count_stars(&layer, view, seconds);
                if (stars < fewest) fewest = stars;
            }
        }
        CHECK(rest > 40 && fewest > rest * .6);
        printf("drift: %.0f stars at rest, never fewer than %u in 624 directions, speeds and times%s\n", rest, fewest, mirrored ? ", mirrored" : "");
    }

    /* Flying with the field keeps every star where it was, however long. */
    layer.stars.mirror_z = false;
    layer.stars.drift.velocity = (ArgandVec3){3, -2, 5};
    view.time = 0;
    ArgandFrame *first = render(&layer, 1, &view);
    view.time = 400000000;
    view.camera.position = (ArgandVec3){31 + 1200, -8 - 800, 150 + 2000};
    ArgandFrame *later = render(&layer, 1, &view);
    unsigned glyphs, inks, stars;
    compare(first, later, &glyphs, &inks, &stars);
    CHECK(stars > 40 && !glyphs && !inks);
    argand_frame_destroy(first);
    argand_frame_destroy(later);

    /* A velocity no double can carry that far still draws a sky. */
    layer.stars.drift.velocity = (ArgandVec3){1e300, -1e300, 1e17};
    CHECK(count_stars(&layer, view, 1e9) > 20);
}

/* A custom look: one bright hash mark per star. The style's twinkle scales it. */
static ArgandResult hashes(void *user, const ArgandBackdropView *view, const ArgandStar *star, double distance, double depth, ArgandStarLook *out,
                           ArgandStarMark *marks, size_t capacity)
{
    (void)user; (void)view; (void)star; (void)distance; (void)depth; (void)capacity;
    *out = (ArgandStarLook){.color = {255, 255, 255, 255}, .mark_count = 1};
    marks[0] = (ArgandStarMark){.alpha = 1, .scalar = '#'};
    return ARGAND_RESULT_OK;
}

static void custom_look(void)
{
    ArgandBackdropLayer layer = {.kind = ARGAND_BACKDROP_LAYER_STARS};
    layer.stars = (ArgandStarfield){.source = ARGAND_STARS_LATTICE, .cell_size = 12, .radius = 80, .look = hashes};
    ArgandBackdropView view = {.size = SIZE, .background = {0, 0, 0, 255}, .fov_degrees = 70, .time = 900000};
    ArgandFrame *plain = render(&layer, 1, &view);
    layer.stars.style.twinkle = (ArgandTwinkle){.shape = ARGAND_TWINKLE_ENVELOPE, .period_us = 2000000, .period_range_us = 3000000, .floor = .1, .peak = 1};
    ArgandFrame *lit = render(&layer, 1, &view);
    unsigned dimmed = 0, total = 0;
    for (int32_t y = 0; y < H; ++y) for (int32_t x = 0; x < W; ++x) {
        const ArgandCellView a = at(plain, x, y), b = at(lit, x, y);
        CHECK(same_glyph(a, b));
        if (!drawn(a)) continue;
        ++total;
        CHECK(a.style.foreground.red == 255 && b.style.foreground.red >= 25);
        dimmed += b.style.foreground.red < 255;
    }
    CHECK(total > 5 && dimmed > total / 2);
    argand_frame_destroy(plain);
    argand_frame_destroy(lit);
    puts("custom look: the style's twinkle scales a callback's marks");
}

static void cell_stars(void)
{
    static const uint32_t kinds[] = {0x2726, '+'};
    ArgandBackdropLayer layer = {.kind = ARGAND_BACKDROP_LAYER_CELLS};
    layer.cells.stars = (ArgandCellStars){.seed = 7, .density = .1, .glyphs = kinds, .glyph_count = 2, .palette = WARM, .palette_count = 3,
                                          .twinkle = {.shape = ARGAND_TWINKLE_PULSE, .period_us = 2600000, .period_range_us = 5800000, .peak = .7}};
    ArgandBackdropView view = {.size = SIZE, .background = SKY, .time = 1300000};
    CHECK(argand_backdrop_animates(&layer, 1, &view));
    ArgandFrame *a = render(&layer, 1, &view);
    unsigned visible_now = 0, placed = 0;
    for (int32_t y = 0; y < H; ++y) for (int32_t x = 0; x < W; ++x) {
        bool visible;
        uint32_t scalar;
        ArgandRgba color;
        double alpha;
        OK(argand_cell_stars_sample(&layer.cells.stars, view.time, x, y, &visible, &scalar, &color, &alpha));
        /* A cell holds a star at some time or never: the lattice does not move. */
        bool ever = false;
        for (ArgandTimeUs t = 0; t < 9000000 && !ever; t += 200000) {
            bool v;
            uint32_t other;
            OK(argand_cell_stars_sample(&layer.cells.stars, t, x, y, &v, &other, &color, &alpha));
            ever = v;
        }
        placed += ever;
        /* The layer draws exactly what the function samples (a light almost
         * out can round to the sky's own color). */
        const ArgandCellView c = at(a, x, y);
        if (!drawn(c)) continue;
        CHECK(visible);
        ++visible_now;
        CHECK(c.glyph.count == (scalar == '+' ? 1u : 3u) && (scalar == '+' || scalar == 0x2726));
    }
    /* About a tenth of 768 cells hold a star; a pulse leaves most dark at any instant. */
    CHECK(placed > 45 && placed < 115 && visible_now > 0 && visible_now < placed);
    view.time = 2500000;
    ArgandFrame *b = render(&layer, 1, &view);
    unsigned glyphs, inks, stars;
    compare(a, b, &glyphs, &inks, &stars);
    CHECK(glyphs + inks > 0);
    argand_frame_destroy(a);
    argand_frame_destroy(b);

    /* The zero record is a sparse steady sky. */
    ArgandBackdropLayer stock = {.kind = ARGAND_BACKDROP_LAYER_CELLS};
    view.time = 0;
    ArgandFrame *s0 = render(&stock, 1, &view);
    view.time = 5000000;
    ArgandFrame *s1 = render(&stock, 1, &view);
    compare(s0, s1, &glyphs, &inks, &stars);
    CHECK(stars > 5 && stars < 60 && !glyphs && !inks && !argand_backdrop_animates(&stock, 1, &view));
    argand_frame_destroy(s0);
    argand_frame_destroy(s1);

    stock.cells.stars.density = 1.5;
    ArgandFrame *frame;
    OK(argand_frame_create(NULL, SIZE, &frame));
    CHECK(argand_backdrop_render(&stock, 1, &view, frame) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_frame_destroy(frame);
    puts("cell stars: a stock twinkling sky fixed to the screen, sampled by a pure function");
}

static bool same_frames(const ArgandFrame *a, const ArgandFrame *b)
{
    for (int32_t y = 0; y < H; ++y) for (int32_t x = 0; x < W; ++x) {
        const ArgandCellView p = at(a, x, y), q = at(b, x, y);
        if (!same_glyph(p, q) || (drawn(p) && !same_ink(p, q))) return false;
    }
    return true;
}

static unsigned count_drawn(const ArgandFrame *frame)
{
    unsigned n = 0;
    for (int32_t y = 0; y < H; ++y) for (int32_t x = 0; x < W; ++x) n += drawn(at(frame, x, y));
    return n;
}

static void flight(void)
{
    const ArgandFlightStep steps[] = {{.kind = ARGAND_FLIGHT_CRUISE, .duration_us = 2000000, .speed = 12},
                                      {.kind = ARGAND_FLIGHT_TURN, .duration_us = 2000000, .speed = 12, .degrees = 60, .bank = 20, .coordinated = true}};
    const ArgandFlightPlan plan = {.kind = ARGAND_FLIGHT_PLAN_STEPS, .steps = steps, .step_count = 2};
    ArgandBackdropLayer layer = {.kind = ARGAND_BACKDROP_LAYER_STARS};
    layer.stars = (ArgandStarfield){.source = ARGAND_STARS_LATTICE, .cell_size = 12, .radius = 80, .per_cell = 2};
    ArgandBackdropView view = {.size = SIZE, .background = SKY, .fov_degrees = 70, .flight = &plan, .flight_start_us = 500000};
    CHECK(argand_backdrop_animates(&layer, 1, &view));

    /* Each render samples the plan: the frame is the one a caller would get
     * by computing the pose itself, and the given camera is not used. */
    static const ArgandTimeUs times[] = {0, 500000, 1500000, 3400000, 9000000};
    ArgandFrame *frames[5];
    for (size_t i = 0; i < 5; ++i) {
        view.time = times[i];
        view.camera = (ArgandCameraPose){.position = {500, 500, 500}};
        frames[i] = render(&layer, 1, &view);
        ArgandBackdropView manual = view;
        manual.flight = NULL;
        OK(argand_flight_pose(&plan, times[i] > 500000 ? times[i] - 500000 : 0, NULL, &manual.camera));
        ArgandFrame *expected = render(&layer, 1, &manual);
        CHECK(same_frames(frames[i], expected));
        argand_frame_destroy(expected);
    }
    CHECK(same_frames(frames[0], frames[1]));        /* before the start the plan holds its origin */
    CHECK(!same_frames(frames[1], frames[2]) && !same_frames(frames[2], frames[3]) && !same_frames(frames[3], frames[4]));

    /* An exposure gives the previous pose, and a trail in the style draws it. */
    view.time = 1500000;
    view.exposure_us = 400000;
    ArgandFrame *no_trail = render(&layer, 1, &view);
    CHECK(same_frames(no_trail, frames[2]));         /* the stock look draws no trail until asked */
    layer.stars.style.trail_alpha = .6;
    ArgandFrame *trail = render(&layer, 1, &view);
    CHECK(count_drawn(trail) > count_drawn(no_trail) + 10);
    view.exposure_us = 0;
    ArgandFrame *no_exposure = render(&layer, 1, &view);
    CHECK(same_frames(no_exposure, frames[2]));
    argand_frame_destroy(no_trail);
    argand_frame_destroy(trail);
    argand_frame_destroy(no_exposure);
    for (size_t i = 0; i < 5; ++i) argand_frame_destroy(frames[i]);

    /* A plan the flight functions refuse is refused by the render. */
    const ArgandFlightPlan broken = {.kind = (ArgandFlightPlanKind)9};
    view.flight = &broken;
    ArgandFrame *frame;
    OK(argand_frame_create(NULL, SIZE, &frame));
    CHECK(argand_backdrop_render(&layer, 1, &view, frame) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_frame_destroy(frame);
    puts("flight: a view flies its plan at every render, with trails from its exposure");
}

static void drift(void)
{
    ArgandBackdropLayer layer = {.kind = ARGAND_BACKDROP_LAYER_STARS};
    layer.stars = (ArgandStarfield){.source = ARGAND_STARS_LATTICE, .cell_size = 12, .radius = 80, .per_cell = 2, .cull = ARGAND_STARS_CUBE};
    ArgandBackdropView view = {.size = SIZE, .background = SKY, .fov_degrees = 70, .time = 2000000};
    ArgandFrame *still = render(&layer, 1, &view);
    /* A zero velocity leaves the field as it was; a velocity carries it. */
    layer.stars.drift = (ArgandStarDrift){.velocity = {0, 0, 0}, .trail_us = 200000};
    CHECK(!argand_backdrop_animates(&layer, 1, &view));
    ArgandFrame *zero = render(&layer, 1, &view);
    CHECK(same_frames(still, zero));
    layer.stars.drift.velocity = (ArgandVec3){0, 0, -30};
    CHECK(argand_backdrop_animates(&layer, 1, &view));
    ArgandFrame *moved = render(&layer, 1, &view);
    view.time = 2400000;
    ArgandFrame *later = render(&layer, 1, &view);
    CHECK(!same_frames(still, moved) && !same_frames(moved, later) && count_drawn(moved) > 20);
    /* The box wraps: the sky is as full after a long time as at the start. */
    view.time = 3600000000u;
    ArgandFrame *much_later = render(&layer, 1, &view);
    CHECK(count_drawn(much_later) > count_drawn(moved) / 2);
    /* With a trail in the style, each star draws where it came from. */
    view.time = 2000000;
    layer.stars.style.trail_alpha = .6;
    ArgandFrame *streaks = render(&layer, 1, &view);
    CHECK(count_drawn(streaks) > count_drawn(moved) + 10);
    layer.stars.drift.wrap = -1;
    ArgandFrame *frame;
    OK(argand_frame_create(NULL, SIZE, &frame));
    CHECK(argand_backdrop_render(&layer, 1, &view, frame) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_frame_destroy(frame);
    argand_frame_destroy(still); argand_frame_destroy(zero); argand_frame_destroy(moved); argand_frame_destroy(later);
    argand_frame_destroy(much_later); argand_frame_destroy(streaks);
    puts("drift: stars move under a still camera, wrap around it and leave streaks");
}

static bool tree_matches(ArgandTree *tree, const ArgandBackdropLayer *layers, size_t count, ArgandBackdropView view, ArgandTimeUs time)
{
    view.time = time;
    ArgandFrame *direct = render(layers, count, &view);
    const bool same = same_frames(argand_tree_frame(tree), direct);
    argand_frame_destroy(direct);
    return same;
}

static void mounted(void)
{
    const ArgandFlightPlan plan = {.kind = ARGAND_FLIGHT_PLAN_CRUISE, .cruise_speed = 9};
    ArgandBackdropLayer layers[2] = {{.kind = ARGAND_BACKDROP_LAYER_STARS}, {.kind = ARGAND_BACKDROP_LAYER_CELLS}};
    layers[0].stars = (ArgandStarfield){.source = ARGAND_STARS_LATTICE, .cell_size = 12, .radius = 80, .per_cell = 2,
                                        .style = {.trail_alpha = .5, .twinkle = {.shape = ARGAND_TWINKLE_SINE, .period_us = 9000000, .floor = .66}}};
    layers[1].cells.stars = (ArgandCellStars){.density = .04, .twinkle = {.shape = ARGAND_TWINKLE_PULSE, .period_us = 2600000, .period_range_us = 5800000, .peak = .7}};
    ArgandBackdropOptions options = {.layers = layers, .count = 2, .view = {.background = SKY, .fov_degrees = 70, .flight = &plan, .exposure_us = 120000}};
    ArgandTree *tree;
    ArgandNodeId sky;
    OK(argand_tree_create(NULL, &tree));
    OK(argand_backdrop_mount(tree, (ArgandNodeId){0}, display, &options, &sky));
    OK(argand_tree_tick(tree, 0, ARGAND_MOTION_FULL));
    OK(argand_tree_publish(tree, SIZE));
    CHECK(tree_matches(tree, layers, 2, options.view, 0));
    /* No cadence was given: a sky that moves asks for 30 frames a second. */
    CHECK(argand_tree_next_update(tree).scheduled && argand_tree_next_update(tree).at == ARGAND_FRAME_US);
    ArgandFrame *first;
    OK(argand_frame_create(NULL, SIZE, &first));
    for (int32_t y = 0; y < H; ++y) for (int32_t x = 0; x < W; ++x) {
        const ArgandCellView c = at(argand_tree_frame(tree), x, y);
        if (c.glyph.count) OK(argand_frame_set_glyph(first, (ArgandCellPoint){x, y}, c.glyph, 1, c.style, 0));
    }
    OK(argand_tree_tick(tree, 2000000, ARGAND_MOTION_FULL));
    CHECK(argand_tree_pending(tree) != ARGAND_INVALIDATE_NONE);
    OK(argand_tree_publish(tree, SIZE));
    CHECK(tree_matches(tree, layers, 2, options.view, 2000000) && !same_frames(argand_tree_frame(tree), first));
    argand_frame_destroy(first);
    /* Reduced motion holds the sky where it was. */
    OK(argand_tree_tick(tree, 2500000, ARGAND_MOTION_REDUCED));
    OK(argand_tree_publish(tree, SIZE));
    OK(argand_tree_tick(tree, 4000000, ARGAND_MOTION_REDUCED));
    OK(argand_tree_publish(tree, SIZE));
    CHECK(tree_matches(tree, layers, 2, options.view, 2500000));
    /* A sky with nothing that moves asks for nothing. */
    options.view.flight = NULL;
    options.count = 1;
    layers[0].stars.style.twinkle.shape = ARGAND_TWINKLE_NONE;
    OK(argand_backdrop_set(tree, sky, &options));
    OK(argand_tree_tick(tree, 5000000, ARGAND_MOTION_FULL));
    OK(argand_tree_publish(tree, SIZE));
    CHECK(!argand_tree_next_update(tree).scheduled);
    argand_tree_destroy(tree);
    puts("mounted: a flying, twinkling backdrop repaints itself; reduced motion holds it");
}

static ArgandFrame *copy(const ArgandFrame *frame)
{
    ArgandFrame *out;
    OK(argand_frame_create(NULL, SIZE, &out));
    for (int32_t y = 0; y < H; ++y) for (int32_t x = 0; x < W; ++x) {
        const ArgandCellView c = at(frame, x, y);
        if (c.glyph.count) OK(argand_frame_set_glyph(out, (ArgandCellPoint){x, y}, c.glyph, 1, c.style, 0));
    }
    return out;
}

static ArgandFrame *scene_frame(ArgandScene *scene, ArgandTimeUs time)
{
    const ArgandFrame *frame;
    OK(argand_scene_advance(scene, time, ARGAND_MOTION_FULL));
    OK(argand_scene_render(scene, SIZE, &frame));
    return copy(frame);
}

static ArgandScene *scene_of(const char *document)
{
    ArgandScene *scene;
    OK(argand_scene_create(NULL, NULL, &scene));
    OK(argand_scene_register_stock(scene));
    OK(argand_scene_register_spatial(scene));
    if (argand_scene_command(scene, (ArgandByteView){document, strlen(document)}) != ARGAND_RESULT_OK) {
        fprintf(stderr, "scene refused: %s\n", argand_scene_error(scene));
        exit(EXIT_FAILURE);
    }
    return scene;
}

static void documents(void)
{
    /* A flight with no clock field and no cadence: the camera flies. */
    ArgandScene *scene = scene_of(
        "{\"op\":\"backdrop\",\"id\":\"sky\",\"layers\":[{\"kind\":\"stars\",\"stars\":{\"source\":\"lattice\",\"cellSize\":12,\"radius\":80,\"perCell\":2,"
        "\"style\":{\"trailAlpha\":0.5}}}],"
        "\"view\":{\"background\":\"#04060e\",\"fovDegrees\":70,\"camera\":{\"flight\":{\"kind\":\"cruise\",\"cruiseSpeed\":9},\"exposureUs\":120000}}}");
    ArgandFrame *a = scene_frame(scene, 0), *b = scene_frame(scene, 1500000), *c = scene_frame(scene, 3000000);
    CHECK(!same_frames(a, b) && !same_frames(b, c) && count_drawn(b) > 10);
    /* The document's frame is the component's. */
    const ArgandFlightPlan plan = {.kind = ARGAND_FLIGHT_PLAN_CRUISE, .cruise_speed = 9};
    ArgandBackdropLayer layer = {.kind = ARGAND_BACKDROP_LAYER_STARS};
    layer.stars = (ArgandStarfield){.source = ARGAND_STARS_LATTICE, .cell_size = 12, .radius = 80, .per_cell = 2, .style = {.trail_alpha = .5}};
    const ArgandBackdropView view = {.size = SIZE, .background = SKY, .fov_degrees = 70, .flight = &plan, .exposure_us = 120000, .time = 1500000};
    ArgandFrame *direct = render(&layer, 1, &view);
    CHECK(same_frames(b, direct));
    argand_frame_destroy(direct);
    argand_frame_destroy(a); argand_frame_destroy(b); argand_frame_destroy(c);
    argand_scene_destroy(scene);

    /* Twinkle, palette, glyph and stock cell stars as fields. */
    scene = scene_of(
        "{\"op\":\"backdrop\",\"id\":\"sky\",\"layers\":["
        "{\"kind\":\"stars\",\"stars\":{\"source\":\"lattice\",\"cellSize\":12,\"radius\":80,\"perCell\":2,\"style\":{\"glyph\":\"*\","
        "\"palette\":[\"#ffbe78\",\"#fa785a\",\"#ffebaa\"],\"twinkle\":{\"shape\":\"sine\",\"periodUs\":4000000,\"periodRangeUs\":5000000,\"floor\":0.3}}}},"
        "{\"kind\":\"cells\",\"cells\":{\"stars\":{\"seed\":7,\"density\":0.1,\"glyphs\":\"+.\",\"color\":\"#9fd8ff\","
        "\"twinkle\":{\"shape\":\"pulse\",\"periodUs\":2600000,\"periodRangeUs\":5800000,\"peak\":0.7}}}}],"
        "\"view\":{\"background\":\"#04060e\",\"fovDegrees\":70}}");
    a = scene_frame(scene, 0);
    b = scene_frame(scene, 1700000);
    unsigned glyphs, inks, stars, asterisks = 0;
    compare(a, b, &glyphs, &inks, &stars);
    CHECK(stars > 20 && glyphs + inks > stars / 3);
    for (int32_t y = 0; y < H; ++y) for (int32_t x = 0; x < W; ++x) {
        const ArgandCellView cell = at(b, x, y);
        if (!drawn(cell)) continue;
        CHECK(cell.glyph.count == 1 && strchr("*+.", cell.glyph.data[0]));
        asterisks += cell.glyph.data[0] == '*';
    }
    CHECK(asterisks > 10);
    argand_frame_destroy(a); argand_frame_destroy(b);
    argand_scene_destroy(scene);

    /* Brighter glyphs and light-scaled trails as fields draw the component's frame. */
    scene = scene_of(
        "{\"op\":\"backdrop\",\"id\":\"sky\",\"layers\":[{\"kind\":\"stars\",\"stars\":{\"source\":\"lattice\",\"cellSize\":12,\"radius\":80,"
        "\"perCell\":2,\"style\":{\"glyph\":\".\",\"glyphs\":\"+*#\",\"trailAlpha\":1,\"trailByLight\":true},"
        "\"drift\":{\"velocity\":[6,-2,-14],\"trailUs\":900000}}}],\"view\":{\"background\":\"#04060e\",\"fovDegrees\":70}}");
    b = scene_frame(scene, 2000000);
    {
        ArgandBackdropLayer layer = {.kind = ARGAND_BACKDROP_LAYER_STARS};
        layer.stars = (ArgandStarfield){.source = ARGAND_STARS_LATTICE, .cell_size = 12, .radius = 80, .per_cell = 2,
                                        .style = {.glyph = '.', .glyphs = {'+', '*', '#'}, .trail_alpha = 1, .trail_by_light = true},
                                        .drift = {.velocity = {6, -2, -14}, .trail_us = 900000}};
        const ArgandBackdropView view = {.size = SIZE, .background = SKY, .fov_degrees = 70, .time = 2000000};
        ArgandFrame *direct = render(&layer, 1, &view);
        CHECK(same_frames(b, direct));
        argand_frame_destroy(direct);
    }
    argand_frame_destroy(b);
    argand_scene_destroy(scene);
    OK(argand_scene_create(NULL, NULL, &scene));
    OK(argand_scene_register_stock(scene));
    OK(argand_scene_register_spatial(scene));
    const char *four = "{\"op\":\"backdrop\",\"id\":\"sky\",\"layers\":[{\"kind\":\"stars\",\"stars\":{\"style\":{\"glyphs\":\"+*#@\"}}}]}";
    CHECK(argand_scene_command(scene, (ArgandByteView){four, strlen(four)}) != ARGAND_RESULT_OK);
    argand_scene_destroy(scene);

    /* hashSeed places the stock lattice stars of another seed in the same
     * world: seed 0 is the stock sky exactly, another seed as many stars
     * elsewhere. */
    {
        static const char *const seeded[3] = {
            "{\"op\":\"backdrop\",\"id\":\"sky\",\"layers\":[{\"kind\":\"stars\",\"stars\":{\"source\":\"lattice\",\"cellSize\":12,\"radius\":80,\"perCell\":2}}],"
            "\"view\":{\"background\":\"#04060e\",\"fovDegrees\":70}}",
            "{\"op\":\"backdrop\",\"id\":\"sky\",\"layers\":[{\"kind\":\"stars\",\"stars\":{\"source\":\"lattice\",\"cellSize\":12,\"radius\":80,\"perCell\":2,"
            "\"hashSeed\":0}}],\"view\":{\"background\":\"#04060e\",\"fovDegrees\":70}}",
            "{\"op\":\"backdrop\",\"id\":\"sky\",\"layers\":[{\"kind\":\"stars\",\"stars\":{\"source\":\"lattice\",\"cellSize\":12,\"radius\":80,\"perCell\":2,"
            "\"hashSeed\":2030}}],\"view\":{\"background\":\"#04060e\",\"fovDegrees\":70}}"};
        ArgandFrame *frames[3];
        for (int k = 0; k < 3; ++k) {
            ArgandScene *one = scene_of(seeded[k]);
            frames[k] = scene_frame(one, 0);
            argand_scene_destroy(one);
        }
        const unsigned stock = count_drawn(frames[0]), other = count_drawn(frames[2]);
        CHECK(same_frames(frames[0], frames[1]) && !same_frames(frames[0], frames[2]));
        CHECK(stock > 20 && other * 2 > stock && other < stock * 2);
        for (int k = 0; k < 3; ++k) argand_frame_destroy(frames[k]);
    }

    /* Out-of-range values are refused by name. */
    OK(argand_scene_create(NULL, NULL, &scene));
    OK(argand_scene_register_stock(scene));
    OK(argand_scene_register_spatial(scene));
    const char *bad = "{\"op\":\"backdrop\",\"id\":\"sky\",\"layers\":[{\"kind\":\"stars\",\"stars\":{\"style\":{\"twinkle\":{\"shape\":\"sine\",\"floor\":4}}}}]}";
    CHECK(argand_scene_command(scene, (ArgandByteView){bad, strlen(bad)}) != ARGAND_RESULT_OK && strstr(argand_scene_error(scene), "floor"));
    argand_scene_destroy(scene);
    puts("documents: a flight plays and stars twinkle from fields alone");
}

/* The limits of a flight document are those of 2.0.2.
 * (256 steps, 24 hours a step.) What a pose would
 * refuse at every paint is refused when the document is read. */
static const char *flight_refusal(const char *camera_flight)
{
    static char text[262144], error[256];
    snprintf(text, sizeof text,
             "{\"op\":\"backdrop\",\"id\":\"sky\",\"layers\":[{\"kind\":\"stars\",\"stars\":{\"source\":\"lattice\",\"cellSize\":12,\"radius\":80,\"perCell\":2}}],"
             "\"view\":{\"background\":\"#04060e\",\"fovDegrees\":70,\"camera\":{\"flight\":%s}}}", camera_flight);
    ArgandScene *scene;
    OK(argand_scene_create(NULL, NULL, &scene));
    OK(argand_scene_register_stock(scene));
    OK(argand_scene_register_spatial(scene));
    const ArgandResult r = argand_scene_command(scene, (ArgandByteView){text, strlen(text)});
    snprintf(error, sizeof error, "%s", r == ARGAND_RESULT_OK ? "" : argand_scene_error(scene));
    argand_scene_destroy(scene);
    return r == ARGAND_RESULT_OK ? NULL : error;
}

static void limits(void)
{
    static char flight[131072];
    for (int count = 255; count <= 257; ++count) {
        size_t n = (size_t)snprintf(flight, sizeof flight, "{\"kind\":\"steps\",\"steps\":[");
        for (int i = 0; i < count; ++i)
            n += (size_t)snprintf(flight + n, sizeof flight - n, "%s{\"kind\":\"cruise\",\"durationUs\":1000000,\"speed\":2}", i ? "," : "");
        snprintf(flight + n, sizeof flight - n, "]}");
        const char *refused = flight_refusal(flight);
        CHECK(count < 257 ? refused == NULL : refused && strstr(refused, "steps"));
    }
    const char *day = "{\"kind\":\"steps\",\"steps\":[{\"kind\":\"cruise\",\"durationUs\":86400000000,\"speed\":2}]}";
    const char *more = "{\"kind\":\"steps\",\"steps\":[{\"kind\":\"cruise\",\"durationUs\":86400000001,\"speed\":2}]}";
    CHECK(flight_refusal(day) == NULL);
    const char *error = flight_refusal(more);
    CHECK(error && strstr(error, "durationUs"));
    /* A repeating pass that lasts no time has nothing to repeat, and a jump alone is a plan. */
    error = flight_refusal("{\"kind\":\"steps\",\"repeat\":true,\"steps\":[{\"kind\":\"turn\",\"durationUs\":0,\"degrees\":90}]}");
    CHECK(error && strstr(error, "repeat"));
    CHECK(flight_refusal("{\"kind\":\"steps\",\"steps\":[{\"kind\":\"turn\",\"durationUs\":0,\"degrees\":90}]}") == NULL);
    CHECK(flight_refusal("{\"kind\":\"steps\",\"repeat\":true,\"steps\":[{\"kind\":\"turn\",\"durationUs\":0,\"degrees\":90},"
                         "{\"kind\":\"cruise\",\"durationUs\":1000000,\"speed\":3}]}") == NULL);
    /* A plan the flight's own checks refuse names the field at fault: an odd quadrature, or a minimum pitch
     * above its maximum (the pitch's or the look's), repeating or not. */
    error = flight_refusal("{\"kind\":\"steps\",\"quadrature\":3,\"steps\":[{\"kind\":\"cruise\",\"durationUs\":1000000,\"speed\":1}]}");
    CHECK(error && strstr(error, "quadrature"));
    error = flight_refusal("{\"kind\":\"steps\",\"repeat\":true,\"quadrature\":3,\"steps\":[{\"kind\":\"cruise\",\"durationUs\":1000000,\"speed\":1}]}");
    CHECK(error && strstr(error, "quadrature"));
    error = flight_refusal("{\"kind\":\"steps\",\"pitchMin\":10,\"pitchMax\":-10,\"steps\":[{\"kind\":\"cruise\",\"durationUs\":1000000,\"speed\":1}]}");
    CHECK(error && strstr(error, "pitchMin"));
    error = flight_refusal("{\"kind\":\"steps\",\"repeat\":true,\"pitchMin\":10,\"pitchMax\":-10,\"steps\":[{\"kind\":\"cruise\",\"durationUs\":1000000,\"speed\":1}]}");
    CHECK(error && strstr(error, "pitchMin"));
    error = flight_refusal("{\"kind\":\"steps\",\"lookPitchMin\":10,\"lookPitchMax\":-10,\"steps\":[{\"kind\":\"cruise\",\"durationUs\":1000000,\"speed\":1}]}");
    CHECK(error && strstr(error, "lookPitchMin"));
    /* A cruise and an orbit plan refuse an inverted look pitch range by its field name, as a steps plan does. */
    error = flight_refusal("{\"kind\":\"cruise\",\"cruiseSpeed\":5,\"lookPitchMin\":10,\"lookPitchMax\":-10}");
    CHECK(error && strstr(error, "lookPitchMin") && !strstr(error, "no valid pose"));
    error = flight_refusal("{\"kind\":\"orbit\",\"origin\":{\"position\":[0,10,48]},\"orbit\":{\"target\":[0,0,0],\"periodSeconds\":10},\"lookPitchMin\":10,\"lookPitchMax\":-10}");
    CHECK(error && strstr(error, "lookPitchMin") && !strstr(error, "no valid pose"));
    /* A plan whose pose is refused at its start (an orbit beginning on its target) is refused here. */
    error = flight_refusal("{\"kind\":\"orbit\",\"origin\":{\"position\":[0,0,0]},\"orbit\":{\"target\":[0,0,0],\"periodSeconds\":10}}");
    CHECK(error && strstr(error, "flight"));
    /* A falling orbit with a negative rate is fine at the start and grows out of range later: refused when read,
     * by the probe at the largest time. An escape takes the same rate and stays in range. */
    error = flight_refusal("{\"kind\":\"orbit\",\"origin\":{\"position\":[0,10,48]},\"orbit\":{\"law\":\"falling\",\"target\":[0,0,0],\"periodSeconds\":24,\"radialRate\":-1000}}");
    CHECK(error && strstr(error, "flight"));
    CHECK(flight_refusal("{\"kind\":\"orbit\",\"origin\":{\"position\":[0,10,48]},\"orbit\":{\"law\":\"escape\",\"target\":[0,0,0],\"periodSeconds\":24,\"radialRate\":-1000}}") == NULL);
    /* The boundary of a negative falling rate in the scene reader: -1e-9 stays in range at the largest time it probes and
     * is accepted; -0.1 has a valid start and leaves its range by that time, and is refused by the probe. */
    CHECK(flight_refusal("{\"kind\":\"orbit\",\"origin\":{\"position\":[0,10,48]},\"orbit\":{\"law\":\"falling\",\"target\":[0,0,0],\"periodSeconds\":24,\"radialRate\":-1e-9}}") == NULL);
    const char *rejected = flight_refusal("{\"kind\":\"orbit\",\"origin\":{\"position\":[0,10,48]},\"orbit\":{\"law\":\"falling\",\"target\":[0,0,0],\"periodSeconds\":24,\"radialRate\":-0.1}}");
    CHECK(rejected && strstr(rejected, "flight"));
    /* The most steps, each the longest a step may last, pass the probes plain and repeating: a valid long plan is accepted. */
    for (int repeat = 0; repeat < 2; ++repeat) {
        size_t n = (size_t)snprintf(flight, sizeof flight, "{\"kind\":\"steps\",\"repeat\":%s,\"steps\":[", repeat ? "true" : "false");
        for (int i = 0; i < 256; ++i)
            n += (size_t)snprintf(flight + n, sizeof flight - n, "%s{\"kind\":\"cruise\",\"durationUs\":86400000000,\"speed\":1}", i ? "," : "");
        snprintf(flight + n, sizeof flight - n, "]}");
        CHECK(flight_refusal(flight) == NULL);
    }
    puts("limits: 256 steps, 24 hours a step, and a flight no pose could fly is refused when read");
}

/* A backdrop whose flight turns, climbs and rolls in the same steps and
 * repeats: the document draws the frames of the C plan, across the seam
 * between passes and with a trail that crosses it. */
static void manoeuvres(void)
{
    static const char *const steps =
        "[{\"kind\":\"turn\",\"durationUs\":2000000,\"speed\":12,\"degrees\":70,\"pitch\":25,\"roll\":360,\"bank\":20,\"coordinated\":true},"
        "{\"kind\":\"cruise\",\"durationUs\":1500000,\"speed\":10,\"yaw\":-30,\"pitch\":-25,\"roll\":360}]";
    char document[1024];
    snprintf(document, sizeof document,
             "{\"op\":\"backdrop\",\"id\":\"sky\",\"layers\":[{\"kind\":\"stars\",\"stars\":{\"source\":\"lattice\",\"cellSize\":12,\"radius\":80,"
             "\"perCell\":2,\"style\":{\"trailAlpha\":0.6}}}],\"view\":{\"background\":\"#04060e\",\"fovDegrees\":70,"
             "\"camera\":{\"flight\":{\"kind\":\"steps\",\"repeat\":true,\"steps\":%s},\"exposureUs\":300000}}}", steps);
    const ArgandFlightStep plan_steps[] = {
        {.kind = ARGAND_FLIGHT_TURN, .duration_us = 2000000, .speed = 12, .degrees = 70, .pitch = 25, .roll = 360, .bank = 20, .coordinated = true},
        {.kind = ARGAND_FLIGHT_CRUISE, .duration_us = 1500000, .speed = 10, .yaw = -30, .pitch = -25, .roll = 360}};
    const ArgandFlightPlan plan = {.kind = ARGAND_FLIGHT_PLAN_STEPS, .steps = plan_steps, .step_count = 2, .repeat = true};
    ArgandBackdropLayer layer = {.kind = ARGAND_BACKDROP_LAYER_STARS};
    layer.stars = (ArgandStarfield){.source = ARGAND_STARS_LATTICE, .cell_size = 12, .radius = 80, .per_cell = 2, .style = {.trail_alpha = .6}};
    ArgandScene *scene = scene_of(document);
    /* 3.5 s a pass: inside the first, just after the first and the fifth
     * seams (the 300 ms trail reaches back across them), and far on. */
    static const ArgandTimeUs times[] = {0, 1000000, 3600000, 17600000, 350100000};
    ArgandFrame *frames[5];
    for (size_t i = 0; i < 5; ++i) {
        frames[i] = scene_frame(scene, times[i]);
        const ArgandBackdropView view = {.size = SIZE, .background = SKY, .fov_degrees = 70, .flight = &plan, .exposure_us = 300000, .time = times[i]};
        ArgandFrame *direct = render(&layer, 1, &view);
        CHECK(same_frames(frames[i], direct) && count_drawn(frames[i]) > 10);
        argand_frame_destroy(direct);
    }
    CHECK(!same_frames(frames[1], frames[2]) && !same_frames(frames[2], frames[3]));
    /* Past the seam the flight goes on: the same as the steps written out
     * six times over, trail included. */
    char unrolled[4096], list[2048] = "[";
    for (int k = 0; k < 6; ++k) {
        strcat(list, steps + 1);
        list[strlen(list) - 1] = k < 5 ? ',' : ']';
    }
    snprintf(unrolled, sizeof unrolled,
             "{\"op\":\"backdrop\",\"id\":\"sky\",\"layers\":[{\"kind\":\"stars\",\"stars\":{\"source\":\"lattice\",\"cellSize\":12,\"radius\":80,"
             "\"perCell\":2,\"style\":{\"trailAlpha\":0.6}}}],\"view\":{\"background\":\"#04060e\",\"fovDegrees\":70,"
             "\"camera\":{\"flight\":{\"kind\":\"steps\",\"steps\":%s},\"exposureUs\":300000}}}", list);
    ArgandScene *written = scene_of(unrolled);
    for (size_t i = 0; i < 4; ++i) {
        ArgandFrame *frame = scene_frame(written, times[i]);
        CHECK(same_frames(frame, frames[i]));
        argand_frame_destroy(frame);
    }
    argand_scene_destroy(written);
    for (size_t i = 0; i < 5; ++i) argand_frame_destroy(frames[i]);
    argand_scene_destroy(scene);

    /* An orbit step takes combined angles: the document draws the C plan's frames. */
    static const char *const turned =
        "{\"op\":\"backdrop\",\"id\":\"sky\",\"layers\":[{\"kind\":\"stars\",\"stars\":{\"source\":\"lattice\",\"cellSize\":12,\"radius\":80,"
        "\"perCell\":2}}],\"view\":{\"background\":\"#04060e\",\"fovDegrees\":70,\"camera\":{\"flight\":{\"kind\":\"steps\","
        "\"profile\":\"eased\",\"origin\":{\"position\":[0,0,20]},\"steps\":[{\"kind\":\"orbit\",\"durationUs\":4000000,\"radius\":10,"
        "\"degrees\":120,\"yaw\":20,\"pitch\":-15,\"roll\":50}]}}}}";
    const ArgandFlightStep orbit_step[] = {{.kind = ARGAND_FLIGHT_ORBIT, .duration_us = 4000000, .radius = 10, .degrees = 120, .yaw = 20, .pitch = -15, .roll = 50}};
    const ArgandFlightPlan orbiting = {.kind = ARGAND_FLIGHT_PLAN_STEPS, .origin = {.position = {0, 0, 20}}, .steps = orbit_step, .step_count = 1,
                                       .profile = ARGAND_FLIGHT_EASED};
    scene = scene_of(turned);
    ArgandFrame *orbit_frame = scene_frame(scene, 3000000);
    const ArgandBackdropView orbit_view = {.size = SIZE, .background = SKY, .fov_degrees = 70, .flight = &orbiting, .time = 3000000};
    ArgandFrame *orbit_direct = render(&layer, 1, &orbit_view);
    CHECK(same_frames(orbit_frame, orbit_direct) && count_drawn(orbit_frame) > 10);
    argand_frame_destroy(orbit_frame);
    argand_frame_destroy(orbit_direct);
    argand_scene_destroy(scene);

    /* Any pass repeats: one that ends nose up and rolled, and repeat on a cruise, which does nothing. */
    static const char *const accepted[] = {
        "{\"op\":\"backdrop\",\"id\":\"sky\",\"layers\":[],\"view\":{\"camera\":{\"flight\":{\"kind\":\"steps\",\"repeat\":true,"
        "\"steps\":[{\"kind\":\"cruise\",\"durationUs\":1000000,\"speed\":3,\"pitch\":10,\"roll\":90}]}}}}",
        "{\"op\":\"backdrop\",\"id\":\"sky\",\"layers\":[],\"view\":{\"camera\":{\"flight\":{\"kind\":\"cruise\",\"cruiseSpeed\":4,"
        "\"repeat\":true}}}}"};
    for (size_t i = 0; i < 2; ++i) {
        OK(argand_scene_create(NULL, NULL, &scene));
        OK(argand_scene_register_stock(scene));
        OK(argand_scene_register_spatial(scene));
        OK(argand_scene_command(scene, (ArgandByteView){accepted[i], strlen(accepted[i])}));
        argand_scene_destroy(scene);
    }
    puts("manoeuvres: a repeating flight of combined steps draws the C plan's frames across its seams");
}

int main(void)
{
    twinkle_levels();
    stock_stars();
    drift_never_runs_out();
    custom_look();
    cell_stars();
    flight();
    drift();
    mounted();
    documents();
    manoeuvres();
    limits();
    return 0;
}
