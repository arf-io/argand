/* The surface-flow-float example's formulas, compiled from its own sources:
 * the example's wave trigonometry, degree table and per-particle draw, the
 * weather painters, and the chrome's node card, header and breathing caret
 * (chrome.c, included for its painters). Everything else of a simulation
 * scene is document data for the simulation-view element.
 *
 *   float-wave-math, float-table-math  camera-math providers;
 *   float-random                       the particle-random draw;
 *   float-weather                      a simulation-emitter provider;
 *   float-weather-cores                a simulation-painters provider;
 *   float-node-card                    a paint hook with params {label, color, path,
 *                                      speed, columns, rows, camera};
 *   float-header                       the header bar, params {columns};
 *   float-breathe                      the compact caret style. */
#include "streams.h"

#include "../../surface-flow-float/chrome.c"

#include <stdlib.h>

static ArgandResult wave_math(void *instance, void *record) { (void)instance; *(ArgandMath *)record = flow_math; return ARGAND_RESULT_OK; }
static ArgandResult degree_math(void *instance, void *record) { (void)instance; *(ArgandMath *)record = table_math; return ARGAND_RESULT_OK; }
static double random_unit(void *context, uint64_t seed, uint64_t id, uint64_t salt)
{
    (void)context;
    return flow_draw((uint32_t)seed, (uint32_t)id, (uint32_t)salt);
}

static uint32_t number_at(const ArgandJson *params, uint32_t array, size_t index, double *out)
{
    uint32_t child = argand_json_first(params, array);
    for (size_t i = 0; i < index && child != ARGAND_JSON_NONE; i++) child = argand_json_after(params, array, child);
    const ArgandJsonToken *t = child != ARGAND_JSON_NONE ? argand_json_token(params, child) : NULL;
    if (t && t->type == ARGAND_JSON_NUMBER) *out = t->number;
    return child;
}

static ArgandVec3 vec_param(const ArgandJson *params, uint32_t at, const char *name)
{
    ArgandVec3 v = {0, 0, 0};
    const uint32_t field = params ? argand_json_field(params, at, name) : ARGAND_JSON_NONE;
    if (field == ARGAND_JSON_NONE) return v;
    number_at(params, field, 0, &v.x);
    number_at(params, field, 1, &v.y);
    number_at(params, field, 2, &v.z);
    return v;
}

static bool bool_param(const ArgandJson *params, uint32_t at, const char *name)
{
    const uint32_t field = params ? argand_json_field(params, at, name) : ARGAND_JSON_NONE;
    return field != ARGAND_JSON_NONE && argand_json_token(params, field)->type == ARGAND_JSON_TRUE;
}

static double weather_number(const ArgandJson *params, uint32_t at, const char *name, double fallback, double max)
{
    double value;
    return param_number(params, at, name, &value) && value >= 0 && value <= max ? value : fallback;
}

static ArgandResult make_weather(void *user, const ArgandSceneArgs *element, const ArgandJson *params, uint32_t at, void **instance)
{
    (void)user; (void)element;
    Emitter *e = calloc(1, sizeof *e);
    if (!e) return ARGAND_RESULT_ALLOCATION_FAILED;
    char algorithm[16];
    param_text(params, at, "algorithm", algorithm, sizeof algorithm);
    static const char *const algorithms[] = {"leaf", "rain", "snow", "cinder", "burst", "nova", "arc"};
    for (size_t i = 0; i < sizeof algorithms / sizeof *algorithms; ++i)
        if (!strcmp(algorithm, algorithms[i])) e->algorithm = (int)i;
    e->tumble = vec_param(params, at, "tumble");
    param_number(params, at, "surfaceAlpha", &e->surface_alpha);
    param_number(params, at, "vein", &e->vein);
    param_number(params, at, "curl", &e->curl);
    param_number(params, at, "backTint", &e->back_tint);
    e->two_sided = bool_param(params, at, "twoSided");
    e->orientation = vec_param(params, at, "birthOrientation");
    e->topology = (int)weather_number(params, at, "topology", 0, 5);
    e->profile = (int)weather_number(params, at, "profile", 0, 2);
    e->near_distance = weather_number(params, at, "nearDistance", 0, 100000);
    e->far_distance = weather_number(params, at, "farDistance", 0, 100000);
    e->far_fade = weather_number(params, at, "farFadeDistance", 0, 100000);
    e->core_us = (ArgandTimeUs)weather_number(params, at, "coreUs", 120000, 10000000);
    e->residual_us = (ArgandTimeUs)weather_number(params, at, "residualUs", 180000, 60000000);
    e->glitter_hz = weather_number(params, at, "glitterHz", 18, 60);
    e->glitter_depth = weather_number(params, at, "glitterDepth", .6, 1);
    e->core_alpha = weather_number(params, at, "coreAlpha", 1, 1);
    e->residual_alpha = weather_number(params, at, "residualAlpha", 1, 1);
    *instance = e;
    return ARGAND_RESULT_OK;
}

static ArgandResult fill_weather(void *instance, void *record)
{
    weather_attach(instance, record);
    return ARGAND_RESULT_OK;
}

static ArgandResult fill_weather_cores(void *instance, void *record)
{
    (void)instance;
    ((ArgandSimPainters *)record)->particles = weather_cores;
    return ARGAND_RESULT_OK;
}

/* The node card and header read the chrome from their params; the card
 * projects through a simulation holding only the scene's camera. */
typedef struct Card { Scene scene; Screen screen; ArgandSimulation *camera; char label[64]; } Card;

