/* The weather-catalog example's study, compiled from its own sources
 * (main.c with its entry point renamed, and chrome.c): an identity's
 * environment, its SDK weather or surface field (<argand/weather.h>) or
 * electrical study, and the study chrome's header and caret.
 *
 * "weather-environment", "weather-samples" and "weather-paint" provide a
 * layer view's draws and paints. Params: identity (a catalogue name, which
 * selects the formulas and their profile) and the study scene as data:
 * camera {position, yaw, pitch, roll, fov, near, far, span, orthographic}, emitter [x, y, z],
 * orientation [x, y, z] (degrees), sceneSeed, background, stars, and the
 * optional seed and lifetime [min, max] ms overrides. The node's size, the
 * scene time and the raster are the layer view's. */
#include "streams.h"

#include <argand/layer_view.h>

#define main weather_catalog_main
#include "../../weather-catalog/main.c"
#undef main
#include "../../weather-catalog/chrome.c"

typedef struct Weather { Scene scene; const Identity *identity; ArgandWeather *weather; } Weather;

static double number_at(const ArgandJson *j, uint32_t object, const char *name, double fallback)
{
    const uint32_t f = argand_json_field(j, object, name);
    return f != ARGAND_JSON_NONE && argand_json_token(j, f)->type == ARGAND_JSON_NUMBER ? argand_json_token(j, f)->number : fallback;
}

static void triple(const ArgandJson *j, uint32_t object, const char *name, double out[3])
{
    const uint32_t f = argand_json_field(j, object, name);
    if (f == ARGAND_JSON_NONE || argand_json_token(j, f)->count != 3) return;
    uint32_t item = argand_json_first(j, f);
    for (int k = 0; k < 3 && item != ARGAND_JSON_NONE; k++, item = argand_json_after(j, f, item)) out[k] = argand_json_token(j, item)->number;
}

static ArgandResult make(void *user, const ArgandSceneArgs *element, const ArgandJson *params, uint32_t at, void **instance)
{
    (void)user; (void)element;
    char name[96];
    const Identity *identity = params ? find(param_text(params, at, "identity", name, sizeof name)) : NULL;
    if (!identity || identity->setup) return ARGAND_RESULT_INVALID_ARGUMENT;
    Weather *w = calloc(1, sizeof *w);
    if (!w) return ARGAND_RESULT_ALLOCATION_FAILED;
    w->identity = identity;
    Scene *s = &w->scene;
    *s = (Scene){.size = {100, 40}, .camera = {{24, 16, 36}, -33, -12, 0, 67, .15, 500, false, 0}, .scene_seed = 2030,
                 .background = 0x111018, .stars = 150};
    const uint32_t camera = argand_json_field(params, at, "camera");
    if (camera != ARGAND_JSON_NONE) {
        triple(params, camera, "position", s->camera.position);
        s->camera.yaw = number_at(params, camera, "yaw", 0);
        s->camera.pitch = number_at(params, camera, "pitch", 0);
        s->camera.roll = number_at(params, camera, "roll", 0);
        s->camera.fov = number_at(params, camera, "fov", 67);
        s->camera.near = number_at(params, camera, "near", .15);
        s->camera.far = number_at(params, camera, "far", 500);
        s->camera.span = number_at(params, camera, "span", 0);
        const uint32_t ortho = argand_json_field(params, camera, "orthographic");
        s->camera.orthographic = ortho != ARGAND_JSON_NONE && argand_json_token(params, ortho)->type == ARGAND_JSON_TRUE;
    }
    triple(params, at, "emitter", s->emitter);
    triple(params, at, "orientation", s->orientation);
    s->scene_seed = (uint32_t)number_at(params, at, "sceneSeed", 2030);
    s->background = (uint32_t)number_at(params, at, "background", 0x111018);
    s->stars = (unsigned)number_at(params, at, "stars", 150);
    double v;
    if (param_number(params, at, "seed", &v)) { s->seed = (uint32_t)v; s->seeded = true; }
    const uint32_t life = argand_json_field(params, at, "lifetime");
    if (life != ARGAND_JSON_NONE && argand_json_token(params, life)->count == 2) {
        s->life_min_ms = argand_json_token(params, life + 1)->number;
        s->life_max_ms = argand_json_token(params, life + 2)->number;
    }
    if (identity->source == WEATHER) {
        /* The frame sets the viewport: its rows less four. */
        ArgandWeatherOptions o = scene_weather_options(s, sdk_name(identity));
        o.set &= ~(uint32_t)ARGAND_WEATHER_SET_VIEWPORT;
        const ArgandResult r = argand_weather_create(NULL, sdk_name(identity), &o, &w->weather);
        if (r) { free(w); return r; }
    }
    *instance = w;
    return ARGAND_RESULT_OK;
}

