/* Stock weathers, surface fields and electrical arcs (<argand/weather.h>):
 * names resolve; every weather changes cells during its run and ends in its
 * documented final state; every parameter a weather lists changes its
 * frames, and out-of-range or unlisted parameters are refused; the stages
 * are replaceable (wrapped draws, the simulation's emitter and deposits, the
 * settled ink, the inks); surface fields paint, blend and refuse bad
 * records; arcs grow and fade; and the layer-view op's weather and
 * surfaceField items draw the same frames as the C calls. */
#include <argand/layer_view.h>
#include <argand/scene.h>
#include <argand/scene_spatial.h>
#include <argand/surface.h>
#include <argand/weather.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

#define CHECK(condition) do { if (!(condition)) { ++failures; fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); } } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)

static const ArgandCellSize study = {100, 40};
static const ArgandMountOptions plain = {.enabled = true, .focusable = false, .hit_testable = false};
static const ArgandRgba ink = {0x11, 0x10, 0x18, 255};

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

/* A layer view of draws and paints at the root, published at a time. */
static ArgandFrame *layer_frame(const ArgandLayerViewDraw *draws, size_t draw_count, const ArgandLayerViewPaint *paints, size_t paint_count,
                                ArgandTimeUs time, ArgandCellSize size)
{
    ArgandTree *tree;
    ArgandNodeId node;
    ArgandFrame *out = NULL;
    if (argand_tree_create(NULL, &tree)) return NULL;
    const ArgandLayerViewOptions o = {.raster = {.sampling = ARGAND_GLYPHS_HYBRID}, .background = ink, .draws = draws, .draw_count = draw_count,
                                      .paints = paints, .paint_count = paint_count};
    ArgandResult r = argand_layer_view_mount(tree, (ArgandNodeId){0}, plain, &o, &node);
    if (!r) r = argand_tree_tick(tree, time, ARGAND_MOTION_FULL);
    if (!r) r = argand_tree_publish(tree, size);
    if (!r) {
        ArgandSurfaceView root;
        const ArgandSurfaceLayer copy = {.source = argand_tree_frame(tree), .region = {{0, 0}, size}, .opacity = 1};
        if (argand_frame_create(NULL, size, &out) || argand_surface_root(out, &root) || argand_surface_compose(&root, &copy, 1)) {
            argand_frame_destroy(out);
            out = NULL;
        }
    } else fprintf(stderr, "layer view failed %d\n", (int)r);
    argand_tree_destroy(tree);
    return out;
}

/* A weather drawn and painted by a layer view. */
static ArgandFrame *weather_frame(ArgandWeather *w, ArgandTimeUs time)
{
    ArgandLayerViewDraw d;
    ArgandLayerViewPaint p;
    if (!w || argand_weather_layer(w, &d, &p)) return NULL;
    return layer_frame(&d, 1, &p, 1, time, study);
}

static ArgandFrame *named_frame(const char *name, const ArgandWeatherOptions *o, ArgandTimeUs time)
{
    ArgandWeather *w;
    if (argand_weather_create(NULL, name, o, &w)) return NULL;
    ArgandFrame *f = weather_frame(w, time);
    argand_weather_destroy(w);
    return f;
}

static ArgandFrame *blank;

/* ---- names, runs and final states ---- */

static void names(void)
{
    CHECK(argand_weather_count() == 28);
    size_t painted = 0, stepped = 0, index;
    for (size_t i = 0; i < argand_weather_count(); ++i) {
        ArgandWeatherInfo info;
        OK(argand_weather_info(i, &info));
        CHECK(info.name && info.description && strlen(info.description) > 10 && info.duration_ms > 0);
        CHECK(argand_weather_find(info.name, &index) == ARGAND_RESULT_OK && index == i);
        CHECK((info.parameters & (ARGAND_WEATHER_SET_CAMERA | ARGAND_WEATHER_SET_VIEWPORT | ARGAND_WEATHER_SET_REPEAT | ARGAND_WEATHER_SET_INKS)) == 0);
        painted += info.kind == ARGAND_WEATHER_PAINTED;
        stepped += info.kind == ARGAND_WEATHER_STEPPED;
    }
    CHECK(painted == 26 && stepped == 2);
    CHECK(argand_weather_find("no-such", &index) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_weather_find(NULL, &index) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_weather_info(28, &(ArgandWeatherInfo){0}) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_surface_field_count() == 4);
    for (size_t i = 0; i < 4; ++i) {
        ArgandNameInfo info;
        OK(argand_surface_field_info(i, &info));
        CHECK(argand_surface_field_find(info.name, &index) == ARGAND_RESULT_OK && index == i && strlen(info.description) > 10);
    }
    CHECK(argand_surface_field_find("no-such", &index) == ARGAND_RESULT_INVALID_ARGUMENT);
}

static void runs(void)
{
    size_t running = 0, ended = 0;
    for (size_t i = 0; i < argand_weather_count(); ++i) {
        ArgandWeatherInfo info;
        OK(argand_weather_info(i, &info));
        /* A painted weather draws through its event and nothing after it. */
        const ArgandTimeUs during[] = {300000, 900000}, after = (ArgandTimeUs)(info.duration_ms * 1000) + 1000000;
        size_t shown = 0;
        for (size_t t = 0; t < 2; ++t) {
            ArgandFrame *f = named_frame(info.name, NULL, during[t]);
            const size_t n = differ(f, blank);
            shown += n > 0 && n != SIZE_MAX;
            argand_frame_destroy(f);
        }
        if (shown == 2) ++running;
        else fprintf(stderr, "%s: drew in %zu of 2 frames of its run\n", info.name, shown);
        if (info.kind == ARGAND_WEATHER_PAINTED) {
            ArgandFrame *f = named_frame(info.name, NULL, after);
            const size_t n = differ(f, blank);
            if (n == 0) ++ended;
            else fprintf(stderr, "%s: %zu cells after its event\n", info.name, n);
            argand_frame_destroy(f);
        } else {
            /* In stock, rain splashes out and snow melts before it lands: nothing is left. */
            ArgandFrame *a = named_frame(info.name, NULL, 30000000), *b = named_frame(info.name, NULL, 40000000);
            const size_t n = differ(a, blank);
            if (n == 0 && differ(a, b) == 0) ++ended;
            else fprintf(stderr, "%s: final state %zu cells, %zu changing\n", info.name, n, differ(a, b));
            argand_frame_destroy(a);
            argand_frame_destroy(b);
        }
    }
    CHECK(running == 28 && ended == 28);
    printf("weather: all %zu weathers draw during their run and %zu end in their final state\n", running, ended);
}

/* ---- parameters ---- */

static ArgandResult red_ink(void *user, uint64_t particle, ArgandTimeUs now, ArgandRgba *out)
{
    (void)particle; (void)now;
    ++*(int *)user;
    *out = (ArgandRgba){255, 0, 0, 255};
    return ARGAND_RESULT_OK;
}

static int settled;

