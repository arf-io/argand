/* The catalog vocabulary's world: the weather-catalog example's environment
 * (the SDK's sky fields and study starfield, <argand/sky.h>, as the
 * example composes them) under the catalog camera,
 * compiled from the example's main.c where it is, and the SDK's electrical
 * arcs and surface fields (<argand/weather.h>).
 *
 * "catalog-environment" provides a layer view's draw. Params: camera
 * {position, yaw, pitch, roll, fov, near, far, span, orthographic}, sceneSeed, background,
 * style (0 solid .. 5 contours), stars, starFar, and viewportRows: the rows the scene is projected
 * into. */
#include "vocabulary.h"
#include "streams.h"

#include <argand/layer_view.h>

#define main catalog_weather_main
#include "../../../examples/weather-catalog/main.c"
#undef main

typedef struct World {
    Scene scene;
    int32_t viewport_rows;
    double floor_height, floor_alpha;
    ArgandGlyphStyle floor_sampling;
    ArgandWeatherArc arc;
    ArgandWeatherArcPoint *arc_points;  /* The arc's points, which the arc borrows. */
    ArgandSurfaceField field;
    ArgandJson *camera;          /* The camera params: a pose or a flight, sampled per frame. */
} World;

static double at_number(const ArgandJson *j, uint32_t object, const char *name, double fallback)
{
    const uint32_t f = argand_json_field(j, object, name);
    return f != ARGAND_JSON_NONE && argand_json_token(j, f)->type == ARGAND_JSON_NUMBER ? argand_json_token(j, f)->number : fallback;
}

