/* The window palette, the stock window backgrounds, glass and the warp
 * starfield: names resolve; the palette ramp and wheel follow their options
 * and refuse bad ones; every background animates in every sampling, its
 * options change frames, its stars twinkle (and only when asked); glass lays
 * text over a tinted pane; the warp's stars fly; and the shade op's
 * `background` and `glass` fields and the backdrop op's `windowBackground`
 * draw the same frames as the C calls. */
#include <argand/backdrop.h>
#include <argand/paint_view.h>
#include <argand/scene.h>
#include <argand/scene_spatial.h>
#include <argand/surface.h>
#include <argand/mix.h>
#include <argand/window_background.h>
#include <argand/window_background_warp.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

#define CHECK(condition) do { if (!(condition)) { ++failures; fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); } } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)

static const ArgandCellSize screen = {60, 20};
static const ArgandMountOptions plain = {.enabled = true, .focusable = false, .hit_testable = false};

static bool same_cell(ArgandCellView a, ArgandCellView b)
{
    return a.glyph.count == b.glyph.count && (!a.glyph.count || !memcmp(a.glyph.data, b.glyph.data, a.glyph.count)) &&
           !memcmp(&a.style.foreground, &b.style.foreground, sizeof(ArgandRgba)) &&
           !memcmp(&a.style.background, &b.style.background, sizeof(ArgandRgba));
}

static size_t differ(const ArgandFrame *a, const ArgandFrame *b)
{
    if (!a || !b) return SIZE_MAX;
    const ArgandCellSize size = argand_frame_size(a);
    size_t n = 0;
    for (int32_t y = 0; y < (int32_t)size.rows; ++y)
        for (int32_t x = 0; x < (int32_t)size.columns; ++x) {
            ArgandCellView p, q;
            if (argand_frame_cell(a, (ArgandCellPoint){x, y}, &p) || argand_frame_cell(b, (ArgandCellPoint){x, y}, &q) || !same_cell(p, q)) ++n;
        }
    return n;
}

static bool rgba_equal(ArgandRgba a, ArgandRgba b) { return a.red == b.red && a.green == b.green && a.blue == b.blue && a.alpha == b.alpha; }

/* ---- the palette ---- */

static bool palettes_equal(const ArgandWindowPalette *a, const ArgandWindowPalette *b)
{
    for (int i = 0; i < ARGAND_WINDOW_PALETTE_RAMP; ++i) if (!rgba_equal(a->ramp[i], b->ramp[i])) return false;
    for (int i = 0; i < ARGAND_WINDOW_PALETTE_WHEEL; ++i) if (!rgba_equal(a->wheel[i], b->wheel[i])) return false;
    return a->stop_total == b->stop_total && rgba_equal(a->background, b->background) && rgba_equal(a->ink, b->ink);
}

static ArgandWindowPalette stock, other;

