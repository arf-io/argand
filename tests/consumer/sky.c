/* The stock skies (<argand/sky.h>) and the window background's variant
 * and cell ink: every name resolves; every field but solid moves, solid is
 * its background everywhere; the study stars are braille dots that
 * twinkle, the source stars glyphs that streak under a moving camera;
 * options change frames and bad ones are refused; every formula can be
 * replaced in the layers; the observatory variant and the matched cell ink
 * change what they say; and a backdrop layer's `sky` field, and
 * windowBackgroundOptions' variant and cellInk, draw the same frames as the
 * C calls; a layer view takes the same stock layers. */
#include <argand/backdrop.h>
#include <argand/scene.h>
#include <argand/scene_spatial.h>
#include <argand/sky.h>
#include <argand/surface.h>
#include <argand/window_background.h>
#include <argand/window_background_warp.h>

#include <argand/numeric.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

#define CHECK(condition) do { if (!(condition)) { ++failures; fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); } } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)

static const ArgandCellSize screen = {80, 28};
static const ArgandMountOptions plain = {.enabled = true, .focusable = false, .hit_testable = false};
static const ArgandBackdropView base_view = {.size = {80, 28}, .background = {0x11, 0x10, 0x18, 255},
                                             .camera = {.position = {0, 10, 48}, .pitch = -8}, .fov_degrees = 65, .near_depth = .15,
                                             .far_depth = 500};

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

static uint32_t scalar_of(ArgandByteView g)
{
    const unsigned char *b = (const unsigned char *)g.data;
    if (!g.count) return 32;
    if (g.count == 1) return b[0];
    if (g.count == 2) return ((b[0] & 31u) << 6) | (b[1] & 63u);
    if (g.count == 3) return ((b[0] & 15u) << 12) | ((b[1] & 63u) << 6) | (b[2] & 63u);
    return ((b[0] & 7u) << 18) | ((b[1] & 63u) << 12) | ((b[2] & 63u) << 6) | (b[3] & 63u);
}

static size_t glyph_cells(const ArgandFrame *f, uint32_t first, uint32_t last)
{
    size_t n = 0;
    if (!f) return 0;
    const ArgandCellSize size = argand_frame_size(f);
    for (int32_t y = 0; y < (int32_t)size.rows; ++y)
        for (int32_t x = 0; x < (int32_t)size.columns; ++x) {
            ArgandCellView c;
            if (!argand_frame_cell(f, (ArgandCellPoint){x, y}, &c)) {
                const uint32_t s = scalar_of(c.glyph);
                n += s >= first && s <= last;
            }
        }
    return n;
}

static ArgandFrame *render(ArgandBackdropLayer *layers, size_t count, const ArgandBackdropView *view)
{
    ArgandFrame *f = NULL;
    if (argand_frame_create(NULL, view->size, &f) || argand_backdrop_render(layers, count, view, f)) {
        argand_frame_destroy(f);
        return NULL;
    }
    return f;
}

static ArgandFrame *sky_frame(const char *name, const ArgandSkyOptions *o, ArgandTimeUs time)
{
    ArgandSky *sky;
    ArgandBackdropLayer layers[ARGAND_SKY_LAYERS];
    size_t count;
    ArgandBackdropView view = base_view;
    view.time = time;
    if (o && o->stars == ARGAND_SKY_SOURCE_STARS) {
        view.previous = view.camera;
        view.previous.position.z += 2;
        view.previous.yaw -= 3;
        view.has_previous = true;
    }
    if (argand_sky_create(NULL, name, o, &sky)) return NULL;
    ArgandFrame *f = argand_sky_layers(sky, layers, &count) ? NULL : render(layers, count, &view);
    argand_sky_destroy(sky);
    return f;
}

/* ---- names, fields and stars ---- */

static void names(void)
{
    static const char *const expected[] = {"solid", "linear", "plasma", "wave", "caustic", "contours", "haze"};
    CHECK(argand_sky_count() == 7);
    for (size_t i = 0; i < argand_sky_count(); ++i) {
        ArgandNameInfo info;
        size_t index = 99;
        OK(argand_sky_info(i, &info));
        CHECK(!strcmp(info.name, expected[i]) && info.description && info.description[0]);
        OK(argand_sky_find(info.name, &index));
        CHECK(index == i);
    }
    ArgandNameInfo info;
    size_t index;
    CHECK(argand_sky_info(7, &info) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_sky_find("aurora", &index) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_sky_find(NULL, &index) == ARGAND_RESULT_INVALID_ARGUMENT);
    printf("sky: 7 fields resolve by name and index\n");
}

static void fields(void)
{
    size_t moving = 0;
    for (size_t i = 0; i < argand_sky_count(); ++i) {
        ArgandNameInfo info;
        OK(argand_sky_info(i, &info));
        ArgandFrame *a = sky_frame(info.name, NULL, 0), *b = sky_frame(info.name, NULL, 1700000);
        const size_t n = differ(a, b);
        if (i == 0) {
            /* Solid: the background in every cell, at every time. */
            CHECK(n == 0);
            size_t flat = 0;
            for (int32_t y = 0; a && y < (int32_t)screen.rows; ++y)
                for (int32_t x = 0; x < (int32_t)screen.columns; ++x) {
                    ArgandCellView c;
                    flat += !argand_frame_cell(a, (ArgandCellPoint){x, y}, &c) && c.style.background.red == 0x11 &&
                            c.style.background.green == 0x10 && c.style.background.blue == 0x18;
                }
            CHECK(flat == (size_t)screen.columns * screen.rows);
        } else {
            if (n == 0 || n == SIZE_MAX) { ++failures; fprintf(stderr, "sky %s does not move\n", info.name); }
            moving += n > 0 && n != SIZE_MAX;
        }
        argand_frame_destroy(a);
        argand_frame_destroy(b);
    }
    CHECK(moving == 6);
    /* The background, the sampling and the seed are parameters. */
    ArgandFrame *plasma = sky_frame("plasma", NULL, 900000);
    const ArgandSkyOptions lighter = {.set = ARGAND_SKY_SET_BACKGROUND, .background = {0x30, 0x20, 0x40, 255}};
    const ArgandSkyOptions braille = {.set = ARGAND_SKY_SET_SAMPLING, .sampling = ARGAND_GLYPHS_CELL};
    ArgandFrame *a = sky_frame("plasma", &lighter, 900000), *b = sky_frame("plasma", &braille, 900000);
    CHECK(differ(plasma, a) > 0 && differ(plasma, b) > 0);
    argand_frame_destroy(a);
    argand_frame_destroy(b);
    argand_frame_destroy(plasma);
    printf("sky fields: six move with time, solid is its background, background and sampling change frames\n");
}

