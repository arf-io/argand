#include "particle_internal.h"

#include "fp_environment_internal.h"

#include <math.h>

#if defined(__clang__) && !defined(__wasm__)
#pragma STDC FENV_ACCESS ON
#elif defined(_MSC_VER)
#pragma fenv_access(on)
#endif

ArgandResult argand_particle_effect_motion_validate(const ArgandParticleEffectMotion *motion)
{
    fenv_t saved;
    if (!argand_begin_standard_fp(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    const bool radial = !motion->radial ||
        (motion->direction_turns >= 0 && motion->direction_turns < 1 &&
         motion->sweep_turns >= 0 && motion->sweep_turns <= 1 &&
         motion->speed_min >= 0 && motion->speed_min <= motion->speed_max && isfinite(motion->speed_max));
    const bool sway = isfinite(motion->sway_amplitude.x) && isfinite(motion->sway_amplitude.y);
    if (!argand_finish_standard_fp(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    return radial && sway ? ARGAND_RESULT_OK : ARGAND_RESULT_INVALID_ARGUMENT;
}

static void configure_burst(ArgandParticleEffectOptions *options)
{
    ArgandParticleEmitterOptions *emitter = &options->view.emitter;
    emitter->origin = (ArgandParticleRange){.min={16,4},.max={16,4}};
    emitter->period_us = 0;
    emitter->births_per_tick = 24;
    emitter->lifetime_min_us = 350000;
    emitter->lifetime_max_us = 650000;
    emitter->birth_color = (ArgandRgba){255,231,172,255};
    emitter->end_color = (ArgandRgba){255,114,46,0};
    emitter->color_easing = ARGAND_EASE_OUT;
    options->motion.radial = true;
    options->motion.sweep_turns = 1;
    options->motion.speed_min = 6;
    options->motion.speed_max = 14;
}

static void configure_fall(ArgandParticleEffectOptions *options)
{
    ArgandParticleEmitterOptions *emitter = &options->view.emitter;
    emitter->origin = (ArgandParticleRange){.min={0,0},.max={32,0}};
    emitter->births_per_tick = 3;
    emitter->period_us = 90000;
    emitter->velocity = (ArgandParticleRange){.min={1,13},.max={3,19}};
    emitter->lifetime_min_us = 400000;
    emitter->lifetime_max_us = 850000;
    emitter->birth_color = (ArgandRgba){115,181,219,220};
    emitter->end_color = (ArgandRgba){93,126,168,0};
    options->view.paint.glyph = (ArgandByteView){"/",1};
}

ArgandResult argand_particle_effect_recipe(ArgandParticleRecipe recipe, ArgandParticleEffectOptions *out)
{
    if (!out) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandParticleEffectOptions options = {.view=argand_particle_view_options_default()};
    ArgandParticleEmitterOptions *emitter = &options.view.emitter;
    ArgandParticlePaintOptions *paint = &options.view.paint;
    ArgandParticleEffectMotion *motion = &options.motion;
    switch (recipe) {
    case ARGAND_PARTICLE_RECIPE_BURST:
        configure_burst(&options);
        break;
    case ARGAND_PARTICLE_RECIPE_NOVA:
        configure_burst(&options);
        emitter->births_per_tick = 40;
        emitter->lifetime_max_us = 1000000;
        motion->speed_max = 24;
        paint->trail = (ArgandParticleTrailOptions){.spacing_us=35000,.samples=5};
        break;
    case ARGAND_PARTICLE_RECIPE_GLITTER:
        emitter->origin = (ArgandParticleRange){.min={1,1},.max={31,8}};
        emitter->birth_color = (ArgandRgba){220,199,255,255};
        emitter->end_color = (ArgandRgba){131,157,240,0};
        motion->glitter_period_us = 70000;
        motion->glitter_min_alpha = 56;
        paint->glyph = (ArgandByteView){"+",1};
        break;
    case ARGAND_PARTICLE_RECIPE_RAIN:
        configure_fall(&options);
        paint->trail = (ArgandParticleTrailOptions){.spacing_us=22000,.samples=3};
        break;
    case ARGAND_PARTICLE_RECIPE_SNOW:
        configure_fall(&options);
        emitter->velocity = (ArgandParticleRange){.min={-.3,1.4},.max={.6,3.2}};
        emitter->lifetime_min_us = 2000000;
        emitter->lifetime_max_us = 2800000;
        emitter->capacity = 128;
        emitter->birth_color = (ArgandRgba){232,244,255,235};
        emitter->end_color = (ArgandRgba){205,221,255,0};
        motion->sway_amplitude = (ArgandPoint){1.3,0};
        motion->sway_period_us = 1600000;
        paint->glyph = (ArgandByteView){"*",1};
        break;
    case ARGAND_PARTICLE_RECIPE_EMBERS:
        emitter->origin = (ArgandParticleRange){.min={12,8},.max={20,8}};
        emitter->velocity = (ArgandParticleRange){.min={-2,-7},.max={2,-3}};
        emitter->acceleration = (ArgandPoint){0,1.5};
        emitter->birth_color = (ArgandRgba){255,207,100,255};
        emitter->end_color = (ArgandRgba){180,55,34,0};
        motion->sway_amplitude = (ArgandPoint){.7,0};
        motion->sway_period_us = 900000;
        motion->glitter_period_us = 65000;
        motion->glitter_min_alpha = 145;
        break;
    case ARGAND_PARTICLE_RECIPE_LEAVES:
        configure_fall(&options);
        emitter->births_per_tick = 1;
        emitter->period_us = 190000;
        emitter->lifetime_min_us = 1800000;
        emitter->lifetime_max_us = 3400000;
        emitter->velocity = (ArgandParticleRange){.min={1,1.2},.max={3,2}};
        emitter->acceleration = (ArgandPoint){.1,.25};
        emitter->birth_color = (ArgandRgba){244,170,78,250};
        emitter->end_color = (ArgandRgba){170,78,53,0};
        motion->sway_amplitude = (ArgandPoint){1.6,.3};
        motion->sway_period_us = 1250000;
        paint->glyph = (ArgandByteView){"~",1};
        break;
    case ARGAND_PARTICLE_RECIPE_SPARKS:
        configure_burst(&options);
        motion->direction_turns = .625;
        motion->sweep_turns = .25;
        emitter->acceleration = (ArgandPoint){0,13};
        emitter->lifetime_min_us = 140000;
        emitter->lifetime_max_us = 400000;
        paint->trail = (ArgandParticleTrailOptions){.spacing_us=26000,.samples=3};
        break;
    case ARGAND_PARTICLE_RECIPE_FIREWORK:
        configure_burst(&options);
        emitter->births_per_tick = 56;
        emitter->lifetime_min_us = 650000;
        emitter->lifetime_max_us = 1350000;
        emitter->acceleration = (ArgandPoint){0,7};
        emitter->birth_color = (ArgandRgba){156,224,255,255};
        emitter->end_color = (ArgandRgba){134,125,230,0};
        paint->trail = (ArgandParticleTrailOptions){.spacing_us=42000,.samples=7};
        break;
    default:
        return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    *out = options;
    return ARGAND_RESULT_OK;
}