static ArgandResult make_world(void *user, const ArgandSceneArgs *element, const ArgandJson *params, uint32_t at, void **instance)
{
    (void)user; (void)element;
    if (!params) return ARGAND_RESULT_INVALID_ARGUMENT;
    World *w = calloc(1, sizeof *w);
    if (!w) return ARGAND_RESULT_ALLOCATION_FAILED;
    Scene *s = &w->scene;
    *s = (Scene){.camera = {{0, 10, 48}, 0, -8, 0, 65, .15, 500, false, 0}, .scene_seed = 2030, .background = 0x111018, .stars = 150};
    const uint32_t camera = argand_json_field(params, at, "camera");
    if (camera != ARGAND_JSON_NONE) {
        const uint32_t p = argand_json_field(params, camera, "position");
        if (p != ARGAND_JSON_NONE && argand_json_token(params, p)->count == 3)
            for (int k = 0; k < 3; k++) s->camera.position[k] = argand_json_token(params, p + 1 + (uint32_t)k)->number;
        s->camera.yaw = at_number(params, camera, "yaw", 0);
        s->camera.pitch = at_number(params, camera, "pitch", -8);
        s->camera.roll = at_number(params, camera, "roll", 0);
        s->camera.fov = at_number(params, camera, "fov", 65);
        s->camera.near = at_number(params, camera, "near", .15);
        s->camera.far = at_number(params, camera, "far", 500);
        s->camera.span = at_number(params, camera, "span", 65);
        const uint32_t ortho = argand_json_field(params, camera, "orthographic");
        s->camera.orthographic = ortho != ARGAND_JSON_NONE && argand_json_token(params, ortho)->type == ARGAND_JSON_TRUE;
        if (argand_json_field(params, camera, "flight") != ARGAND_JSON_NONE) {
            static const ArgandJsonLimits limits = {.bytes = 0, .tokens = 1u << 16, .depth = 0};
            if (argand_json_parse(NULL, argand_json_span(params, camera), &limits, &w->camera, NULL)) { free(w); return ARGAND_RESULT_ALLOCATION_FAILED; }
        }
    }
    s->scene_seed = (uint32_t)at_number(params, at, "sceneSeed", 2030);
    s->background = (uint32_t)at_number(params, at, "background", 0x111018);
    s->stars = (unsigned)at_number(params, at, "stars", 150);
    s->star_far = at_number(params, at, "starFar", 150);
    s->env_style = (int)at_number(params, at, "style", 0);
    w->viewport_rows = (int32_t)at_number(params, at, "viewportRows", -1);
    const uint32_t floor = argand_json_field(params, at, "floor");
    w->floor_height = floor != ARGAND_JSON_NONE ? at_number(params, floor, "height", 0) : 0;
    w->floor_alpha = floor != ARGAND_JSON_NONE ? at_number(params, floor, "alpha", .15) : .15;
    /* The floor's sampling: cell, half, braille; hybrid is half. */
    const int sampling = floor != ARGAND_JSON_NONE ? (int)at_number(params, floor, "sampling", 1) : 1;
    w->floor_sampling = sampling == 0 ? ARGAND_GLYPHS_CELL : sampling == 2 ? ARGAND_GLYPHS_BRAILLE : ARGAND_GLYPHS_HALF_BLOCK;
    const uint32_t arc = argand_json_field(params, at, "arc");
    if (arc != ARGAND_JSON_NONE) {
        ArgandWeatherArc *a = &w->arc;
        a->id = (uint32_t)at_number(params, arc, "id", 1);
        a->seed = (uint32_t)at_number(params, arc, "seed", 0);
        a->color = rgb((uint32_t)at_number(params, arc, "color", 0x71c2bc));
        a->speed = at_number(params, arc, "speed", 30);
        a->jitter = at_number(params, arc, "jitter", .15);
        a->alpha = at_number(params, arc, "alpha", .8);
        a->flicker = at_number(params, arc, "flicker", .15);
        a->delay_us = (ArgandTimeUs)(uint64_t)(at_number(params, arc, "delayMs", 0) * 1000);
        a->hold_us = (ArgandTimeUs)(uint64_t)(at_number(params, arc, "holdMs", 100) * 1000);
        a->fade_us = (ArgandTimeUs)(uint64_t)(at_number(params, arc, "fadeMs", 150) * 1000);
        a->period_us = (ArgandTimeUs)(uint64_t)(at_number(params, arc, "repeatMs", 0) * 1000);
        a->start_us = (ArgandTimeUs)at_number(params, arc, "startUs", 0);
        const uint32_t points = argand_json_field(params, arc, "points");
        const uint32_t given = points == ARGAND_JSON_NONE || argand_json_token(params, points)->type != ARGAND_JSON_ARRAY ? 0
                             : argand_json_token(params, points)->count;
        if (given && !(w->arc_points = calloc(given, sizeof *w->arc_points))) {
            argand_json_destroy(w->camera);
            free(w);
            return ARGAND_RESULT_ALLOCATION_FAILED;
        }
        a->points = w->arc_points;
        for (uint32_t p = given ? argand_json_first(params, points) : ARGAND_JSON_NONE; p != ARGAND_JSON_NONE && a->count < given;
             p = argand_json_after(params, points, p)) {
            ArgandWeatherArcPoint *q = &w->arc_points[a->count++];
            uint32_t v = argand_json_first(params, p);
            for (int k = 0; k < 4 && v != ARGAND_JSON_NONE; k++, v = argand_json_after(params, p, v)) {
                const double x = argand_json_token(params, v)->number;
                if (k == 0) q->position.x = x;
                else if (k == 1) q->position.y = x;
                else if (k == 2) q->position.z = x;
                else q->parent = (int32_t)x;
            }
        }
    }
    const uint32_t field = argand_json_field(params, at, "field");
    if (field != ARGAND_JSON_NONE) {
        ArgandSurfaceField *f = &w->field;
        f->id = (uint32_t)at_number(params, field, "id", 1);
        f->seed = (uint32_t)at_number(params, field, "seed", 0);
        f->x = at_number(params, field, "x", 0);
        f->y = at_number(params, field, "y", 0);
        f->width = at_number(params, field, "width", 1.4);
        f->speed = at_number(params, field, "speed", 8);
        f->strength = at_number(params, field, "strength", .65);
        f->at_us = (ArgandTimeUs)at_number(params, field, "atUs", 0);
        f->life_us = (ArgandTimeUs)at_number(params, field, "lifeUs", 3000000);
        f->algorithm = (uint32_t)at_number(params, field, "algorithm", 0);
        f->optics = (uint32_t)at_number(params, field, "optics", 0);
        f->paint = at_number(params, field, "paint", 0) != 0;
        f->continuous = at_number(params, field, "continuous", 0) != 0;
        f->falloff = (uint32_t)at_number(params, field, "falloff", 2);
        f->frequency = at_number(params, field, "frequency", 100);
        f->phase = at_number(params, field, "phase", 0);
        f->interference = at_number(params, field, "interference", 0);
        f->vx = at_number(params, field, "vx", 0);
        f->vy = at_number(params, field, "vy", 0);
        f->rings = (uint32_t)at_number(params, field, "rings", 0);
        const uint32_t surface = argand_json_field(params, field, "surface");
        if (surface != ARGAND_JSON_NONE) {
            f->surface = true;
            f->surface_x = at_number(params, surface, "x", 0);
            f->surface_y = at_number(params, surface, "y", 0);
            f->surface_width = at_number(params, surface, "width", 0);
            f->surface_height = at_number(params, surface, "height", 0);
        }
    }
    *instance = w;
    return ARGAND_RESULT_OK;
}

