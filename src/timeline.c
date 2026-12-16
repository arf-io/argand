#include "allocator.h"
#include "animation_internal.h"
#include "timeline_internal.h"

#include <string.h>

typedef struct CompiledClip {
    ArgandTimelineClip spec;
    ArgandTimeUs start, end;
    size_t order;
} CompiledClip;

typedef struct TimelineChannel {
    uint64_t id;
    size_t first, end;
} TimelineChannel;

struct ArgandTimeline {
    ArgandAllocator allocator;
    ArgandTimelineOptions options;
    ArgandTimeUs duration;
    CompiledClip *clips;
    size_t count;
    TimelineChannel *channels;
    size_t channel_count;
};

ARGAND_DECLARE_ALIGNMENT(ArgandTimeline);
ARGAND_DECLARE_ALIGNMENT(CompiledClip);
ARGAND_DECLARE_ALIGNMENT(TimelineChannel);
ARGAND_DECLARE_ALIGNMENT(ArgandKeyframe);
ARGAND_DECLARE_ALIGNMENT(ArgandTrackEdit);

static ArgandResult source_value(const ArgandTimelineClip *clip, ArgandTimeUs source_time, double *out)
{
    if (clip->kind == ARGAND_TRACK_RANDOM)
        return argand_random_track_sample(&clip->source.random,source_time,out);
    ArgandAnimationSample sample;
    const ArgandStatus result = clip->kind == ARGAND_TRACK_TWEEN ?
        argand_tween_sample(&clip->source.tween,source_time,&sample) :
        argand_keyframes_sample(&clip->source.keyframes,source_time,&sample);
    if (result == ARGAND_INVALID_ARGUMENT) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (result != ARGAND_OK) return ARGAND_RESULT_OUT_OF_RANGE;
    *out = sample.value;
    return ARGAND_RESULT_OK;
}

static ArgandResult validate_clip(const ArgandTimelineClip *clip)
{
    if (clip->kind < ARGAND_TRACK_TWEEN || clip->kind > ARGAND_TRACK_RANDOM)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (clip->kind == ARGAND_TRACK_KEYFRAMES &&
        clip->source.keyframes.count > SIZE_MAX / sizeof(ArgandKeyframe)) return ARGAND_RESULT_OUT_OF_RANGE;
    ArgandTimeUs at;
    ArgandResult result = argand_track_time(&clip->timing,clip->span_us,&at);
    double value;
    if (result == ARGAND_RESULT_OK) result = source_value(clip,at,&value);
    return result;
}

static ArgandResult copy_clip(const ArgandAllocator *allocator, CompiledClip *target, const ArgandTimelineClip *clip,
                           ArgandTimeUs start, ArgandTimeUs end, size_t order)
{
    *target = (CompiledClip){*clip,start,end,order};
    target->spec.timing.edits = NULL;
    if (clip->kind == ARGAND_TRACK_KEYFRAMES) target->spec.source.keyframes.keys = NULL;
    if (clip->timing.count) {
        const size_t bytes = clip->timing.count * sizeof(ArgandTrackEdit);
        ArgandTrackEdit *edits = argand_allocate(allocator,bytes,ARGAND_ALIGNMENT(ArgandTrackEdit));
        if (!edits) return ARGAND_RESULT_ALLOCATION_FAILED;
        memcpy(edits,clip->timing.edits,bytes);
        target->spec.timing.edits = edits;
    }
    if (clip->kind == ARGAND_TRACK_KEYFRAMES) {
        const size_t bytes = clip->source.keyframes.count * sizeof(ArgandKeyframe);
        ArgandKeyframe *keys = argand_allocate(allocator,bytes,ARGAND_ALIGNMENT(ArgandKeyframe));
        if (!keys) return ARGAND_RESULT_ALLOCATION_FAILED;
        memcpy(keys,clip->source.keyframes.keys,bytes);
        target->spec.source.keyframes.keys = keys;
    }
    return ARGAND_RESULT_OK;
}

/* The same walk measures a validated description and then copies it. No
 * pointer to a group or caller-owned source survives compilation. */