static void stars(void)
{
    const ArgandSkyOptions study = {.stars = ARGAND_SKY_STUDY_STARS};
    ArgandFrame *a = sky_frame("solid", &study, 0), *b = sky_frame("solid", &study, 1300000);
    const size_t dots = glyph_cells(a, 0x2801, 0x28ff);
    CHECK(dots > 10);
    CHECK(differ(a, b) > 0);   /* The twinkle. */
    const ArgandSkyOptions seeded = {.set = ARGAND_SKY_SET_SEED, .seed = 7, .stars = ARGAND_SKY_STUDY_STARS};
    const ArgandSkyOptions dense = {.set = ARGAND_SKY_SET_STAR_COUNT, .star_count = 1000, .stars = ARGAND_SKY_STUDY_STARS};
    ArgandFrame *c = sky_frame("solid", &seeded, 0), *d = sky_frame("solid", &dense, 0);
    CHECK(differ(a, c) > 0 && glyph_cells(d, 0x2801, 0x28ff) > dots);
    argand_frame_destroy(c);
    argand_frame_destroy(d);
    argand_frame_destroy(b);
    /* Source stars: glyphs at every distance, trails under a moving camera. */
    const ArgandSkyOptions source = {.stars = ARGAND_SKY_SOURCE_STARS};
    const ArgandSkyOptions still = {.set = ARGAND_SKY_SET_TRAIL, .trail_ms = 0, .stars = ARGAND_SKY_SOURCE_STARS};
    const ArgandSkyOptions faint = {.set = ARGAND_SKY_SET_EXPOSURE, .exposure = 400, .stars = ARGAND_SKY_SOURCE_STARS};
    ArgandFrame *s = sky_frame("solid", &source, 0), *t = sky_frame("solid", &still, 0), *u = sky_frame("solid", &faint, 0);
    const size_t glyphs = glyph_cells(s, 0xb7, 0xb7) + glyph_cells(s, 0x2219, 0x2219) + glyph_cells(s, 0x22c6, 0x22c6);
    CHECK(glyphs > 10);
    CHECK(differ(s, t) > 0);   /* Trails drawn only with a trail time. */
    CHECK(differ(s, u) > 0);
    printf("sky stars: %zu study dots twinkle, seed and count change them; %zu source glyphs streak, trail and exposure change them\n",
           dots, glyphs);
    argand_frame_destroy(s);
    argand_frame_destroy(t);
    argand_frame_destroy(u);
    argand_frame_destroy(a);
}

/* Replace one formula: the field's scalar. */
static ArgandResult flat_scalar(void *user, const ArgandBackdropView *view, ArgandBackdropSample at, double *out)
{
    (void)user; (void)view; (void)at;
    *out = 0;
    return ARGAND_RESULT_OK;
}

/* The fields' hue turns once in 90 s, for as long as a screen is up: the same
 * colours come back after hours, days and ten years. */
static void long_run(void)
{
    static const uint64_t turns[] = {1, 100, 1000, 384000, 3504000};
    ArgandSky *sky;
    OK(argand_sky_create(NULL, "caustic", NULL, &sky));
    ArgandBackdropView view = base_view;
    int off = 0, kinds = 0;
    for (int i = 0; i < 256; ++i) {
        ArgandRgba first, later, last = {0};
        view.time = 60000000;
        OK(argand_sky_field_color(sky, &view, i / 63.0, &first));
        for (size_t k = 0; k < sizeof turns / sizeof *turns; ++k) {
            view.time = 60000000 + turns[k] * 90000000;
            OK(argand_sky_field_color(sky, &view, i / 63.0, &later));
            off += abs(first.red - later.red) > 1 || abs(first.green - later.green) > 1 || abs(first.blue - later.blue) > 1;
        }
        kinds += memcmp(&last, &first, sizeof last) != 0;
        /* A field value that has grown for a hundred years still picks a colour. */
        OK(argand_sky_field_color(sky, &view, i / 63.0 + 256.0 * 1000000, &later));
        OK(argand_sky_field_color(sky, &view, i / 63.0, &first));
        off += memcmp(&first, &later, sizeof first) != 0;
    }
    CHECK(!off && kinds > 200);
    argand_sky_destroy(sky);
}

