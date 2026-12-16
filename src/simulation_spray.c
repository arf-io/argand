#include "simulation_internal.h"
#include "seed_internal.h"

#define ARGAND_SPRAY_VOLUME_LIMIT 1e18
#define ARGAND_DROPLET_VOLUME_MIN 1e-18

static bool valid_spray(const ArgandSprayOptions *options)
{
    return argand_simulation_vector(options->origin) && argand_simulation_vector(options->velocity) &&
        argand_simulation_vector(options->velocity_spread) && argand_simulation_vector(options->acceleration) &&
        options->velocity_spread.x >= 0 && options->velocity_spread.y >= 0 && options->velocity_spread.z >= 0 &&
        isfinite(options->droplet_volume) && options->droplet_volume >= ARGAND_DROPLET_VOLUME_MIN &&
        options->droplet_volume <= ARGAND_SPRAY_VOLUME_LIMIT &&
        options->lifetime_us > 0 && options->lifetime_us <= ARGAND_FLOW_STAGE_TIME_LIMIT;
}

ArgandResult argand_spray_emit(const ArgandSprayOptions *options, double available, size_t capacity,
                      uint64_t first_id, ArgandTimeUs birth, ArgandSprayBatch *out)
{
    if (!options || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (capacity > ARGAND_SPRAY_MAX_DROPLETS) return ARGAND_RESULT_OUT_OF_RANGE;
    fenv_t saved;
    if (!argand_begin_standard_fp(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    if (!valid_spray(options) || !isfinite(available) || available < 0 || available > ARGAND_SPRAY_VOLUME_LIMIT)
        return argand_simulation_finish(&saved,ARGAND_RESULT_INVALID_ARGUMENT);
    size_t low = 0, high = capacity + 1;
    while (high-low > 1) {
        const size_t mid = low + (high-low)/2;
        if (fma(-(double)mid,options->droplet_volume,available) >= 0) low = mid;
        else high = mid;
    }
    if (low && (uint64_t)(low-1) > UINT64_MAX-first_id)
        return argand_simulation_finish(&saved,ARGAND_RESULT_OUT_OF_RANGE);
    const ArgandSprayBatch batch = {.options=*options,.birth_us=birth,.first_id=first_id,.count=low,.emitted_volume=low*options->droplet_volume,
                               .remaining_volume=fma(-(double)low,options->droplet_volume,available)};
    const ArgandResult status = argand_simulation_finish(&saved,ARGAND_RESULT_OK);
    if (status == ARGAND_RESULT_OK) *out = batch;
    return status;
}

static double speed(const ArgandSprayOptions *options, uint64_t id, uint64_t axis,
                    double nominal, double spread)
{
    const uint64_t seed = argand_seed_bits(options->seed,options->stream,id);
    return fma(2*argand_seed_unit(seed,axis,0)-1.0,spread,nominal);
}

static double position(double origin, double velocity, double acceleration, double seconds)
{
    return fma(fma(.5*seconds,acceleration,velocity),seconds,origin);
}

ArgandResult argand_spray_sample(const ArgandSprayBatch *batch, size_t index, ArgandTimeUs now,
                                 bool *active, ArgandSpraySample *out)
{
    if (!batch || !active || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (batch->count > ARGAND_SPRAY_MAX_DROPLETS ||
        (batch->count && (uint64_t)(batch->count-1) > UINT64_MAX-batch->first_id) ||
        index >= batch->count) return ARGAND_RESULT_OUT_OF_RANGE;
    fenv_t saved;
    if (!argand_begin_standard_fp(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    const ArgandSprayOptions *options = &batch->options;
    if (!valid_spray(options)) return argand_simulation_finish(&saved,ARGAND_RESULT_INVALID_ARGUMENT);
    if (now < batch->birth_us || now-batch->birth_us >= options->lifetime_us) {
        const ArgandResult status = argand_simulation_finish(&saved,ARGAND_RESULT_OK);
        if (status == ARGAND_RESULT_OK) *active = false;
        return status;
    }
    const ArgandTimeUs elapsed = now-batch->birth_us;
    const double seconds = (double)elapsed/1000000.0;
    const uint64_t id = batch->first_id+index;
    const ArgandVec3 v = {speed(options,id,0,options->velocity.x,options->velocity_spread.x),
                          speed(options,id,1,options->velocity.y,options->velocity_spread.y),
                          speed(options,id,2,options->velocity.z,options->velocity_spread.z)};
    const ArgandVec3 p = options->origin, a = options->acceleration;
    const ArgandSpraySample sample = {
        .id=id,
        .position={position(p.x,v.x,a.x,seconds),position(p.y,v.y,a.y,seconds),position(p.z,v.z,a.z,seconds)},
        .velocity={fma(a.x,seconds,v.x),fma(a.y,seconds,v.y),fma(a.z,seconds,v.z)},
        .volume=options->droplet_volume,.progress=(double)elapsed/(double)options->lifetime_us
    };
    const ArgandResult status = argand_simulation_finish(&saved,ARGAND_RESULT_OK);
    if (status == ARGAND_RESULT_OK) {
        *out = sample;
        *active = true;
    }
    return status;
}
