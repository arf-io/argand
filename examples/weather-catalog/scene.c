#include "scene.h"

#include <argand/color.h>
#include <argand/text_transition.h>

#include <stdlib.h>
#include <string.h>

ArgandWeatherCamera scene_weather_camera(const Scene *scene)
{
    const Camera *c = &scene->camera;
    return (ArgandWeatherCamera){.pose = {.position = {c->position[0], c->position[1], c->position[2]}, .yaw = c->yaw,
                                          .pitch = c->pitch, .roll = c->roll},
                                 .fov_degrees = c->fov, .near_depth = c->near, .far_depth = c->far,
                                 .orthographic = c->orthographic, .span = c->span};
}

ArgandWeatherView scene_view(const Scene *scene)
{
    return (ArgandWeatherView){.size = scene->size, .viewport_rows = scene->viewport_rows, .camera = scene_weather_camera(scene),
                               .now = scene->now};
}

ArgandLayerViewFrame scene_frame(const Scene *scene)
{
    return (ArgandLayerViewFrame){.cells = scene->size, .now = scene->now, .motion = ARGAND_MOTION_FULL};
}

ArgandLayerCamera scene_layer_view(const Scene *scene)
{
    const ArgandWeatherView view = scene_view(scene);
    ArgandLayerCamera out = {0};
    argand_weather_view_camera(&view, &out);
    return out;
}

bool scene_project(const Scene *scene, const double world[3], double out[3])
{
    const ArgandWeatherView view = scene_view(scene);
    bool visible = false;
    ArgandVec3 p;
    if (argand_weather_view_project(&view, ARGAND_WEATHER_TRIG_TABLE, (ArgandVec3){world[0], world[1], world[2]}, &visible, &p) ||
        !visible)
        return false;
    out[0] = p.x;
    out[1] = p.y;
    out[2] = p.z;
    return true;
}

ArgandWeatherOptions scene_weather_options(const Scene *scene, const char *weather)
{
    size_t index = 0;
    ArgandWeatherInfo info = {0};
    if (argand_weather_find(weather, &index) == ARGAND_RESULT_OK) argand_weather_info(index, &info);
    ArgandWeatherOptions o = {.set = ARGAND_WEATHER_SET_CAMERA | ARGAND_WEATHER_SET_VIEWPORT, .camera = scene_weather_camera(scene),
                              .viewport_rows = scene->viewport_rows};
    if (scene->seeded && (info.parameters & ARGAND_WEATHER_SET_SEED)) {
        o.set |= ARGAND_WEATHER_SET_SEED;
        o.seed = scene->seed;
    }
    if (scene->life_min_ms && (info.parameters & ARGAND_WEATHER_SET_LIFETIME)) {
        o.set |= ARGAND_WEATHER_SET_LIFETIME;
        o.lifetime_min_ms = scene->life_min_ms;
        o.lifetime_max_ms = scene->life_max_ms;
    }
    if (scene->reemit_count && (info.parameters & ARGAND_WEATHER_SET_REEMIT)) {
        o.set |= ARGAND_WEATHER_SET_REEMIT;
        o.reemit = (ArgandWeatherReemit){.at_us = scene->reemit_us, .tile = scene->reemit_tile, .count = scene->reemit_count,
                                         .velocity = {scene->reemit_velocity[0], scene->reemit_velocity[1], scene->reemit_velocity[2]}};
    }
    if (scene->inks) {
        o.set |= ARGAND_WEATHER_SET_INKS;
        o.inks = scene->inks;
    }
    return o;
}

/* The ink wheel: the SDK's stock wheel, or (WHEEL_SDK) the same OKLCH
 * wheel from argand_color_to_rgba, so a conversion that reproduces the wheel's
 * fixed-point rounding replaces it without touching any painter. */
WheelSource wheel_source = WHEEL_TABLE;

const ArgandRgba *scene_inks(void)
{
    static ArgandRgba wheel[360];
    if (wheel_source != WHEEL_SDK) return NULL;
    for (int h = 0; h < 360; ++h) {
        ArgandRgba out = {0, 0, 0, 255};
        argand_text_transition_wheel(.83, .1, h, &out);
        const ArgandColor c = {.space = ARGAND_COLOR_OKLCH, .channel = {.83, .1, h, 0}, .alpha = 1};
        argand_color_to_rgba(c, ARGAND_GAMUT_REDUCE_CHROMA, &out);
        out.alpha = 255;
        wheel[h] = out;
    }
    return wheel;
}

int volume_dump(const ArgandParticleEmitter *emitter, const char *path)
{
    size_t count;
    if (argand_particle_emitter_states(emitter, NULL, 0, &count) != ARGAND_RESULT_OK) return 0;
    static ArgandParticleState states[4096];
    if (count > 4096 || argand_particle_emitter_states(emitter, states, 4096, &count) != ARGAND_RESULT_OK) return 0;
    FILE *out = fopen(path, "w");
    if (!out) return 0;
    for (size_t i = 0; i < count; ++i) {
        const ArgandParticleState *p = &states[i];
        fprintf(out, "%llu\t%u", (unsigned long long)p->serial + 1, p->phase == 2 ? 2u : 1u);
        for (int k = 0; k < 3; ++k) fprintf(out, "\t%lld", (long long)llround(p->position[k] * 65536));
        for (int k = 0; k < 3; ++k) fprintf(out, "\t%lld", (long long)llround(p->velocity[k] * 65536));
        fprintf(out, "\t%u\t%u\n", p->born_step, p->life_steps);
    }
    return fclose(out) == 0;
}