static ArgandResult walk(const ArgandTimelineNode *node, ArgandTimeUs base, unsigned depth,
                         ArgandTimeline *timeline, size_t *count, ArgandTimeUs *end)
{
    if (depth == 128 || base > UINT64_MAX - node->delay_us) return ARGAND_RESULT_OUT_OF_RANGE;
    const ArgandTimeUs start = base + node->delay_us;
    if (node->kind == ARGAND_TIMELINE_CLIP) {
        const ArgandTimelineClip *clip = &node->data.clip;
        if (*count == SIZE_MAX / sizeof(CompiledClip) || start > UINT64_MAX - clip->span_us)
            return ARGAND_RESULT_OUT_OF_RANGE;
        *end = start + clip->span_us;
        const ArgandResult result = timeline ?
            copy_clip(&timeline->allocator,&timeline->clips[*count],clip,start,*end,*count) :
            validate_clip(clip);
        ++*count;
        return result;
    }

    if ((node->kind != ARGAND_TIMELINE_SEQUENCE && node->kind != ARGAND_TIMELINE_PARALLEL) ||
        !node->data.group.count || !node->data.group.children) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (node->data.group.count > SIZE_MAX / sizeof(ArgandTimelineNode)) return ARGAND_RESULT_OUT_OF_RANGE;
    const bool sequence = node->kind == ARGAND_TIMELINE_SEQUENCE;
    ArgandTimeUs furthest = start;
    for (size_t i = 0; i < node->data.group.count; ++i) {
        ArgandTimeUs child_end;
        const ArgandResult result = walk(&node->data.group.children[i],sequence ? furthest : start,
                                         depth+1,timeline,count,&child_end);
        if (result != ARGAND_RESULT_OK) return result;
        if (child_end > furthest) furthest = child_end;
    }
    *end = furthest;
    return ARGAND_RESULT_OK;
}

static int compare_clip(const void *a, const void *b)
{
    const CompiledClip *first = a, *second = b;
    if (first->spec.channel != second->spec.channel)
        return first->spec.channel < second->spec.channel ? -1 : 1;
    if (first->start != second->start) return first->start < second->start ? -1 : 1;
    const bool first_instant = first->start == first->end;
    const bool second_instant = second->start == second->end;
    if (first_instant != second_instant) return first_instant ? -1 : 1;
    return first->order < second->order ? -1 : first->order > second->order;
}

