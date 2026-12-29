/* The stock window transitions: every name resolves and is described; every
 * transition, in each geometry, draws nothing hidden, changes cells during
 * its run and ends with the window in place; parameters, pose, camera and
 * the replaceable callbacks change frames; bad names and options are
 * refused; and the panel-mesh op's "transition" field draws the same frames
 * as the C call. */
#include <argand/content.h>
#include <argand/paint_view.h>
#include <argand/scene.h>
#include <argand/surface.h>
#include <argand/widgets.h>
#include <argand/window_transition.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

#define CHECK(condition) do { if (!(condition)) { ++failures; fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); } } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)

static const ArgandCellSize screen = {80, 30};
static const ArgandRgba backdrop = {0x10, 0x13, 0x19, 255};
enum { TW = 24, TH = 10 };

/* The texture: a border, letters, blanks and per-cell colours. */
static uint32_t texel_glyph(int x, int y)
{
    const bool top = y == 0, low = y == TH - 1, left = x == 0, right = x == TW - 1;
    if ((top || low) && (left || right)) return top ? (left ? 0x250c : 0x2510) : (left ? 0x2514 : 0x2518);
    if (top || low) return 0x2500;
    if (left || right) return 0x2502;
    return (x + 2 * y) % 7 == 0 ? 32 : 65 + (uint32_t)(x * 7 + y * 3) % 26;
}
static uint32_t texel_ink(int x, int y) { return ((200u + (uint32_t)(x * 5 % 56)) << 16) | ((180u + (uint32_t)(y * 9 % 76)) << 8) | (150u + (uint32_t)(x * y % 100)); }
static uint32_t texel_paper(int x, int y) { return ((32u + (uint32_t)x * 4) << 16) | ((48u + (uint32_t)y * 6) << 8) | (64u + (uint32_t)(x + y) * 3); }
static ArgandRgba rgb(uint32_t v) { return (ArgandRgba){(uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v, 255}; }

static size_t utf8(uint32_t s, char *g)
{
    if (s >= 0x800) { g[0] = (char)(0xe0 | s >> 12); g[1] = (char)(0x80 | ((s >> 6) & 63)); g[2] = (char)(0x80 | (s & 63)); return 3; }
    if (s >= 0x80) { g[0] = (char)(0xc0 | s >> 6); g[1] = (char)(0x80 | (s & 63)); return 2; }
    g[0] = (char)s;
    return 1;
}

static ArgandFrame *texture(void)
{
    static char glyphs[TW * TH][4];
    ArgandPlacedGlyph cells[TW * TH];
    for (int i = 0; i < TW * TH; ++i) {
        const int x = i % TW, y = i / TW;
        const size_t n = utf8(texel_glyph(x, y), glyphs[i]);
        cells[i] = (ArgandPlacedGlyph){.position = {x, y}, .glyph = {glyphs[i], n}, .columns = 1,
                                       .style = {.foreground = rgb(texel_ink(x, y)), .background = rgb(texel_paper(x, y))}, .owner = 0};
    }
    ArgandFrame *f = NULL;
    OK(argand_frame_from_cells(NULL, (ArgandCellSize){TW, TH}, cells, TW * TH, &f));
    return f;
}

/* The C call: a screen of backdrop half blocks, then the program at a visibility. */
static ArgandFrame *draw(const char *name, uint32_t seed, ArgandWindowTransitionOptions o, double visibility)
{
    ArgandFrame *screen_frame = NULL, *tex = texture();
    ArgandWindowTransition *t = NULL;
    ArgandSurfaceView root;
    if (!tex || argand_frame_create(NULL, screen, &screen_frame)) { argand_frame_destroy(tex); return NULL; }
    for (int32_t y = 0; y < (int32_t)screen.rows; ++y)
        for (int32_t x = 0; x < (int32_t)screen.columns; ++x)
            argand_frame_set_glyph(screen_frame, (ArgandCellPoint){x, y}, (ArgandByteView){"\xe2\x96\x80", 3}, 1,
                                   (ArgandCellStyle){.foreground = backdrop, .background = backdrop}, 0);
    ArgandResult r = argand_window_transition_create(NULL, name, seed, &o, &t);
    if (!r) r = argand_surface_root(screen_frame, &root);
    const ArgandCellRect region = {{0, 0}, {TW, TH}}, viewport = {{0, 0}, screen};
    if (!r && o.geometry == ARGAND_WINDOW_GEOMETRY_TEXEL) {
        ArgandPanelSplat splat;
        r = argand_window_transition_splat(t, visibility, tex, region, viewport, &splat);
        if (!r) r = argand_surface_splat_panels(&root, &splat, 1, NULL);
    } else if (!r) {
        ArgandPanelMesh mesh;
        r = argand_window_transition_mesh(t, visibility, tex, region, viewport, &mesh);
        if (!r) r = argand_surface_project_meshes(&root, &mesh, 1, NULL);
    }
    argand_window_transition_destroy(t);
    argand_frame_destroy(tex);
    if (r) { argand_frame_destroy(screen_frame); return NULL; }
    return screen_frame;
}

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

static size_t changes(const char *name, ArgandWindowTransitionOptions a, ArgandWindowTransitionOptions b, double visibility)
{
    ArgandFrame *x = draw(name, 2030, a, visibility), *y = draw(name, 2030, b, visibility);
    const size_t n = x && y ? differ(x, y) : 0;
    argand_frame_destroy(x);
    argand_frame_destroy(y);
    return n;
}

/* A TEXEL window laid flat in the middle of the screen, under a camera 62
 * units away with a 67 degree horizontal field. */
static ArgandWindowTransitionOptions texel_window(void)
{
    return (ArgandWindowTransitionOptions){.geometry = ARGAND_WINDOW_GEOMETRY_TEXEL, .position = {(80 - TW) / 2, (30 - TH) / 2, 0},
                                           .camera = {.position = {0, 0, 62}, .fov_degrees = 67, .far_plane = 100000,
                                                      .projection = ARGAND_WINDOW_PROJECTION_HORIZONTAL}};
}

/* ---- names ---- */

static void enumeration(void)
{
    const size_t count = argand_window_transition_count();
    CHECK(count == 43);
    size_t theatre = 0, index;
    for (size_t i = 0; i < count; ++i) {
        ArgandWindowTransitionInfo info, other;
        OK(argand_window_transition_info(i, &info));
        CHECK(info.name && info.name[0] && info.description && strlen(info.description) > 10);
        CHECK(argand_window_transition_find(info.name, &index) == ARGAND_RESULT_OK && index == i);
        theatre += info.kind == ARGAND_WINDOW_TRANSITION_THEATRE;
        CHECK(info.kind == (i < 21 ? ARGAND_WINDOW_TRANSITION_THEATRE : ARGAND_WINDOW_TRANSITION_BLOOM));
        for (size_t k = 0; k < i; ++k) CHECK(!argand_window_transition_info(k, &other) && strcmp(other.name, info.name) != 0);
    }
    CHECK(theatre == 21);
    ArgandWindowTransitionInfo info;
    CHECK(argand_window_transition_info(count, &info) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_window_transition_info(0, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_window_transition_find("no-such-transition", &index) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_window_transition_find("window-transition/lamp-genie", &index) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_window_transition_find(NULL, &index) == ARGAND_RESULT_INVALID_ARGUMENT);
}

/* ---- every transition's run ---- */

static bool listed(const char *name, const char *const *list)
{
    for (; *list; ++list) if (!strcmp(name, *list)) return true;
    return false;
}

static void runs(void)
{
    static const ArgandWindowGeometry geometries[3] = {ARGAND_WINDOW_GEOMETRY_NATIVE, ARGAND_WINDOW_GEOMETRY_SOURCE, ARGAND_WINDOW_GEOMETRY_TEXEL};
    static const char *const geometry_names[3] = {"native", "source", "texel"};
    /* TEXEL documents these: four hold still, and these keep trimming edge texels at 1. */
    static const char *const still[] = {"portal-fold", "orbital-bloom", "venetian", "ribbon-unfurl", NULL};
    static const char *const trimmed[] = {"rail-left", "rail-right", "rail-top", "rail-bottom", "circular-iris", "circle-bloom",
                                          "pocket-left", "pocket-right", "pocket-top", "pocket-bottom", "ribbon-unspool", NULL};
    ArgandFrame *empty = draw("glass-dissolve", 2030, (ArgandWindowTransitionOptions){0}, 0);
    size_t runs = 0, settled = 0, moving = 0;
    for (int g = 0; g < 3; ++g) {
        const ArgandWindowTransitionOptions o = g == 2 ? texel_window() : (ArgandWindowTransitionOptions){.geometry = geometries[g]};
        ArgandFrame *dissolve[2] = {draw("glass-dissolve", 2030, o, 1), draw("silk-dissolve", 2030, o, 1)};
        for (size_t i = 0; i < argand_window_transition_count(); ++i) {
            ArgandWindowTransitionInfo info;
            OK(argand_window_transition_info(i, &info));
            ArgandFrame *hidden = draw(info.name, 2030, o, 0), *last = draw(info.name, 2030, o, 1);
            CHECK(hidden && last);
            if (differ(hidden, empty)) { ++failures; fprintf(stderr, "%s %s: hidden draws\n", info.name, geometry_names[g]); }
            CHECK(differ(last, empty) > 50);
            /* In place at 1: the frame of the kind's dissolve, but for TEXEL's trimmed edges. */
            const size_t off = differ(last, dissolve[info.kind]);
            const bool trims = g == 2 && listed(info.name, trimmed);
            if (trims ? !off || off > 12 : off != 0) { ++failures; fprintf(stderr, "%s %s ends %zu cells from its dissolve\n", info.name, geometry_names[g], off); }
            settled += !off;
            /* Cells change during the run, except TEXEL's still four, which show at once. */
            size_t during = 0;
            for (double v = .2; v < .95; v += .2) {
                ArgandFrame *mid = draw(info.name, 2030, o, v);
                during += differ(mid, last) > 0 && differ(mid, empty) > 0;
                if (g == 2 && listed(info.name, still)) CHECK(differ(mid, last) == 0);
                argand_frame_destroy(mid);
            }
            const bool holds = g == 2 && listed(info.name, still);
            if (holds ? during != 0 : !during) { ++failures; fprintf(stderr, "%s %s: moved %zu of 4\n", info.name, geometry_names[g], during); }
            moving += during > 0;
            ++runs;
            argand_frame_destroy(hidden);
            argand_frame_destroy(last);
        }
        argand_frame_destroy(dissolve[0]);
        argand_frame_destroy(dissolve[1]);
    }
    argand_frame_destroy(empty);
    CHECK(runs == 129 && moving == 125 && settled == 118);
    printf("window transition: %zu runs (43 names x 3 geometries) draw nothing hidden; %zu move during the run (TEXEL holds 4 still); "
           "%zu end exactly on their dissolve, the other 11 (TEXEL) trim only edge texels\n", runs, moving, settled);
}

/* ---- parameters, pose and camera ---- */

#define S(bit) ARGAND_WINDOW_TRANSITION_SET_##bit
static void parameters(void)
{
    const ArgandWindowTransitionOptions stock = {0}, texel = texel_window();
    ArgandWindowTransitionOptions o;
    size_t shown = 0, cases = 0;
#define SHOWS(name, assign, visibility) do { o = stock; assign; ++cases; const size_t n = changes(name, stock, o, visibility); \
        if (n) ++shown; else { ++failures; fprintf(stderr, "%s: %s changes nothing\n", name, #assign); } } while (0)
#define TEXEL_SHOWS(name, assign, visibility) do { o = texel; assign; ++cases; const size_t n = changes(name, texel, o, visibility); \
        if (n) ++shown; else { ++failures; fprintf(stderr, "%s texel: %s changes nothing\n", name, #assign); } } while (0)
    SHOWS("shard-burst", (o.set = S(SCATTER), o.scatter = 4), .5);
    SHOWS("elastic-pop", (o.set = S(OVERSHOOT), o.overshoot = 1.5), .3);
    SHOWS("ribbon-genie", (o.set = S(BEND), o.bend = -30), .5);
    SHOWS("lamp-genie", (o.set = S(ANCHOR_X), o.anchor_x = 1.5), .5);
    SHOWS("lamp-genie", (o.set = S(ANCHOR_Y), o.anchor_y = -1), .5);
    SHOWS("venetian", (o.folds = 3), .5);
    SHOWS("glass-dissolve", (o.set = S(ALPHA), o.alpha = .3), 1);
    SHOWS("glass-dissolve", (o.shape = ARGAND_SHAPE_ELLIPSE), 1);
    SHOWS("glass-dissolve", (o.shape = ARGAND_SHAPE_WAVE), 1);
    SHOWS("glass-dissolve", (o.width = 40, o.height = 10), 1);
    SHOWS("glass-dissolve", (o.position = (ArgandVec3){5, -3, 2}), 1);
    SHOWS("glass-dissolve", (o.yaw = 30, o.pitch = -10, o.roll = 8), 1);
    SHOWS("glass-dissolve", (o.camera = (ArgandWindowCamera){.position = {0, 12, 48}, .pitch = -9, .fov_degrees = 60}), 1);
    SHOWS("glass-dissolve", (o.camera = (ArgandWindowCamera){.fov_degrees = 80}), 1);
    SHOWS("glass-dissolve", (o.camera.projection = ARGAND_WINDOW_PROJECTION_HORIZONTAL), 1);
    SHOWS("center-bloom", (o.geometry = ARGAND_WINDOW_GEOMETRY_SOURCE), .5);
    SHOWS("glass-dissolve", (o.camera = (ArgandWindowCamera){.position = {0, 0, 40}, .fov_degrees = 60, .near_plane = 50}), 1);
    SHOWS("glass-dissolve", (o.camera = (ArgandWindowCamera){.position = {0, 0, 40}, .fov_degrees = 60, .far_plane = 30}), 1);
    SHOWS("glass-dissolve", (o.camera = (ArgandWindowCamera){.fov_degrees = 60, .position = {0, 0, 40}, .screen = {60, 20}}), 1);
    TEXEL_SHOWS("glass-dissolve", (o.fade = .4, o.set = S(FADE)), 1);
    TEXEL_SHOWS("glass-dissolve", (o.body = .5, o.set = S(BODY), o.header_rows = 2), 1);
    TEXEL_SHOWS("glass-dissolve", (o.shape = ARGAND_SHAPE_CLOUD), 1);
    TEXEL_SHOWS("glass-dissolve", (o.shape = ARGAND_SHAPE_POLYGON, o.polygon = (const ArgandPoint[]){{.5, 0}, {1, 1}, {0, 1}}, o.polygon_count = 3), 1);
    TEXEL_SHOWS("glass-dissolve", (o.clip = (ArgandCellRect){{0, 0}, {40, 30}}), 1);
    TEXEL_SHOWS("lamp-genie", (o.anchored = true, o.anchor = (ArgandPoint){10, 28}), .4);
    TEXEL_SHOWS("glass-dissolve", (o.camera.exact = true, o.yaw = 20), 1);
    /* The seed moves the scattered formulas and nothing else. */
    ArgandFrame *a = draw("shard-burst", 1, stock, .5), *b = draw("shard-burst", 2, stock, .5), *c = draw("glass-dissolve", 1, stock, .5),
            *d = draw("glass-dissolve", 2, stock, .5);
    CHECK(differ(a, b) > 0 && differ(c, d) == 0);
    argand_frame_destroy(a); argand_frame_destroy(b); argand_frame_destroy(c); argand_frame_destroy(d);
    /* An anchor moves only the genies. */
    o = texel;
    o.anchored = true;
    o.anchor = (ArgandPoint){10, 28};
    CHECK(changes("elastic-pop", texel, o, .4) == 0);
    /* Explicit stock values through `set` equal the stock. */
    o = stock;
    o.set = S(OVERSHOOT) | S(BEND) | S(SCATTER) | S(ANCHOR_X) | S(ANCHOR_Y) | S(ALPHA);
    o.overshoot = .18; o.bend = 9; o.scatter = 32; o.anchor_x = .5; o.anchor_y = 1.15; o.alpha = .8; o.folds = 6; o.width = 30; o.height = 14;
    CHECK(changes("shard-burst", stock, o, .5) == 0 && changes("lamp-genie", stock, o, .5) == 0);
    CHECK(shown == cases);
    printf("window transition: %zu parameter, pose and camera cases each change frames; set with stock values is the stock\n", cases);
#undef SHOWS
#undef TEXEL_SHOWS
}

/* The patches at the cut of a pocket and of circle-bloom fill with the last frame, which is the stock, or before it where the
 * options say over how much of the way. Nothing else changes, and no other transition. */
static void settling(void)
{
    static const char *const cuts[] = {"pocket-left", "pocket-right", "pocket-top", "pocket-bottom", "circle-bloom", NULL};
    size_t filled = 0, stock_short = 0;
    for (int source = 0; source < 2; ++source)
        for (size_t k = 0; k < argand_window_transition_count(); ++k) {
            ArgandWindowTransitionInfo info;
            OK(argand_window_transition_info(k, &info));
            const ArgandWindowTransitionOptions stock = {.geometry = source ? ARGAND_WINDOW_GEOMETRY_SOURCE : ARGAND_WINDOW_GEOMETRY_NATIVE};
            ArgandWindowTransitionOptions o = stock;
            o.settle = .2;
            ArgandFrame *end = draw(info.name, 2030, stock, 1), *near = draw(info.name, 2030, stock, .999999), *full = draw(info.name, 2030, o, .999999),
                        *soon = draw(info.name, 2030, o, .985), *before = draw(info.name, 2030, stock, .985);
            if (listed(info.name, cuts)) {
                stock_short += differ(near, end) > 0;
                filled += differ(full, end) == 0;
                size_t fills = differ(soon, before);
                for (int i = 0; i < 6; ++i) fills += changes(info.name, stock, o, .85 + i * .02);
                if (!fills) fprintf(stderr, "%s, %s: nothing fills before the end\n", info.name, source ? "source" : "native");
                CHECK(fills > 0);
            } else CHECK(changes(info.name, stock, o, .9) == 0 && differ(full, near) == 0 && differ(soon, before) == 0);
            /* Before its time and at either end it is the stock. */
            CHECK(changes(info.name, stock, o, .4) == 0 && changes(info.name, stock, o, .8) == 0 && changes(info.name, stock, o, 1) == 0 && changes(info.name, stock, o, 0) == 0);
            argand_frame_destroy(end); argand_frame_destroy(near); argand_frame_destroy(full); argand_frame_destroy(soon); argand_frame_destroy(before);
        }
    CHECK(filled == 10 && stock_short >= 7);
    ArgandWindowTransitionOptions o = texel_window();
    const ArgandWindowTransitionOptions texel = o;
    o.settle = 1;
    CHECK(changes("pocket-left", texel, o, .95) == 0);
    printf("window transition: settle fills the patches at the cut before the end (%zu of 10; %zu of them fall short in the stock)\n", filled, stock_short);
}

/* ---- the callbacks, to wrap, and the formula alone ---- */

static unsigned wrapped;
static ArgandResult lifted(void *context, ArgandPoint uv, ArgandMeshVertex *out, bool *visible)
{
    const ArgandResult r = argand_window_transition_place(context, uv, out, visible);
    out->position.y -= 3;
    ++wrapped;
    return r;
}
static ArgandResult reddened(void *context, const ArgandMeshFragment *f, ArgandShadeCell *out, bool *keep)
{
    const ArgandResult r = argand_window_transition_shade(context, f, out, keep);
    out->style.background.red = 255;
    return r;
}

static ArgandFrame *wrapped_draw(ArgandMeshPlace place, ArgandMeshShade shade)
{
    ArgandFrame *f = draw("glass-dissolve", 2030, (ArgandWindowTransitionOptions){0}, 0), *tex = texture();
    ArgandWindowTransition *t;
    ArgandSurfaceView root;
    ArgandPanelMesh mesh;
    OK(argand_window_transition_create(NULL, "glass-dissolve", 2030, NULL, &t));
    OK(argand_window_transition_mesh(t, 1, tex, (ArgandCellRect){{0, 0}, {TW, TH}}, (ArgandCellRect){{0, 0}, screen}, &mesh));
    CHECK(mesh.place == argand_window_transition_place && mesh.shade == argand_window_transition_shade && mesh.place_context == t &&
          mesh.columns == 12 && mesh.rows == 8);
    if (place) mesh.place = place;
    if (shade) mesh.shade = shade;
    OK(argand_surface_root(f, &root));
    OK(argand_surface_project_meshes(&root, &mesh, 1, NULL));
    argand_window_transition_destroy(t);
    argand_frame_destroy(tex);
    return f;
}

static void hooks(void)
{
    ArgandFrame *stock = draw("glass-dissolve", 2030, (ArgandWindowTransitionOptions){0}, 1);
    ArgandFrame *same = wrapped_draw(NULL, NULL), *up = wrapped_draw(lifted, NULL), *red = wrapped_draw(NULL, reddened);
    CHECK(differ(stock, same) == 0 && differ(stock, up) > 0 && differ(stock, red) > 0 && wrapped > 0);
    argand_frame_destroy(stock); argand_frame_destroy(same); argand_frame_destroy(up); argand_frame_destroy(red);
    /* Grid sizes: SOURCE is 8 x max(12, 2 folds); shard-burst SOURCE is 6 x 4 with a seam. */
    ArgandWindowTransition *t;
    ArgandFrame *tex = texture();
    ArgandPanelMesh m;
    const ArgandCellRect region = {{0, 0}, {TW, TH}}, view = {{0, 0}, screen};
    const ArgandWindowTransitionOptions source = {.geometry = ARGAND_WINDOW_GEOMETRY_SOURCE, .folds = 9};
    OK(argand_window_transition_create(NULL, "venetian", 1, &source, &t));
    OK(argand_window_transition_mesh(t, .5, tex, region, view, &m));
    CHECK(m.columns == 8 && m.rows == 18 && m.seam == 0);
    argand_window_transition_destroy(t);
    OK(argand_window_transition_create(NULL, "shard-burst", 1, &source, &t));
    OK(argand_window_transition_mesh(t, .5, tex, region, view, &m));
    CHECK(m.columns == 6 && m.rows == 4 && m.seam > 0);
    ArgandPanelSplat sp;
    CHECK(argand_window_transition_splat(t, .5, tex, region, view, &sp) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_window_transition_destroy(t);
    /* The formula alone: in place at 1, scaled at .5, hidden at 0. */
    OK(argand_window_transition_create(NULL, "center-aperture", 1, NULL, &t));
    ArgandVec3 p;
    double opacity;
    bool visible;
    OK(argand_window_transition_point(t, (ArgandPoint){0, 0}, 1, (ArgandCellSize){0, 0}, &p, &opacity, &visible));
    CHECK(p.x == -15 && p.y == 7 && p.z == 0 && opacity == 1 && visible);
    OK(argand_window_transition_point(t, (ArgandPoint){0, 0}, .5, (ArgandCellSize){0, 0}, &p, &opacity, &visible));
    CHECK(p.x == -7.5 && p.y == 3.5 && opacity == 1);
    OK(argand_window_transition_point(t, (ArgandPoint){1, 1}, 0, (ArgandCellSize){0, 0}, &p, &opacity, &visible));
    CHECK(opacity == 0);
    CHECK(argand_window_transition_point(t, (ArgandPoint){0, 0}, 1.5, (ArgandCellSize){0, 0}, &p, &opacity, &visible) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_window_transition_contains(t, .01, .01) && !argand_window_transition_contains(t, 1.2, .5));
    CHECK(argand_window_transition_splat(t, .5, tex, region, view, &sp) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_window_transition_destroy(t);
    /* ALPHA is a surface mask's own; a window has no outline of it. */
    const ArgandWindowTransitionOptions alpha = {.shape = ARGAND_SHAPE_ALPHA};
    CHECK(argand_window_transition_create(NULL, "glass-dissolve", 1, &alpha, &t) == ARGAND_RESULT_INVALID_ARGUMENT);
    const ArgandWindowTransitionOptions ellipse = {.shape = ARGAND_SHAPE_ELLIPSE};
    OK(argand_window_transition_create(NULL, "glass-dissolve", 1, &ellipse, &t));
    CHECK(argand_window_transition_contains(t, .5, .5) && !argand_window_transition_contains(t, .02, .02));
    argand_window_transition_destroy(t);
    ArgandWindowTransitionOptions texel = texel_window();
    OK(argand_window_transition_create(NULL, "rail-left", 1, &texel, &t));
    /* Half in: texels slide right by half the width, and those left of the edge are dropped. */
    OK(argand_window_transition_point(t, (ArgandPoint){20.5, 2.5}, .5, (ArgandCellSize){TW, TH}, &p, &opacity, &visible));
    CHECK(visible && p.x == 20.5 - TW * .5 && p.y == 2.5 && opacity == 1);
    OK(argand_window_transition_point(t, (ArgandPoint){3.5, 2.5}, .5, (ArgandCellSize){TW, TH}, &p, &opacity, &visible));
    CHECK(!visible);
    CHECK(argand_window_transition_mesh(t, .5, tex, region, view, &m) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_window_transition_destroy(t);
    texel.shape = ARGAND_SHAPE_POLYGON;
    texel.polygon = (const ArgandPoint[]){{0, 0}, {1, 0}, {0, 1}};
    texel.polygon_count = 3;
    OK(argand_window_transition_create(NULL, "glass-dissolve", 1, &texel, &t));
    CHECK(argand_window_transition_contains(t, .2, .2) && !argand_window_transition_contains(t, .8, .8));
    argand_window_transition_destroy(t);
    argand_frame_destroy(tex);
    printf("window transition: the place and shade wrap, grids size by geometry, and the formula and outline answer alone\n");
}

/* ---- refusals ---- */

static ArgandResult made(const char *name, const ArgandWindowTransitionOptions *o)
{
    ArgandWindowTransition *t = (ArgandWindowTransition *)&t;
    const ArgandResult r = argand_window_transition_create(NULL, name, 1, o, &t);
    if (r) CHECK(t == NULL);
    argand_window_transition_destroy(r ? NULL : t);
    return r;
}

static void refusals(void)
{
    ArgandWindowTransitionOptions o;
    CHECK(made("nope", NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(made(NULL, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(made("lamp-genie", NULL) == ARGAND_RESULT_OK);
#define REFUSED(assign, expected) do { o = (ArgandWindowTransitionOptions){0}; assign; CHECK(made("lamp-genie", &o) == (expected)); } while (0)
    REFUSED((o.set = S(OVERSHOOT), o.overshoot = 3.5), ARGAND_RESULT_OUT_OF_RANGE);
    REFUSED((o.set = S(BEND), o.bend = -101), ARGAND_RESULT_OUT_OF_RANGE);
    REFUSED((o.set = S(SCATTER), o.scatter = 501), ARGAND_RESULT_OUT_OF_RANGE);
    REFUSED((o.set = S(ANCHOR_X), o.anchor_x = 11), ARGAND_RESULT_OUT_OF_RANGE);
    REFUSED((o.set = S(ANCHOR_Y), o.anchor_y = NAN), ARGAND_RESULT_OUT_OF_RANGE);
    REFUSED((o.set = S(ALPHA), o.alpha = 1.5), ARGAND_RESULT_OUT_OF_RANGE);
    REFUSED((o.set = S(FADE), o.fade = -.1), ARGAND_RESULT_OUT_OF_RANGE);
    REFUSED((o.set = S(BODY), o.body = 2), ARGAND_RESULT_OUT_OF_RANGE);
    REFUSED((o.settle = -.1), ARGAND_RESULT_OUT_OF_RANGE);
    REFUSED((o.settle = 1.1), ARGAND_RESULT_OUT_OF_RANGE);
    REFUSED((o.settle = NAN), ARGAND_RESULT_OUT_OF_RANGE);
    REFUSED((o.set = 1u << 12), ARGAND_RESULT_INVALID_ARGUMENT);
    REFUSED((o.folds = 65), ARGAND_RESULT_OUT_OF_RANGE);
    REFUSED((o.width = -1), ARGAND_RESULT_OUT_OF_RANGE);
    REFUSED((o.height = INFINITY), ARGAND_RESULT_OUT_OF_RANGE);
    REFUSED((o.header_rows = 5000), ARGAND_RESULT_OUT_OF_RANGE);
    REFUSED((o.geometry = (ArgandWindowGeometry)3), ARGAND_RESULT_INVALID_ARGUMENT);
    REFUSED((o.shape = ARGAND_SHAPE_CLOUD), ARGAND_RESULT_INVALID_ARGUMENT);
    REFUSED((o.shape = (ArgandShape)12, o.geometry = ARGAND_WINDOW_GEOMETRY_TEXEL), ARGAND_RESULT_INVALID_ARGUMENT);
    REFUSED((o.shape = ARGAND_SHAPE_POLYGON, o.geometry = ARGAND_WINDOW_GEOMETRY_TEXEL, o.polygon_count = 2,
             o.polygon = (const ArgandPoint[]){{0, 0}, {1, 1}}), ARGAND_RESULT_INVALID_ARGUMENT);
    REFUSED((o.shape = ARGAND_SHAPE_POLYGON, o.geometry = ARGAND_WINDOW_GEOMETRY_TEXEL, o.polygon_count = 3), ARGAND_RESULT_INVALID_ARGUMENT);
    REFUSED((o.shape = ARGAND_SHAPE_POLYGON, o.geometry = ARGAND_WINDOW_GEOMETRY_TEXEL, o.polygon_count = 3,
             o.polygon = (const ArgandPoint[]){{0, 0}, {1, NAN}, {0, 1}}), ARGAND_RESULT_OUT_OF_RANGE);
    REFUSED((o.camera.projection = (ArgandWindowProjection)2), ARGAND_RESULT_INVALID_ARGUMENT);
    REFUSED((o.camera.fov_degrees = 180), ARGAND_RESULT_OUT_OF_RANGE);
    REFUSED((o.camera.fov_degrees = 60, o.camera.near_plane = 10, o.camera.far_plane = 5), ARGAND_RESULT_OUT_OF_RANGE);
    REFUSED((o.camera.fov_degrees = 60, o.camera.near_plane = -1), ARGAND_RESULT_OUT_OF_RANGE);
    REFUSED((o.yaw = NAN), ARGAND_RESULT_OUT_OF_RANGE);
    REFUSED((o.position.z = INFINITY), ARGAND_RESULT_OUT_OF_RANGE);
#undef REFUSED
    CHECK(argand_window_transition_create(NULL, "lamp-genie", 1, NULL, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    const ArgandAllocator half = {.allocate = NULL, .release = NULL, .context = NULL};
    ArgandWindowTransition *t;
    CHECK(argand_window_transition_create(&half, "lamp-genie", 1, NULL, &t) == ARGAND_RESULT_INVALID_ARGUMENT);
    OK(argand_window_transition_create(NULL, "lamp-genie", 1, NULL, &t));
    ArgandFrame *tex = texture();
    ArgandPanelMesh m;
    CHECK(argand_window_transition_mesh(t, NAN, tex, (ArgandCellRect){{0, 0}, {TW, TH}}, (ArgandCellRect){{0, 0}, screen}, &m) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_window_transition_mesh(t, -.1, tex, (ArgandCellRect){{0, 0}, {TW, TH}}, (ArgandCellRect){{0, 0}, screen}, &m) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_window_transition_mesh(t, .5, NULL, (ArgandCellRect){{0, 0}, {TW, TH}}, (ArgandCellRect){{0, 0}, screen}, &m) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_window_transition_mesh(NULL, .5, tex, (ArgandCellRect){{0, 0}, {TW, TH}}, (ArgandCellRect){{0, 0}, screen}, &m) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_window_transition_destroy(t);
    argand_window_transition_destroy(NULL);
    argand_frame_destroy(tex);
    printf("window transition: unknown names, out-of-range and non-finite options, and wrong programs are refused\n");
}

/* ---- the scene field ---- */

static ArgandResult command(ArgandScene *scene, const char *json) { return argand_scene_command(scene, (ArgandByteView){json, strlen(json)}); }

static char *texture_json(void)
{
    const size_t capacity = TW * TH * 40 + 256;
    char *doc = malloc(capacity);
    size_t n = (size_t)snprintf(doc, capacity, "{\"op\":\"frame\",\"id\":\"tex\",\"size\":{\"columns\":%d,\"rows\":%d},\"cells\":[", TW, TH);
    for (int i = 0; i < TW * TH; ++i)
        n += (size_t)snprintf(doc + n, capacity - n, "%s[%u,%u,%u]", i ? "," : "", texel_glyph(i % TW, i / TW), texel_ink(i % TW, i / TW), texel_paper(i % TW, i / TW));
    strcpy(doc + n, "]}");
    return doc;
}

static ArgandScene *scene_with(const char *name, const char *options)
{
    ArgandScene *scene;
    if (argand_scene_create(NULL, NULL, &scene) || argand_scene_register_stock(scene)) return NULL;
    char *tex = texture_json(), doc[2048];
    snprintf(doc, sizeof doc,
             "[{\"op\":\"panel\",\"id\":\"screen\",\"fill\":\"#101319\"},"
             "{\"op\":\"panel-mesh\",\"id\":\"w\",\"parent\":\"screen\",\"clock\":{\"expression\":{\"time\":\"us\"}},"
             "\"meshes\":[{\"source\":\"tex\",\"region\":{\"x\":0,\"y\":0,\"columns\":%d,\"rows\":%d},"
             "\"viewport\":{\"x\":0,\"y\":0,\"columns\":80,\"rows\":30},\"owner\":1,\"transition\":\"%s\",\"transitionOptions\":{%s}}]}]",
             TW, TH, name, options);
    if (command(scene, tex) || command(scene, doc)) {
        fprintf(stderr, "scene refused %s {%s}: %s\n", name, options, argand_scene_error(scene));
        argand_scene_destroy(scene);
        free(tex);
        return NULL;
    }
    free(tex);
    return scene;
}

/* The same in C: a panel holding a mesh view of the transition's mesh. */
static ArgandFrame *tree_draw(const char *name, uint32_t seed, ArgandWindowTransitionOptions o, double visibility)
{
    ArgandTree *tree;
    ArgandNodeId panel, view;
    ArgandWindowTransition *t;
    ArgandFrame *tex = texture(), *out = NULL;
    ArgandPanelMesh mesh;
    const ArgandMountOptions plain = {.enabled = true, .focusable = false, .hit_testable = false};
    const ArgandPanelOptions fill = {.fill = backdrop};
    if (argand_window_transition_create(NULL, name, seed, &o, &t)) { argand_frame_destroy(tex); return NULL; }
    ArgandResult r = argand_window_transition_mesh(t, visibility, tex, (ArgandCellRect){{0, 0}, {TW, TH}}, (ArgandCellRect){{0, 0}, screen}, &mesh);
    const ArgandMeshViewOptions options = {.meshes = &mesh, .count = 1};
    if (!r) r = argand_tree_create(NULL, &tree);
    if (!r) {
        r = argand_panel_mount(tree, (ArgandNodeId){0}, plain, &fill, &panel);
        if (!r) r = argand_mesh_view_mount(tree, panel, plain, &options, &view);
        if (!r) r = argand_tree_tick(tree, 0, ARGAND_MOTION_FULL);
        if (!r) r = argand_tree_publish(tree, screen);
        if (!r) {
            const ArgandFrame *f = argand_tree_frame(tree);
            ArgandSurfaceView root;
            const ArgandSurfaceLayer copy = {.source = f, .region = {{0, 0}, screen}, .opacity = 1};
            if (!argand_frame_create(NULL, screen, &out) && (argand_surface_root(out, &root) || argand_surface_compose(&root, &copy, 1))) {
                argand_frame_destroy(out);
                out = NULL;
            }
        }
        argand_tree_destroy(tree);
    }
    argand_window_transition_destroy(t);
    argand_frame_destroy(tex);
    return out;
}

static double eased(ArgandTimeUs time, double duration, bool exit)
{
    if (duration < 0) time %= 600000, duration = 1e6;   /* repeatUs 600000 */
    const double p = time / duration > 1 ? 1 : time / duration, e = p * p * (3 - 2 * p);
    return exit ? 1 - e : e;
}

static void scene_field(void)
{
    static const struct { const char *name, *json; uint32_t seed; double duration; bool exit, held; double visibility; ArgandWindowTransitionOptions c; } cases[] = {
        {"vortex-fold", "", 2030, 1e6, false, false, 0, {0}},
        {"shard-burst", "\"seed\":77", 77, 1e6, false, false, 0, {0}},
        {"center-bloom", "\"geometry\":\"source\"", 2030, 1e6, false, false, 0, {.geometry = ARGAND_WINDOW_GEOMETRY_SOURCE}},
        {"lamp-genie", "\"phase\":\"exit\"", 2030, 1e6, true, false, 0, {0}},
        {"lamp-genie", "\"durationUs\":400000", 2030, 4e5, false, false, 0, {0}},
        {"lamp-genie", "\"visibility\":0.35", 2030, 1e6, false, true, .35, {0}},
        {"lamp-genie", "\"repeatUs\":600000", 2030, 1e6, false, false, -1, {0}},
        {"glass-dissolve", "\"shape\":\"petal\"", 2030, 1e6, false, false, 0, {.shape = ARGAND_SHAPE_PETAL}},
        {"glass-dissolve", "\"width\":44,\"height\":9", 2030, 1e6, false, false, 0, {.width = 44, .height = 9}},
        {"elastic-pop", "\"overshoot\":1.2", 2030, 1e6, false, false, 0, {.set = S(OVERSHOOT), .overshoot = 1.2}},
        {"ribbon-genie", "\"bend\":-25", 2030, 1e6, false, false, 0, {.set = S(BEND), .bend = -25}},
        {"fragment-scatter", "\"scatter\":0", 2030, 1e6, false, false, 0, {.set = S(SCATTER)}},
        {"lamp-genie", "\"anchorX\":1.4", 2030, 1e6, false, false, 0, {.set = S(ANCHOR_X), .anchor_x = 1.4}},
        {"lamp-genie", "\"anchorY\":-0.5", 2030, 1e6, false, false, 0, {.set = S(ANCHOR_Y), .anchor_y = -.5}},
        {"concertina", "\"folds\":11", 2030, 1e6, false, false, 0, {.folds = 11}},
        {"pocket-top", "\"settle\":0.5", 2030, 1e6, false, false, 0, {.settle = .5}},
        {"glass-dissolve", "\"alpha\":0.4", 2030, 1e6, false, false, 0, {.set = S(ALPHA), .alpha = .4}},
        {"glass-dissolve", "\"position\":[6,2,-4],\"yaw\":25,\"pitch\":-10,\"roll\":5", 2030, 1e6, false, false, 0,
         {.position = {6, 2, -4}, .yaw = 25, .pitch = -10, .roll = 5}},
        {"glass-dissolve", "\"camera\":{\"position\":[0,12,48],\"pitch\":-9}", 2030, 1e6, false, false, 0,
         {.camera = {.position = {0, 12, 48}, .pitch = -9, .fov_degrees = 60}}},
        {"glass-dissolve", "\"camera\":{\"yaw\":8,\"roll\":4,\"fov\":75,\"near\":0.5,\"far\":200}", 2030, 1e6, false, false, 0,
         {.camera = {.position = {0, 0, 40}, .yaw = 8, .roll = 4, .fov_degrees = 75, .near_plane = .5, .far_plane = 200}}},
        {"glass-dissolve", "\"camera\":{\"projection\":\"horizontal\",\"exact\":true}", 2030, 1e6, false, false, 0,
         {.camera = {.position = {0, 0, 40}, .fov_degrees = 60, .projection = ARGAND_WINDOW_PROJECTION_HORIZONTAL, .exact = true}}},
        {"glass-dissolve", "\"camera\":{\"screen\":{\"columns\":60,\"rows\":24}}", 2030, 1e6, false, false, 0,
         {.camera = {.position = {0, 0, 40}, .fov_degrees = 60, .screen = {60, 24}}}},
    };
    const size_t count = sizeof cases / sizeof *cases;
    const ArgandTimeUs times[] = {0, 150000, 400000, 700000, 1000000, 1600000};
    const size_t steps = sizeof times / sizeof *times;
    size_t frames = 0, shown = 0;
    for (size_t k = 0; k < count; ++k) {
        /* The option shows: the C frames with it differ from stock at some time. */
        const bool repeats = cases[k].visibility < 0;
        bool visible = !cases[k].json[0];
        for (size_t t = 0; t < steps && !visible; ++t) {
            ArgandFrame *a = tree_draw(cases[k].name, 2030, (ArgandWindowTransitionOptions){0}, eased(times[t], 1e6, false));
            ArgandFrame *b = tree_draw(cases[k].name, cases[k].seed, cases[k].c,
                                       cases[k].held ? cases[k].visibility : eased(times[t], repeats ? -1 : cases[k].duration, cases[k].exit));
            visible = differ(a, b) > 0;
            argand_frame_destroy(a);
            argand_frame_destroy(b);
        }
        if (!visible) { ++failures; fprintf(stderr, "scene case %s {%s}: the option changes nothing\n", cases[k].name, cases[k].json); }
        shown += visible;
        ArgandScene *scene = scene_with(cases[k].name, cases[k].json);
        CHECK(scene != NULL);
        if (!scene) continue;
        for (size_t t = 0; t < steps; ++t) {
            const ArgandFrame *view;
            const double v = cases[k].held ? cases[k].visibility : eased(times[t], repeats ? -1 : cases[k].duration, cases[k].exit);
            ArgandFrame *c = tree_draw(cases[k].name, cases[k].seed, cases[k].c, v);
            const size_t n = argand_scene_advance(scene, times[t], ARGAND_MOTION_FULL) || argand_scene_render(scene, screen, &view) || !c ? SIZE_MAX : differ(view, c);
            if (n) { ++failures; fprintf(stderr, "scene %s {%s} at %llu: %zu cells differ from the C call\n", cases[k].name, cases[k].json, (unsigned long long)times[t], n); }
            frames += !n;
            argand_frame_destroy(c);
        }
        argand_scene_destroy(scene);
    }
    CHECK(frames == count * steps && shown == count);
    /* Refusals: an unknown name, an option out of range, transition with formula, options without transition, neither. */
    ArgandScene *scene;
    OK(argand_scene_create(NULL, NULL, &scene));
    OK(argand_scene_register_stock(scene));
    char *tex = texture_json();
    OK(command(scene, tex));
    free(tex);
    static const char *const bad[] = {
        "\"transition\":\"no-such\"",
        "\"transition\":\"lamp-genie\",\"transitionOptions\":{\"overshoot\":4}",
        "\"transition\":\"lamp-genie\",\"transitionOptions\":{\"folds\":65}",
        "\"transition\":\"pocket-top\",\"transitionOptions\":{\"settle\":1.5}",
        "\"transition\":\"lamp-genie\",\"transitionOptions\":{\"camera\":{\"fov\":180}}",
        "\"transition\":\"lamp-genie\",\"transitionOptions\":{\"camera\":{\"near\":10,\"far\":5}}",
        "\"transition\":\"lamp-genie\",\"formula\":{\"callback\":\"nope\"}",
        "\"transitionOptions\":{\"seed\":1}",
        "\"owner\":1",
    };
    for (size_t i = 0; i < sizeof bad / sizeof *bad; ++i) {
        char doc[512];
        snprintf(doc, sizeof doc, "{\"op\":\"panel-mesh\",\"id\":\"m\",\"meshes\":[{\"source\":\"tex\",%s}]}", bad[i]);
        if (command(scene, doc) == ARGAND_RESULT_OK) { ++failures; fprintf(stderr, "scene accepted %s\n", bad[i]); }
    }
    OK(command(scene, "{\"op\":\"panel-mesh\",\"id\":\"m\",\"meshes\":[{\"source\":\"tex\",\"transition\":\"lamp-genie\"}]}"));
    /* A failed update keeps drawing the transition it had, from the memory
     * kept for that realization; a valid one then takes effect. */
    OK(command(scene, "{\"op\":\"panel-mesh\",\"id\":\"m\",\"meshes\":[{\"source\":\"tex\",\"viewport\":{\"x\":0,\"y\":0,\"columns\":80,\"rows\":30},"
                      "\"region\":{\"x\":0,\"y\":0,\"columns\":24,\"rows\":10},\"transition\":\"lamp-genie\",\"transitionOptions\":{\"visibility\":0.5}}]}"));
    const ArgandFrame *seen;
    ArgandFrame *before = NULL;
    OK(argand_scene_render(scene, screen, &seen));
    OK(argand_frame_create(NULL, screen, &before));
    ArgandSurfaceView copy_root;
    const ArgandSurfaceLayer copy = {.source = seen, .region = {{0, 0}, screen}, .opacity = 1};
    OK(argand_surface_root(before, &copy_root));
    OK(argand_surface_compose(&copy_root, &copy, 1));
    CHECK(command(scene, "{\"op\":\"panel-mesh\",\"id\":\"m\",\"meshes\":[{\"source\":\"tex\",\"viewport\":{\"x\":0,\"y\":0,\"columns\":80,\"rows\":30},"
                         "\"region\":{\"x\":0,\"y\":0,\"columns\":24,\"rows\":10},\"transition\":\"lamp-genie\","
                         "\"transitionOptions\":{\"visibility\":0.5,\"overshoot\":4}}]}") != ARGAND_RESULT_OK);
    OK(argand_scene_render(scene, screen, &seen));
    CHECK(differ(seen, before) == 0 && differ(seen, before) != SIZE_MAX);
    OK(command(scene, "{\"op\":\"panel-mesh\",\"id\":\"m\",\"meshes\":[{\"source\":\"tex\",\"viewport\":{\"x\":0,\"y\":0,\"columns\":80,\"rows\":30},"
                      "\"region\":{\"x\":0,\"y\":0,\"columns\":24,\"rows\":10},\"transition\":\"lamp-genie\",\"transitionOptions\":{\"visibility\":0.8}}]}"));
    OK(argand_scene_render(scene, screen, &seen));
    CHECK(differ(seen, before) > 0);
    argand_frame_destroy(before);
    /* The help lists every name, in the SDK's order. */
    ArgandJsonWriter *writer;
    OK(argand_json_writer_create(NULL, 0, &writer));
    OK(argand_scene_help(scene, writer));
    const ArgandByteView help = argand_json_writer_view(writer);
    char *text = malloc(help.count + 1);
    memcpy(text, help.data, help.count);
    text[help.count] = 0;
    const char *choices = strstr(text, "\"glass-dissolve\",\"elastic-pop\"");
    CHECK(choices != NULL);
    for (size_t i = 0; choices && i < argand_window_transition_count(); ++i) {
        ArgandWindowTransitionInfo info;
        OK(argand_window_transition_info(i, &info));
        const size_t n = strlen(info.name);
        CHECK(choices[0] == '"' && !strncmp(choices + 1, info.name, n) && choices[n + 1] == '"');
        choices += n + 2 + (choices[n + 2] == ',');
    }
    free(text);
    argand_json_writer_destroy(writer);
    argand_scene_destroy(scene);
    printf("window transition: the scene field draws the C call's frames (%zu of %zu, %zu cases, each option shown), refuses bad input, "
           "and help lists all 43 names in order\n", frames, count * steps, count);
}
#undef S

/* The polygon's points: 64 at the stock limit, one more refused; raised, a triangle traced by 200 points along its
 * edges draws as the same triangle of 3, and one past the raised limit is refused. */
static void polygon_points(void)
{
    static ArgandPoint traced[201];
    const ArgandPoint corners[3] = {{.5, 0}, {1, 1}, {0, 1}};
    for (size_t i = 0; i < 201; ++i) {
        const size_t edge = i * 3 / 201, first = edge * 67;
        const double t = (double)(i - first) / 67;
        const ArgandPoint a = corners[edge], b = corners[(edge + 1) % 3];
        traced[i] = (ArgandPoint){a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t};
    }
    ArgandWindowTransitionOptions o = texel_window();
    o.shape = ARGAND_SHAPE_POLYGON;
    o.polygon = traced;
    o.polygon_count = 64;
    CHECK(made("glass-dissolve", &o) == ARGAND_RESULT_OK);
    o.polygon_count = 65;
    CHECK(made("glass-dissolve", &o) == ARGAND_RESULT_OUT_OF_RANGE);
    o.max_polygon_points = 65;
    CHECK(made("glass-dissolve", &o) == ARGAND_RESULT_OK);
    o.max_polygon_points = 200;
    o.polygon_count = 201;
    CHECK(made("glass-dissolve", &o) == ARGAND_RESULT_OUT_OF_RANGE);
    o.polygon_count = 200;
    ArgandWindowTransitionOptions three = texel_window();
    three.shape = ARGAND_SHAPE_POLYGON;
    three.polygon = corners;
    three.polygon_count = 3;
    const ArgandWindowTransitionOptions plain = texel_window();
    CHECK(changes("glass-dissolve", plain, o, 1) > 0);
    const size_t apart = changes("glass-dissolve", three, o, 1);
    if (apart) fprintf(stderr, "200 points along the triangle draw %zu cells unlike its 3 corners\n", apart);
    CHECK(apart == 0);
}

int main(void)
{
    polygon_points();
    enumeration();
    runs();
    parameters();
    settling();
    hooks();
    refusals();
    scene_field();
    if (failures) fprintf(stderr, "%d failures\n", failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