static void replaceable(void)
{
    ArgandSky *sky;
    ArgandBackdropLayer layers[ARGAND_SKY_LAYERS];
    size_t count;
    OK(argand_sky_create(NULL, "wave", NULL, &sky));
    OK(argand_sky_layers(sky, layers, &count));
    CHECK(count == 1 && layers[0].field.scalar == argand_sky_field_scalar && layers[0].field.color == argand_sky_field_color &&
          layers[0].field.contrast == argand_sky_field_contrast && layers[0].field.user == sky);
    ArgandBackdropView view = base_view;
    view.time = 800000;
    ArgandFrame *a = render(layers, count, &view), *b, *c;
    layers[0].field.scalar = flat_scalar;
    b = render(layers, count, &view);
    view.time = 2400000;
    c = render(layers, count, &view);
    CHECK(differ(a, b) > 0);
    /* A flat scalar leaves only the palette's drift. */
    CHECK(b && c);
    argand_frame_destroy(a);
    argand_frame_destroy(b);
    argand_frame_destroy(c);
    argand_sky_destroy(sky);
    const ArgandSkyOptions study = {.stars = ARGAND_SKY_STUDY_STARS}, source = {.stars = ARGAND_SKY_SOURCE_STARS};
    OK(argand_sky_create(NULL, "solid", &study, &sky));
    OK(argand_sky_layers(sky, layers, &count));
    CHECK(count == 2 && layers[1].stars.star == argand_sky_study_star && layers[1].stars.look == argand_sky_study_look &&
          layers[1].stars.project == argand_sky_study_project && layers[1].stars.output == ARGAND_STARS_DOTS);
    /* The study look writes a near star's second mark only when there is room for it, and refuses no room. */
    {
        ArgandBackdropView near_view = base_view;
        const ArgandStar near = {.position = {near_view.camera.position.x, near_view.camera.position.y, near_view.camera.position.z - 3},
                                 .luminance = 1};
        ArgandStarLook look;
        ArgandStarMark marks[4];
        OK(argand_sky_study_look(sky, &near_view, &near, 3, 3, &look, marks, 4));
        CHECK(look.mark_count == 2 && marks[1].dx == 1);
        OK(argand_sky_study_look(sky, &near_view, &near, 3, 3, &look, marks, 1));
        CHECK(look.mark_count == 1);
        CHECK(argand_sky_study_look(sky, &near_view, &near, 3, 3, &look, NULL, 4) == ARGAND_RESULT_INVALID_ARGUMENT);
        CHECK(argand_sky_study_look(sky, &near_view, &near, 3, 3, &look, marks, 0) == ARGAND_RESULT_INVALID_ARGUMENT);
    }
    argand_sky_destroy(sky);
    OK(argand_sky_create(NULL, "solid", &source, &sky));
    OK(argand_sky_layers(sky, layers, &count));
    CHECK(count == 2 && layers[1].stars.star == argand_sky_source_star && layers[1].stars.look == argand_sky_source_look &&
          layers[1].stars.output == ARGAND_STARS_GLYPHS);
    {
        const ArgandStar near = {.position = {base_view.camera.position.x, base_view.camera.position.y, base_view.camera.position.z - 3},
                                 .luminance = 1};
        ArgandStarLook look;
        ArgandStarMark marks[1];
        CHECK(argand_sky_source_look(sky, &base_view, &near, 3, 3, &look, NULL, 1) == ARGAND_RESULT_INVALID_ARGUMENT);
        CHECK(argand_sky_source_look(sky, &base_view, &near, 3, 3, &look, marks, 0) == ARGAND_RESULT_INVALID_ARGUMENT);
        OK(argand_sky_source_look(sky, &base_view, &near, 3, 3, &look, marks, 1));
        CHECK(look.mark_count <= 1);
    }
    argand_sky_destroy(sky);
    printf("sky formulas: the layers carry the public callbacks, and replacing one changes the frame\n");
}

/* ---- the haze ---- */

/* The haze's colour at one sample, from its formula as sky.h states it,
 * apart from the color conversion, to check the field against. */
static double haze_level_at(const ArgandSkyOptions *o, double u, double v, double t);