static void frame_world(World *w, ArgandLayerRaster *raster, const ArgandLayerViewFrame *frame)
{
    ArgandCameraPose pose;
    if (w->camera && catalog_camera_pose(w->camera, 0, frame->now, &pose)) {
        w->scene.camera.position[0] = pose.position.x;
        w->scene.camera.position[1] = pose.position.y;
        w->scene.camera.position[2] = pose.position.z;
        w->scene.camera.yaw = pose.yaw;
        w->scene.camera.pitch = pose.pitch;
        w->scene.camera.roll = pose.roll;
    }
    w->scene.size = frame->cells;
    w->scene.viewport_rows = w->viewport_rows >= 0 ? w->viewport_rows : (int32_t)frame->cells.rows - 4;
    w->scene.now = frame->now;
    w->scene.raster = raster;
}

static ArgandResult draw_world(void *user, ArgandLayerRaster *raster, const ArgandLayerViewFrame *frame)
{
    World *w = user;
    frame_world(w, raster, frame);
    return environment_draw(&w->scene, raster);
}

static ArgandResult draw_floor_guide(void *user, ArgandLayerRaster *raster, const ArgandLayerViewFrame *frame)
{
    World *w = user;
    frame_world(w, raster, frame);
    const ArgandLayerCamera view = scene_layer_view(&w->scene);
    return floor_draw(raster, &view, w->floor_height, w->floor_alpha, w->floor_sampling);
}

static ArgandResult fill_floor(void *instance, void *record)
{
    *(ArgandLayerViewDraw *)record = (ArgandLayerViewDraw){.draw = draw_floor_guide, .user = instance};
    return ARGAND_RESULT_OK;
}

static ArgandResult draw_arc(void *user, ArgandLayerRaster *raster, const ArgandLayerViewFrame *frame)
{
    World *w = user;
    frame_world(w, raster, frame);
    const ArgandWeatherView view = scene_view(&w->scene);
    return argand_weather_arc_draw(&view, &w->arc, raster);
}

static ArgandResult fill_arc(void *instance, void *record)
{
    *(ArgandLayerViewDraw *)record = (ArgandLayerViewDraw){.draw = draw_arc, .user = instance};
    return ARGAND_RESULT_OK;
}