static ArgandResult index_channels(ArgandTimeline *timeline)
{
    CompiledClip *clips = timeline->clips;
    qsort(clips,timeline->count,sizeof(*clips),compare_clip);
    size_t count = 1;
    for (size_t i = 1; i < timeline->count; ++i) {
        if (clips[i-1].spec.channel != clips[i].spec.channel) ++count;
        else if (clips[i-1].end > clips[i].start) return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    TimelineChannel *channels = argand_allocate(&timeline->allocator,count * sizeof(*channels),
                                             ARGAND_ALIGNMENT(TimelineChannel));
    if (!channels) return ARGAND_RESULT_ALLOCATION_FAILED;
    timeline->channels = channels;
    timeline->channel_count = count;
    size_t first = 0, channel = 0;
    for (size_t i = 1; i < timeline->count; ++i) {
        if (clips[i-1].spec.channel == clips[i].spec.channel) continue;
        channels[channel++] = (TimelineChannel){clips[first].spec.channel,first,i};
        first = i;
    }
    channels[channel] = (TimelineChannel){clips[first].spec.channel,first,timeline->count};
    return ARGAND_RESULT_OK;
}

void argand_timeline_destroy(ArgandTimeline *timeline)
{
    if (!timeline) return;
    const ArgandAllocator allocator = timeline->allocator;
    if (timeline->clips) {
        for (size_t i = 0; i < timeline->count; ++i) {
            const ArgandTimelineClip *clip = &timeline->clips[i].spec;
            argand_release(&allocator,(void *)clip->timing.edits,clip->timing.count * sizeof(ArgandTrackEdit),
                           ARGAND_ALIGNMENT(ArgandTrackEdit));
            if (clip->kind == ARGAND_TRACK_KEYFRAMES)
                argand_release(&allocator,(void *)clip->source.keyframes.keys,
                               clip->source.keyframes.count * sizeof(ArgandKeyframe),ARGAND_ALIGNMENT(ArgandKeyframe));
        }
    }
    argand_release(&allocator,timeline->clips,timeline->count * sizeof(CompiledClip),ARGAND_ALIGNMENT(CompiledClip));
    argand_release(&allocator,timeline->channels,timeline->channel_count * sizeof(TimelineChannel),
                   ARGAND_ALIGNMENT(TimelineChannel));
    argand_release(&allocator,timeline,sizeof(*timeline),ARGAND_ALIGNMENT(ArgandTimeline));
}

ArgandResult argand_timeline_create(const ArgandAllocator *provided, const ArgandTimelineNode *root,
                                    const ArgandTimelineOptions *options, ArgandTimeline **out)
{
    ArgandAllocator allocator;
    if (!root || !out || !argand_allocator_get(provided,&allocator)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandTimelineOptions policy = options ? *options : (ArgandTimelineOptions){0};
    if (policy.repeat < ARGAND_ONCE || policy.repeat > ARGAND_PING_PONG) return ARGAND_RESULT_INVALID_ARGUMENT;
    size_t count = 0;
    ArgandTimeUs duration;
    ArgandResult result = walk(root,0,0,NULL,&count,&duration);
    if (result != ARGAND_RESULT_OK) return result;
    if (!duration && policy.repeat != ARGAND_ONCE) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (duration > UINT64_MAX - policy.delay_us) return ARGAND_RESULT_OUT_OF_RANGE;

    ArgandTimeline *timeline = argand_allocate(&allocator,sizeof(*timeline),ARGAND_ALIGNMENT(ArgandTimeline));
    if (!timeline) return ARGAND_RESULT_ALLOCATION_FAILED;
    *timeline = (ArgandTimeline){.allocator=allocator,.options=policy,.duration=duration,.count=count};
    timeline->clips = argand_allocate(&allocator,count * sizeof(CompiledClip),ARGAND_ALIGNMENT(CompiledClip));
    if (!timeline->clips) {
        argand_timeline_destroy(timeline);
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    for (size_t i = 0; i < count; ++i) timeline->clips[i] = (CompiledClip){0};
    size_t used = 0;
    result = walk(root,0,0,timeline,&used,&duration);
    if (result == ARGAND_RESULT_OK) result = index_channels(timeline);
    if (result == ARGAND_RESULT_OK) *out = timeline;
    else argand_timeline_destroy(timeline);
    return result;
}

ArgandTimeUs argand_timeline_duration(const ArgandTimeline *timeline)
{
    return timeline ? timeline->duration : 0;
}

size_t argand_timeline_channel_count(const ArgandTimeline *timeline)
{
    return timeline ? timeline->channel_count : 0;
}

ArgandResult argand_timeline_channel_at(const ArgandTimeline *timeline, size_t index, uint64_t *out)
{
    if (!timeline || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (index >= timeline->channel_count) return ARGAND_RESULT_OUT_OF_RANGE;
    *out = timeline->channels[index].id;
    return ARGAND_RESULT_OK;
}

static const TimelineChannel *find_channel(const ArgandTimeline *timeline, uint64_t id)
{
    size_t first = 0, end = timeline->channel_count;
    while (first < end) {
        const size_t middle = first + (end - first) / 2;
        const TimelineChannel *channel = &timeline->channels[middle];
        if (channel->id == id) return channel;
        if (channel->id < id) first = middle + 1;
        else end = middle;
    }
    return NULL;
}

static const CompiledClip *find_clip(const ArgandTimeline *timeline, const TimelineChannel *channel,
                                     ArgandTimeUs playhead)
{
    size_t first = channel->first, end = channel->end;
    if (playhead < timeline->clips[first].start) playhead = timeline->clips[first].start;
    while (first + 1 < end) {
        const size_t middle = first + (end - first) / 2;
        if (timeline->clips[middle].start <= playhead) first = middle;
        else end = middle;
    }
    return &timeline->clips[first];
}

ArgandResult argand_timeline_sample(const ArgandTimeline *timeline, uint64_t channel,
                                    ArgandTimeUs elapsed_us, ArgandTimelineSample *out)
{
    if (!timeline || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    const TimelineChannel *binding = find_channel(timeline,channel);
    if (!binding) return ARGAND_RESULT_OUT_OF_RANGE;
    const ArgandTimelineOptions policy = timeline->options;
    ArgandAnimationSample position;
    ArgandTimeUs at = argand_animation_timing(elapsed_us,policy.delay_us,timeline->duration,policy.repeat,&position);
    if (policy.reverse) at = timeline->duration - at;
    const CompiledClip *clip = find_clip(timeline,binding,at);
    const ArgandPhase phase = at < clip->start ? ARGAND_DELAYED : at >= clip->end ? ARGAND_FINISHED : ARGAND_RUNNING;
    const ArgandTimeUs elapsed = phase == ARGAND_DELAYED ? 0 :
        phase == ARGAND_FINISHED ? clip->spec.span_us : at - clip->start;
    ArgandTimelineSample sample = {.playhead_us=at,.iteration=position.iteration,.phase=position.phase,
        .clip_phase=phase,.direction=policy.reverse ? -position.direction : position.direction};
    ArgandResult result = argand_track_time_validated(&clip->spec.timing,elapsed,&sample.source_us);
    if (result == ARGAND_RESULT_OK) result = source_value(&clip->spec,sample.source_us,&sample.value);
    if (result == ARGAND_RESULT_OK) *out = sample;
    return result;
}