static void haze(void)
{
    ArgandFrame *a = sky_frame("haze", NULL, 0), *b = sky_frame("haze", NULL, 2500000);
    CHECK(differ(a, b) > 0);
    /* Upper half blocks over every cell, and hazes of many hues over clear sky. */
    CHECK(glyph_cells(a, 0x2580, 0x2580) == (size_t)screen.columns * screen.rows);
    size_t clear = 0, hazy = 0;
    uint8_t hues[8] = {0};
    for (int32_t y = 0; a && y < (int32_t)screen.rows; ++y)
        for (int32_t x = 0; x < (int32_t)screen.columns; ++x) {
            ArgandCellView c;
            if (argand_frame_cell(a, (ArgandCellPoint){x, y}, &c)) continue;
            const ArgandRgba k = c.style.background;
            const int d = abs(k.red - 0x11) + abs(k.green - 0x10) + abs(k.blue - 0x18);
            clear += d < 6;
            if (d > 40) {
                ++hazy;
                const int r = k.red > k.green && k.red > k.blue, g = k.green > k.red && k.green > k.blue;
                hues[r ? 0 : g ? 1 : 2] = 1;
            }
        }
    CHECK(clear > 60 && hazy > 60);
    /* Over time the haze turns through more of the wheel. */
    ArgandFrame *late = sky_frame("haze", NULL, 60000000);
    for (int32_t y = 0; late && y < (int32_t)screen.rows; ++y)
        for (int32_t x = 0; x < (int32_t)screen.columns; ++x) {
            ArgandCellView c;
            if (argand_frame_cell(late, (ArgandCellPoint){x, y}, &c)) continue;
            const ArgandRgba k = c.style.background;
            if (abs(k.red - 0x11) + abs(k.green - 0x10) + abs(k.blue - 0x18) <= 40) continue;
            const int r = k.red > k.green && k.red > k.blue, g = k.green > k.red && k.green > k.blue;
            hues[3 + (r ? 0 : g ? 1 : 2)] = 1;
        }
    CHECK(hues[0] + hues[1] + hues[2] + hues[3] + hues[4] + hues[5] >= 3);
    /* Depth zero is the background alone. */
    const ArgandSkyOptions none = {.set = ARGAND_SKY_SET_HAZE_DEPTH, .haze_depth = 0};
    ArgandFrame *bare = sky_frame("haze", &none, 2500000), *solid = sky_frame("solid", NULL, 2500000);
    size_t flat = 0;
    for (int32_t y = 0; bare && y < (int32_t)screen.rows; ++y)
        for (int32_t x = 0; x < (int32_t)screen.columns; ++x) {
            ArgandCellView c;
            flat += !argand_frame_cell(bare, (ArgandCellPoint){x, y}, &c) && c.style.background.red == 0x11 &&
                    c.style.background.green == 0x10 && c.style.background.blue == 0x18 && c.style.foreground.red == 0x11 &&
                    c.style.foreground.green == 0x10 && c.style.foreground.blue == 0x18;
        }
    CHECK(flat == (size_t)screen.columns * screen.rows);
    /* Each option changes the frame. */
    static const ArgandSkyOptions each[] = {
        {.set = ARGAND_SKY_SET_HAZE_DEPTH, .haze_depth = .9}, {.set = ARGAND_SKY_SET_HAZE_TURN, .haze_turn_s = 20},
        {.set = ARGAND_SKY_SET_HAZE_SCALE, .haze_scale = 2}, {.set = ARGAND_SKY_SET_HAZE_LIGHTNESS, .haze_lightness = .6},
        {.set = ARGAND_SKY_SET_HAZE_CHROMA, .haze_chroma = .08}, {.set = ARGAND_SKY_SET_HAZE_HEADING, .haze_heading = 90},
        {.set = ARGAND_SKY_SET_HAZE_ENERGY, .haze_energy = 0}, {.set = ARGAND_SKY_SET_SAMPLING, .sampling = ARGAND_GLYPHS_CELL},
        {.set = ARGAND_SKY_SET_BACKGROUND, .background = {0x06, 0x11, 0x18, 255}},
        {.set = ARGAND_SKY_SET_HAZE_HUE, .haze_hue = 120}, {.set = ARGAND_SKY_SET_HAZE_RANGE, .haze_range = 40},
    };
    size_t changed = 0;
    for (size_t i = 0; i < sizeof each / sizeof *each; ++i) {
        ArgandFrame *f = sky_frame("haze", &each[i], 2500000);
        const size_t n = differ(b, f);
        changed += n > 0 && n != SIZE_MAX;
        if (!(n > 0 && n != SIZE_MAX)) fprintf(stderr, "haze option %zu changes nothing\n", i);
        argand_frame_destroy(f);
    }
    CHECK(changed == sizeof each / sizeof *each);
    /* The level follows the stated formula: where the formula says clear sky
     * the cell is the background, where it says thick haze it is not. */
    size_t agree = 0, sampled = 0;
    for (int32_t y = 0; b && y < (int32_t)screen.rows; y += 3)
        for (int32_t x = 0; x < (int32_t)screen.columns; x += 3) {
            ArgandCellView c;
            if (argand_frame_cell(b, (ArgandCellPoint){x, y}, &c)) continue;
            const double level = haze_level_at(&(ArgandSkyOptions){0}, (x + .5) / screen.columns, (y + .25) / screen.rows, 2.5);
            const ArgandRgba k = c.style.foreground;  /* the upper half */
            const int d = abs(k.red - 0x11) + abs(k.green - 0x10) + abs(k.blue - 0x18);
            if (level < .001) { ++sampled; agree += d <= 1; }
            else if (level > .5) { ++sampled; agree += d > 20; }
        }
    CHECK(sampled > 30 && agree == sampled);
    /* From violet by way of red to orange and back: green is never the strongest, over a whole turn of the wheel, where the
     * whole wheel has it. Half a turn on, the colours are at the range's far end, and there is no step where it ends. */
    const ArgandSkyOptions warm = {.set = ARGAND_SKY_SET_HAZE_HUE | ARGAND_SKY_SET_HAZE_RANGE, .haze_hue = 300, .haze_range = 115};
    size_t green[2] = {0, 0}, steps = 0;
    for (int k = 0; k < 2; ++k) {
        ArgandSky *field;
        OK(argand_sky_create(NULL, "haze", k ? &warm : NULL, &field));
        ArgandRgba before = {0};
        for (int degree = 0; degree <= 360; ++degree) {
            ArgandRgba c;
            OK(argand_sky_field_color(field, &base_view, degree % 360 * 10 + .999, &c));
            green[k] += c.green > c.red && c.green > c.blue;
            if (k && degree) steps += abs(c.red - before.red) + abs(c.green - before.green) + abs(c.blue - before.blue) > 12;
            before = c;
        }
        argand_sky_destroy(field);
    }
    CHECK(green[0] > 60 && !green[1] && !steps);
    /* argand_sky_update draws what a sky created with the same options draws,
     * through the layers taken before, and a refusal changes nothing. */
    ArgandSky *sky;
    ArgandBackdropLayer layers[ARGAND_SKY_LAYERS];
    size_t count;
    OK(argand_sky_create(NULL, "haze", NULL, &sky));
    OK(argand_sky_layers(sky, layers, &count));
    ArgandBackdropView view = base_view;
    view.time = 2500000;
    const ArgandSkyOptions turned = {.set = ARGAND_SKY_SET_HAZE_HEADING | ARGAND_SKY_SET_HAZE_ENERGY, .haze_heading = 40, .haze_energy = .3};
    OK(argand_sky_update(sky, &turned));
    ArgandFrame *updated = render(layers, count, &view), *fresh = sky_frame("haze", &turned, 2500000);
    CHECK(differ(updated, fresh) == 0 && differ(updated, b) > 0);
    const ArgandSkyOptions wrong = {.set = ARGAND_SKY_SET_HAZE_DEPTH, .haze_depth = 3};
    CHECK(argand_sky_update(sky, &wrong) == ARGAND_RESULT_OUT_OF_RANGE);
    ArgandFrame *kept = render(layers, count, &view);
    CHECK(differ(kept, fresh) == 0);
    CHECK(argand_sky_update(NULL, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_frame_destroy(kept);
    argand_frame_destroy(updated);
    argand_frame_destroy(fresh);
    argand_sky_destroy(sky);
    printf("sky haze: %zu clear and %zu hazy cells in half blocks, turns through the hues, depth 0 is the background, "
           "%zu options each change it, %zu samples agree with the formula, update matches create\n", clear, hazy, changed, sampled);
    argand_frame_destroy(bare);
    argand_frame_destroy(solid);
    argand_frame_destroy(late);
    argand_frame_destroy(a);
    argand_frame_destroy(b);
}

static double unit_smooth(double t) { t = t < 0 ? 0 : t > 1 ? 1 : t; return t * t * (3 - 2 * t); }

static double lattice_at(int32_t x, int32_t y, int32_t z)
{
    return (double)(argand_hash32((uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u ^ (uint32_t)z * 83492791u) & 0xffffu) / 65535.0;
}

static double value_noise(double x, double y, double z)
{
    const double fx = floor(x), fy = floor(y), fz = floor(z);
    const int32_t ix = (int32_t)fx, iy = (int32_t)fy, iz = (int32_t)fz;
    const double ux = unit_smooth(x - fx), uy = unit_smooth(y - fy), uz = unit_smooth(z - fz);
    double plane[2];
    for (int k = 0; k < 2; k++) {
        const double a = lattice_at(ix, iy, iz + k), b = lattice_at(ix + 1, iy, iz + k);
        const double c = lattice_at(ix, iy + 1, iz + k), d = lattice_at(ix + 1, iy + 1, iz + k);
        plane[k] = a + (b - a) * ux + (c - a) * uy + (a - b - c + d) * ux * uy;
    }
    return plane[0] + (plane[1] - plane[0]) * uz;
}

/* Stock options: scale 1, heading 0, energy 1. */
static double haze_level_at(const ArgandSkyOptions *o, double u, double v, double t)
{
    (void)o;
    const double flow = value_noise(u * 1.6, v * 1.2, t * .04);
    const double cloud = value_noise(u * 3.4 + flow * 1.4 + t * .02, v * 2.6 - t * .015, t * .07);
    const double fine = value_noise(u * 7.0 - t * .03, v * 5.0, t * .1);
    return unit_smooth((.72 * cloud + .28 * fine - .3) / .42);
}

static void refusals(void)
{
    ArgandSky *sky = (ArgandSky *)1;
    static const ArgandSkyOptions bad[] = {
        {.set = 1u << 20},
        {.set = ARGAND_SKY_SET_HAZE_DEPTH, .haze_depth = 1.5},
        {.set = ARGAND_SKY_SET_HAZE_TURN, .haze_turn_s = .5},
        {.set = ARGAND_SKY_SET_HAZE_SCALE, .haze_scale = 0},
        {.set = ARGAND_SKY_SET_HAZE_LIGHTNESS, .haze_lightness = -.1},
        {.set = ARGAND_SKY_SET_HAZE_CHROMA, .haze_chroma = .5},
        {.set = ARGAND_SKY_SET_HAZE_HEADING, .haze_heading = 4000},
        {.set = ARGAND_SKY_SET_HAZE_ENERGY, .haze_energy = 2},
        {.set = ARGAND_SKY_SET_HAZE_HUE, .haze_hue = 400},
        {.set = ARGAND_SKY_SET_HAZE_RANGE, .haze_range = -1},
        {.set = ARGAND_SKY_SET_HAZE_RANGE, .haze_range = 361},
        {.stars = (ArgandSkyStars)3},
        {.set = ARGAND_SKY_SET_SAMPLING, .sampling = (ArgandGlyphStyle)(ARGAND_GLYPHS_DITHER + 1)},
        {.set = ARGAND_SKY_SET_SAMPLING, .sampling = ARGAND_GLYPHS_HALF_COLUMNS},
        {.set = ARGAND_SKY_SET_STAR_FAR, .star_far = 0},
        {.set = ARGAND_SKY_SET_STAR_COUNT, .star_count = 2000000},
        {.set = ARGAND_SKY_SET_DENSITY, .density = 0},
        {.set = ARGAND_SKY_SET_RADIUS, .radius = 1e6},
        {.set = ARGAND_SKY_SET_EXPOSURE, .exposure = -1},
        {.set = ARGAND_SKY_SET_TRAIL, .trail_ms = 20000},
        {.set = ARGAND_SKY_SET_TEXT_LIGHTNESS, .text_lightness = 1.5},
        {.set = ARGAND_SKY_SET_TEXT_CHROMA, .text_chroma = .5},
    };
    size_t refused = 0;
    for (size_t i = 0; i < sizeof bad / sizeof *bad; ++i) {
        const ArgandResult r = argand_sky_create(NULL, "plasma", &bad[i], &sky);
        refused += r == ARGAND_RESULT_INVALID_ARGUMENT || r == ARGAND_RESULT_OUT_OF_RANGE;
        if (r == ARGAND_RESULT_OK) argand_sky_destroy(sky);
    }
    CHECK(refused == sizeof bad / sizeof *bad);
    CHECK(argand_sky_create(NULL, "nebula", NULL, &sky) == ARGAND_RESULT_INVALID_ARGUMENT && sky == NULL);
    CHECK(argand_sky_create(NULL, "plasma", NULL, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_sky_layers(NULL, NULL, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    ArgandWindowBackground *b = NULL;
    const ArgandWindowBackgroundOptions variant = {.variant = (ArgandWindowBackgroundVariant)2}, ink = {.cell_ink = (ArgandWindowBackgroundCellInk)2};
    CHECK(argand_window_background_create(NULL, "plasma", &variant, &b) == ARGAND_RESULT_INVALID_ARGUMENT && !b);
    CHECK(argand_window_background_create(NULL, "plasma", &ink, &b) == ARGAND_RESULT_INVALID_ARGUMENT && !b);
    printf("sky refusals: %zu bad options, an unknown name and the window background's bad variant and cell ink\n", refused);
}

/* ---- the window background's variant and cell ink ---- */

static ArgandFrame *window_frame(const char *name, const ArgandWindowBackgroundOptions *o, ArgandTimeUs time)
{
    ArgandWindowBackground *b;
    ArgandBackdropLayer layers[ARGAND_WINDOW_WARP_LAYERS];
    ArgandBackdropView view = base_view;
    view.time = time;
    view.camera = (ArgandCameraPose){.position = {0, 0, 62}};
    view.fov_degrees = 67;
    view.near_depth = .1;
    view.far_depth = 100000;
    if (argand_window_background_create(NULL, name, o, &b)) return NULL;
    ArgandFrame *f = argand_window_background_warp(b, layers) ? NULL : render(layers, strcmp(name, "warp") ? 1 : 2, &view);
    argand_window_background_destroy(b);
    return f;
}

static void variants(void)
{
    const ArgandWindowBackgroundOptions observatory = {.variant = ARGAND_WINDOW_BACKGROUND_OBSERVATORY};
    ArgandFrame *a = window_frame("plasma", NULL, 1200000), *b = window_frame("plasma", &observatory, 1200000);
    CHECK(differ(a, b) > 0);
    argand_frame_destroy(a);
    argand_frame_destroy(b);
    a = window_frame("warp", NULL, 2500000);
    b = window_frame("warp", &observatory, 2500000);
    CHECK(differ(a, b) > 0);
    CHECK(glyph_cells(a, '*', '*') + glyph_cells(a, 0xb7, 0xb7) > 0);
    argand_frame_destroy(a);
    argand_frame_destroy(b);
    /* Cell sampling: the matched ink is the cell's background on every blank cell. */
    const ArgandWindowBackgroundOptions cell = {.sampling = ARGAND_GLYPHS_CELL, .stars = ARGAND_WINDOW_BACKGROUND_NO_STARS};
    const ArgandWindowBackgroundOptions match = {.sampling = ARGAND_GLYPHS_CELL, .stars = ARGAND_WINDOW_BACKGROUND_NO_STARS,
                                                 .cell_ink = ARGAND_WINDOW_BACKGROUND_CELL_MATCH};
    a = window_frame("aurora", &cell, 700000);
    b = window_frame("aurora", &match, 700000);
    size_t matched = 0, inked = 0, same_background = 0;
    for (int32_t y = 0; a && b && y < (int32_t)screen.rows; ++y)
        for (int32_t x = 0; x < (int32_t)screen.columns; ++x) {
            ArgandCellView p, q;
            if (argand_frame_cell(a, (ArgandCellPoint){x, y}, &p) || argand_frame_cell(b, (ArgandCellPoint){x, y}, &q)) continue;
            matched += !memcmp(&q.style.foreground, &q.style.background, sizeof(ArgandRgba));
            inked += p.style.foreground.red == 0xdf && p.style.foreground.green == 0xd8 && p.style.foreground.blue == 0xcc;
            same_background += !memcmp(&p.style.background, &q.style.background, sizeof(ArgandRgba));
        }
    const size_t cells = (size_t)screen.columns * screen.rows;
    CHECK(matched == cells && inked == cells && same_background == cells);
    argand_frame_destroy(a);
    argand_frame_destroy(b);
    printf("window background: the observatory variant changes the field and flies its own starfield; a matched cell ink "
           "is every blank cell's background\n");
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

static ArgandFrame *tree_frame(const ArgandBackdropOptions *backdrop, ArgandTimeUs time, ArgandCellSize size)
{
    ArgandTree *tree;
    ArgandNodeId node;
    ArgandFrame *out = NULL;
    if (argand_tree_create(NULL, &tree)) return NULL;
    ArgandResult r = argand_backdrop_mount(tree, (ArgandNodeId){0}, plain, backdrop, &node);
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

#define VIEW "\"view\":{\"background\":\"#111018\",\"camera\":{\"pose\":{\"position\":[0,10,48],\"pitch\":-8}}," \
             "\"fovDegrees\":65,\"nearDepth\":0.15,\"farDepth\":500}"

/* markCapacity: taken by a hashed starfield (whose stock look writes one
 * mark, so the frame is the same), refused out of range and on a sky's layer. */
static void mark_capacity(void)
{
    static const char *const docs[] = {
        "{\"op\":\"backdrop\",\"id\":\"sky\",\"layers\":[{\"kind\":\"stars\",\"stars\":{\"hashSeed\":7,\"cellSize\":20,\"radius\":120}}]," VIEW "}",
        "{\"op\":\"backdrop\",\"id\":\"sky\",\"layers\":[{\"kind\":\"stars\",\"stars\":{\"hashSeed\":7,\"cellSize\":20,\"radius\":120,\"markCapacity\":9}}]," VIEW "}",
    };
    ArgandScene *a = scene_of(docs[0]), *b = scene_of(docs[1]);
    CHECK(a && b);
    const ArgandFrame *x, *y;
    if (a && b) {
        OK(argand_scene_advance(a, 900000, ARGAND_MOTION_FULL));
        OK(argand_scene_render(a, screen, &x));
        OK(argand_scene_advance(b, 900000, ARGAND_MOTION_FULL));
        OK(argand_scene_render(b, screen, &y));
        CHECK(differ(x, y) == 0);
    }
    argand_scene_destroy(a);
    argand_scene_destroy(b);
    static const char *const bad[] = {
        "{\"op\":\"backdrop\",\"id\":\"sky\",\"layers\":[{\"kind\":\"stars\",\"stars\":{\"hashSeed\":7,\"markCapacity\":-1}}]," VIEW "}",
        "{\"op\":\"backdrop\",\"id\":\"sky\",\"layers\":[{\"kind\":\"stars\",\"stars\":{\"hashSeed\":7,\"markCapacity\":1048577}}]," VIEW "}",
        "{\"op\":\"backdrop\",\"id\":\"sky\",\"layers\":[{\"kind\":\"stars\",\"stars\":{\"sky\":\"study\",\"markCapacity\":8}}]," VIEW "}",
    };
    for (size_t i = 0; i < sizeof bad / sizeof *bad; ++i) {
        ArgandScene *scene;
        OK(argand_scene_create(NULL, NULL, &scene));
        OK(argand_scene_register_stock(scene));
        OK(argand_scene_register_spatial(scene));
        CHECK(command(scene, bad[i]) != ARGAND_RESULT_OK);
        argand_scene_destroy(scene);
    }
    printf("sky scene: markCapacity taken, and refused out of range or on a stock sky\n");
}

static void scene_fields(void)
{
    static const struct { const char *layers; const char *field; ArgandSkyOptions fo; ArgandSkyStars stars; ArgandSkyOptions so; } cases[] = {
        {"{\"kind\":\"field\",\"field\":{\"sky\":\"plasma\"}}", "plasma", {0}, ARGAND_SKY_NO_STARS, {0}},
        {"{\"kind\":\"field\",\"field\":{\"sky\":\"caustic\",\"skyOptions\":{\"sampling\":\"braille\",\"background\":\"#202838\"}}}",
         "caustic", {.set = ARGAND_SKY_SET_SAMPLING | ARGAND_SKY_SET_BACKGROUND, .sampling = ARGAND_GLYPHS_BRAILLE, .background = {0x20, 0x28, 0x38, 255}},
         ARGAND_SKY_NO_STARS, {0}},
        {"{\"kind\":\"field\",\"field\":{\"sky\":\"wave\"}},{\"kind\":\"stars\",\"stars\":{\"sky\":\"study\",\"skyOptions\":{\"seed\":11,\"starCount\":300}}}",
         "wave", {0}, ARGAND_SKY_STUDY_STARS, {.set = ARGAND_SKY_SET_SEED | ARGAND_SKY_SET_STAR_COUNT, .seed = 11, .star_count = 300}},
        {"{\"kind\":\"field\",\"field\":{\"sky\":\"contours\"}},{\"kind\":\"stars\",\"stars\":{\"sky\":\"source\",\"skyOptions\":{\"density\":4,\"trailMs\":0}}}",
         "contours", {0}, ARGAND_SKY_SOURCE_STARS, {.set = ARGAND_SKY_SET_DENSITY | ARGAND_SKY_SET_TRAIL, .density = 4}},
        {"{\"kind\":\"field\",\"field\":{\"sky\":\"haze\",\"skyOptions\":{\"hazeDepth\":0.8,\"hazeTurnSeconds\":30,\"hazeScale\":1.5,"
         "\"hazeLightness\":0.5,\"hazeChroma\":0.15,\"hazeHeading\":25,\"hazeEnergy\":0.7,\"hazeHue\":300,\"hazeRange\":115}}}",
         "haze", {.set = ARGAND_SKY_SET_HAZE_DEPTH | ARGAND_SKY_SET_HAZE_TURN | ARGAND_SKY_SET_HAZE_SCALE | ARGAND_SKY_SET_HAZE_LIGHTNESS |
                         ARGAND_SKY_SET_HAZE_CHROMA | ARGAND_SKY_SET_HAZE_HEADING | ARGAND_SKY_SET_HAZE_ENERGY | ARGAND_SKY_SET_HAZE_HUE | ARGAND_SKY_SET_HAZE_RANGE,
                  .haze_hue = 300, .haze_range = 115, .haze_depth = .8, .haze_turn_s = 30, .haze_scale = 1.5, .haze_lightness = .5, .haze_chroma = .15, .haze_heading = 25,
                  .haze_energy = .7},
         ARGAND_SKY_NO_STARS, {0}},
    };
    const size_t count = sizeof cases / sizeof *cases;
    const ArgandTimeUs times[] = {0, 900000, 2600000};
    size_t frames = 0;
    for (size_t k = 0; k < count; ++k) {
        char doc[2048];
        snprintf(doc, sizeof doc, "{\"op\":\"backdrop\",\"id\":\"sky\",\"layers\":[%s]," VIEW "}", cases[k].layers);
        ArgandScene *scene = scene_of(doc);
        CHECK(scene != NULL);
        ArgandSky *field, *star = NULL;
        ArgandBackdropLayer layers[4], extra[ARGAND_SKY_LAYERS];
        size_t n = 0, m = 0;
        OK(argand_sky_create(NULL, cases[k].field, &cases[k].fo, &field));
        OK(argand_sky_layers(field, layers, &n));
        if (cases[k].stars) {
            ArgandSkyOptions so = cases[k].so;
            so.stars = cases[k].stars;
            OK(argand_sky_create(NULL, "solid", &so, &star));
            OK(argand_sky_layers(star, extra, &m));
            layers[n++] = extra[1];
        }
        ArgandBackdropOptions bo = {.layers = layers, .count = n, .view = base_view};
        bo.view.size = (ArgandCellSize){0, 0};
        for (size_t t = 0; scene && t < 3; ++t) {
            ArgandFrame *c = tree_frame(&bo, times[t], screen);
            const size_t d = scene_differs(scene, times[t], c, screen);
            if (d) { ++failures; fprintf(stderr, "scene sky %s at %llu: %zu cells differ\n", cases[k].layers, (unsigned long long)times[t], d); }
            frames += !d;
            argand_frame_destroy(c);
        }
        argand_sky_destroy(field);
        argand_sky_destroy(star);
        argand_scene_destroy(scene);
    }
    /* The window background's variant and cell ink on the backdrop op. */
    ArgandScene *scene = scene_of("{\"op\":\"backdrop\",\"id\":\"w\",\"windowBackground\":\"warp\",\"windowBackgroundOptions\":"
                                  "{\"sampling\":\"cell\",\"variant\":\"observatory\",\"cellInk\":\"match\"}," VIEW "}");
    ArgandWindowBackground *b;
    ArgandBackdropLayer warp[ARGAND_WINDOW_WARP_LAYERS];
    const ArgandWindowBackgroundOptions wo = {.sampling = ARGAND_GLYPHS_CELL, .variant = ARGAND_WINDOW_BACKGROUND_OBSERVATORY,
                                              .cell_ink = ARGAND_WINDOW_BACKGROUND_CELL_MATCH};
    OK(argand_window_background_create(NULL, "warp", &wo, &b));
    OK(argand_window_background_warp(b, warp));
    ArgandBackdropOptions bo = {.layers = warp, .count = ARGAND_WINDOW_WARP_LAYERS, .view = base_view};
    bo.view.size = (ArgandCellSize){0, 0};
    for (size_t t = 0; scene && t < 3; ++t) {
        ArgandFrame *c = tree_frame(&bo, times[t], screen);
        const size_t d = scene_differs(scene, times[t], c, screen);
        if (d) { ++failures; fprintf(stderr, "scene observatory warp at %llu: %zu cells differ\n", (unsigned long long)times[t], d); }
        frames += !d;
        argand_frame_destroy(c);
    }
    argand_window_background_destroy(b);
    argand_scene_destroy(scene);
    CHECK(frames == count * 3 + 3);
    /* A layer view takes the same layers into its raster: the field moves
     * and the study stars resolve as braille dots. */
    scene = scene_of("{\"op\":\"layer-view\",\"id\":\"lv\",\"raster\":{\"sampling\":\"braille\"},\"background\":\"#111018\","
                     "\"backdrop\":[{\"kind\":\"field\",\"field\":{\"sky\":\"wave\"}},"
                     "{\"kind\":\"stars\",\"stars\":{\"sky\":\"study\",\"skyOptions\":{\"starCount\":400}}}]," VIEW ",\"frameUs\":33000}");
    CHECK(scene != NULL);
    ArgandFrame *early = NULL;
    const ArgandFrame *late = NULL;
    const ArgandFrame *view;
    if (scene && !argand_scene_advance(scene, 0, ARGAND_MOTION_FULL) && !argand_scene_render(scene, screen, &view) &&
        !argand_frame_create(NULL, screen, &early)) {
        ArgandSurfaceView root;
        const ArgandSurfaceLayer copy = {.source = view, .region = {{0, 0}, screen}, .opacity = 1};
        if (argand_surface_root(early, &root) || argand_surface_compose(&root, &copy, 1)) { argand_frame_destroy(early); early = NULL; }
    }
    if (scene && !argand_scene_advance(scene, 1500000, ARGAND_MOTION_FULL) && !argand_scene_render(scene, screen, &view)) late = view;
    const size_t layer_dots = glyph_cells(early, 0x2801, 0x28ff);
    CHECK(early && late && differ(early, late) > 0 && layer_dots > 10);
    argand_frame_destroy(early);
    argand_scene_destroy(scene);
    /* Refusals. */
    OK(argand_scene_create(NULL, NULL, &scene));
    OK(argand_scene_register_stock(scene));
    OK(argand_scene_register_spatial(scene));
    static const char *const bad[] = {
        "{\"op\":\"backdrop\",\"id\":\"b\",\"layers\":[{\"kind\":\"field\",\"field\":{\"sky\":\"nebula\"}}]}",
        "{\"op\":\"backdrop\",\"id\":\"b\",\"layers\":[{\"kind\":\"field\",\"field\":{\"sky\":\"plasma\",\"grid\":\"cell\"}}]}",
        "{\"op\":\"backdrop\",\"id\":\"b\",\"layers\":[{\"kind\":\"field\",\"field\":{\"skyOptions\":{\"seed\":1}}}]}",
        "{\"op\":\"backdrop\",\"id\":\"b\",\"layers\":[{\"kind\":\"stars\",\"field\":{\"sky\":\"plasma\"}}]}",
        "{\"op\":\"backdrop\",\"id\":\"b\",\"layers\":[{\"kind\":\"stars\",\"stars\":{\"sky\":\"study\",\"skyOptions\":{\"starFar\":0}}}]}",
        "{\"op\":\"backdrop\",\"id\":\"b\",\"layers\":[{\"kind\":\"stars\",\"stars\":{\"sky\":\"source\",\"cellSize\":30}}]}",
        "{\"op\":\"backdrop\",\"id\":\"b\",\"layers\":[{\"kind\":\"stars\",\"stars\":{\"sky\":\"comet\"}}]}",
        "{\"op\":\"backdrop\",\"id\":\"b\",\"windowBackground\":\"plasma\",\"windowBackgroundOptions\":{\"variant\":\"harbour\"}}",
    };
    for (size_t i = 0; i < sizeof bad / sizeof *bad; ++i)
        if (command(scene, bad[i]) == ARGAND_RESULT_OK) { ++failures; fprintf(stderr, "scene accepted %s\n", bad[i]); }
    /* The help lists every field name, in the SDK's order, and both starfields. */
    ArgandJsonWriter *writer;
    OK(argand_json_writer_create(NULL, 0, &writer));
    OK(argand_scene_help(scene, writer));
    const ArgandByteView help = argand_json_writer_view(writer);
    char *text = malloc(help.count + 1);
    memcpy(text, help.data, help.count);
    text[help.count] = 0;
    const char *choices = strstr(text, "\"solid\",\"linear\",\"plasma\"");
    CHECK(choices != NULL);
    for (size_t i = 0; choices && i < argand_sky_count(); ++i) {
        ArgandNameInfo info;
        OK(argand_sky_info(i, &info));
        const size_t n = strlen(info.name);
        CHECK(choices[0] == '"' && !strncmp(choices + 1, info.name, n) && choices[n + 1] == '"');
        choices += n + 2 + (choices[n + 2] == ',');
    }
    CHECK(strstr(text, "\"study\",\"source\"") != NULL && strstr(text, "\"workspace\",\"observatory\"") != NULL);
    free(text);
    argand_json_writer_destroy(writer);
    argand_scene_destroy(scene);
    printf("sky scene fields: a layer's sky and the window background's variant and cell ink draw the C calls' frames "
           "(%zu of %zu), bad input is refused, and help lists all 7 fields and both starfields\n", frames, count * 3 + 3);
}

int main(void)
{
    names();
    fields();
    stars();
    haze();
    long_run();
    replaceable();
    refusals();
    variants();
    scene_fields();
    mark_capacity();
    if (failures) fprintf(stderr, "%d failures\n", failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