static ArgandResult draw_field(void *user, ArgandLayerRaster *raster, const ArgandLayerViewFrame *frame)
{
    World *w = user;
    frame_world(w, raster, frame);
    return argand_surface_field_blend(&w->field, w->scene.now, raster);
}

static ArgandResult paint_field(void *user, ArgandCellLayer *cells, const ArgandLayerViewFrame *frame)
{
    World *w = user;
    frame_world(w, w->scene.raster, frame);
    return argand_surface_field_paint(&w->field, w->scene.now, cells);
}

static ArgandResult fill_field_draw(void *instance, void *record)
{
    *(ArgandLayerViewDraw *)record = (ArgandLayerViewDraw){.draw = draw_field, .user = instance};
    return ARGAND_RESULT_OK;
}

static ArgandResult fill_field_paint(void *instance, void *record)
{
    *(ArgandLayerViewPaint *)record = (ArgandLayerViewPaint){.paint = paint_field, .user = instance};
    return ARGAND_RESULT_OK;
}

static ArgandResult fill_world(void *instance, void *record)
{
    *(ArgandLayerViewDraw *)record = (ArgandLayerViewDraw){.draw = draw_world, .user = instance};
    return ARGAND_RESULT_OK;
}

static void release_world(void *user, void *instance)
{
    (void)user;
    World *w = instance;
    if (w) {
        argand_json_destroy(w->camera);
        free(w->arc_points);
    }
    free(w);
}

ArgandResult catalog_register_weather(ArgandScene *scene)
{
    const ArgandSceneCallback world = {
        .name = "catalog-environment", .kind = ARGAND_SCENE_CALLBACK_FUNCTION, .function = (void (*)(void))fill_world,
        .signature = "layer-draw", .make = make_world, .release = release_world,
        .help = "The catalog environment: solid background and default starfield under the catalog camera (weather-catalog)."};
    const ArgandSceneCallback floor = {
        .name = "catalog-floor", .kind = ARGAND_SCENE_CALLBACK_FUNCTION, .function = (void (*)(void))fill_floor,
        .signature = "layer-draw", .make = make_world, .release = release_world,
        .help = "The visible floor guide under the catalog camera. Params: the environment's, and floor {height, alpha, sampling 0..3}."};
    const ArgandSceneCallback arc = {
        .name = "catalog-electrical", .kind = ARGAND_SCENE_CALLBACK_FUNCTION, .function = (void (*)(void))fill_arc,
        .signature = "layer-draw", .make = make_world, .release = release_world,
        .help = "A catalog electrical arc under the catalog camera. Params: the environment's, and arc {id, seed, color, speed, jitter, "
                "alpha, flicker, delayMs, holdMs, fadeMs, repeatMs, startUs, points [[x, y, z, parent], ...]}."};
    static const char field_help[] =
        "A catalog surface field. Params: the environment's, and field {id, seed, x, y, width, speed, strength, atUs, lifeUs, "
        "algorithm 0..3, optics 0..4, paint 0/1, continuous, falloff, frequency, phase, interference, vx, vy, rings, "
        "surface {x, y, width, height}}.";
    const ArgandSceneCallback fields[] = {
        {.name = "catalog-field", .kind = ARGAND_SCENE_CALLBACK_FUNCTION, .function = (void (*)(void))fill_field_draw,
         .signature = "layer-draw", .make = make_world, .release = release_world, .help = field_help},
        {.name = "catalog-field-paint", .kind = ARGAND_SCENE_CALLBACK_FUNCTION, .function = (void (*)(void))fill_field_paint,
         .signature = "layer-paint", .make = make_world, .release = release_world, .help = field_help},
    };
    ArgandResult r = argand_scene_register_callback(scene, &world);
    if (!r) r = argand_scene_register_callback(scene, &floor);
    if (!r) r = argand_scene_register_callback(scene, &arc);
    for (size_t i = 0; !r && i < 2; i++) r = argand_scene_register_callback(scene, &fields[i]);
    return r;
}