static void frame_scene(Weather *w, ArgandLayerRaster *raster, const ArgandLayerViewFrame *frame)
{
    w->scene.size = frame->cells;
    w->scene.viewport_rows = (int32_t)frame->cells.rows - 4;
    w->scene.now = frame->now;
    if (raster) w->scene.raster = raster;
}

static ArgandResult draw_environment(void *user, ArgandLayerRaster *raster, const ArgandLayerViewFrame *frame)
{
    Weather *w = user;
    frame_scene(w, raster, frame);
    return environment_draw(&w->scene, raster);
}

static ArgandResult draw_samples(void *user, ArgandLayerRaster *raster, const ArgandLayerViewFrame *frame)
{
    Weather *w = user;
    frame_scene(w, raster, frame);
    if (w->weather) return argand_weather_draw(w->weather, raster, frame);
    return w->identity->samples ? w->identity->samples(&w->scene, w->identity->profile) : ARGAND_RESULT_OK;
}

static ArgandResult paint_cells(void *user, ArgandCellLayer *cells, const ArgandLayerViewFrame *frame)
{
    Weather *w = user;
    frame_scene(w, NULL, frame);
    if (w->weather) return argand_weather_paint(w->weather, cells, frame);
    return w->identity->source == FIELD ? field_paint(&w->scene, w->identity, cells) : ARGAND_RESULT_OK;
}

static ArgandResult fill_environment(void *instance, void *record)
{
    *(ArgandLayerViewDraw *)record = (ArgandLayerViewDraw){.draw = draw_environment, .user = instance};
    return ARGAND_RESULT_OK;
}

static ArgandResult fill_samples(void *instance, void *record)
{
    *(ArgandLayerViewDraw *)record = (ArgandLayerViewDraw){.draw = draw_samples, .user = instance};
    return ARGAND_RESULT_OK;
}

static ArgandResult fill_paint(void *instance, void *record)
{
    *(ArgandLayerViewPaint *)record = (ArgandLayerViewPaint){.paint = paint_cells, .user = instance};
    return ARGAND_RESULT_OK;
}

static void release(void *user, void *instance)
{
    (void)user;
    Weather *w = instance;
    if (w) argand_weather_destroy(w->weather);
    free(instance);
}

static void release_header(void *user, void *instance) { (void)user; free(instance); }

/* The header bar's formula reads the screen width for its title. */
static ArgandResult make_header(void *user, const ArgandSceneArgs *element, const ArgandJson *params, uint32_t at, void **instance)
{
    (void)user; (void)element;
    Chrome *c = calloc(1, sizeof *c);
    if (!c) return ARGAND_RESULT_ALLOCATION_FAILED;
    double columns = 100;
    if (params) param_number(params, at, "columns", &columns);
    c->size = (ArgandCellSize){(uint32_t)columns, 0};
    *instance = c;
    return ARGAND_RESULT_OK;
}

ArgandResult register_weather_stream(ArgandScene *scene)
{
    const ArgandSceneCallback callbacks[] = {
        {.name = "weather-environment", .kind = ARGAND_SCENE_CALLBACK_FUNCTION, .function = (void (*)(void))fill_environment,
         .signature = "layer-draw", .make = make, .release = release,
         .help = "The study environment: solid background and the default starfield, in the raster."},
        {.name = "weather-samples", .kind = ARGAND_SCENE_CALLBACK_FUNCTION, .function = (void (*)(void))fill_samples,
         .signature = "layer-draw", .make = make, .release = release, .help = "An identity's sample-stage weather."},
        {.name = "weather-paint", .kind = ARGAND_SCENE_CALLBACK_FUNCTION, .function = (void (*)(void))fill_paint,
         .signature = "layer-paint", .make = make, .release = release, .help = "An identity's cell-stage painters."},
        {.name = "weather-header", .kind = ARGAND_SCENE_CALLBACK_PAINT_HOOK, .paint = {.after = header_paint},
         .make = make_header, .release = release_header, .help = "The study header bar: params {columns}."},
        {.name = "weather-breathe", .kind = ARGAND_SCENE_CALLBACK_FUNCTION, .function = (void (*)(void))breathe,
         .signature = "caret-style", .help = "The study prompt's breathing caret."},
    };
    ArgandResult r = ARGAND_RESULT_OK;
    for (size_t i = 0; !r && i < sizeof callbacks / sizeof *callbacks; i++) r = argand_scene_register_callback(scene, &callbacks[i]);
    return r;
}