/* A value of one parameter other than the stock, and the time it shows at. */
static ArgandTimeUs vary(uint32_t bit, const ArgandWeatherInfo *info, ArgandWeatherOptions *o)
{
    o->set |= bit;
    /* Lifetimes long enough for snow to land, for the floor's parameters. */
    o->lifetime_min_ms = 20000;
    o->lifetime_max_ms = 30000;
    switch (bit) {
    case ARGAND_WEATHER_SET_SEED: o->seed = 7; break;
    case ARGAND_WEATHER_SET_EMITTER: o->emitter = (ArgandVec3){info->emitter.x + 2, info->emitter.y + 1, info->emitter.z}; break;
    case ARGAND_WEATHER_SET_ORIENTATION: o->orientation = (ArgandVec3){30, 10, 0}; break;
    case ARGAND_WEATHER_SET_DURATION: o->duration_ms = 800; break;
    case ARGAND_WEATHER_SET_SPEED: o->speed = 30; break;
    case ARGAND_WEATHER_SET_INTENSITY: o->intensity = .3; break;
    case ARGAND_WEATHER_SET_WIDTH: o->width = 4; break;
    case ARGAND_WEATHER_SET_GRAVITY: o->gravity = -20; break;
    case ARGAND_WEATHER_SET_SCALE: o->scale = 1.5; break;
    case ARGAND_WEATHER_SET_OPACITY: o->opacity = .3; break;
    case ARGAND_WEATHER_SET_STRENGTH: o->strength = .4; break;
    case ARGAND_WEATHER_SET_COUNT: o->count = 7; break;
    case ARGAND_WEATHER_SET_RINGS: o->rings = 1; return 1500000;
    case ARGAND_WEATHER_SET_LIFETIME: o->lifetime_min_ms = 500; o->lifetime_max_ms = 900; return 1200000;
    case ARGAND_WEATHER_SET_RUNNING: o->running_ms = 500; return 1200000;
    case ARGAND_WEATHER_SET_VELOCITY: o->velocity = (ArgandVec3){3, -10, 2}; return 1200000;
    case ARGAND_WEATHER_SET_DRAG: o->drag = 5; return 1200000;
    /* The floor's deposits show as tiles past the limit; re-emission and the
     * settled ink act on tiles. */
    case ARGAND_WEATHER_SET_DEPOSITS: o->set |= ARGAND_WEATHER_SET_LIFETIME; o->deposits = 2; return 14000000;
    case ARGAND_WEATHER_SET_REEMIT:
        o->set |= ARGAND_WEATHER_SET_DEPOSITS | ARGAND_WEATHER_SET_LIFETIME;
        o->deposits = 2;
        o->reemit = (ArgandWeatherReemit){.at_us = 13000000, .tile = 0, .count = 1, .velocity = {0, 4, 0}};
        return 14000000;
    case ARGAND_WEATHER_SET_SETTLE_INK:
        o->set |= ARGAND_WEATHER_SET_DEPOSITS | ARGAND_WEATHER_SET_LIFETIME;
        o->deposits = 2;
        o->settle_ink = red_ink;
        o->settle_user = &settled;
        return 14000000;
    default: break;
    }
    return info->kind == ARGAND_WEATHER_STEPPED ? 1200000 : 500000;
}

