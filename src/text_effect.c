#include "allocator.h"
#include "animation_internal.h"
#include "text_effect_internal.h"
#include "text_layout_internal.h"

#include <math.h>
#include <string.h>
#include "argand_math.h"

ARGAND_DECLARE_ALIGNMENT(EffectEntry);
ARGAND_DECLARE_ALIGNMENT(EffectGlyph);

static bool unit(double value)
{
    return isfinite(value) && value >= 0 && value <= 1;
}

static bool point_finite(ArgandPoint value)
{
    return isfinite(value.x) && isfinite(value.y);
}

static bool pose_valid(const ArgandTextPose *pose)
{
    return pose && point_finite(pose->offset) && isfinite(pose->hue_degrees) && unit(pose->opacity);
}

static bool bytes_equal(ArgandByteView a, ArgandByteView b)
{
    return a.count == b.count && (!a.count || (a.data && b.data && !memcmp(a.data,b.data,a.count)));
}

ArgandResult argand_text_effect_glyph_(ArgandByteView glyph, ArgandWidthPolicy width, uint8_t *columns)
{
    ArgandGlyphMetrics metrics;
    const ArgandResult result = argand_glyph_measure(glyph,width,&metrics);
    if (result != ARGAND_RESULT_OK) return result;
    if ((metrics.presentation != ARGAND_GLYPH_PRESENTATION_TEXT && metrics.presentation != ARGAND_GLYPH_PRESENTATION_EMOJI) ||
        !metrics.columns || metrics.columns > 2) return ARGAND_RESULT_INVALID_ARGUMENT;
    *columns = metrics.columns;
    return ARGAND_RESULT_OK;
}

static ArgandResult sample_random(uint64_t seed, uint64_t identity, ArgandTimeUs at, ArgandTimeUs interval,
                                  bool smooth, double low, double high, double *out)
{
    const ArgandRandomTrack track = {.from=low,.to=high,.interval_us=interval,.seed=seed,.stream=identity,.smooth=smooth};
    return argand_random_track_sample(&track,at,out);
}

