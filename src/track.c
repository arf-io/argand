#include "animation_internal.h"
#include "seed_internal.h"
#include "timeline_internal.h"

#include <math.h>

static ArgandTrackRate rate_default(ArgandTrackRate rate)
{
    return !rate.numerator && !rate.denominator ? (ArgandTrackRate){.numerator=1,.denominator=1} : rate;
}

static bool rate_less(ArgandTrackRate a, ArgandTrackRate b)
{
    return (uint64_t)a.numerator * b.denominator < (uint64_t)b.numerator * a.denominator;
}

ArgandResult argand_track_rate_limit(ArgandTrackRate requested, ArgandTrackRate minimum,
                                     ArgandTrackRate maximum, ArgandTrackRate *out)
{
    requested = rate_default(requested);
    minimum = rate_default(minimum);
    maximum = rate_default(maximum);
    if (!out || !requested.denominator || !minimum.denominator || !maximum.denominator ||
        rate_less(maximum,minimum)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (rate_less(requested,minimum)) requested = minimum;
    else if (rate_less(maximum,requested)) requested = maximum;
    *out = requested;
    return ARGAND_RESULT_OK;
}

static ArgandResult scale_time(ArgandTimeUs time, ArgandTrackRate rate, ArgandTimeUs *out)
{
    rate = rate_default(rate);
    if (!rate.numerator) {
        *out = 0;
        return ARGAND_RESULT_OK;
    }
    const ArgandTimeUs whole = time / rate.denominator;
    const ArgandTimeUs tail = (time % rate.denominator) * rate.numerator / rate.denominator;
    if (whole > (UINT64_MAX - tail) / rate.numerator) return ARGAND_RESULT_OUT_OF_RANGE;
    *out = whole * rate.numerator + tail;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_track_time_validated(const ArgandTrackTime *timing, ArgandTimeUs elapsed, ArgandTimeUs *out)
{
    ArgandTimeUs budget;
    const ArgandResult result = scale_time(elapsed,timing->rate,&budget);
    if (result != ARGAND_RESULT_OK) return result;
    if (timing->quantum_us) budget -= budget % timing->quantum_us;
    ArgandTimeUs source = 0;
    for (size_t i = 0; i < timing->count; ++i) {
        const ArgandTrackEdit edit = timing->edits[i];
        const ArgandTimeUs distance = edit.at_us - source;
        if (budget < distance) break;
        budget -= distance;
        source = edit.at_us;
        if (edit.kind == ARGAND_TRACK_SKIP) {
            source += edit.length_us;
        } else if (budget < edit.length_us) {
            budget = 0;
            break;
        } else {
            budget -= edit.length_us;
        }
    }
    if (source > UINT64_MAX - budget) return ARGAND_RESULT_OUT_OF_RANGE;
    *out = source + budget;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_track_time(const ArgandTrackTime *timing, ArgandTimeUs elapsed_us, ArgandTimeUs *out)
{
    if (!out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!timing) {
        *out = elapsed_us;
        return ARGAND_RESULT_OK;
    }
    if (!rate_default(timing->rate).denominator || (timing->count && !timing->edits))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (timing->count > SIZE_MAX / sizeof(ArgandTrackEdit)) return ARGAND_RESULT_OUT_OF_RANGE;
    ArgandTimeUs cursor = 0;
    for (size_t i = 0; i < timing->count; ++i) {
        const ArgandTrackEdit edit = timing->edits[i];
        if (edit.kind < ARGAND_TRACK_DWELL || edit.kind > ARGAND_TRACK_SKIP ||
            !edit.length_us || edit.at_us < cursor) return ARGAND_RESULT_INVALID_ARGUMENT;
        cursor = edit.at_us;
        if (edit.kind == ARGAND_TRACK_SKIP) {
            if (cursor > UINT64_MAX - edit.length_us) return ARGAND_RESULT_OUT_OF_RANGE;
            cursor += edit.length_us;
        }
    }
    return argand_track_time_validated(timing,elapsed_us,out);
}

ArgandResult argand_random_track_sample(const ArgandRandomTrack *track, ArgandTimeUs at_us, double *out)
{
    if (!out || !track || !track->interval_us || !isfinite(track->from) || !isfinite(track->to))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    const uint64_t index = at_us / track->interval_us;
    const ArgandTimeUs extra = at_us % track->interval_us;
    double unit = argand_seed_unit(track->seed,track->stream,index);
    if (track->smooth && extra) {
        const double ratio = (double)extra / (double)track->interval_us;
        const double weight = ratio * ratio * (3 - 2 * ratio);
        unit = argand_animation_mix(unit,argand_seed_unit(track->seed,track->stream,index+1),weight);
    }
    const double value = argand_animation_mix(track->from,track->to,unit);
    if (!isfinite(value)) return ARGAND_RESULT_OUT_OF_RANGE;
    *out = value;
    return ARGAND_RESULT_OK;
}

static uint64_t bounded(uint64_t sample, uint64_t maximum)
{
    return maximum == UINT64_MAX ? sample : sample % (maximum + 1);
}

ArgandResult argand_track_schedule(const ArgandTrackSchedule *schedule, uint64_t rank, uint64_t item,
                                   ArgandTimeUs span_us, ArgandTrackSlot *out)
{
    if (!schedule || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    const uint64_t batch = rank / (schedule->batch_size ? schedule->batch_size : 1);
    const uint64_t jitter = bounded(argand_seed_bits(schedule->seed,0,item),schedule->jitter_us);
    if (schedule->stagger_us && batch > (UINT64_MAX - jitter) / schedule->stagger_us)
        return ARGAND_RESULT_OUT_OF_RANGE;
    const uint64_t variation = bounded(argand_seed_bits(schedule->seed,1,item),schedule->duration_variation_us);
    if (argand_seed_bits(schedule->seed,2,item) & 1) {
        if (span_us > UINT64_MAX - variation) return ARGAND_RESULT_OUT_OF_RANGE;
        span_us += variation;
    } else {
        span_us = variation > span_us ? 0 : span_us - variation;
    }
    *out = (ArgandTrackSlot){.delay_us=batch * schedule->stagger_us + jitter,.span_us=span_us};
    return ARGAND_RESULT_OK;
}