static ArgandResult make_card(void *user, const ArgandSceneArgs *element, const ArgandJson *params, uint32_t at, void **instance)
{
    (void)user; (void)element;
    Card *c = calloc(1, sizeof *c);
    if (!c) return ARGAND_RESULT_ALLOCATION_FAILED;
    double columns = 160, rows = 52, color = 0, speed = 0;
    param_number(params, at, "columns", &columns);
    param_number(params, at, "rows", &rows);
    param_number(params, at, "color", &color);
    param_number(params, at, "speed", &speed);
    c->scene.chrome.node_label = param_text(params, at, "label", c->label, sizeof c->label);
    c->scene.chrome.node_color = (uint32_t)color;
    c->scene.chrome.path_speed = speed;
    const uint32_t path = params ? argand_json_field(params, at, "path") : ARGAND_JSON_NONE;
    for (uint32_t p = path != ARGAND_JSON_NONE ? argand_json_first(params, path) : ARGAND_JSON_NONE; p != ARGAND_JSON_NONE && c->scene.chrome.path_count < 8;
         p = argand_json_after(params, path, p)) {
        ArgandVec3 *v = &c->scene.chrome.path[c->scene.chrome.path_count++];
        number_at(params, p, 0, &v->x);
        number_at(params, p, 1, &v->y);
        number_at(params, p, 2, &v->z);
    }
    const uint32_t cam = params ? argand_json_field(params, at, "camera") : ARGAND_JSON_NONE;
    ArgandSimulationOptions o = {.math = table_math};
    if (cam != ARGAND_JSON_NONE) {
        double v = 0;
        o.camera.position = vec_param(params, cam, "position");
        if (param_number(params, cam, "yaw", &v)) o.camera.yaw = v;
        if (param_number(params, cam, "pitch", &v)) o.camera.pitch = v;
        if (param_number(params, cam, "roll", &v)) o.camera.roll = v;
        if (param_number(params, cam, "fov", &v)) o.camera.fov = v;
        if (param_number(params, cam, "span", &v)) o.camera.span = v;
        if (param_number(params, cam, "columns", &v)) o.camera.columns = (uint32_t)v;
        if (param_number(params, cam, "rows", &v)) o.camera.rows = (uint32_t)v;
        o.camera.orthographic = bool_param(params, cam, "orthographic");
    }
    ArgandResult r = argand_simulation_create(NULL, &o, &c->camera);
    if (r) { free(c); return r; }
    c->screen = (Screen){.scene = &c->scene, .simulation = c->camera, .size = {(uint32_t)columns, (uint32_t)rows}};
    *instance = c;
    return ARGAND_RESULT_OK;
}

static ArgandResult card_after(void *user, ArgandPaintContext *paint, ArgandCellSize size)
{
    Card *c = user;
    c->screen.now = argand_paint_time(paint);
    return c->scene.chrome.node_label && *c->scene.chrome.node_label ? node_paint(&c->screen, paint, size) : ARGAND_RESULT_OK;
}

static ArgandResult header_after(void *user, ArgandPaintContext *paint, ArgandCellSize size)
{
    Card *c = user;
    return header_paint(&c->screen, paint, size);
}

static void release_card(void *user, void *instance)
{
    (void)user;
    Card *c = instance;
    argand_simulation_destroy(c->camera);
    free(c);
}

static void release(void *user, void *instance) { (void)user; free(instance); }

ArgandResult register_float_stream(ArgandScene *scene)
{
    const ArgandSceneCallback callbacks[] = {
        {.name = "float-wave-math", .kind = ARGAND_SCENE_CALLBACK_FUNCTION, .function = (void (*)(void))wave_math,
         .signature = "camera-math", .help = "The example's wave trigonometry (16-term Taylor, radians) and Newton square root."},
        {.name = "float-table-math", .kind = ARGAND_SCENE_CALLBACK_FUNCTION, .function = (void (*)(void))degree_math,
         .signature = "camera-math", .help = "The example's degree table and Newton square root."},
        {.name = "float-random", .kind = ARGAND_SCENE_CALLBACK_FUNCTION, .function = (void (*)(void))random_unit,
         .signature = "particle-random", .help = "The example's per-particle draw: lowbias32 of seed, index and salt."},
        {.name = "float-weather", .kind = ARGAND_SCENE_CALLBACK_FUNCTION, .function = (void (*)(void))fill_weather,
         .signature = "simulation-emitter", .make = make_weather, .release = release,
         .help = "Weather birth and paint settings, including burst, nova and arc algorithms."},
        {.name = "float-weather-cores", .kind = ARGAND_SCENE_CALLBACK_FUNCTION, .function = (void (*)(void))fill_weather_cores,
         .signature = "simulation-painters", .help = "Paint each burst emitter's shared core after its particles."},
        {.name = "float-node-card", .kind = ARGAND_SCENE_CALLBACK_PAINT_HOOK, .paint = {.after = card_after},
         .make = make_card, .release = release_card,
         .help = "A labelled node card on a closed path: params {label, color, path, speed, columns, rows, camera}."},
        {.name = "float-header", .kind = ARGAND_SCENE_CALLBACK_PAINT_HOOK, .paint = {.after = header_after},
         .make = make_card, .release = release_card, .help = "The header bar: params {columns, rows}."},
        {.name = "float-breathe", .kind = ARGAND_SCENE_CALLBACK_FUNCTION, .function = (void (*)(void))breathe,
         .signature = "caret-style", .help = "The compact caret's breathing tint."},
    };
    ArgandResult r = ARGAND_RESULT_OK;
    for (size_t i = 0; !r && i < sizeof callbacks / sizeof *callbacks; i++) r = argand_scene_register_callback(scene, &callbacks[i]);
    return r;
}