ArgandResult argand_text_pose_motion(const ArgandTextEffectSample *sample, const ArgandTextMotion *motion, ArgandTextPose *pose)
{
    if (!sample || !motion || !pose_valid(pose) || !unit(sample->progress) ||
        !point_finite(motion->travel) || !point_finite(motion->orbit) ||
        !isfinite(motion->phase_turns) || !isfinite(motion->cycles) ||
        !isfinite(motion->rank_turns) || !isfinite(motion->hue_degrees))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    double weight;
    if (argand_ease(motion->easing,sample->travel,&weight) != ARGAND_OK) return ARGAND_RESULT_INVALID_ARGUMENT;
    double phase = motion->phase_turns + motion->cycles * sample->progress +
        motion->rank_turns * (double)sample->rank;
    if (motion->seeded_phase) {
        double shift;
        const ArgandResult result = sample_random(sample->seed,sample->identity,0,1,false,0,1,&shift);
        if (result != ARGAND_RESULT_OK) return result;
        phase += shift;
    }
    if (!isfinite(phase)) return ARGAND_RESULT_OUT_OF_RANGE;
    const double angle = fmod(phase,1) * 6.28318530717958647692;
    ArgandTextPose next = *pose;
    next.offset.x += weight * motion->travel.x + weight * argand_cos(angle) * motion->orbit.x;
    next.offset.y += weight * motion->travel.y + weight * argand_sin(angle) * motion->orbit.y;
    next.hue_degrees += weight * motion->hue_degrees;
    if (!pose_valid(&next)) return ARGAND_RESULT_OUT_OF_RANGE;
    *pose = next;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_text_pose_noise(const ArgandTextEffectSample *sample, ArgandPoint extent,
                                    ArgandTimeUs interval_us, bool smooth, ArgandTextPose *pose)
{
    if (!sample || !pose_valid(pose) || !unit(sample->travel) || !point_finite(extent) ||
        extent.x < 0 || extent.y < 0 || !interval_us) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandPoint noise;
    ArgandResult result = sample_random(sample->seed,sample->identity,sample->local_us,interval_us,
                                        smooth,-1,1,&noise.x);
    if (result == ARGAND_RESULT_OK)
        result = sample_random(sample->seed ^ UINT64_C(0x7266686578),sample->identity,sample->local_us,
                               interval_us,smooth,-1,1,&noise.y);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandTextPose next = *pose;
    next.offset.x += sample->travel * noise.x * extent.x;
    next.offset.y += sample->travel * noise.y * extent.y;
    if (!pose_valid(&next)) return ARGAND_RESULT_OUT_OF_RANGE;
    *pose = next;
    return ARGAND_RESULT_OK;
}

static int compare_visual(const void *left, const void *right)
{
    const EffectEntry *a = left, *b = right;
    return a->visual < b->visual ? -1 : a->visual > b->visual;
}

static int compare_logical(const void *left, const void *right)
{
    const EffectEntry *a = left, *b = right;
    if (a->cluster.source.begin != b->cluster.source.begin)
        return a->cluster.source.begin < b->cluster.source.begin ? -1 : 1;
    return compare_visual(left,right);
}

static ArgandTextEffectSample entry_sample(const EffectWork *work, const EffectEntry *entry)
{
    return (ArgandTextEffectSample){.cluster=entry->cluster,.visual_index=entry->visual,
        .logical_index=entry->logical,.rank=entry->rank,.count=work->count,
        .line_begin=entry->line_begin,.line_end=entry->line_end,
        .duration_us=entry->duration,.seed=work->effect->seed,.identity=entry->identity,
        .start_us=entry->hooked ? entry->exact_start : (double)entry->start,
        .span_us=entry->hooked ? entry->exact_span : (double)entry->duration};
}

static ArgandResult schedule_entry(EffectWork *work, EffectEntry *entry)
{
    const ArgandTextEffect *effect = work->effect;
    const ArgandTextEffectSample sample = entry_sample(work,entry);
    ArgandTextSlot slot = {.start_us=(double)entry->start,.duration_us=(double)entry->duration};
    const ArgandResult result = effect->schedule_hook(effect->context,&sample,&slot);
    if (result != ARGAND_RESULT_OK) return result;
    if (!isfinite(slot.start_us) || !isfinite(slot.duration_us) || slot.start_us < 0 ||
        slot.duration_us < 0) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (effect->path.count && entry->blank) slot.duration_us = 0;
    const double end = slot.start_us + slot.duration_us;
    if (!(end < 18446744073709551616.0)) return ARGAND_RESULT_OUT_OF_RANGE;
    entry->hooked = true;
    entry->exact_start = slot.start_us;
    entry->exact_span = slot.duration_us;
    entry->start = (ArgandTimeUs)floor(slot.start_us);
    entry->duration = (ArgandTimeUs)ceil(end) - entry->start;
    if (slot.duration_us > 0) {
        if (entry->start < work->first_start) work->first_start = entry->start;
        if (entry->start+entry->duration > work->last_end) work->last_end = entry->start+entry->duration;
    }
    return ARGAND_RESULT_OK;
}

typedef struct FractionProduct { uint64_t whole, remainder; } FractionProduct;

/* Return the quotient and remainder of numerator * factor / denominator.
 * Numerator is below denominator, so the quotient fits even if the product
 * does not. The wide path doubles the quotient and residue one bit at a time. */
static FractionProduct scale_fraction(uint64_t numerator, uint64_t factor, uint64_t denominator)
{
    if (!factor || numerator <= UINT64_MAX / factor) {
        const uint64_t product = numerator * factor;
        return (FractionProduct){product / denominator,product % denominator};
    }
    FractionProduct product = {0};
    for (uint64_t bit = UINT64_C(1) << 63; bit; bit >>= 1) {
        product.whole *= 2;
        if (product.remainder >= denominator-product.remainder) {
            product.remainder -= denominator-product.remainder;
            ++product.whole;
        } else {
            product.remainder *= 2;
        }
        if (!(factor & bit)) continue;
        if (product.remainder >= denominator-numerator) {
            product.remainder -= denominator-numerator;
            ++product.whole;
        } else {
            product.remainder += numerator;
        }
    }
    return product;
}

/* span * part / whole, for a part of at most the whole. */
static ArgandTimeUs scale_time(ArgandTimeUs span, uint64_t part, uint64_t whole)
{
    return part >= whole ? span : scale_fraction(part,span,whole).whole;
}

/* What stands for space: it does not travel. */
static bool is_blank(ArgandByteView text)
{
    static const struct { const char *bytes; size_t count; } blanks[] = {{" ",1},{"\t",1},{"\n",1},{"\r",1},{"\xc2\xa0",2},{"\xe3\x80\x80",3}};
    for (size_t i = 0; i < sizeof blanks / sizeof *blanks; ++i)
        if (bytes_equal(text,(ArgandByteView){blanks[i].bytes,blanks[i].count})) return true;
    return !text.count;
}

static ArgandResult prepare_entries(const ArgandAllocator *allocator, const ArgandTextLayout *layout,
                                    const ArgandTextEffect *effect, EffectWork *work)
{
    const size_t count = argand_text_layout_cluster_count(layout);
    if (!count) return ARGAND_RESULT_OK;
    if (count > SIZE_MAX / sizeof(EffectEntry)) return ARGAND_RESULT_OUT_OF_RANGE;
    EffectEntry *entries = argand_allocate(allocator,count*sizeof(*entries),ARGAND_ALIGNMENT(EffectEntry));
    if (!entries) return ARGAND_RESULT_ALLOCATION_FAILED;
    work->entries = entries;
    work->count = count;
    const ArgandByteView source = argand_text_layout_source(layout);
    for (size_t i = 0; i < count; ++i) {
        ArgandClusterView cluster;
        const ArgandResult result = argand_text_layout_cluster(layout,i,&cluster);
        if (result != ARGAND_RESULT_OK) return result;
        entries[i] = (EffectEntry){.visual=i,.cluster=cluster,
            .identity=cluster.id ? cluster.id : UINT64_MAX-(uint64_t)i,
            .tab=cluster.source.end-cluster.source.begin == 1 && source.data[cluster.source.begin] == '\t',
            .blank=work->playing && is_blank(cluster.source.end > cluster.source.begin
                ? (ArgandByteView){source.data+cluster.source.begin,cluster.source.end-cluster.source.begin} : cluster.glyph)};
    }
    qsort(entries,count,sizeof(*entries),compare_logical);
    for (size_t i = 0; i < count; ++i) entries[i].logical = i;
    qsort(entries,count,sizeof(*entries),compare_visual);
    ArgandResult result = argand_text_path_ranks_(allocator,work);
    if (result == ARGAND_RESULT_OK && effect->path.count) result = argand_text_path_travellers_(allocator,work);
    if (result != ARGAND_RESULT_OK) return result;
    const uint64_t batch_size = effect->schedule.batch_size ? effect->schedule.batch_size : 1, last_batch = work->last_rank/batch_size;
    ArgandTrackSchedule schedule = effect->schedule;
    if (effect->order_span_us) schedule.stagger_us = 0;
    work->first_start = UINT64_MAX;
    for (size_t first = 0; first < count;) {
        size_t end = first + 1;
        while (end < count && entries[end].cluster.position.y == entries[first].cluster.position.y) ++end;
        const int32_t left = entries[first].cluster.position.x;
        const ArgandClusterView last = entries[end-1].cluster;
        const int32_t right = last.position.x + (int32_t)last.columns;
        for (size_t i = first; i < end; ++i) {
            EffectEntry *entry = &entries[i];
            entry->line_begin = left;
            entry->line_end = right;
            ArgandTrackSlot slot;
            ArgandTimeUs span = effect->duration_us;
            if (effect->path.count && !entry->blank) {
                result = argand_text_path_natural_(work,entry);
                if (result != ARGAND_RESULT_OK) return result;
                if (!span) span = (ArgandTimeUs)ceil(entry->natural);
            }
            result = argand_track_schedule(&schedule,(uint64_t)entry->rank,entry->identity,span,&slot);
            if (result != ARGAND_RESULT_OK) return result;
            if (effect->order_span_us && last_batch) {
                const ArgandTimeUs at = scale_time(effect->order_span_us,(uint64_t)entry->rank/batch_size,last_batch);
                if (at > UINT64_MAX-slot.delay_us) return ARGAND_RESULT_OUT_OF_RANGE;
                slot.delay_us += at;
            }
            if (slot.delay_us > UINT64_MAX-effect->delay_us) return ARGAND_RESULT_OUT_OF_RANGE;
            entry->start = effect->delay_us + slot.delay_us;
            entry->duration = effect->path.count && entry->blank ? 0 : slot.span_us;
            if (entry->duration > UINT64_MAX-entry->start) return ARGAND_RESULT_OUT_OF_RANGE;
            if (effect->schedule_hook) {
                const ArgandResult hooked = schedule_entry(work,entry);
                if (hooked != ARGAND_RESULT_OK) return hooked;
            } else if (entry->duration) {
                if (entry->start < work->first_start) work->first_start = entry->start;
                if (entry->start+entry->duration > work->last_end) work->last_end = entry->start+entry->duration;
            }
        }
        first = end;
    }
    return argand_text_path_finish_(allocator,work);
}

ArgandResult argand_text_effect_prepare(const ArgandAllocator *allocator, const ArgandTextLayout *layout,
                                        const ArgandTextEffect *effect, EffectWork *work)
{
    *work = (EffectWork){.effect=effect,.width=argand_text_layout_width_policy(layout)};
    work->playing = effect->path.count || effect->light.count || effect->light.flash_every_us || effect->sparks.count ||
        effect->extra_count;
    if (work->playing && effect->visibility == ARGAND_TEXT_HIDE) {
        work->mirrored = true;
        work->forward = *effect;
        work->forward.visibility = ARGAND_TEXT_REVEAL;
        effect = work->effect = &work->forward;
    }
    const ArgandTextGlyphEffect glyphs = effect->glyphs;
    if (effect->order < ARGAND_TEXT_EFFECT_LOGICAL || effect->order > ARGAND_TEXT_EFFECT_SPREAD ||
        effect->visibility < ARGAND_TEXT_REVEAL || effect->visibility > ARGAND_TEXT_VISIBLE ||
        !argand_easing_valid(effect->opacity_easing) ||
        glyphs.kind < ARGAND_TEXT_ORIGINAL_GLYPHS || glyphs.kind > ARGAND_TEXT_FLIPBOARD ||
        !unit(effect->trails.decay) || effect->trails.mode < ARGAND_TEXT_TRAIL_HISTORY ||
        effect->trails.mode > ARGAND_TEXT_TRAIL_ECHO_RISING ||
        (effect->trails.mode == ARGAND_TEXT_TRAIL_HISTORY && effect->trails.count && !effect->trails.spacing_us) ||
        (effect->trails.mode != ARGAND_TEXT_TRAIL_HISTORY && effect->trails.spacing_us) ||
        effect->hue < ARGAND_TEXT_HUE_HSL || effect->hue > ARGAND_TEXT_HUE_OKLAB ||
        effect->quantize < ARGAND_QUANTIZE_ENCODED || effect->quantize > ARGAND_QUANTIZE_LINEAR ||
        effect->ink < ARGAND_TEXT_INK_OVER || effect->ink > ARGAND_TEXT_INK_FLATTEN ||
        effect->rounding < ARGAND_TEXT_ROUND_NEAREST || effect->rounding > ARGAND_TEXT_ROUND_FLOOR || !argand_mix_rules_valid(&effect->mix) ||
        !argand_text_path_valid_(effect)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandResult known = argand_text_path_glyphs_(effect,work->width);
    if (known != ARGAND_RESULT_OK) return known;
    if (glyphs.kind != ARGAND_TEXT_ORIGINAL_GLYPHS) {
        if (!glyphs.alphabet || !glyphs.count || !glyphs.interval_us) return ARGAND_RESULT_INVALID_ARGUMENT;
        if (glyphs.count > SIZE_MAX / sizeof(EffectGlyph)) return ARGAND_RESULT_OUT_OF_RANGE;
        EffectGlyph *alphabet = argand_allocate(allocator,glyphs.count*sizeof(*alphabet),ARGAND_ALIGNMENT(EffectGlyph));
        if (!alphabet) return ARGAND_RESULT_ALLOCATION_FAILED;
        work->glyphs = alphabet;
        work->glyph_count = glyphs.count;
        for (size_t i = 0; i < glyphs.count; ++i) {
            uint8_t columns;
            const ArgandResult result = argand_text_effect_glyph_(glyphs.alphabet[i],work->width,&columns);
            if (result != ARGAND_RESULT_OK) return result;
            alphabet[i] = (EffectGlyph){glyphs.alphabet[i],columns};
            ++work->widths[columns];
        }
    }
    return prepare_entries(allocator,layout,effect,work);
}

void argand_text_effect_release(const ArgandAllocator *allocator, EffectWork *work)
{
    argand_text_path_release_(allocator,work);
    argand_release(allocator,work->glyphs,work->glyph_count*sizeof(EffectGlyph),ARGAND_ALIGNMENT(EffectGlyph));
    argand_release(allocator,work->entries,work->count*sizeof(EffectEntry),ARGAND_ALIGNMENT(EffectEntry));
}

static size_t alphabet_index(const EffectWork *work, unsigned columns, ArgandByteView original)
{
    size_t index = 0;
    for (size_t i = 0; i < work->glyph_count; ++i) {
        if (work->glyphs[i].columns != columns) continue;
        if (bytes_equal(original,work->glyphs[i].glyph)) return index;
        ++index;
    }
    return index;
}

static size_t rotation_steps(ArgandTimeUs tick, ArgandTimeUs duration, uint32_t rotations,
                             size_t count, size_t distance)
{
    /* Drop whole rotations before scaling the fractional rotation by the
     * alphabet width. Add the quantized forward distance on the same clock. */
    const uint64_t phase = scale_fraction(tick,rotations,duration).remainder;
    const FractionProduct rotation = scale_fraction(phase,(uint64_t)count,duration);
    const FractionProduct forward = scale_fraction(tick,(uint64_t)distance,duration);
    const bool carry = rotation.remainder >= duration-forward.remainder;
    return (size_t)((rotation.whole+forward.whole+carry) % (uint64_t)count);
}

static ArgandResult substitute(const EffectWork *work, const ArgandTextEffectSample *sample, ArgandTextPose *pose)
{
    const unsigned columns = sample->cluster.columns;
    if (!work->glyphs || columns > 2 || !work->widths[columns]) return ARGAND_RESULT_OK;
    const ArgandTextGlyphEffect glyphs = work->effect->glyphs;
    const size_t count = work->widths[columns];
    const bool scramble = glyphs.kind == ARGAND_TEXT_SCRAMBLE;
    double random;
    const ArgandResult result = sample_random(sample->seed,sample->identity,scramble ? sample->local_us : 0,
                                              glyphs.interval_us,false,0,1,&random);
    if (result != ARGAND_RESULT_OK) return result;
    size_t index = (size_t)(random * (double)count);
    if (index >= count) index = count-1;
    if (!scramble) {
        size_t steps;
        if (glyphs.rotations) {
            const size_t target = alphabet_index(work,columns,pose->glyph);
            const size_t distance = target == count ? count : (target+count-index)%count;
            const ArgandTimeUs tick = sample->local_us - sample->local_us % glyphs.interval_us;
            steps = rotation_steps(tick,sample->duration_us,glyphs.rotations,count,distance);
        } else {
            steps = (size_t)((sample->local_us / glyphs.interval_us) % (uint64_t)count);
        }
        index = (index+steps) % count;
    }
    for (size_t i = 0; i < work->glyph_count; ++i) {
        if (work->glyphs[i].columns != columns) continue;
        if (index == 0) {
            pose->glyph = work->glyphs[i].glyph;
            break;
        }
        --index;
    }
    return ARGAND_RESULT_OK;
}

typedef struct EffectClock {
    ArgandPhase phase;
    ArgandTimeUs local;
    double progress, travel, age;
} EffectClock;

static EffectClock effect_clock(const EffectWork *work, const EffectEntry *entry, ArgandTimeUs elapsed,
                                ArgandMotionPolicy motion)
{
    const bool hide = work->effect->visibility == ARGAND_TEXT_HIDE;
    EffectClock clock = {0};
    if (entry->hooked) {
        clock.age = (double)elapsed - entry->exact_start;
        const double raw = clock.age < 0 ? 0 : entry->exact_span == 0 ? 1 : clock.age / entry->exact_span;
        clock.phase = clock.age < 0 ? ARGAND_DELAYED : raw >= 1 ? ARGAND_FINISHED : ARGAND_RUNNING;
        clock.progress = raw >= 1 ? 1 : raw;
        clock.local = clock.age <= 0 ? 0 : (ArgandTimeUs)clock.age;
    } else {
        ArgandAnimationSample sample;
        clock.local = argand_animation_timing(elapsed,entry->start,entry->duration,ARGAND_ONCE,&sample);
        clock.phase = sample.phase;
        clock.progress = sample.progress;
        clock.age = (double)elapsed - (double)entry->start;
    }
    if (motion == ARGAND_MOTION_REDUCED) {
        clock.phase = ARGAND_FINISHED;
        clock.progress = 1;
    }
    if (hide) clock.travel = clock.progress;
    else if (clock.phase == ARGAND_RUNNING && !entry->hooked)
        clock.travel = argand_animation_progress(entry->duration-clock.local,entry->duration);
    else clock.travel = 1 - clock.progress;
    return clock;
}

static ArgandTextEffectSample clock_sample(const EffectWork *work, const EffectEntry *entry, ArgandTimeUs elapsed,
                                           EffectClock clock, uint32_t trail, ArgandMotionPolicy motion)
{
    ArgandTextEffectSample sample = entry_sample(work,entry);
    sample.motion = motion;
    sample.elapsed_us = elapsed;
    sample.local_us = clock.local;
    sample.progress = clock.progress;
    sample.travel = clock.travel;
    sample.phase = clock.phase;
    sample.age_us = clock.age;
    sample.trail = trail;
    return sample;
}

static ArgandResult checked_pose(const EffectWork *work, const EffectEntry *entry, const ArgandTextPose *pose)
{
    if (!pose_valid(pose)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!bytes_equal(pose->glyph,entry->cluster.glyph)) {
        uint8_t columns;
        if (entry->tab || argand_text_effect_glyph_(pose->glyph,work->width,&columns) != ARGAND_RESULT_OK ||
            columns != entry->cluster.columns) return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult path_pose(const EffectWork *work, const EffectEntry *entry, EffectClock clock, ArgandTextPose *pose)
{
    return argand_text_path_pose_(work,entry,clock.age,entry->hooked ? entry->exact_span : (double)entry->duration,
                                  clock.phase == ARGAND_RUNNING,pose);
}

ArgandResult argand_text_effect_sample(const EffectWork *work, const EffectEntry *entry,
                                       ArgandTimeUs elapsed, ArgandMotionPolicy motion, uint32_t history, ArgandTextPose *pose)
{
    const ArgandTextEffect *effect = work->effect;
    const EffectClock clock = effect_clock(work,entry,elapsed,motion);
    *pose = (ArgandTextPose){.glyph=entry->cluster.glyph,.opacity=1};
    if (history && clock.phase != ARGAND_RUNNING) {
        pose->opacity = 0;
        return ARGAND_RESULT_OK;
    }
    const bool hide = effect->visibility == ARGAND_TEXT_HIDE, running = clock.phase == ARGAND_RUNNING;
    const bool travels = effect->path.count && !entry->blank;
    if (effect->path.count && effect->path.shown) {
        /* It is there all the time. */
    } else if (travels && running && effect->visibility == ARGAND_TEXT_REVEAL) {
        const double fade = effect->path.fade;
        if (fade > 0 && argand_ease_share(effect->opacity_easing,clock.progress < fade ? clock.progress/fade : 1,&pose->opacity) != ARGAND_OK)
            return ARGAND_RESULT_INVALID_ARGUMENT;
    } else if (effect->visibility != ARGAND_TEXT_VISIBLE) {
        double alpha;
        if (argand_ease_share(effect->opacity_easing,clock.progress,&alpha) != ARGAND_OK)
            return ARGAND_RESULT_INVALID_ARGUMENT;
        pose->opacity = hide ? 1-alpha : alpha;
    }
    ArgandResult result = ARGAND_RESULT_OK;
    if (running || (effect->transform_all && effect->transform)) {
        const ArgandTextEffectSample sample = clock_sample(work,entry,elapsed,clock,history,motion);
        if (!entry->tab && running) result = substitute(work,&sample,pose);
        if (result == ARGAND_RESULT_OK && travels && clock.phase != ARGAND_FINISHED) result = path_pose(work,entry,clock,pose);
        if (result == ARGAND_RESULT_OK && effect->transform) result = effect->transform(effect->context,&sample,pose);
        if (result == ARGAND_RESULT_OK) result = checked_pose(work,entry,pose);
    } else if (travels && clock.phase == ARGAND_DELAYED && pose->opacity > 0) result = path_pose(work,entry,clock,pose);
    if (result != ARGAND_RESULT_OK || motion == ARGAND_MOTION_REDUCED || pose->opacity <= 0) return result;
    const ArgandPoint home = pose->placed ? (ArgandPoint){0} : (ArgandPoint){entry->cluster.position.x,entry->cluster.position.y};
    return argand_text_path_light_(work,elapsed,(ArgandPoint){home.x+pose->offset.x,home.y+pose->offset.y},pose);
}

ArgandResult argand_text_effect_echo(const EffectWork *work, const EffectEntry *entry, ArgandTimeUs elapsed,
                                     ArgandMotionPolicy motion, uint32_t layer, const ArgandTextPose *current,
                                     ArgandTextPose *pose)
{
    const ArgandTextEffect *effect = work->effect;
    const EffectClock clock = effect_clock(work,entry,elapsed,motion);
    *pose = *current;
    if (motion == ARGAND_MOTION_REDUCED || (clock.phase != ARGAND_RUNNING && !effect->transform_all)) {
        pose->opacity = 0;
        pose->stamp = false;
        return ARGAND_RESULT_OK;
    }
    if (!effect->transform) return ARGAND_RESULT_OK;
    const ArgandTextEffectSample sample = clock_sample(work,entry,elapsed,clock,layer,motion);
    const ArgandResult result = effect->transform(effect->context,&sample,pose);
    if (result != ARGAND_RESULT_OK) return result;
    return checked_pose(work,entry,pose);
}

ArgandResult argand_text_effect_measure(const ArgandAllocator *provided, const ArgandTextLayout *layout,
                                        const ArgandTextEffect *effect, ArgandTimeUs *out)
{
    ArgandAllocator allocator;
    if (!layout || !effect || !out || !argand_allocator_get(provided,&allocator)) return ARGAND_RESULT_INVALID_ARGUMENT;
    EffectWork work;
    const ArgandResult result = argand_text_effect_prepare(&allocator,layout,effect,&work);
    if (result == ARGAND_RESULT_OK) *out = work.length;
    argand_text_effect_release(&allocator,&work);
    return result;
}

ArgandResult argand_text_effect_color(const ArgandTextEffect *effect, ArgandCellStyle *color, const ArgandTextPose *pose,
                                      double opacity)
{
    color->foreground = argand_text_path_tint_(color->foreground,pose->tint);
    if (pose->hue_degrees && color->foreground.alpha) {
        const bool oklab = effect->hue == ARGAND_TEXT_HUE_OKLAB;
        const ArgandResult result = argand_rgba_rotate_hue(color->foreground,pose->hue_degrees,
            oklab ? ARGAND_COLOR_OKLCH : ARGAND_COLOR_HSL,oklab ? ARGAND_GAMUT_REDUCE_CHROMA : ARGAND_GAMUT_CLIP,
            oklab ? effect->quantize : ARGAND_QUANTIZE_ENCODED,&color->foreground);
        if (result != ARGAND_RESULT_OK) return result;
    }
    if (effect->ink == ARGAND_TEXT_INK_FLATTEN) return ARGAND_RESULT_OK;
    color->foreground.alpha = (uint8_t)round(color->foreground.alpha*opacity);
    color->background.alpha = (uint8_t)round(color->background.alpha*opacity);
    return ARGAND_RESULT_OK;
}
