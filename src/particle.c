#include "particle_internal.h"

#include <argand/color.h>

#include "animation_internal.h"
#include "fp_environment_internal.h"
#include "scaled_ticks_internal.h"
#include "seed_internal.h"

#include <math.h>
#include "argand_math.h"

ARGAND_DECLARE_ALIGNMENT(ArgandParticleEmitter);
ARGAND_DECLARE_ALIGNMENT(ArgandParticleSample);

ArgandParticleEmitterOptions argand_particle_emitter_options_default(void)
{
    return (ArgandParticleEmitterOptions){
        .period_us=100000,.births_per_tick=1,.capacity=64,
        .lifetime_min_us=800000,.lifetime_max_us=800000,
        .birth_color={171,221,255,255},.end_color={171,221,255,0},.color_easing=ARGAND_LINEAR
    };
}

static bool finite_point(ArgandPoint point)
{
    return isfinite(point.x) && isfinite(point.y);
}

static bool valid_range(ArgandParticleRange range)
{
    return finite_point(range.min) && finite_point(range.max) &&
           range.min.x <= range.max.x && range.min.y <= range.max.y;
}

ArgandResult argand_particle_options_validate(const ArgandParticleEmitterOptions *options)
{
    if (!options || !options->births_per_tick || !options->capacity || !options->lifetime_min_us ||
        options->lifetime_max_us < options->lifetime_min_us ||
        options->color_easing < ARGAND_LINEAR || options->color_easing > ARGAND_BOUNCE_OUT)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (options->capacity > (options->max_capacity ? options->max_capacity : ARGAND_PARTICLE_MAX_CAPACITY) ||
        options->births_per_tick > (options->max_births_per_tick ? options->max_births_per_tick : ARGAND_PARTICLE_MAX_BATCH))
        return ARGAND_RESULT_OUT_OF_RANGE;
    fenv_t saved;
    if (!argand_begin_standard_fp(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    const bool valid = valid_range(options->origin) && valid_range(options->velocity) &&
                       finite_point(options->acceleration) && isfinite(options->stepping.quantum) &&
                       options->stepping.quantum >= 0 && isfinite(options->stepping.limit) &&
                       options->stepping.limit >= 0 &&
                       (!options->stepping.rate || (options->program && options->program->birth &&
                                                    options->program->spawn));
    if (!argand_finish_standard_fp(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    return valid ? ARGAND_RESULT_OK : ARGAND_RESULT_INVALID_ARGUMENT;
}

static ArgandResult create_emitter(const ArgandAllocator *provided, const ArgandParticleEmitterOptions *options,
                                   const ArgandParticleEffectMotion *motion, ArgandParticleEmitter **out)
{
    ArgandAllocator allocator;
    if (!out || !argand_allocator_get(provided,&allocator)) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandResult valid = argand_particle_options_validate(options);
    if (valid != ARGAND_RESULT_OK) return valid;
    if (motion) valid = argand_particle_effect_motion_validate(motion);
    if (valid != ARGAND_RESULT_OK) return valid;
    ArgandParticleEmitter *emitter = argand_allocate(&allocator,sizeof(*emitter),ARGAND_ALIGNMENT(ArgandParticleEmitter));
    if (!emitter) return ARGAND_RESULT_ALLOCATION_FAILED;
    *emitter = (ArgandParticleEmitter){.allocator=allocator,.options=*options};
    if (motion) emitter->motion = *motion;
    if (options->stepping.rate) {
        const ArgandResult stepped = argand_particle_stepping_create(emitter);
        if (stepped != ARGAND_RESULT_OK) {
            argand_release(&allocator,emitter,sizeof(*emitter),ARGAND_ALIGNMENT(ArgandParticleEmitter));
            return stepped;
        }
    }
    *out = emitter;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_particle_emitter_create(const ArgandAllocator *provided, const ArgandParticleEmitterOptions *options,
                                            ArgandParticleEmitter **out)
{
    return create_emitter(provided,options,NULL,out);
}

ArgandResult argand_particle_effect_emitter_create(const ArgandAllocator *allocator, const ArgandParticleEffectOptions *options,
                                                   ArgandParticleEmitter **out)
{
    if (!options || options->view.emitter.stepping.rate) return ARGAND_RESULT_INVALID_ARGUMENT;
    return create_emitter(allocator,&options->view.emitter,&options->motion,out);
}

void argand_particle_emitter_destroy(ArgandParticleEmitter *emitter)
{
    if (!emitter) return;
    const ArgandAllocator allocator = emitter->allocator;
    argand_particle_stepping_destroy(emitter);
    argand_release(&allocator,emitter,sizeof(*emitter),ARGAND_ALIGNMENT(ArgandParticleEmitter));
}

static uint64_t last_id(const ArgandParticleEmitterOptions *options)
{
    const uint64_t maximum = options->emission_limit ? options->emission_limit-1 : UINT64_MAX;
    const uint64_t batch_last = options->births_per_tick-1;
    return !options->period_us && batch_last < maximum ? batch_last : maximum;
}

static bool born_at(const ArgandParticleEmitterOptions *options, uint64_t id, ArgandTimeUs *out)
{
    if (id > last_id(options)) return false;
    const uint64_t batch = id/options->births_per_tick;
    if (options->period_us && batch > (UINT64_MAX-options->start_us)/options->period_us)
        return false;
    *out = options->start_us+batch*options->period_us;
    return true;
}

ArgandParticleRangeId argand_particle_recent(const ArgandParticleEmitter *emitter, ArgandTimeUs now)
{
    const ArgandParticleEmitterOptions *options = &emitter->options;
    if (now < options->start_us) return (ArgandParticleRangeId){0};
    const uint64_t latest_batch = options->period_us ? (now-options->start_us)/options->period_us : 0;
    const uint64_t maximum = last_id(options);
    const uint64_t batch_size = options->births_per_tick;
    uint64_t last = maximum;
    if (latest_batch < maximum/batch_size)
        last = latest_batch*batch_size+(batch_size-1);
    const size_t count = last < options->capacity-1 ? (size_t)last+1 : options->capacity;
    return (ArgandParticleRangeId){last-(count-1),count};
}

/* Each property gets its own draw in a stream. Using a second seed mix
 * keeps the caller's stream separate from the per-property substream. */
static double custom_unit(const ArgandParticleEmitterOptions *options, uint64_t id, uint64_t channel)
{
    const double value = options->random.unit(options->random.context,options->seed,id,channel);
    return value >= 0 && value < 1 ? value : 0;
}

static uint64_t particle_bits(const ArgandParticleEmitterOptions *options, uint64_t id, uint64_t channel)
{
    if (options->random.unit) return (uint64_t)(custom_unit(options,id,channel)*9007199254740992.) << 11;
    const uint64_t stream_seed = argand_seed_bits(options->seed,options->stream,0);
    return argand_seed_bits(stream_seed,channel,id);
}

static double particle_unit(const ArgandParticleEmitterOptions *options, uint64_t id, uint64_t channel)
{
    if (options->random.unit) return custom_unit(options,id,channel);
    return (double)(particle_bits(options,id,channel) >> 11) / 9007199254740992.;
}

ArgandResult argand_particle_random(const ArgandParticleContext *context, uint64_t id, uint64_t salt, double *out)
{
    if (!context || !context->options || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandParticleEmitterOptions *options = context->options;
    if (options->random.unit) {
        const double value = options->random.unit(options->random.context,options->seed,id,salt);
        if (!(value >= 0 && value < 1)) return ARGAND_RESULT_OUT_OF_RANGE;
        *out = value;
        return ARGAND_RESULT_OK;
    }
    *out = particle_unit(options,id,salt);
    return ARGAND_RESULT_OK;
}

bool argand_particle_alive(const ArgandParticleEmitter *emitter, uint64_t id, ArgandTimeUs now, ArgandParticleAge *out)
{
    const ArgandParticleEmitterOptions *options = &emitter->options;
    ArgandTimeUs birth;
    if (!born_at(options,id,&birth) || now < birth) return false;
    const ArgandTimeUs age = now-birth;
    const ArgandTimeUs variation = options->lifetime_max_us-options->lifetime_min_us;
    ArgandTimeUs offset = 0;
    if (variation && options->random.unit) {
        const double scaled = floor(custom_unit(options,id,0)*((double)variation+1));
        offset = scaled >= (double)variation ? variation : (ArgandTimeUs)scaled;
    } else if (variation) offset = particle_bits(options,id,0)%(variation+1);
    const ArgandTimeUs lifetime = options->lifetime_min_us+offset;
    if (age >= lifetime) return false;
    *out = (ArgandParticleAge){birth,lifetime,age};
    return true;
}

static ArgandPoint random_point(const ArgandParticleEmitterOptions *options, ArgandParticleRange range,
                             uint64_t id, uint64_t channel)
{
    const double x = particle_unit(options,id,channel);
    const double y = particle_unit(options,id,channel+1);
    return (ArgandPoint){argand_animation_mix(range.min.x,range.max.x,x),argand_animation_mix(range.min.y,range.max.y,y)};
}

static const double turn_radians = 0x1.921fb54442d18p+2;

static int turn_quadrant(double turn)
{
    return (int)floor(turn*4+.5);
}

static ArgandPoint quadrant_vector(int quadrant, double radians)
{
    const double x = argand_cos(radians), y = argand_sin(radians);
    switch ((unsigned)quadrant%4) {
    case 1: return (ArgandPoint){-y,x};
    case 2: return (ArgandPoint){-x,-y};
    case 3: return (ArgandPoint){y,-x};
    default: return (ArgandPoint){x,y};
    }
}

static ArgandPoint initial_velocity(const ArgandParticleEmitter *emitter, uint64_t id)
{
    const ArgandParticleEmitterOptions *options = &emitter->options;
    const ArgandParticleEffectMotion *motion = &emitter->motion;
    if (!motion->radial) return random_point(options,options->velocity,id,3);
    const double draw = particle_unit(options,id,5);
    const int quadrant = turn_quadrant(motion->direction_turns + motion->sweep_turns*draw);
    ArgandScaledSum arc = {0};
    argand_scaled_add(&arc,argand_scaled_term(motion->direction_turns,0));
    argand_scaled_add(&arc,argand_scaled_term(-.25*quadrant,0));
    argand_scaled_add_product(&arc,argand_scaled_term(motion->sweep_turns,0),argand_scaled_term(draw,0));
    /* Convert the exact turn residual before rounding. A fractional turn
     * below the smallest double can still give a representable angle. */
    ArgandScaledSum radians = {0};
    argand_scaled_add_sum(&radians,&arc,argand_scaled_term(turn_radians,0));
    const ArgandScaledTerm unit = {.5,1};
    const ArgandScaledSum divisor = {.partials={unit},.count=1};
    const ArgandPoint direction = quadrant_vector(quadrant,argand_scaled_quotient(&radians,&divisor,unit));
    const double speed = argand_animation_mix(motion->speed_min,motion->speed_max,particle_unit(options,id,6));
    return (ArgandPoint){direction.x*speed,direction.y*speed};
}

static ArgandPoint shifted_wave(double phase, ArgandTimeUs ticks, double step, double approximate_offset,
                           ArgandTimeUs period, const ArgandScaledSum *divisor, ArgandScaledTerm divisor_value)
{
    const int quadrant = turn_quadrant(phase+approximate_offset);
    /* The seed phase is an exact multiple of 2^-53. Subtract the nearby
     * quadrant first, then combine the dyadic phase with integer clock
     * ticks before division. This keeps tiny shifts at a turning point. */
    ArgandScaledSum numerator = {0};
    argand_scaled_add_tick_product(&numerator,phase-.25*quadrant,period,1);
    argand_scaled_add_tick_product(&numerator,step,ticks,1);
    ArgandScaledSum radians = {0};
    argand_scaled_add_sum(&radians,&numerator,argand_scaled_term(turn_radians,0));
    return quadrant_vector(quadrant,argand_scaled_quotient(&radians,divisor,divisor_value));
}

typedef struct ParticleSway {
    double cosine, midpoint_cosine, half_step_sine;
    ArgandTimeUs period;
} ParticleSway;

static ParticleSway sway_at(const ArgandParticleEmitter *emitter, uint64_t id, ArgandTimeUs age)
{
    const ArgandTimeUs period = emitter->motion.sway_period_us;
    const double phase = particle_unit(&emitter->options,id,7);
    const ArgandTimeUs remainder = age%period;
    const bool backward = remainder > period/2;
    const ArgandTimeUs ticks = backward ? period-remainder : remainder;
    const double step = backward ? -1. : 1.;
    const double approximate = step*(double)ticks/(double)period;
    ArgandScaledSum divisor = {0};
    argand_scaled_add_tick_product(&divisor,1,period,1);
    const ArgandScaledTerm divisor_value = argand_scaled_value(&divisor);
    const ArgandPoint current = shifted_wave(phase,ticks,step,approximate,period,&divisor,divisor_value);
    ParticleSway wave = {.cosine=current.x,.period=period};
    if (!ticks) return wave;

    /* sin(a+d)-sin(a) = 2*cos(a+d/2)*sin(d/2). The signed clock
     * remainder and this identity preserve both ends of a long cycle. */
    const ArgandPoint midpoint = shifted_wave(phase,ticks,step*.5,approximate*.5,period,&divisor,divisor_value);
    ArgandScaledSum half_ticks = {0};
    argand_scaled_add_tick_product(&half_ticks,step*.5*turn_radians,ticks,1);
    const double radians = argand_scaled_quotient(&half_ticks,&divisor,divisor_value);
    wave.midpoint_cosine = midpoint.x;
    wave.half_step_sine = argand_sin(radians);
    return wave;
}

static bool same_color(ArgandRgba a, ArgandRgba b)
{
    return a.red == b.red && a.green == b.green && a.blue == b.blue && a.alpha == b.alpha;
}

static ArgandResult color_at(const ArgandParticleEmitterOptions *options, double progress, ArgandRgba *out)
{
    if (progress == 0 || same_color(options->birth_color,options->end_color)) {
        *out = options->birth_color;
        return ARGAND_RESULT_OK;
    }
    double weight;
    (void)argand_ease(options->color_easing,progress,&weight);
    if (weight == 0 || weight == 1) {
        *out = weight == 0 ? options->birth_color : options->end_color;
        return ARGAND_RESULT_OK;
    }
    ArgandColor mixed;
    const ArgandColorInterpolation policy = {.space=ARGAND_COLOR_LINEAR_SRGB,.gamut=ARGAND_GAMUT_CLIP,
                                             .hue=ARGAND_HUE_SHORTER,.alpha=ARGAND_ALPHA_PREMULTIPLIED};
    const ArgandResult result = argand_color_mix(argand_color_from_rgba(options->birth_color),
                                                 argand_color_from_rgba(options->end_color),weight,policy,&mixed);
    return result == ARGAND_RESULT_OK ? argand_color_to_rgba(mixed,ARGAND_GAMUT_CLIP,out) : result;
}

static double divide_motion(const ArgandScaledSum *sum, double units, bool preserve_cell)
{
    const ArgandScaledTerm scale = argand_scaled_term(units,0);
    const ArgandScaledSum divisor = {.partials={scale},.count=1};
    const double nearest = argand_scaled_quotient(sum,&divisor,scale);
    /* Nearest rounding can move a point across a cell boundary only
     * by landing on that boundary. Keep the exact side for painting. */
    if (preserve_cell && nearest >= INT32_MIN && nearest <= (double)INT32_MAX+1 &&
        floor(nearest) == nearest && argand_scaled_compare_boundary(sum,&divisor,nearest) < 0)
        return nextafter(nearest,-INFINITY);
    return nearest;
}

static void add_wave_product(ArgandScaledSum *sum, double amplitude, double component, double factor, ArgandScaledTerm scale)
{
    if (!amplitude || !component || !factor) return;
    ArgandScaledSum contribution = {0};
    argand_scaled_add_product(&contribution,argand_scaled_term(amplitude,0),argand_scaled_term(component,0));
    ArgandScaledSum weighted = {0};
    argand_scaled_add_sum(&weighted,&contribution,argand_scaled_term(factor,0));
    argand_scaled_add_sum(sum,&weighted,scale);
}

static double sway_speed(double velocity, double acceleration, ArgandTimeUs age, double amplitude, ParticleSway wave)
{
    /* Use a common denominator of one million times the sway period.
     * Keep the oscillator derivative and ballistic speed together through
     * the range check, even when an individual contribution is huge. */
    ArgandScaledSum numerator = {0}, divisor = {0};
    argand_scaled_add_tick_product(&numerator,velocity,1000000,wave.period);
    argand_scaled_add_tick_product(&numerator,acceleration,age,wave.period);
    add_wave_product(&numerator,amplitude,wave.cosine,turn_radians,argand_scaled_term(1000000000000.,0));
    argand_scaled_add_tick_product(&divisor,1000000.,wave.period,1);
    return argand_scaled_quotient(&numerator,&divisor,argand_scaled_value(&divisor));
}

static void motion_at(double origin, double velocity, double acceleration, ArgandTimeUs age,
                      double amplitude, ParticleSway wave,
                      bool preserve_cell, double *position, double *speed)
{
    *position = origin;
    *speed = velocity;
    /* For u integer microseconds, use common denominators 2e12 and 1e6
     * for position and velocity. The integer products stay exact even
     * when u or u squared exceeds the precision of a double. */
    if ((age && (velocity || acceleration)) || (amplitude && wave.midpoint_cosine && wave.half_step_sine)) {
        ArgandScaledSum numerator = {0};
        const ArgandScaledTerm scale = argand_scaled_term(2000000000000.,0);
        argand_scaled_add_product(&numerator,argand_scaled_term(origin,0),scale);
        argand_scaled_add_tick_product(&numerator,velocity,age,2000000);
        argand_scaled_add_tick_product(&numerator,acceleration,age,age);
        add_wave_product(&numerator,amplitude,wave.midpoint_cosine,2*wave.half_step_sine,scale);
        *position = divide_motion(&numerator,2000000000000.,preserve_cell);
    }
    if (amplitude && wave.cosine) *speed = sway_speed(velocity,acceleration,age,amplitude,wave);
    else if (age && acceleration) {
        ArgandScaledSum derivative = {0};
        const ArgandScaledTerm scale = argand_scaled_term(1000000.,0);
        argand_scaled_add_product(&derivative,argand_scaled_term(velocity,0),scale);
        argand_scaled_add_tick_product(&derivative,acceleration,age,1);
        *speed = divide_motion(&derivative,1000000.,false);
    }
}

ArgandResult argand_particle_sample_age(const ArgandParticleEmitter *emitter, uint64_t id, ArgandParticleAge age,
                                 bool preserve_cell, ArgandParticleSample *out)
{
    fenv_t saved;
    if (!argand_begin_standard_fp(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    const ArgandParticleEmitterOptions *options = &emitter->options;
    const ArgandPoint origin = random_point(options,options->origin,id,1);
    const ArgandPoint velocity = initial_velocity(emitter,id);
    const ArgandPoint acceleration = options->acceleration;
    const ArgandParticleEffectMotion *motion = &emitter->motion;
    ParticleSway wave = {0};
    if (motion->sway_period_us && (motion->sway_amplitude.x || motion->sway_amplitude.y))
        wave = sway_at(emitter,id,age.age);
    ArgandParticleSample sample = {.id=id,.born_us=age.born,.age_us=age.age,.lifetime_us=age.lifetime};
    motion_at(origin.x,velocity.x,acceleration.x,age.age,motion->sway_amplitude.x,wave,
              preserve_cell,&sample.position.x,&sample.velocity.x);
    motion_at(origin.y,velocity.y,acceleration.y,age.age,motion->sway_amplitude.y,wave,
              preserve_cell,&sample.position.y,&sample.velocity.y);
    ArgandResult result = ARGAND_RESULT_OUT_OF_RANGE;
    if (finite_point(sample.position) && finite_point(sample.velocity)) {
        sample.progress = argand_animation_progress(age.age,age.lifetime);
        result = color_at(options,sample.progress,&sample.color);
        if (result == ARGAND_RESULT_OK && motion->glitter_period_us) {
            const unsigned low = motion->glitter_min_alpha;
            const uint64_t key = particle_bits(options,id,8);
            const unsigned alpha = low + argand_seed_bits(key,0,age.age/motion->glitter_period_us)%(256-low);
            sample.color.alpha = (uint8_t)((sample.color.alpha*alpha+127)/255);
        }
    }
    sample.opacity = sample.color.alpha/255.0;
    if (!argand_finish_standard_fp(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    if (result == ARGAND_RESULT_OK) *out = sample;
    return result;
}

ArgandResult argand_particle_evaluate(const ArgandParticleEmitter *emitter, uint64_t id, ArgandParticleAge age, ArgandTimeUs now,
                                      bool preserve_cell, ArgandParticleSample *out, bool *alive)
{
    ArgandParticleSample sample;
    ArgandResult result = argand_particle_sample_age(emitter,id,age,preserve_cell,&sample);
    if (result != ARGAND_RESULT_OK) return result;
    bool live = true;
    const ArgandParticleProgram *program = emitter->options.program;
    if (program && program->evaluate) {
        const ArgandParticleContext context = {.options=&emitter->options,.now=now};
        result = program->evaluate(program->context,&context,&sample,&live);
        if (result != ARGAND_RESULT_OK) return result;
    }
    *alive = live;
    if (live) *out = sample;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_particle_emitter_particle(const ArgandParticleEmitter *emitter, uint64_t id, ArgandTimeUs now,
                                              bool *alive, ArgandParticleSample *out)
{
    if (!emitter || !alive || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (emitter->states) return ARGAND_RESULT_WRONG_PHASE;
    ArgandParticleAge age;
    if (!argand_particle_alive(emitter,id,now,&age)) {
        *alive = false;
        return ARGAND_RESULT_OK;
    }
    return argand_particle_evaluate(emitter,id,age,now,false,out,alive);
}

static ArgandResult recent_samples(const ArgandParticleEmitter *emitter, ArgandTimeUs now, ArgandParticleSample *samples,
                                   size_t *count)
{
    const ArgandParticleRangeId range = argand_particle_recent(emitter,now);
    *count = 0;
    for (size_t i = 0; i < range.count; ++i) {
        const uint64_t id = range.first+i;
        ArgandParticleAge age;
        if (!argand_particle_alive(emitter,id,now,&age)) continue;
        ArgandParticleSample sample;
        bool live;
        const ArgandResult result = argand_particle_evaluate(emitter,id,age,now,false,&sample,&live);
        if (result != ARGAND_RESULT_OK) return result;
        if (!live) continue;
        if (samples) samples[*count] = sample;
        ++*count;
    }
    return ARGAND_RESULT_OK;
}

ArgandResult argand_particle_emitter_sample(const ArgandParticleEmitter *emitter, ArgandTimeUs now,
                                            ArgandParticleSample *samples, size_t capacity, size_t *count)
{
    if (!emitter || !count || (!samples && capacity)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (emitter->states) return ARGAND_RESULT_WRONG_PHASE;
    size_t live;
    ArgandResult result = recent_samples(emitter,now,NULL,&live);
    if (result != ARGAND_RESULT_OK) return result;
    *count = live;
    if (!samples) return ARGAND_RESULT_OK;
    if (capacity < live) return ARGAND_RESULT_INSUFFICIENT_BUFFER;
    return recent_samples(emitter,now,samples,&live);
}

ArgandResult argand_particle_trail_validate(ArgandParticleTrailOptions trail)
{
    if (trail.samples > (trail.max_samples ? trail.max_samples : ARGAND_PARTICLE_MAX_TRAIL_SAMPLES)) return ARGAND_RESULT_OUT_OF_RANGE;
    if (trail.samples && !trail.spacing_us) return ARGAND_RESULT_INVALID_ARGUMENT;
    return ARGAND_RESULT_OK;
}

uint32_t argand_particle_trail_count(ArgandParticleAge age, ArgandParticleTrailOptions trail)
{
    if (!trail.samples) return 0;
    const uint64_t possible = age.age/trail.spacing_us;
    return possible < trail.samples ? (uint32_t)possible : trail.samples;
}

ArgandResult argand_particle_emitter_trail(const ArgandParticleEmitter *emitter, uint64_t id, ArgandTimeUs now,
                                           ArgandParticleTrailOptions trail, ArgandParticleSample *samples,
                                           size_t capacity, size_t *count)
{
    if (!emitter || !count || (!samples && capacity)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (emitter->states) return ARGAND_RESULT_WRONG_PHASE;
    const ArgandResult valid = argand_particle_trail_validate(trail);
    if (valid != ARGAND_RESULT_OK) return valid;
    ArgandParticleAge head;
    if (!argand_particle_alive(emitter,id,now,&head)) {
        *count = 0;
        return ARGAND_RESULT_OK;
    }
    ArgandParticleSample head_sample;
    bool head_live;
    const ArgandResult head_result = argand_particle_evaluate(emitter,id,head,now,false,&head_sample,&head_live);
    if (head_result != ARGAND_RESULT_OK) return head_result;
    if (!head_live) {
        *count = 0;
        return ARGAND_RESULT_OK;
    }
    const uint32_t length = argand_particle_trail_count(head,trail);
    /* Staged so a sample past its life leaves the caller's buffer as it was: on the stack up to the stock limit,
     * from the emitter's allocator past it. */
    ArgandParticleSample local[ARGAND_PARTICLE_MAX_TRAIL_SAMPLES], *staged = local;
    const size_t staged_bytes = (size_t)length * sizeof(*staged);
    if (length > ARGAND_PARTICLE_MAX_TRAIL_SAMPLES) {
        if (staged_bytes / sizeof(*staged) != length) return ARGAND_RESULT_OUT_OF_RANGE;
        staged = argand_allocate(&emitter->allocator,staged_bytes,ARGAND_ALIGNMENT(ArgandParticleSample));
        if (!staged) return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    ArgandResult result = ARGAND_RESULT_OK;
    bool live = true;
    for (uint32_t i = 0; i < length && result == ARGAND_RESULT_OK && live; ++i) {
        ArgandParticleAge age = head;
        age.age -= (length-i)*trail.spacing_us;
        result = argand_particle_evaluate(emitter,id,age,now-(length-i)*trail.spacing_us,false,&staged[i],&live);
    }
    if (result == ARGAND_RESULT_OK) {
        *count = live ? length : 0;
        if (live && samples) {
            if (capacity < length) result = ARGAND_RESULT_INSUFFICIENT_BUFFER;
            else for (uint32_t i = 0; i < length; ++i) samples[i] = staged[i];
        }
    }
    if (staged != local) argand_release(&emitter->allocator,staged,staged_bytes,ARGAND_ALIGNMENT(ArgandParticleSample));
    return result;
}

static void earliest(ArgandDeadline *deadline, ArgandTimeUs time)
{
    if (!deadline->scheduled || time < deadline->at) *deadline = (ArgandDeadline){.scheduled=true,.at=time};
}

ArgandResult argand_particle_emitter_deadline(const ArgandParticleEmitter *emitter, ArgandTimeUs now,
                                              ArgandMotionPolicy motion, ArgandTimeUs interval, ArgandDeadline *out)
{
    if (!emitter || !out || (motion != ARGAND_MOTION_FULL && motion != ARGAND_MOTION_REDUCED))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (emitter->states) return ARGAND_RESULT_WRONG_PHASE;
    const ArgandParticleRangeId range = argand_particle_recent(emitter,now);
    ArgandDeadline deadline = {0};
    if (!range.count) earliest(&deadline,emitter->options.start_us);
    else {
        const uint64_t last = range.first+(range.count-1);
        ArgandTimeUs birth;
        if (last != UINT64_MAX && born_at(&emitter->options,last+1,&birth) && birth > now)
            earliest(&deadline,birth);
    }
    bool has_live = false;
    for (size_t i = 0; i < range.count; ++i) {
        ArgandParticleAge age;
        if (!argand_particle_alive(emitter,range.first+i,now,&age)) continue;
        has_live = true;
        if (age.lifetime <= UINT64_MAX-age.born) earliest(&deadline,age.born+age.lifetime);
        const ArgandTimeUs glitter = emitter->motion.glitter_period_us;
        if (motion == ARGAND_MOTION_FULL && glitter) {
            const ArgandTimeUs wait = glitter-age.age%glitter;
            if (wait <= UINT64_MAX-now) earliest(&deadline,now+wait);
        }
    }
    if (has_live && motion == ARGAND_MOTION_FULL) {
        if (!interval) interval = 16000;
        if (interval <= UINT64_MAX-now) earliest(&deadline,now+interval);
    }
    *out = deadline;
    return ARGAND_RESULT_OK;
}