static void palette(void)
{
    OK(argand_window_palette_prepare(NULL, &stock));
    CHECK(stock.stop_total == 5 && rgba_equal(stock.background, (ArgandRgba){0x10, 0x13, 0x19, 255}) &&
          rgba_equal(stock.ink, (ArgandRgba){0xdf, 0xd8, 0xcc, 255}));
    size_t distinct = 0;
    for (int i = 1; i < ARGAND_WINDOW_PALETTE_RAMP; ++i) distinct += !rgba_equal(stock.ramp[i], stock.ramp[i - 1]);
    CHECK(distinct > 50);
    ArgandRgba a, b;
    OK(argand_window_palette_color_at(&stock, 1.25, &a));
    OK(argand_window_palette_color_at(&stock, 1.25 + stock.stop_total * 3, &b));
    CHECK(rgba_equal(a, b) && rgba_equal(a, stock.ramp[512]));
    OK(argand_window_palette_ink(&stock, 359.6, &a));
    CHECK(rgba_equal(a, stock.wheel[0]));
    OK(argand_window_palette_ink(&stock, -90, &a));
    CHECK(rgba_equal(a, stock.wheel[270]));
    CHECK(argand_window_palette_color_at(&stock, NAN, &a) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_window_palette_ink(&stock, INFINITY, &a) == ARGAND_RESULT_INVALID_ARGUMENT);
    /* Each option changes the palette; the stock values through `set` do not. */
    const ArgandRgba colors[3] = {{0xff, 0x40, 0x40, 255}, {0x40, 0xff, 0x40, 255}, {0x40, 0x40, 0xff, 255}};
    const double weights[3] = {1, 2, .5};
    ArgandWindowPaletteOptions o;
    size_t cases = 0, shown = 0;
#define CHANGES(assign) do { o = (ArgandWindowPaletteOptions){0}; assign; ++cases; \
        if (argand_window_palette_prepare(&o, &other) == ARGAND_RESULT_OK && !palettes_equal(&stock, &other)) ++shown; \
        else { ++failures; fprintf(stderr, "palette: %s changes nothing\n", #assign); } } while (0)
    CHANGES((o.colors = colors, o.color_count = 3));
    CHANGES((o.colors = colors, o.color_count = 3, o.weights = weights, o.weight_count = 3));
    CHANGES((o.weights = weights, o.weight_count = 2));
    CHANGES((o.set = ARGAND_WINDOW_PALETTE_SET_BACKGROUND, o.background = (ArgandRgba){0x30, 0x10, 0x10, 255}));
    CHANGES((o.set = ARGAND_WINDOW_PALETTE_SET_INK, o.ink = (ArgandRgba){0xff, 0xff, 0xff, 255}));
    CHANGES((o.set = ARGAND_WINDOW_PALETTE_SET_LOCK_LIGHTNESS));
    CHANGES((o.set = ARGAND_WINDOW_PALETTE_SET_LIGHTNESS, o.lightness = .8));
    CHANGES((o.set = ARGAND_WINDOW_PALETTE_SET_CHROMA, o.chroma = .02));
    CHANGES((o.set = ARGAND_WINDOW_PALETTE_SET_BRIGHTNESS, o.brightness = .9));
    CHANGES((o.hue_offset = 120));
    CHANGES((o.set = ARGAND_WINDOW_PALETTE_SET_FEATHER, o.feather = 0));
    CHANGES((o.set = ARGAND_WINDOW_PALETTE_SET_TEXT_LIGHTNESS, o.text_lightness = .5));
    CHANGES((o.set = ARGAND_WINDOW_PALETTE_SET_TEXT_CHROMA, o.text_chroma = 0));
#undef CHANGES
    CHECK(shown == cases);
    o = (ArgandWindowPaletteOptions){.set = 0x1ff, .background = {0x10, 0x13, 0x19, 255}, .ink = {0xdf, 0xd8, 0xcc, 255}, .lock_lightness = true,
                                     .lightness = .62, .chroma = .14, .brightness = .28, .feather = 1, .text_lightness = .83, .text_chroma = .1};
    OK(argand_window_palette_prepare(&o, &other));
    CHECK(palettes_equal(&stock, &other));
    /* Refusals. */
    const double zero_weight[1] = {0};
    ArgandRgba many[33];
    memset(many, 0, sizeof many);
#define REFUSED(assign, expected) do { o = (ArgandWindowPaletteOptions){0}; assign; CHECK(argand_window_palette_prepare(&o, &other) == (expected)); } while (0)
    REFUSED((o.set = ARGAND_WINDOW_PALETTE_SET_LIGHTNESS, o.lightness = 1.2), ARGAND_RESULT_OUT_OF_RANGE);
    REFUSED((o.set = ARGAND_WINDOW_PALETTE_SET_CHROMA, o.chroma = .5), ARGAND_RESULT_OUT_OF_RANGE);
    REFUSED((o.set = ARGAND_WINDOW_PALETTE_SET_TEXT_CHROMA, o.text_chroma = NAN), ARGAND_RESULT_OUT_OF_RANGE);
    REFUSED((o.hue_offset = 4000), ARGAND_RESULT_OUT_OF_RANGE);
    REFUSED((o.weights = zero_weight, o.weight_count = 1), ARGAND_RESULT_OUT_OF_RANGE);
    REFUSED((o.colors = many, o.color_count = 33), ARGAND_RESULT_OUT_OF_RANGE);
    REFUSED((o.color_count = 2), ARGAND_RESULT_INVALID_ARGUMENT);
    REFUSED((o.set = 1u << 12), ARGAND_RESULT_INVALID_ARGUMENT);
#undef REFUSED
    CHECK(argand_window_palette_prepare(NULL, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    printf("window palette: a 2048-step ramp and 360-step wheel; %zu options each change it, stock values through set do not; bad options are refused\n", cases);
}

/* ---- backgrounds ---- */

static ArgandFrame *shaded(const char *name, const ArgandWindowBackgroundOptions *o, ArgandTimeUs time)
{
    ArgandWindowBackground *b;
    ArgandFrame *f = NULL;
    ArgandSurfaceView root;
    if (argand_window_background_create(NULL, name, o, &b)) return NULL;
    if (argand_frame_create(NULL, screen, &f) || argand_surface_root(f, &root) ||
        argand_surface_shade(&root, (ArgandCellRect){{0, 0}, screen}, time, ARGAND_MOTION_FULL, argand_window_background_shade, b, 0)) {
        argand_frame_destroy(f);
        f = NULL;
    }
    argand_window_background_destroy(b);
    return f;
}

static size_t glyph_cells(const ArgandFrame *f, uint32_t first, uint32_t last)
{
    size_t n = 0;
    for (int32_t y = 0; f && y < (int32_t)argand_frame_size(f).rows; ++y)
        for (int32_t x = 0; x < (int32_t)argand_frame_size(f).columns; ++x) {
            ArgandCellView c;
            if (argand_frame_cell(f, (ArgandCellPoint){x, y}, &c)) continue;
            const unsigned char *g = (const unsigned char *)c.glyph.data;
            uint32_t s = c.glyph.count == 1 ? g[0] : c.glyph.count == 2 ? ((g[0] & 31u) << 6) | (g[1] & 63u)
                       : c.glyph.count == 3 ? ((g[0] & 15u) << 12) | ((g[1] & 63u) << 6) | (g[2] & 63u)
                       : c.glyph.count == 4 ? ((g[0] & 7u) << 18) | ((g[1] & 63u) << 12) | ((g[2] & 63u) << 6) | (g[3] & 63u) : 0;
            n += s >= first && s <= last;
        }
    return n;
}

/* The mean over the screen of what its cells read as, by their true shares. */
static void mean_of(const ArgandFrame *f, double out[3])
{
    const ArgandMixRules shapes = {.flatten = ARGAND_FLATTEN_SHAPES};
    out[0] = out[1] = out[2] = 0;
    for (int32_t y = 0; f && y < (int32_t)screen.rows; ++y)
        for (int32_t x = 0; x < (int32_t)screen.columns; ++x) {
            ArgandCellView c;
            OK(argand_frame_cell(f, (ArgandCellPoint){x, y}, &c));
            const ArgandRgba flat = argand_glyph_flatten(c.glyph, c.style, &shapes);
            out[0] += flat.red / 1200.0;
            out[1] += flat.green / 1200.0;
            out[2] += flat.blue / 1200.0;
        }
}

/* The finer samplings draw the same picture as half blocks, with the characters they are named for; a star over one of
 * them stands on a colour between the two of its cell. */
static void finer(void)
{
    size_t shaped[5] = {0}, pictures = 0;
    for (size_t i = 0; i < 15; ++i) {
        ArgandNameInfo info;
        OK(argand_window_background_info(i, &info));
        ArgandWindowBackgroundOptions o = {.stars = ARGAND_WINDOW_BACKGROUND_NO_STARS};
        ArgandFrame *half = shaded(info.name, &o, 2500000);
        double a[3], b[3];
        mean_of(half, a);
        static const ArgandGlyphStyle fitted[] = {ARGAND_GLYPHS_QUADRANT, ARGAND_GLYPHS_SEXTANT, ARGAND_GLYPHS_OCTANT, ARGAND_GLYPHS_WEDGE, ARGAND_GLYPHS_FINEST};
        for (int s = 0; s < 5; ++s) {
            o.sampling = fitted[s];
            ArgandFrame *f = shaded(info.name, &o, 2500000);
            mean_of(f, b);
            const bool alike = fabs(a[0] - b[0]) < 3 && fabs(a[1] - b[1]) < 3 && fabs(a[2] - b[2]) < 3;
            pictures += f && alike;
            if (!alike) fprintf(stderr, "%s sampling %d: %.1f %.1f %.1f and %.1f %.1f %.1f in half blocks\n", info.name, s + 4, b[0], b[1], b[2], a[0], a[1], a[2]);
            const size_t quadrants = glyph_cells(f, 0x2596, 0x259f), sextants = glyph_cells(f, 0x1fb00, 0x1fb3b), wedges = glyph_cells(f, 0x1fb3c, 0x1fb6f),
                         octants = glyph_cells(f, 0x1cd00, 0x1cde5);
            shaped[s] += s == 0 ? quadrants : s == 1 ? sextants : s == 2 ? octants : s == 3 ? wedges : quadrants + sextants + wedges;
            CHECK((s == 1 || s == 4 || !sextants) && (s >= 3 || !wedges) && (s == 2 || !octants));
            argand_frame_destroy(f);
            const ArgandWindowBackgroundOptions starry = {.set = ARGAND_WINDOW_BACKGROUND_SET_STAR_DENSITY, .star_density = .3, .sampling = o.sampling};
            ArgandFrame *with = shaded(info.name, &starry, 1700000);
            mean_of(with, b);
            CHECK(with && fabs(a[0] - b[0]) < 20 && fabs(a[1] - b[1]) < 20 && fabs(a[2] - b[2]) < 20);
            argand_frame_destroy(with);
        }
        argand_frame_destroy(half);
    }
    CHECK(pictures == 75);
    for (int s = 0; s < 5; ++s) CHECK(shaped[s] > 0);
    printf("window background: five finer samplings draw the same picture (%zu of 75) in %zu quadrants, %zu sextants, %zu octants, %zu wedges and %zu of the closest\n",
           pictures, shaped[0], shaped[1], shaped[2], shaped[3], shaped[4]);
}

static void backgrounds(void)
{
    CHECK(argand_window_background_count() == 15);
    size_t index;
    for (size_t i = 0; i < argand_window_background_count(); ++i) {
        ArgandNameInfo info;
        OK(argand_window_background_info(i, &info));
        CHECK(info.name && info.description && strlen(info.description) > 10);
        CHECK(argand_window_background_find(info.name, &index) == ARGAND_RESULT_OK && index == i);
    }
    CHECK(argand_window_background_find("no-such", &index) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_window_background_info(15, &(ArgandNameInfo){0}) == ARGAND_RESULT_INVALID_ARGUMENT);
    /* Every style animates in every sampling; stars are hashed cells that differ from a starless frame. */
    size_t animated = 0, twinkled = 0;
    for (size_t i = 0; i < 15; ++i) {
        ArgandNameInfo info;
        OK(argand_window_background_info(i, &info));
        for (int s = 0; s < 9; ++s) {
            const ArgandWindowBackgroundOptions o = {.sampling = (ArgandGlyphStyle)s};
            ArgandFrame *a = shaded(info.name, &o, 0), *b = shaded(info.name, &o, 3000000);
            if (differ(a, b) > 0 && differ(a, b) != SIZE_MAX) ++animated;
            else { ++failures; fprintf(stderr, "%s sampling %d does not move\n", info.name, s); }
            argand_frame_destroy(a);
            argand_frame_destroy(b);
        }
        const ArgandWindowBackgroundOptions starless = {.stars = ARGAND_WINDOW_BACKGROUND_NO_STARS}, dense = {.set = ARGAND_WINDOW_BACKGROUND_SET_STAR_DENSITY, .star_density = .3};
        ArgandFrame *with = shaded(info.name, &dense, 1700000), *without = shaded(info.name, &starless, 1700000);
        const size_t stars = differ(with, without);
        if (strcmp(info.name, "warp") ? stars > 0 : stars == 0) ++twinkled;
        else { ++failures; fprintf(stderr, "%s: %zu star cells\n", info.name, stars); }
        argand_frame_destroy(with);
        argand_frame_destroy(without);
    }
    CHECK(animated == 135 && twinkled == 15);
    /* Every option changes frames. */
    const ArgandWindowBackgroundOptions stock_options = {0};
    ArgandWindowBackgroundOptions o;
    size_t cases = 0, shown = 0;
    const ArgandWindowPaletteOptions turned = {.hue_offset = 120};
    OK(argand_window_palette_prepare(&turned, &other));
#define SHOWS(name, assign) do { o = stock_options; assign; ++cases; \
        ArgandFrame *x = shaded(name, &stock_options, 2500000), *y = shaded(name, &o, 2500000); \
        if (x && y && differ(x, y) > 0) ++shown; else { ++failures; fprintf(stderr, "%s: %s changes nothing\n", name, #assign); } \
        argand_frame_destroy(x); argand_frame_destroy(y); } while (0)
    SHOWS("plasma", (o.set = ARGAND_WINDOW_BACKGROUND_SET_SCREENS, o.gradient_screens = 2));
    SHOWS("linear", (o.set = ARGAND_WINDOW_BACKGROUND_SET_ANGLE, o.gradient_angle = 60));
    SHOWS("plasma", (o.set = ARGAND_WINDOW_BACKGROUND_SET_SPEED, o.gradient_speed = 1));
    SHOWS("plasma", (o.gradient_phase = .3));
    SHOWS("vortex", (o.set = ARGAND_WINDOW_BACKGROUND_SET_PIVOT_X, o.pivot_x = .2));
    SHOWS("vortex", (o.set = ARGAND_WINDOW_BACKGROUND_SET_PIVOT_Y, o.pivot_y = .8));
    SHOWS("double-axis", (o.set = ARGAND_WINDOW_BACKGROUND_SET_AXIS_PITCH, o.axis_pitch = 70));
    SHOWS("aurora", (o.set = ARGAND_WINDOW_BACKGROUND_SET_ROTATION, o.rotation_speed = 40));
    SHOWS("double-axis", (o.set = ARGAND_WINDOW_BACKGROUND_SET_SECOND_AXIS, o.second_axis_speed = 30));
    SHOWS("tunnel", (o.set = ARGAND_WINDOW_BACKGROUND_SET_STAR_DENSITY, o.star_density = 0));
    SHOWS("tunnel", (o.palette = &other));
    SHOWS("woven", (o.sampling = ARGAND_GLYPHS_BRAILLE));
#undef SHOWS
    CHECK(shown == cases);
    /* The field alone, and the palette the background draws with. */
    ArgandWindowBackground *b;
    OK(argand_window_background_create(NULL, "linear", NULL, &b));
    double p0, p1;
    OK(argand_window_background_field(b, .25, .5, 0, &p0));
    OK(argand_window_background_field(b, .25, .5, 1000000, &p1));
    CHECK(fabs((p1 - p0) - .06 / .75) < 1e-12);
    CHECK(palettes_equal(argand_window_background_palette(b), &stock));
    CHECK(argand_window_background_field(b, NAN, .5, 0, &p0) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_window_background_destroy(b);
    /* Refusals. */
#define REFUSED(name, assign, expected) do { o = stock_options; assign; b = (ArgandWindowBackground *)&b; \
        CHECK(argand_window_background_create(NULL, name, &o, &b) == (expected) && b == NULL); } while (0)
    REFUSED("nope", (void)0, ARGAND_RESULT_INVALID_ARGUMENT);
    REFUSED("plasma", (o.set = ARGAND_WINDOW_BACKGROUND_SET_SCREENS, o.gradient_screens = 0), ARGAND_RESULT_OUT_OF_RANGE);
    REFUSED("plasma", (o.set = ARGAND_WINDOW_BACKGROUND_SET_STAR_DENSITY, o.star_density = 1.5), ARGAND_RESULT_OUT_OF_RANGE);
    REFUSED("plasma", (o.set = ARGAND_WINDOW_BACKGROUND_SET_ANGLE, o.gradient_angle = NAN), ARGAND_RESULT_OUT_OF_RANGE);
    REFUSED("plasma", (o.sampling = (ArgandGlyphStyle)9), ARGAND_RESULT_INVALID_ARGUMENT);
    REFUSED("plasma", (o.stars = (ArgandWindowBackgroundStars)2), ARGAND_RESULT_INVALID_ARGUMENT);
    REFUSED("plasma", (o.set = 1u << 10), ARGAND_RESULT_INVALID_ARGUMENT);
#undef REFUSED
    printf("window background: 15 styles animate in all 4 samplings; 14 twinkle and warp does not; %zu options each change frames; "
           "bad options are refused\n", cases);
}

/* ---- glass ---- */

static void glass(void)
{
    ArgandFrame *f;
    ArgandSurfaceView root;
    OK(argand_frame_create(NULL, (ArgandCellSize){20, 3}, &f));
    OK(argand_surface_root(f, &root));
    OK(argand_surface_fill(&root, (ArgandCellRect){{0, 0}, {20, 3}}, (ArgandRgba){200, 0, 0, 255}, 0));
    const ArgandByteView lines[] = {{"TOP", 3}, {"", 0}, {"a long line of text", 19}};
    const ArgandRgba inks[] = {{255, 255, 0, 255}, {0, 0, 0, 0}, {0, 255, 0, 255}};
    const ArgandWindowGlass g = {.color = {0, 0, 200, 255}, .alpha = .5, .lines = lines, .ink = inks, .line_count = 3, .indent = 2};
    OK(argand_surface_shade(&root, (ArgandCellRect){{0, 0}, {20, 3}}, 0, ARGAND_MOTION_FULL, argand_window_glass_shade, (void *)&g, 0));
    ArgandCellView c;
    OK(argand_frame_cell(f, (ArgandCellPoint){2, 0}, &c));
    CHECK(c.glyph.count == 1 && c.glyph.data[0] == 'T' && c.style.foreground.red == 255 && c.style.foreground.green == 255);
    CHECK(c.style.background.red == 100 && c.style.background.blue == 100);
    OK(argand_frame_cell(f, (ArgandCellPoint){1, 0}, &c));
    CHECK(c.glyph.count == 1 && c.glyph.data[0] == ' ');
    OK(argand_frame_cell(f, (ArgandCellPoint){18, 2}, &c));  /* Inside the right indent: blank. */
    CHECK(c.glyph.data[0] == ' ');
    OK(argand_frame_cell(f, (ArgandCellPoint){17, 2}, &c));  /* Column 15 of the line. */
    CHECK(c.glyph.data[0] == 't');
    const ArgandWindowGlass bad = {.alpha = 1.5};
    CHECK(argand_surface_shade(&root, (ArgandCellRect){{0, 0}, {20, 3}}, 0, ARGAND_MOTION_FULL, argand_window_glass_shade, (void *)&bad, 0) != ARGAND_RESULT_OK);
    /* A count with no lines, or with no inks, is refused. */
    const ArgandWindowGlass no_lines = {.alpha = .5, .ink = inks, .line_count = 1}, no_ink = {.alpha = .5, .lines = lines, .line_count = 1};
    CHECK(argand_surface_shade(&root, (ArgandCellRect){{0, 0}, {20, 3}}, 0, ARGAND_MOTION_FULL, argand_window_glass_shade, (void *)&no_lines, 0) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_surface_shade(&root, (ArgandCellRect){{0, 0}, {20, 3}}, 0, ARGAND_MOTION_FULL, argand_window_glass_shade, (void *)&no_ink, 0) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_frame_destroy(f);
    /* More lines than the four the record once held: each row draws its own. */
    OK(argand_frame_create(NULL, (ArgandCellSize){4, 7}, &f));
    OK(argand_surface_root(f, &root));
    const ArgandByteView six[] = {{"a", 1}, {"b", 1}, {"c", 1}, {"d", 1}, {"e", 1}, {"f", 1}};
    ArgandRgba six_ink[6];
    for (int i = 0; i < 6; i++) six_ink[i] = (ArgandRgba){(uint8_t)(40 * i), 255, 0, 255};
    const ArgandWindowGlass tall = {.color = {0, 0, 200, 255}, .alpha = .5, .lines = six, .ink = six_ink, .line_count = 6};
    OK(argand_surface_shade(&root, (ArgandCellRect){{0, 0}, {4, 7}}, 0, ARGAND_MOTION_FULL, argand_window_glass_shade, (void *)&tall, 0));
    for (int row = 0; row < 6; row++) {
        OK(argand_frame_cell(f, (ArgandCellPoint){0, row}, &c));
        CHECK(c.glyph.count == 1 && c.glyph.data[0] == 'a' + row && c.style.foreground.red == 40 * row);
    }
    OK(argand_frame_cell(f, (ArgandCellPoint){0, 6}, &c));  /* Below the last line: blank. */
    CHECK(c.glyph.data[0] == ' ');
    argand_frame_destroy(f);
    printf("window glass: the pane tints, the lines draw in their inks inside the indent, six lines draw on six rows, and an alpha out of range or a count without lines or inks is refused\n");
}

/* ---- the warp ---- */

static const ArgandBackdropView warp_view = {.size = {100, 40}, .background = {0x10, 0x13, 0x19, 255}, .camera = {.position = {0, 10, 48}, .pitch = -8},
                                             .fov_degrees = 65, .near_depth = .15, .far_depth = 500};

static ArgandFrame *warped(ArgandTimeUs time)
{
    ArgandWindowBackground *b;
    ArgandBackdropLayer layers[ARGAND_WINDOW_WARP_LAYERS];
    ArgandFrame *f = NULL;
    ArgandBackdropView view = warp_view;
    view.time = time;
    if (argand_window_background_create(NULL, "warp", NULL, &b)) return NULL;
    if (argand_window_background_warp(b, layers) || argand_frame_create(NULL, view.size, &f) || argand_backdrop_render(layers, ARGAND_WINDOW_WARP_LAYERS, &view, f)) {
        argand_frame_destroy(f);
        f = NULL;
    }
    argand_window_background_destroy(b);
    return f;
}

static void warp(void)
{
    ArgandFrame *a = warped(500000), *b = warped(2500000);
    const size_t stars = glyph_cells(b, '*', '*') + glyph_cells(b, 0xb7, 0xb7) + glyph_cells(b, 0x2219, 0x2219);
    CHECK(a && b && differ(a, b) > 0 && stars > 20);
    CHECK(argand_window_background_warp(NULL, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_frame_destroy(a);
    argand_frame_destroy(b);
    printf("window background warp: the starfield flies (%zu star glyphs at 2.5 s) over the field\n", stars);
}

/* A background has no seam: across the line where an angle starts again the colour is the same, at any length of the
 * gradient. The colours repeat after the whole palette, so a step of the field by that much shows nothing. */
static void seamless(void)
{
    static const double screens[] = {.1, .2, .3, .75, 1, 2.5};
    size_t pairs = 0;
    for (size_t i = 0; i < argand_window_background_count(); ++i)
        for (size_t k = 0; k < sizeof screens / sizeof *screens; ++k)
            for (int variant = 0; variant < 2; ++variant) {
                ArgandNameInfo info;
                ArgandWindowBackground *b;
                const ArgandWindowBackgroundOptions o = {.set = ARGAND_WINDOW_BACKGROUND_SET_SCREENS | ARGAND_WINDOW_BACKGROUND_SET_ANGLE | ARGAND_WINDOW_BACKGROUND_SET_ROTATION |
                                                            ARGAND_WINDOW_BACKGROUND_SET_AXIS_PITCH | ARGAND_WINDOW_BACKGROUND_SET_SECOND_AXIS,
                                                     .gradient_screens = screens[k], .variant = (ArgandWindowBackgroundVariant)variant};
                OK(argand_window_background_info(i, &info));
                OK(argand_window_background_create(NULL, info.name, &o, &b));
                for (double x = .02; x < .48; x += .02) {
                    double above, below;
                    OK(argand_window_background_field(b, x, .5 + 1e-9, 1700000, &above));
                    OK(argand_window_background_field(b, x, .5 - 1e-9, 1700000, &below));
                    const double round = argand_window_background_palette(b)->stop_total, step = fabs(above - below) / round, part = fabs(step - floor(step + .5));
                    ArgandRgba over, under;
                    OK(argand_window_palette_color_at(argand_window_background_palette(b), above, &over));
                    OK(argand_window_palette_color_at(argand_window_background_palette(b), below, &under));
                    CHECK(abs(over.red - under.red) < 4 && abs(over.green - under.green) < 4 && abs(over.blue - under.blue) < 4);
                    if (part > 1e-5) fprintf(stderr, "%s at %.2f, %.2f screens: a step of %g\n", info.name, x, screens[k], step);
                    CHECK(part <= 1e-5);
                    ++pairs;
                }
                argand_window_background_destroy(b);
            }
    printf("window background: no seam in any style (%zu places)\n", pairs);
}

/* ---- the scene fields ---- */

static ArgandResult command(ArgandScene *scene, const char *json) { return argand_scene_command(scene, (ArgandByteView){json, strlen(json)}); }

static ArgandScene *scene_of(const char *doc)
{
    ArgandScene *scene;
    if (argand_scene_create(NULL, NULL, &scene) || argand_scene_register_stock(scene) || argand_scene_register_spatial(scene)) return NULL;
    if (command(scene, doc)) {
        fprintf(stderr, "scene refused %s: %s\n", doc, argand_scene_error(scene));
        argand_scene_destroy(scene);
        return NULL;
    }
    return scene;
}

/* The C call through a tree: a shade view or a backdrop at the root. */
static ArgandFrame *tree_frame(const ArgandShadeViewOptions *shade, const ArgandBackdropOptions *backdrop, ArgandTimeUs time, ArgandCellSize size)
{
    ArgandTree *tree;
    ArgandNodeId node;
    ArgandFrame *out = NULL;
    if (argand_tree_create(NULL, &tree)) return NULL;
    ArgandResult r = shade ? argand_shade_view_mount(tree, (ArgandNodeId){0}, plain, shade, &node) : argand_backdrop_mount(tree, (ArgandNodeId){0}, plain, backdrop, &node);
    if (!r) r = argand_tree_tick(tree, time, ARGAND_MOTION_FULL);
    if (!r) r = argand_tree_publish(tree, size);
    if (!r) {
        ArgandSurfaceView root;
        const ArgandSurfaceLayer copy = {.source = argand_tree_frame(tree), .region = {{0, 0}, size}, .opacity = 1};
        if (argand_frame_create(NULL, size, &out) || argand_surface_root(out, &root) || argand_surface_compose(&root, &copy, 1)) {
            argand_frame_destroy(out);
            out = NULL;
        }
    }
    argand_tree_destroy(tree);
    return out;
}

static size_t scene_differs(ArgandScene *scene, ArgandTimeUs time, const ArgandFrame *c, ArgandCellSize size)
{
    const ArgandFrame *view;
    if (!c || argand_scene_advance(scene, time, ARGAND_MOTION_FULL) || argand_scene_render(scene, size, &view)) return SIZE_MAX;
    return differ(view, c);
}

static void scene_fields(void)
{
    static const ArgandRgba two[2] = {{0x22, 0x88, 0xcc, 255}, {0xcc, 0x44, 0x88, 255}};
    static const double widths[2] = {1, 3};
    static ArgandWindowPalette custom;
    const ArgandWindowPaletteOptions po = {.set = ARGAND_WINDOW_PALETTE_SET_LIGHTNESS | ARGAND_WINDOW_PALETTE_SET_BRIGHTNESS | ARGAND_WINDOW_PALETTE_SET_BACKGROUND |
                                              ARGAND_WINDOW_PALETTE_SET_LOCK_LIGHTNESS | ARGAND_WINDOW_PALETTE_SET_INK,
                                       .colors = two, .color_count = 2, .weights = widths, .weight_count = 2, .background = {0x08, 0x08, 0x10, 255},
                                       .ink = {0xff, 0xee, 0xdd, 255}, .lock_lightness = true, .lightness = .7, .brightness = .5, .hue_offset = 30};
    OK(argand_window_palette_prepare(&po, &custom));
    static const struct { const char *name, *json; ArgandWindowBackgroundOptions c; } cases[] = {
        {"aurora", "", {0}},
        {"plasma", "\"sampling\":\"braille\"", {.sampling = ARGAND_GLYPHS_BRAILLE}},
        {"plasma", "\"sampling\":\"half-columns\",\"stars\":\"none\"", {.sampling = ARGAND_GLYPHS_HALF_COLUMNS, .stars = ARGAND_WINDOW_BACKGROUND_NO_STARS}},
        {"woven", "\"sampling\":\"cell\",\"gradientScreens\":2", {.sampling = ARGAND_GLYPHS_CELL, .set = ARGAND_WINDOW_BACKGROUND_SET_SCREENS, .gradient_screens = 2}},
        {"linear", "\"gradientAngle\":45", {.set = ARGAND_WINDOW_BACKGROUND_SET_ANGLE, .gradient_angle = 45}},
        {"plasma", "\"gradientSpeed\":0.5,\"gradientPhase\":0.25", {.set = ARGAND_WINDOW_BACKGROUND_SET_SPEED, .gradient_speed = .5, .gradient_phase = .25}},
        {"vortex", "\"pivotX\":0.3,\"pivotY\":0.7", {.set = ARGAND_WINDOW_BACKGROUND_SET_PIVOT_X | ARGAND_WINDOW_BACKGROUND_SET_PIVOT_Y, .pivot_x = .3, .pivot_y = .7}},
        {"double-axis", "\"axisPitch\":60,\"rotationSpeed\":20,\"secondAxisSpeed\":12",
         {.set = ARGAND_WINDOW_BACKGROUND_SET_AXIS_PITCH | ARGAND_WINDOW_BACKGROUND_SET_ROTATION | ARGAND_WINDOW_BACKGROUND_SET_SECOND_AXIS,
          .axis_pitch = 60, .rotation_speed = 20, .second_axis_speed = 12}},
        {"tunnel", "\"starDensity\":0.2", {.set = ARGAND_WINDOW_BACKGROUND_SET_STAR_DENSITY, .star_density = .2}},
        {"caustics", "\"palette\":{\"colors\":[\"#2288cc\",\"#cc4488\"],\"stopWidths\":[1,3],\"background\":\"#080810\",\"ink\":\"#ffeedd\","
                     "\"lightness\":0.7,\"brightness\":0.5,\"hueOffset\":30,\"lockLightness\":true}", {.palette = &custom}},
    };
    const size_t count = sizeof cases / sizeof *cases;
    const ArgandTimeUs times[] = {0, 900000, 2600000};
    size_t frames = 0;
    for (size_t k = 0; k < count; ++k) {
        char doc[1024];
        snprintf(doc, sizeof doc, "{\"op\":\"shade\",\"id\":\"bg\",\"background\":\"%s\",\"backgroundOptions\":{%s}}", cases[k].name, cases[k].json);
        ArgandScene *scene = scene_of(doc);
        CHECK(scene != NULL);
        ArgandWindowBackground *b;
        OK(argand_window_background_create(NULL, cases[k].name, &cases[k].c, &b));
        const ArgandShadeViewOptions shade = {.shade = argand_window_background_shade, .context = b};
        for (size_t t = 0; scene && t < 3; ++t) {
            ArgandFrame *c = tree_frame(&shade, NULL, times[t], screen);
            const size_t n = scene_differs(scene, times[t], c, screen);
            if (n) { ++failures; fprintf(stderr, "scene background %s {%s} at %llu: %zu cells differ\n", cases[k].name, cases[k].json, (unsigned long long)times[t], n); }
            frames += !n;
            argand_frame_destroy(c);
        }
        argand_window_background_destroy(b);
        argand_scene_destroy(scene);
    }
    /* Glass over a filled panel. */
    ArgandScene *scene = scene_of("[{\"op\":\"shade\",\"id\":\"g\",\"glass\":{\"color\":\"#1b2830\",\"alpha\":0.95,\"lines\":[\"\",\"F6: full reader\"],"
                                  "\"ink\":[\"#bad9cd\",\"#8ba5b0\"],\"indent\":1}}]");
    const ArgandByteView glass_lines[] = {{"", 0}, {"F6: full reader", 15}};
    const ArgandRgba glass_ink[] = {{0xba, 0xd9, 0xcd, 255}, {0x8b, 0xa5, 0xb0, 255}};
    const ArgandWindowGlass g = {.color = {0x1b, 0x28, 0x30, 255}, .alpha = .95, .lines = glass_lines, .ink = glass_ink,
                                 .line_count = 2, .indent = 1};
    const ArgandShadeViewOptions glass_view = {.shade = argand_window_glass_shade, .context = (void *)&g};
    ArgandFrame *c = tree_frame(&glass_view, NULL, 0, (ArgandCellSize){18, 2});
    const size_t glass_off = scene ? scene_differs(scene, 0, c, (ArgandCellSize){18, 2}) : SIZE_MAX;
    CHECK(glass_off == 0);
    frames += !glass_off;
    argand_frame_destroy(c);
    argand_scene_destroy(scene);
    /* Six lines in a document, more than the four the record once held, and inks for only the first. */
    scene = scene_of("[{\"op\":\"shade\",\"id\":\"g\",\"glass\":{\"color\":\"#1b2830\",\"alpha\":0.5,"
                     "\"lines\":[\"one\",\"two\",\"three\",\"four\",\"five\",\"six\"],\"ink\":[\"#bad9cd\"]}}]");
    const ArgandByteView tall_lines[] = {{"one", 3}, {"two", 3}, {"three", 5}, {"four", 4}, {"five", 4}, {"six", 3}};
    const ArgandRgba tall_ink[6] = {{0xba, 0xd9, 0xcd, 255}};
    const ArgandWindowGlass tall = {.color = {0x1b, 0x28, 0x30, 255}, .alpha = .5, .lines = tall_lines, .ink = tall_ink, .line_count = 6};
    const ArgandShadeViewOptions tall_view = {.shade = argand_window_glass_shade, .context = (void *)&tall};
    c = tree_frame(&tall_view, NULL, 0, (ArgandCellSize){8, 7});
    const size_t tall_off = scene ? scene_differs(scene, 0, c, (ArgandCellSize){8, 7}) : SIZE_MAX;
    CHECK(tall_off == 0);
    frames += !tall_off;
    ArgandCellView six;
    OK(argand_frame_cell(c, (ArgandCellPoint){0, 5}, &six));
    CHECK(six.glyph.count == 1 && six.glyph.data[0] == 's');
    argand_frame_destroy(c);
    argand_scene_destroy(scene);
    /* The warp on the backdrop op. */
    scene = scene_of("{\"op\":\"backdrop\",\"id\":\"sky\",\"windowBackground\":\"warp\",\"windowBackgroundOptions\":{\"sampling\":\"braille\"},"
                     "\"view\":{\"background\":\"#101319\",\"camera\":{\"pose\":{\"position\":[0,10,48],\"pitch\":-8}},"
                     "\"fovDegrees\":65,\"nearDepth\":0.15,\"farDepth\":500}}");
    ArgandWindowBackground *b;
    ArgandBackdropLayer layers[ARGAND_WINDOW_WARP_LAYERS];
    const ArgandWindowBackgroundOptions braille = {.sampling = ARGAND_GLYPHS_BRAILLE};
    OK(argand_window_background_create(NULL, "warp", &braille, &b));
    OK(argand_window_background_warp(b, layers));
    ArgandBackdropOptions bo = {.layers = layers, .count = ARGAND_WINDOW_WARP_LAYERS, .view = warp_view};
    bo.view.size = (ArgandCellSize){0, 0};
    for (size_t t = 0; scene && t < 3; ++t) {
        ArgandFrame *w = tree_frame(NULL, &bo, times[t], (ArgandCellSize){100, 40});
        const size_t n = scene_differs(scene, times[t], w, (ArgandCellSize){100, 40});
        if (n) { ++failures; fprintf(stderr, "scene warp at %llu: %zu cells differ\n", (unsigned long long)times[t], n); }
        frames += !n;
        argand_frame_destroy(w);
    }
    argand_window_background_destroy(b);
    argand_scene_destroy(scene);
    CHECK(frames == count * 3 + 2 + 3);
    /* "none" draws no star: neither the ones in the background's cells nor the ones that fly past. */
    scene = scene_of("{\"op\":\"backdrop\",\"id\":\"sky\",\"windowBackground\":\"aurora\",\"windowBackgroundOptions\":{\"sampling\":\"half-block\",\"stars\":\"none\"}}");
    for (ArgandTimeUs t = 1; scene && t < 4000000; t += 400000) {
        const ArgandFrame *f = NULL;
        OK(argand_scene_advance(scene, t, ARGAND_MOTION_FULL));
        OK(argand_scene_render(scene, (ArgandCellSize){80, 24}, &f));
        CHECK(glyph_cells(f, 0x2580, 0x2580) == 80 * 24);
    }
    argand_scene_destroy(scene);
    /* Refusals. */
    OK(argand_scene_create(NULL, NULL, &scene));
    OK(argand_scene_register_stock(scene));
    OK(argand_scene_register_spatial(scene));
    static const char *const bad[] = {
        "{\"op\":\"shade\",\"id\":\"a\",\"background\":\"no-such\"}",
        "{\"op\":\"shade\",\"id\":\"a\",\"background\":\"plasma\",\"backgroundOptions\":{\"gradientScreens\":0}}",
        "{\"op\":\"shade\",\"id\":\"a\",\"background\":\"plasma\",\"backgroundOptions\":{\"palette\":{\"lightness\":2}}}",
        "{\"op\":\"shade\",\"id\":\"a\",\"backgroundOptions\":{\"sampling\":\"cell\"}}",
        "{\"op\":\"shade\",\"id\":\"a\",\"background\":\"plasma\",\"glass\":{\"alpha\":0.5}}",
        "{\"op\":\"shade\",\"id\":\"a\",\"glass\":{\"alpha\":0.5,\"lines\":[\"caf\\u00e9\"]}}",
        "{\"op\":\"shade\",\"id\":\"a\",\"glass\":{\"alpha\":1.5}}",
        "{\"op\":\"backdrop\",\"id\":\"b\",\"windowBackgroundOptions\":{\"sampling\":\"cell\"}}",
        "{\"op\":\"backdrop\",\"id\":\"b\",\"windowBackground\":\"nope\"}",
        /* Over a window background a layer draws on cells: a samples field and dot stars are refused, not taken and left undrawable. */
        "{\"op\":\"backdrop\",\"id\":\"b\",\"windowBackground\":\"warp\",\"layers\":[{\"kind\":\"field\"}]}",
        "{\"op\":\"backdrop\",\"id\":\"b\",\"windowBackground\":\"warp\",\"layers\":[{\"kind\":\"stars\",\"stars\":{\"output\":\"dots\"}}]}",
    };
    for (size_t i = 0; i < sizeof bad / sizeof *bad; ++i)
        if (command(scene, bad[i]) == ARGAND_RESULT_OK) { ++failures; fprintf(stderr, "scene accepted %s\n", bad[i]); }
    /* A cell layer over a window background is taken and drawn. */
    OK(command(scene, "{\"op\":\"backdrop\",\"id\":\"over\",\"windowBackground\":\"warp\",\"layers\":[{\"kind\":\"field\",\"field\":{\"grid\":\"half-block\"}}]}"));
    {
        const ArgandFrame *drawn;
        OK(argand_scene_render(scene, screen, &drawn));
        OK(command(scene, "{\"op\":\"remove\",\"id\":\"over\"}"));
    }
    /* A failed update keeps drawing the background it had; a valid one then takes effect. */
    OK(command(scene, "{\"op\":\"shade\",\"id\":\"kept\",\"background\":\"plasma\"}"));
    const ArgandFrame *view;
    OK(argand_scene_advance(scene, 1000000, ARGAND_MOTION_FULL));
    OK(argand_scene_render(scene, screen, &view));
    ArgandWindowBackground *plasma;
    OK(argand_window_background_create(NULL, "plasma", NULL, &plasma));
    const ArgandShadeViewOptions plasma_view = {.shade = argand_window_background_shade, .context = plasma};
    ArgandFrame *expected = tree_frame(&plasma_view, NULL, 1000000, screen);
    CHECK(differ(view, expected) == 0);
    CHECK(command(scene, "{\"op\":\"shade\",\"id\":\"kept\",\"background\":\"plasma\",\"backgroundOptions\":{\"palette\":{\"chroma\":0.9}}}") != ARGAND_RESULT_OK);
    OK(argand_scene_render(scene, screen, &view));
    CHECK(differ(view, expected) == 0);
    OK(command(scene, "{\"op\":\"shade\",\"id\":\"kept\",\"background\":\"tunnel\"}"));
    OK(argand_scene_render(scene, screen, &view));
    CHECK(differ(view, expected) > 0);
    argand_frame_destroy(expected);
    argand_window_background_destroy(plasma);
    /* The help lists every name, in the SDK's order. */
    ArgandJsonWriter *writer;
    OK(argand_json_writer_create(NULL, 0, &writer));
    OK(argand_scene_help(scene, writer));
    const ArgandByteView help = argand_json_writer_view(writer);
    char *text = malloc(help.count + 1);
    memcpy(text, help.data, help.count);
    text[help.count] = 0;
    const char *choices = strstr(text, "\"linear\",\"double-axis\"");
    CHECK(choices != NULL);
    for (size_t i = 0; choices && i < argand_window_background_count(); ++i) {
        ArgandNameInfo info;
        OK(argand_window_background_info(i, &info));
        const size_t n = strlen(info.name);
        CHECK(choices[0] == '"' && !strncmp(choices + 1, info.name, n) && choices[n + 1] == '"');
        choices += n + 2 + (choices[n + 2] == ',');
    }
    free(text);
    argand_json_writer_destroy(writer);
    argand_scene_destroy(scene);
    printf("window background: the shade op's background and glass and the backdrop op's windowBackground draw the C calls' frames "
           "(%zu of %zu), refuse bad input, keep a failed update's old frame, and help lists all 15 names in order\n", frames, count * 3 + 5);
}

int main(void)
{
    palette();
    backgrounds();
    finer();
    glass();
    warp();
    seamless();
    scene_fields();
    if (failures) fprintf(stderr, "%d failures\n", failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