static void parameters(void)
{
    size_t cases = 0, shown = 0;
    for (size_t i = 0; i < argand_weather_count(); ++i) {
        ArgandWeatherInfo info;
        OK(argand_weather_info(i, &info));
        if (!strcmp(info.name, "silver-squall")) {
            /* Rain never settles: a re-emission finds no tile. */
            ArgandWeather *w;
            const ArgandWeatherOptions o = {.set = ARGAND_WEATHER_SET_REEMIT, .reemit = {.at_us = 1000000, .tile = 0, .count = 1}};
            OK(argand_weather_create(NULL, info.name, &o, &w));
            ArgandLayerRaster *raster;
            OK(argand_layer_raster_create(NULL, &(ArgandLayerRasterOptions){.cells = study}, &raster));
            CHECK(argand_weather_draw(w, raster, &(ArgandLayerViewFrame){.cells = study, .now = 2000000}) == ARGAND_RESULT_OUT_OF_RANGE);
            argand_layer_raster_destroy(raster);
            argand_weather_destroy(w);
        }
        for (uint32_t bit = 1; bit < (1u << 20); bit <<= 1) {
            if (!(info.parameters & bit) || (bit == ARGAND_WEATHER_SET_REEMIT && !strcmp(info.name, "silver-squall"))) continue;
            ArgandWeatherOptions o = {0};
            const ArgandTimeUs time = vary(bit, &info, &o);
            /* Against the stock, or with the companion deposits limit alone. */
            ArgandWeatherOptions base = {0};
            if (bit == ARGAND_WEATHER_SET_DEPOSITS) base = (ArgandWeatherOptions){.set = ARGAND_WEATHER_SET_LIFETIME, .lifetime_min_ms = 20000, .lifetime_max_ms = 30000};
            if (bit == ARGAND_WEATHER_SET_REEMIT || bit == ARGAND_WEATHER_SET_SETTLE_INK)
                base = (ArgandWeatherOptions){.set = ARGAND_WEATHER_SET_DEPOSITS | ARGAND_WEATHER_SET_LIFETIME, .deposits = 2, .lifetime_min_ms = 20000,
                                              .lifetime_max_ms = 30000};
            ArgandFrame *a = named_frame(info.name, &base, time), *b = named_frame(info.name, &o, time);
            const size_t n = differ(a, b);
            ++cases;
            if (n > 0 && n != SIZE_MAX) ++shown;
            else fprintf(stderr, "%s: parameter bit %#x changes %zu cells\n", info.name, bit, n);
            argand_frame_destroy(a);
            argand_frame_destroy(b);
        }
    }
    CHECK(shown == cases && settled > 0);
    /* Refusals: out of range, not finite, unlisted, unknown bits, NULLs. */
    size_t refused = 0, tried = 0;
#define REFUSED(name, assign) do { ArgandWeatherOptions o = {0}; assign; ArgandWeather *w = (ArgandWeather *)&o; ++tried; \
        if (argand_weather_create(NULL, name, &o, &w) == ARGAND_RESULT_INVALID_ARGUMENT && w == NULL) ++refused; \
        else fprintf(stderr, "accepted %s %s\n", name, #assign); } while (0)
    REFUSED("hearth-spray", (o.set = ARGAND_WEATHER_SET_DURATION, o.duration_ms = 0));
    REFUSED("hearth-spray", (o.set = ARGAND_WEATHER_SET_DURATION, o.duration_ms = NAN));
    REFUSED("hearth-spray", (o.set = ARGAND_WEATHER_SET_SPEED, o.speed = 1001));
    REFUSED("hearth-spray", (o.set = ARGAND_WEATHER_SET_INTENSITY, o.intensity = -1));
    REFUSED("hearth-spray", (o.set = ARGAND_WEATHER_SET_COUNT, o.count = 0));
    REFUSED("hearth-spray", (o.set = ARGAND_WEATHER_SET_COUNT, o.count = 4097));
    REFUSED("hearth-spray", (o.set = ARGAND_WEATHER_SET_EMITTER, o.emitter.x = INFINITY));
    REFUSED("hearth-spray", (o.set = ARGAND_WEATHER_SET_WIDTH, o.width = 2));
    REFUSED("corona-flare", (o.set = ARGAND_WEATHER_SET_SEED, o.seed = 3));
    REFUSED("corona-flare", (o.set = ARGAND_WEATHER_SET_WIDTH, o.width = .01));
    REFUSED("pearl-bloom", (o.set = ARGAND_WEATHER_SET_RINGS, o.rings = 17));
    REFUSED("pearl-bloom", (o.set = ARGAND_WEATHER_SET_OPACITY, o.opacity = 1.5));
    REFUSED("pressure-shell", (o.set = ARGAND_WEATHER_SET_SCALE, o.scale = 0));
    REFUSED("starburst", (o.set = ARGAND_WEATHER_SET_GRAVITY, o.gravity = 2000));
    REFUSED("snowglobe", (o.set = ARGAND_WEATHER_SET_LIFETIME, o.lifetime_min_ms = 900, o.lifetime_max_ms = 500));
    REFUSED("snowglobe", (o.set = ARGAND_WEATHER_SET_DRAG, o.drag = -1));
    REFUSED("snowglobe", (o.set = ARGAND_WEATHER_SET_DEPOSITS, o.deposits = 0));
    REFUSED("snowglobe", (o.set = ARGAND_WEATHER_SET_REEMIT, o.reemit.at_us = 0, o.reemit.count = 1));
    REFUSED("snowglobe", (o.set = ARGAND_WEATHER_SET_SETTLE_INK));
    REFUSED("snowglobe", (o.set = ARGAND_WEATHER_SET_DURATION, o.duration_ms = 500));
    REFUSED("silver-squall", (o.set = ARGAND_WEATHER_SET_DEPOSITS, o.deposits = 5));
    REFUSED("rain-threads", (o.set = ARGAND_WEATHER_SET_CAMERA, o.camera = argand_weather_camera_default(), o.camera.fov_degrees = 180));
    REFUSED("rain-threads", (o.set = ARGAND_WEATHER_SET_CAMERA, o.camera = argand_weather_camera_default(), o.camera.far_depth = .1));
    REFUSED("rain-threads", (o.set = ARGAND_WEATHER_SET_CAMERA, o.camera = argand_weather_camera_default(), o.camera.orthographic = true));
    REFUSED("rain-threads", (o.set = ARGAND_WEATHER_SET_VIEWPORT, o.viewport_rows = -1));
    REFUSED("rain-threads", (o.set = ARGAND_WEATHER_SET_REPEAT, o.repeat_us = 0));
    REFUSED("rain-threads", (o.set = ARGAND_WEATHER_SET_INKS));
    REFUSED("rain-threads", (o.set = 1u << 30));
    REFUSED("no-such", (void)0);
#undef REFUSED
    CHECK(refused == tried);
    ArgandWeather *w = NULL;
    CHECK(argand_weather_create(NULL, NULL, NULL, &w) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_weather_create(NULL, "snowglobe", NULL, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    printf("weather: %zu of %zu listed parameters change frames; %zu of %zu bad options refused\n", shown, cases, refused, tried);
}

/* ---- replaceable stages ---- */

typedef struct Wrapped { ArgandWeather *weather; int calls; } Wrapped;
static ArgandResult wrapped_paint(void *user, ArgandCellLayer *cells, const ArgandLayerViewFrame *frame)
{
    Wrapped *w = user;
    ++w->calls;
    return argand_weather_paint(w->weather, cells, frame);
}

static void stages(void)
{
    /* A wrapped paint draws the same frame. */
    ArgandWeather *w;
    OK(argand_weather_create(NULL, "chrysanthemum", NULL, &w));
    Wrapped wrap = {w, 0};
    const ArgandLayerViewPaint paint = {.paint = wrapped_paint, .user = &wrap};
    ArgandFrame *a = weather_frame(w, 600000), *b = layer_frame(NULL, 0, &paint, 1, 600000, study);
    CHECK(differ(a, b) == 0 && wrap.calls > 0);
    argand_frame_destroy(b);
    /* Replaced inks change the frame. */
    static ArgandRgba red[360];
    for (int h = 0; h < 360; ++h) red[h] = (ArgandRgba){255, 40, 40, 255};
    b = named_frame("chrysanthemum", &(ArgandWeatherOptions){.set = ARGAND_WEATHER_SET_INKS, .inks = red}, 600000);
    CHECK(differ(a, b) > 0 && differ(a, b) != SIZE_MAX);
    argand_frame_destroy(b);
    /* The clock repeats; the camera moves. */
    ArgandWeather *r;
    OK(argand_weather_create(NULL, "chrysanthemum", &(ArgandWeatherOptions){.set = ARGAND_WEATHER_SET_REPEAT, .repeat_us = 1000000}, &r));
    b = weather_frame(r, 1600000);
    CHECK(differ(a, b) == 0);
    argand_frame_destroy(b);
    ArgandWeatherCamera moved = argand_weather_camera_default();
    moved.pose.yaw = -20;
    OK(argand_weather_set_camera(r, &moved, -1));
    b = weather_frame(r, 600000);
    CHECK(differ(a, b) > 0 && differ(a, b) != SIZE_MAX);
    moved.fov_degrees = 0;
    CHECK(argand_weather_set_camera(r, &moved, -1) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_frame_destroy(b);
    argand_frame_destroy(a);
    argand_weather_destroy(r);
    /* The view's camera and projection. */
    ArgandWeatherView view;
    OK(argand_weather_view(w, &(ArgandLayerViewFrame){.cells = study, .now = 5}, &view));
    CHECK(view.viewport_rows == 36 && view.now == 5 && view.camera.fov_degrees == 67);
    bool visible;
    ArgandVec3 p;
    OK(argand_weather_view_project(&view, ARGAND_WEATHER_TRIG_TABLE, (ArgandVec3){-6, 17, 0}, &visible, &p));
    CHECK(visible && p.x > 0 && p.x < 200 && p.y > 0 && p.y < 144);
    OK(argand_weather_view_project(&view, ARGAND_WEATHER_TRIG_TABLE, (ArgandVec3){24, 16, 100}, &visible, &p));
    CHECK(!visible);
    ArgandLayerCamera camera;
    OK(argand_weather_view_camera(&view, &camera));
    CHECK(camera.center.x == 100 && camera.center.y == 72 && camera.near_plane == .15);
    view.camera.near_depth = 0;
    CHECK(argand_weather_view_camera(&view, &camera) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_weather_destroy(w);
    /* A stepped weather's simulation, read and drawn by the caller. */
    OK(argand_weather_create(NULL, "snowglobe", &(ArgandWeatherOptions){.set = ARGAND_WEATHER_SET_DEPOSITS | ARGAND_WEATHER_SET_LIFETIME, .deposits = 2,
                                                                        .lifetime_min_ms = 20000, .lifetime_max_ms = 30000}, &w));
    const ArgandLayerViewFrame at = {.cells = study, .now = 14000000};
    CHECK(argand_weather_emitter(w) == NULL && argand_weather_deposits(w) == NULL);
    OK(argand_weather_simulate(w, &at));
    size_t live = 0, slots = 0, tiles = 0;
    OK(argand_particle_emitter_states(argand_weather_emitter(w), NULL, 0, &live));
    OK(argand_deposits_capacity(argand_weather_deposits(w), &slots, &tiles));
    CHECK(slots == 2 && tiles == 128 && live <= 40);
    bool used = false;
    ArgandDepositTile tile;
    OK(argand_deposits_tile(argand_weather_deposits(w), 0, &used, &tile));
    CHECK(used && tile.count > 0);
    ArgandLayerRaster *raster;
    OK(argand_layer_raster_create(NULL, &(ArgandLayerRasterOptions){.cells = study}, &raster));
    OK(argand_weather_draw_tiles(w, raster, &at));
    argand_layer_raster_destroy(raster);
    ArgandWeather *painted;
    OK(argand_weather_create(NULL, "pinfire", NULL, &painted));
    CHECK(argand_weather_simulate(painted, &at) == ARGAND_RESULT_WRONG_PHASE);
    argand_weather_destroy(painted);
    argand_weather_destroy(w);
    printf("weather: wrapped stages, inks, the repeating clock, the camera, the view and the stepped simulation\n");
}

/* ---- surface fields ---- */

static size_t layer_changed(const ArgandCellLayer *a, ArgandCellSize size, ArgandDrawnCell blank_cell)
{
    size_t n = 0;
    for (int32_t y = 0; y < (int32_t)size.rows; ++y)
        for (int32_t x = 0; x < (int32_t)size.columns; ++x) {
            ArgandDrawnCell c;
            if (argand_cell_layer_get(a, (ArgandCellPoint){x, y}, &c) || memcmp(&c, &blank_cell, sizeof c)) ++n;
        }
    return n;
}

static size_t painted_cells(const ArgandSurfaceField *f, ArgandTimeUs now)
{
    ArgandCellLayer *layer;
    if (argand_cell_layer_create(NULL, study, &layer)) return SIZE_MAX;
    ArgandDrawnCell before;
    memset(&before, 0, sizeof before);
    argand_cell_layer_get(layer, (ArgandCellPoint){0, 0}, &before);
    const ArgandResult r = argand_surface_field_paint(f, now, layer);
    const size_t n = r ? SIZE_MAX : layer_changed(layer, study, before);
    argand_cell_layer_destroy(layer);
    return n;
}

static size_t blended_samples(const ArgandSurfaceField *f, ArgandTimeUs now)
{
    ArgandLayerRaster *raster;
    if (argand_layer_raster_create(NULL, &(ArgandLayerRasterOptions){.cells = study}, &raster) || argand_layer_raster_clear(raster, ink)) return SIZE_MAX;
    const ArgandResult r = argand_surface_field_blend(f, now, raster);
    const ArgandCellSize samples = argand_layer_raster_samples(raster);
    size_t n = 0;
    for (int32_t y = 0; !r && y < (int32_t)samples.rows; ++y)
        for (int32_t x = 0; x < (int32_t)samples.columns; ++x) {
            ArgandRgba under;
            if (argand_layer_raster_background_at(raster, (ArgandCellPoint){x, y}, &under) || memcmp(&under, &ink, sizeof ink)) ++n;
        }
    argand_layer_raster_destroy(raster);
    return r ? SIZE_MAX : n;
}

/* A continuous field stays as long as its screen: its colours turn once in
 * 72/7 s and come back after hours, days and ten years. */
static void continuous_field(void)
{
    static const uint64_t hours[] = {1, 24, 9600, 87600};
    ArgandSurfaceField f;
    OK(argand_surface_field_stock("silk-tide", ARGAND_SURFACE_FIELD_BAND, &f));
    f.continuous = true;
    f.speed = 0;
    f.x = 50;
    f.y = 20;
    ArgandLayerRaster *raster[2];
    for (int i = 0; i < 2; ++i) OK(argand_layer_raster_create(NULL, &(ArgandLayerRasterOptions){.cells = study}, &raster[i]));
    const ArgandCellSize samples = argand_layer_raster_samples(raster[0]);
    size_t drawn = 0, off = 0;
    for (size_t k = 0; k < sizeof hours / sizeof *hours; ++k) {
        for (int i = 0; i < 2; ++i) {
            OK(argand_layer_raster_clear(raster[i], ink));
            OK(argand_surface_field_blend(&f, 10000000 + (i ? hours[k] * 3600000000u : 0), raster[i]));
        }
        for (int32_t y = 0; y < (int32_t)samples.rows; ++y)
            for (int32_t x = 0; x < (int32_t)samples.columns; ++x) {
                ArgandRgba a, b;
                OK(argand_layer_raster_background_at(raster[0], (ArgandCellPoint){x, y}, &a));
                OK(argand_layer_raster_background_at(raster[1], (ArgandCellPoint){x, y}, &b));
                drawn += memcmp(&a, &ink, sizeof a) != 0;
                off += abs(a.red - b.red) > 1 || abs(a.green - b.green) > 1 || abs(a.blue - b.blue) > 1;
            }
    }
    CHECK(drawn > 400 && !off);
    for (int i = 0; i < 2; ++i) argand_layer_raster_destroy(raster[i]);
}

static void fields(void)
{
    static const char *const names[] = {"silk-tide", "satin-rings", "opal-fronts", "interference-tide"};
    ArgandSurfaceField f;
    OK(argand_surface_field_stock("silk-tide", ARGAND_SURFACE_FIELD_PAINT, &f));
    CHECK(f.paint && f.optics == 1 && f.width == 1.5 && f.speed == 9 && f.strength == 1 && f.life_us == 3600000 && f.seed == 1);
    OK(argand_surface_field_stock("opal-fronts", ARGAND_SURFACE_FIELD_BAND, &f));
    CHECK(!f.paint && f.optics == 0 && f.algorithm == 2 && f.width == 1.4 && f.falloff == 2 && f.frequency == 100);
    CHECK(argand_surface_field_stock("no-such", ARGAND_SURFACE_FIELD_BAND, &f) == ARGAND_RESULT_INVALID_ARGUMENT);
    size_t ok = 0, cases = 0;
    for (size_t i = 0; i < 4; ++i)
        for (int mode = 0; mode < 3; ++mode) {
            OK(argand_surface_field_stock(names[i], (ArgandSurfaceFieldMode)mode, &f));
            f.x = 50;
            f.y = 20;
            const ArgandTimeUs end = f.life_us + 1;
            const bool paint = mode == ARGAND_SURFACE_FIELD_PAINT;
            const size_t during = paint ? painted_cells(&f, 600000) : blended_samples(&f, 600000);
            const size_t after = paint ? painted_cells(&f, end) : blended_samples(&f, end);
            const size_t other = paint ? blended_samples(&f, 600000) : painted_cells(&f, 600000);
            ++cases;
            if (during > 0 && during != SIZE_MAX && after == 0 && other == 0) ++ok;
            else fprintf(stderr, "field %s mode %d: %zu during, %zu after, %zu in the other stage\n", names[i], mode, during, after, other);
        }
    CHECK(ok == cases);
    /* Members change what is drawn. */
    size_t changed = 0, tried = 0;
#define CHANGES(name, mode, assign) do { ArgandSurfaceField a, b; argand_surface_field_stock(name, mode, &a); a.x = 50; a.y = 20; b = a; assign; \
        const bool p = (mode) == ARGAND_SURFACE_FIELD_PAINT; ++tried; \
        ArgandLayerRaster *ra, *rb; ArgandCellLayer *la, *lb; size_t n = 0; \
        if (p) { argand_cell_layer_create(NULL, study, &la); argand_cell_layer_create(NULL, study, &lb); \
                 argand_surface_field_paint(&a, 900000, la); argand_surface_field_paint(&b, 900000, lb); \
                 for (int32_t y = 0; y < (int32_t)study.rows; ++y) for (int32_t x = 0; x < (int32_t)study.columns; ++x) { \
                     ArgandDrawnCell ca, cb; argand_cell_layer_get(la, (ArgandCellPoint){x, y}, &ca); argand_cell_layer_get(lb, (ArgandCellPoint){x, y}, &cb); \
                     n += memcmp(&ca, &cb, sizeof ca) != 0; } \
                 argand_cell_layer_destroy(la); argand_cell_layer_destroy(lb); } \
        else { argand_layer_raster_create(NULL, &(ArgandLayerRasterOptions){.cells = study}, &ra); argand_layer_raster_create(NULL, &(ArgandLayerRasterOptions){.cells = study}, &rb); \
               argand_layer_raster_clear(ra, ink); argand_layer_raster_clear(rb, ink); argand_surface_field_blend(&a, 900000, ra); argand_surface_field_blend(&b, 900000, rb); \
               const ArgandCellSize s = argand_layer_raster_samples(ra); \
               for (int32_t y = 0; y < (int32_t)s.rows; ++y) for (int32_t x = 0; x < (int32_t)s.columns; ++x) { \
                   ArgandRgba ca, cb; argand_layer_raster_background_at(ra, (ArgandCellPoint){x, y}, &ca); argand_layer_raster_background_at(rb, (ArgandCellPoint){x, y}, &cb); \
                   n += memcmp(&ca, &cb, sizeof ca) != 0; } \
               argand_layer_raster_destroy(ra); argand_layer_raster_destroy(rb); } \
        if (n) ++changed; else fprintf(stderr, "field %s: %s changes nothing\n", name, #assign); } while (0)
    CHANGES("silk-tide", ARGAND_SURFACE_FIELD_PAINT, b.width = 3);
    CHANGES("silk-tide", ARGAND_SURFACE_FIELD_PAINT, b.rings = 1);
    CHANGES("satin-rings", ARGAND_SURFACE_FIELD_PAINT, b.seed = 9);
    CHANGES("opal-fronts", ARGAND_SURFACE_FIELD_PAINT, b.speed = 20);
    CHANGES("interference-tide", ARGAND_SURFACE_FIELD_PAINT, b.strength = .3);
    CHANGES("silk-tide", ARGAND_SURFACE_FIELD_BAND, b.frequency = 300);
    CHANGES("silk-tide", ARGAND_SURFACE_FIELD_BAND, b.interference = .5);
    CHANGES("satin-rings", ARGAND_SURFACE_FIELD_BAND, b.falloff = 4);
    CHANGES("opal-fronts", ARGAND_SURFACE_FIELD_BAND, b.rings = 3);
    CHANGES("interference-tide", ARGAND_SURFACE_FIELD_BAND, (b.vx = 20, b.vy = -5));
    CHANGES("silk-tide", ARGAND_SURFACE_FIELD_BAND, (b.surface = true, b.surface_x = 50, b.surface_y = 0, b.surface_width = 50, b.surface_height = 40));
    CHANGES("satin-rings", ARGAND_SURFACE_FIELD_OPTICS, b.phase = 120);
    CHANGES("opal-fronts", ARGAND_SURFACE_FIELD_OPTICS, b.speed = 20);
    CHANGES("silk-tide", ARGAND_SURFACE_FIELD_OPTICS, b.continuous = true);
#undef CHANGES
    CHECK(changed == tried);
    size_t refused = 0, bad = 0;
#define REFUSED(assign) do { ArgandSurfaceField g; argand_surface_field_stock("silk-tide", ARGAND_SURFACE_FIELD_PAINT, &g); assign; ++bad; bool l; \
        refused += argand_surface_field_live(&g, 0, &l) == ARGAND_RESULT_INVALID_ARGUMENT && painted_cells(&g, 0) == SIZE_MAX; } while (0)
    REFUSED(g.algorithm = 4);
    REFUSED(g.optics = 5);
    REFUSED(g.optics = 0);
    REFUSED(g.falloff = 9);
    REFUSED(g.rings = 17);
    REFUSED(g.width = 0);
    REFUSED(g.strength = 2);
    REFUSED(g.x = NAN);
    REFUSED(g.vx = 101);
    REFUSED((g.surface = true, g.surface_width = 0, g.surface_height = 3));
#undef REFUSED
    CHECK(refused == bad);
    printf("weather: 4 surface fields paint and blend in %zu of %zu modes and stop after their life; %zu of %zu members change them; "
           "%zu of %zu bad records refused\n", ok, cases, changed, tried, refused, bad);
}

/* ---- electrical arcs ---- */

/* An allocator that counts what it hands out and takes back. */
typedef struct Counted { size_t allocations, live; } Counted;
static void *counted_allocate(void *context, size_t bytes, size_t alignment)
{
    (void)alignment;   /* malloc's alignment suits every record the library allocates. */
    Counted *c = context;
    void *p = malloc(bytes ? bytes : 1);
    if (!p) return NULL;
    c->allocations++;
    c->live++;
    return p;
}
static void counted_release(void *context, void *address, size_t bytes, size_t alignment)
{
    (void)bytes; (void)alignment;
    ((Counted *)context)->live--;
    free(address);
}

/* Cells with a glyph other than a space. */
static size_t marked(const ArgandLayerRaster *raster)
{
    size_t n = 0;
    for (int32_t y = 0; y < (int32_t)study.rows; ++y)
        for (int32_t x = 0; x < (int32_t)study.columns; ++x) {
            ArgandSampledCell c;
            argand_layer_raster_cell(raster, (ArgandCellPoint){x, y}, &c);
            n += c.glyph_size && c.glyph[0] != ' ';
        }
    return n;
}

static void arcs(void)
{
    static const ArgandWeatherArcPoint five[5] = {{{0, 14, 0}, -1}, {{4, 10, 2}, 0}, {{8, 7, 0}, 1}, {{3, 6, 5}, 1}, {{11, 3, 1}, 2}};
    ArgandWeatherArc a = {.id = 1, .count = 5, .points = five,
                          .speed = 20, .jitter = .4, .alpha = .8, .flicker = .15, .hold_us = 300000, .fade_us = 400000, .seed = 9,
                          .color = {0x71, 0xc2, 0xbc, 255}};
    ArgandWeatherView view = {.size = study, .viewport_rows = 36, .camera = argand_weather_camera_default()};
    size_t drawn[4];
    const ArgandTimeUs times[4] = {0, 300000, 1000000, 2000000};
    for (int t = 0; t < 4; ++t) {
        ArgandLayerRaster *raster;
        OK(argand_layer_raster_create(NULL, &(ArgandLayerRasterOptions){.cells = study}, &raster));
        OK(argand_layer_raster_clear(raster, ink));
        view.now = times[t];
        OK(argand_weather_arc_draw(&view, &a, raster));
        drawn[t] = 0;
        for (int32_t y = 0; y < (int32_t)study.rows; ++y)
            for (int32_t x = 0; x < (int32_t)study.columns; ++x) {
                ArgandSampledCell c;
                argand_layer_raster_cell(raster, (ArgandCellPoint){x, y}, &c);
                drawn[t] += c.glyph_size && c.glyph[0] != ' ';
            }
        argand_layer_raster_destroy(raster);
    }
    /* Nothing before the leader moves, a growing arc, then gone after hold and fade. */
    CHECK(drawn[0] == 0 && drawn[1] > 0 && drawn[2] > 0 && drawn[3] == 0);
    ArgandLayerRaster *raster;
    OK(argand_layer_raster_create(NULL, &(ArgandLayerRasterOptions){.cells = study}, &raster));
    ArgandWeatherArcPoint edited[5];
    ArgandWeatherArc b = a;
    b.points = edited;
    memcpy(edited, five, sizeof edited);
    edited[2].parent = 3;
    CHECK(argand_weather_arc_draw(&view, &b, raster) == ARGAND_RESULT_INVALID_ARGUMENT);
    b = a;
    b.speed = 0;
    CHECK(argand_weather_arc_draw(&view, &b, raster) == ARGAND_RESULT_INVALID_ARGUMENT);
    b.speed = a.speed;
    b.points = edited;
    memcpy(edited, five, sizeof edited);
    edited[1].position = edited[0].position;
    CHECK(argand_weather_arc_draw(&view, &b, raster) == ARGAND_RESULT_INVALID_ARGUMENT);
    b = a;
    b.points = NULL;   /* A count with no points. */
    CHECK(argand_weather_arc_draw(&view, &b, raster) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_layer_raster_destroy(raster);

    /* 200 points, more than the 32 the record once held and the 64 drawn without work storage: a chain along a
     * curve. Its work storage comes from the raster's allocator and goes back; five points take none. */
    enum { CHAIN = 200 };
    ArgandWeatherArcPoint *chain = calloc(CHAIN, sizeof *chain);
    CHECK(chain != NULL);
    for (int i = 0; chain && i < CHAIN; ++i)
        chain[i] = (ArgandWeatherArcPoint){{-14 + i * .14, 3 + 10 * sin(i * .03), 0}, i - 1};
    Counted counted = {0};
    const ArgandAllocator allocator = {&counted, counted_allocate, counted_release};
    ArgandWeatherArc long_arc = {.id = 2, .count = CHAIN, .points = chain, .speed = 20, .hold_us = 2000000, .alpha = 1, .seed = 3,
                                 .color = {0x71, 0xc2, 0xbc, 255}};
    size_t growing = 0, grown = 0;
    for (int t = 0; t < 2; ++t) {
        OK(argand_layer_raster_create(&allocator, &(ArgandLayerRasterOptions){.cells = study}, &raster));
        OK(argand_layer_raster_clear(raster, ink));
        const size_t before = counted.allocations, live = counted.live;
        view.now = t ? 1700000 : 400000;   /* The chain is about 31 units long: grown by 1.6 s at 20 a second. */
        OK(argand_weather_arc_draw(&view, &long_arc, raster));
        CHECK(counted.allocations == before + 1 && counted.live == live);
        if (t) {
            grown = marked(raster);
            a.start_us = 0;
            OK(argand_weather_arc_draw(&view, &a, raster));
            CHECK(counted.allocations == before + 1);
        } else growing = marked(raster);
        argand_layer_raster_destroy(raster);
    }
    CHECK(counted.live == 0 && growing > 0 && grown > growing);
    free(chain);
    printf("weather: an arc grows (%zu, %zu cells), is gone after its fade, 200 points grow (%zu, %zu cells) with work storage "
           "from the raster's allocator, and bad arcs are refused\n", drawn[1], drawn[2], growing, grown);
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

static size_t scene_differs(ArgandScene *scene, ArgandTimeUs time, const ArgandFrame *c)
{
    const ArgandFrame *view;
    if (!c || argand_scene_advance(scene, time, ARGAND_MOTION_FULL) || argand_scene_render(scene, study, &view)) return SIZE_MAX;
    return differ(view, c);
}

static void scene_fields(void)
{
    size_t frames = 0, expected = 0;
    const ArgandTimeUs times[] = {400000, 1300000};
    /* Every weather, stock, in both stages. */
    for (size_t i = 0; i < argand_weather_count(); ++i) {
        ArgandWeatherInfo info;
        OK(argand_weather_info(i, &info));
        char doc[512];
        snprintf(doc, sizeof doc, "{\"op\":\"layer-view\",\"id\":\"w\",\"background\":\"#111018\",\"raster\":{\"sampling\":\"hybrid\"},"
                                  "\"draws\":[{\"weather\":\"%s\"}],\"paints\":[{\"weather\":\"%s\"}]}", info.name, info.name);
        ArgandScene *scene = scene_of(doc);
        CHECK(scene != NULL);
        ArgandWeather *w;
        OK(argand_weather_create(NULL, info.name, NULL, &w));
        for (size_t t = 0; scene && t < 2; ++t) {
            ArgandFrame *c = weather_frame(w, times[t]);
            const size_t n = scene_differs(scene, times[t], c);
            if (n) { ++failures; fprintf(stderr, "scene weather %s at %lld: %zu cells differ\n", info.name, (long long)times[t], n); }
            frames += !n;
            argand_frame_destroy(c);
        }
        expected += 2;
        argand_weather_destroy(w);
        argand_scene_destroy(scene);
    }
    /* Options as fields. */
    static const struct { const char *name, *json; ArgandWeatherOptions c; } cases[] = {
        {"hearth-spray", "\"seed\":7,\"count\":20,\"durationMs\":2500,\"intensity\":0.5,\"speed\":20,\"gravity\":3",
         {.set = ARGAND_WEATHER_SET_SEED | ARGAND_WEATHER_SET_COUNT | ARGAND_WEATHER_SET_DURATION | ARGAND_WEATHER_SET_INTENSITY | ARGAND_WEATHER_SET_SPEED |
                 ARGAND_WEATHER_SET_GRAVITY, .seed = 7, .count = 20, .duration_ms = 2500, .intensity = .5, .speed = 20, .gravity = 3}},
        {"pressure-shell", "\"orientation\":[0,20,10],\"emitter\":[0,8,0],\"rings\":2,\"opacity\":0.9",
         {.set = ARGAND_WEATHER_SET_ORIENTATION | ARGAND_WEATHER_SET_EMITTER | ARGAND_WEATHER_SET_RINGS | ARGAND_WEATHER_SET_OPACITY,
          .orientation = {0, 20, 10}, .emitter = {0, 8, 0}, .rings = 2, .opacity = .9}},
        {"corona-flare", "\"camera\":{\"position\":[0,10,40],\"yaw\":0,\"pitch\":-5},\"viewportRows\":30,\"width\":3",
         {.set = ARGAND_WEATHER_SET_CAMERA | ARGAND_WEATHER_SET_VIEWPORT | ARGAND_WEATHER_SET_WIDTH,
          .camera = {.pose = {.position = {0, 10, 40}, .yaw = 0, .pitch = -5}, .fov_degrees = 67, .near_depth = .15, .far_depth = 500},
          .viewport_rows = 30, .width = 3}},
        {"snowglobe", "\"count\":60,\"lifetimeMinMs\":20000,\"lifetimeMaxMs\":30000,\"runningMs\":900,\"velocity\":[1,-2,0],\"drag\":1,"
                      "\"deposits\":2,\"reemit\":{\"atUs\":13000000,\"tile\":0,\"count\":1}",
         {.set = ARGAND_WEATHER_SET_COUNT | ARGAND_WEATHER_SET_LIFETIME | ARGAND_WEATHER_SET_RUNNING | ARGAND_WEATHER_SET_VELOCITY | ARGAND_WEATHER_SET_DRAG |
                 ARGAND_WEATHER_SET_DEPOSITS | ARGAND_WEATHER_SET_REEMIT, .count = 60, .lifetime_min_ms = 20000, .lifetime_max_ms = 30000,
          .running_ms = 900, .velocity = {1, -2, 0}, .drag = 1, .deposits = 2, .reemit = {.at_us = 13000000, .tile = 0, .count = 1}}},
        {"ejecta-shell", "\"repeatUs\":900000,\"scale\":1.2", {.set = ARGAND_WEATHER_SET_REPEAT | ARGAND_WEATHER_SET_SCALE, .repeat_us = 900000, .scale = 1.2}},
    };
    for (size_t k = 0; k < sizeof cases / sizeof *cases; ++k) {
        char doc[1024];
        snprintf(doc, sizeof doc, "{\"op\":\"layer-view\",\"id\":\"w\",\"background\":\"#111018\",\"raster\":{\"sampling\":\"hybrid\"},"
                                  "\"draws\":[{\"weather\":\"%s\",\"weatherOptions\":{%s}}],\"paints\":[{\"weather\":\"%s\",\"weatherOptions\":{%s}}]}",
                 cases[k].name, cases[k].json, cases[k].name, cases[k].json);
        ArgandScene *scene = scene_of(doc);
        CHECK(scene != NULL);
        ArgandWeather *w;
        OK(argand_weather_create(NULL, cases[k].name, &cases[k].c, &w));
        /* 14 s: after the snow's re-emission. */
        const ArgandTimeUs at[3] = {times[0], times[1], 14000000};
        for (size_t t = 0; scene && t < 3; ++t) {
            ArgandFrame *c = weather_frame(w, at[t]);
            const size_t n = scene_differs(scene, at[t], c);
            if (n) { ++failures; fprintf(stderr, "scene weather %s {%s} at %lld: %zu cells differ\n", cases[k].name, cases[k].json, (long long)at[t], n); }
            frames += !n;
            argand_frame_destroy(c);
        }
        expected += 3;
        argand_weather_destroy(w);
        argand_scene_destroy(scene);
    }
    /* Surface fields: a band in draws, a painted field in paints. */
    ArgandScene *scene = scene_of("{\"op\":\"layer-view\",\"id\":\"f\",\"background\":\"#111018\",\"raster\":{\"sampling\":\"hybrid\"},"
                                  "\"draws\":[{\"surfaceField\":\"satin-rings\",\"surfaceFieldOptions\":{\"x\":30,\"y\":15,\"frequency\":200,\"lifeUs\":5000000}},"
                                  "{\"surfaceField\":\"silk-tide\",\"surfaceFieldOptions\":{\"mode\":\"optics\",\"x\":70,\"y\":25}}],"
                                  "\"paints\":[{\"surfaceField\":\"opal-fronts\",\"surfaceFieldOptions\":{\"x\":50,\"y\":20,\"seed\":3}}]}");
    CHECK(scene != NULL);
    ArgandSurfaceField f[3];
    OK(argand_surface_field_stock("satin-rings", ARGAND_SURFACE_FIELD_BAND, &f[0]));
    f[0].x = 30; f[0].y = 15; f[0].frequency = 200; f[0].life_us = 5000000;
    OK(argand_surface_field_stock("silk-tide", ARGAND_SURFACE_FIELD_OPTICS, &f[1]));
    f[1].x = 70; f[1].y = 25;
    OK(argand_surface_field_stock("opal-fronts", ARGAND_SURFACE_FIELD_PAINT, &f[2]));
    f[2].x = 50; f[2].y = 20; f[2].seed = 3;
    const ArgandLayerViewDraw draws[2] = {{argand_surface_field_draw_layer, &f[0]}, {argand_surface_field_draw_layer, &f[1]}};
    const ArgandLayerViewPaint paints[1] = {{argand_surface_field_paint_layer, &f[2]}};
    for (size_t t = 0; scene && t < 2; ++t) {
        ArgandFrame *c = layer_frame(draws, 2, paints, 1, times[t], study);
        const size_t n = scene_differs(scene, times[t], c);
        if (n) { ++failures; fprintf(stderr, "scene fields at %lld: %zu cells differ\n", (long long)times[t], n); }
        frames += !n && differ(c, blank) > 0;
        argand_frame_destroy(c);
    }
    expected += 2;
    argand_scene_destroy(scene);
    CHECK(frames == expected);
    /* Refusals, each naming its rule. */
    OK(argand_scene_create(NULL, NULL, &scene));
    OK(argand_scene_register_stock(scene));
    OK(argand_scene_register_spatial(scene));
    static const char *const bad[] = {
        "{\"op\":\"layer-view\",\"id\":\"a\",\"draws\":[{\"weather\":\"no-such\"}]}",
        "{\"op\":\"layer-view\",\"id\":\"a\",\"draws\":[{}]}",
        "{\"op\":\"layer-view\",\"id\":\"a\",\"draws\":[{\"weather\":\"snowglobe\",\"surfaceField\":\"silk-tide\"}]}",
        "{\"op\":\"layer-view\",\"id\":\"a\",\"draws\":[{\"surfaceField\":\"silk-tide\",\"weatherOptions\":{\"seed\":1}}]}",
        "{\"op\":\"layer-view\",\"id\":\"a\",\"paints\":[{\"weather\":\"corona-flare\",\"weatherOptions\":{\"seed\":1}}]}",
        "{\"op\":\"layer-view\",\"id\":\"a\",\"paints\":[{\"weather\":\"pinfire\",\"weatherOptions\":{\"durationMs\":0}}]}",
        "{\"op\":\"layer-view\",\"id\":\"a\",\"paints\":[{\"weather\":\"pinfire\",\"weatherOptions\":{\"count\":0}}]}",
        "{\"op\":\"layer-view\",\"id\":\"a\",\"draws\":[{\"weather\":\"snowglobe\",\"weatherOptions\":{\"lifetimeMinMs\":100}}]}",
        "{\"op\":\"layer-view\",\"id\":\"a\",\"draws\":[{\"weather\":\"snowglobe\",\"weatherOptions\":{\"camera\":{\"fov\":200}}}]}",
        "{\"op\":\"layer-view\",\"id\":\"a\",\"draws\":[{\"surfaceField\":\"silk-tide\",\"surfaceFieldOptions\":{\"mode\":\"paint\"}}]}",
        "{\"op\":\"layer-view\",\"id\":\"a\",\"paints\":[{\"surfaceField\":\"silk-tide\",\"surfaceFieldOptions\":{\"mode\":\"band\"}}]}",
        "{\"op\":\"layer-view\",\"id\":\"a\",\"draws\":[{\"surfaceField\":\"silk-tide\",\"surfaceFieldOptions\":{\"width\":0}}]}",
        "{\"op\":\"layer-view\",\"id\":\"a\",\"draws\":[{\"surfaceField\":\"satin\"}]}",
    };
    size_t refused = 0;
    for (size_t i = 0; i < sizeof bad / sizeof *bad; ++i)
        if (command(scene, bad[i]) != ARGAND_RESULT_OK) ++refused;
        else fprintf(stderr, "scene accepted %s\n", bad[i]);
    CHECK(refused == sizeof bad / sizeof *bad);
    /* A failed update keeps drawing the weather it had; a valid one then takes effect. */
    static const struct { const char *stage, *kept, *other; ArgandTimeUs time; } updates[] = {
        {"paints", "chrysanthemum", "pinfire", 1000000}, {"draws", "snowglobe", "silver-squall", 1500000}};
    size_t kept = 0;
    for (size_t k = 0; k < 2; ++k) {
        char doc[256];
        snprintf(doc, sizeof doc, "{\"op\":\"layer-view\",\"id\":\"kept%zu\",\"background\":\"#111018\",\"raster\":{\"sampling\":\"hybrid\"},\"%s\":[{\"weather\":\"%s\"}]}",
                 k, updates[k].stage, updates[k].kept);
        OK(command(scene, doc));
        const ArgandFrame *view;
        OK(argand_scene_advance(scene, updates[k].time, ARGAND_MOTION_FULL));
        OK(argand_scene_render(scene, study, &view));
        ArgandFrame *expected = named_frame(updates[k].kept, NULL, updates[k].time);
        const size_t before = differ(view, expected);
        snprintf(doc, sizeof doc, "{\"op\":\"layer-view\",\"id\":\"kept%zu\",\"%s\":[{\"weather\":\"%s\",\"weatherOptions\":{\"count\":0}}]}",
                 k, updates[k].stage, updates[k].kept);
        const ArgandResult refused_update = command(scene, doc);
        OK(argand_scene_render(scene, study, &view));
        const size_t after = differ(view, expected);
        snprintf(doc, sizeof doc, "{\"op\":\"layer-view\",\"id\":\"kept%zu\",\"%s\":[{\"weather\":\"%s\"}]}", k, updates[k].stage, updates[k].other);
        OK(command(scene, doc));
        OK(argand_scene_render(scene, study, &view));
        const size_t changed = differ(view, expected);
        if (before == 0 && refused_update != ARGAND_RESULT_OK && after == 0 && changed > 0 && changed != SIZE_MAX) ++kept;
        else fprintf(stderr, "kept %s: %zu before, refused %d, %zu after, %zu changed\n", updates[k].kept, before, (int)refused_update, after, changed);
        argand_frame_destroy(expected);
        snprintf(doc, sizeof doc, "{\"op\":\"remove\",\"id\":\"kept%zu\"}", k);
        OK(command(scene, doc));
    }
    CHECK(kept == 2);
    /* The help lists every weather and field name, in the SDK's order. */
    ArgandJsonWriter *writer;
    OK(argand_json_writer_create(NULL, 0, &writer));
    OK(argand_scene_help(scene, writer));
    const ArgandByteView help = argand_json_writer_view(writer);
    char *text = malloc(help.count + 1);
    memcpy(text, help.data, help.count);
    text[help.count] = 0;
    const char *choices = strstr(text, "\"hearth-spray\",\"branchlight\"");
    CHECK(choices != NULL);
    for (size_t i = 0; choices && i < argand_weather_count(); ++i) {
        ArgandWeatherInfo info;
        OK(argand_weather_info(i, &info));
        const size_t n = strlen(info.name);
        CHECK(choices[0] == '"' && !strncmp(choices + 1, info.name, n) && choices[n + 1] == '"');
        choices += n + 2 + (choices[n + 2] == ',');
    }
    choices = strstr(text, "\"silk-tide\",\"satin-rings\"");
    for (size_t i = 0; choices && i < argand_surface_field_count(); ++i) {
        ArgandNameInfo info;
        OK(argand_surface_field_info(i, &info));
        const size_t n = strlen(info.name);
        CHECK(choices[0] == '"' && !strncmp(choices + 1, info.name, n) && choices[n + 1] == '"');
        choices += n + 2 + (choices[n + 2] == ',');
    }
    CHECK(choices != NULL);
    free(text);
    argand_json_writer_destroy(writer);
    argand_scene_destroy(scene);
    printf("weather: the layer-view op's weather and surfaceField items draw the C calls' frames (%zu of %zu), refuse %zu of %zu "
           "bad items, keep a failed update's weather (%zu of 2), and help lists all 28 weathers and 4 fields in order\n", frames, expected, refused,
           sizeof bad / sizeof *bad, kept);
}

int main(void)
{
    blank = layer_frame(NULL, 0, NULL, 0, 0, study);
    CHECK(blank != NULL);
    names();
    runs();
    parameters();
    stages();
    fields();
    continuous_field();
    arcs();
    scene_fields();
    argand_frame_destroy(blank);
    if (failures) fprintf(stderr, "%d failures\n", failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
