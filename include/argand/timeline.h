#ifndef ARGAND_TIMELINE_H
#define ARGAND_TIMELINE_H

#include <argand/animation.h>
#include <argand/numeric.h>
#include <argand/base.h>

#ifdef __cplusplus
extern "C" {
#endif

/* A nonnegative rational rate. Zero initialization gives unit rate.
 * A zero numerator with positive denominator freezes source time. */
typedef struct ArgandTrackRate { uint32_t numerator, denominator; } ArgandTrackRate;
ArgandResult argand_track_rate_limit(ArgandTrackRate requested, ArgandTrackRate minimum,
                                     ArgandTrackRate maximum, ArgandTrackRate *out);

typedef enum ArgandTrackEditKind { ARGAND_TRACK_DWELL, ARGAND_TRACK_SKIP } ArgandTrackEditKind;
typedef struct ArgandTrackEdit {
    ArgandTrackEditKind kind;
    ArgandTimeUs at_us, length_us;  /* Source time and positive length. */
} ArgandTrackEdit;
typedef struct ArgandTrackTime {
    ArgandTrackRate rate;
    const ArgandTrackEdit *edits;
    size_t count;
    ArgandTimeUs quantum_us;     /* Zero disables quantization. */
} ArgandTrackTime;
/* Scale time, round down to the clock grid, then apply ordered source edits.
 * NULL timing is the identity. Edits are borrowed for the call. */
ArgandResult argand_track_time(const ArgandTrackTime *timing, ArgandTimeUs elapsed_us, ArgandTimeUs *out);

typedef struct ArgandRandomTrack {
    double from, to;
    ArgandTimeUs interval_us;
    uint64_t seed, stream;
    bool smooth;
} ArgandRandomTrack;
ArgandResult argand_random_track_sample(const ArgandRandomTrack *track, ArgandTimeUs at_us, double *out);
/* argand_hash32, the stable 32-bit avalanche, is declared in <argand/numeric.h>. */

typedef struct ArgandTrackSchedule {
    ArgandTimeUs stagger_us, jitter_us, duration_variation_us;
    uint64_t batch_size, seed;    /* Zero batch size schedules one item per batch. */
} ArgandTrackSchedule;
typedef struct ArgandTrackSlot { ArgandTimeUs delay_us, span_us; } ArgandTrackSlot;
/* The caller supplies a rank (or index) and a separately stable item identity. */
ArgandResult argand_track_schedule(const ArgandTrackSchedule *schedule, uint64_t rank, uint64_t item,
                                   ArgandTimeUs span_us, ArgandTrackSlot *out);

typedef enum ArgandTrackKind { ARGAND_TRACK_TWEEN, ARGAND_TRACK_KEYFRAMES, ARGAND_TRACK_RANDOM } ArgandTrackKind;
typedef struct ArgandTimelineClip {
    uint64_t channel;
    ArgandTimeUs span_us;        /* Clip length on the timeline, before source mapping. */
    ArgandTrackTime timing;
    ArgandTrackKind kind;
    union {
        ArgandTween tween;
        ArgandKeyframeTrack keyframes;
        ArgandRandomTrack random;
    } source;
} ArgandTimelineClip;

typedef enum ArgandTimelineKind { ARGAND_TIMELINE_CLIP, ARGAND_TIMELINE_SEQUENCE, ARGAND_TIMELINE_PARALLEL } ArgandTimelineKind;
typedef struct ArgandTimelineNode ArgandTimelineNode;
struct ArgandTimelineNode {
    ArgandTimelineKind kind;
    ArgandTimeUs delay_us;       /* Offset from the start of this node's assigned slot. */
    union {
        ArgandTimelineClip clip;
        struct { const ArgandTimelineNode *children; size_t count; } group;
    } data;
};

typedef struct ArgandTimelineOptions { ArgandTimeUs delay_us; ArgandRepeat repeat; bool reverse; } ArgandTimelineOptions;
typedef struct ArgandTimeline ArgandTimeline;
typedef struct ArgandTimelineSample {
    double value;
    ArgandTimeUs playhead_us, source_us;
    uint64_t iteration;
    ArgandPhase phase, clip_phase;
    int direction;
} ArgandTimelineSample;

/* Own an immutable copy. A group has at least one child. Positive spans
 * for one channel must be disjoint. An instantaneous clip can occur at a
 * boundary. At equal starts a positive span takes precedence, otherwise
 * the last instantaneous clip in declaration order wins.
 * NULL options select a forward, once-only timeline without outer delay. */
ArgandResult argand_timeline_create(const ArgandAllocator *allocator, const ArgandTimelineNode *root,
                                    const ArgandTimelineOptions *options, ArgandTimeline **out);
void argand_timeline_destroy(ArgandTimeline *timeline);
ArgandTimeUs argand_timeline_duration(const ArgandTimeline *timeline); /* One leg, excluding outer delay. */
size_t argand_timeline_channel_count(const ArgandTimeline *timeline);
ArgandResult argand_timeline_channel_at(const ArgandTimeline *timeline, size_t index, uint64_t *out);
/* Pure sampling. Resolve a channel using the oriented timeline playhead.
 * Before the first scheduled start hold the winner at that coordinate.
 * After any clip hold its endpoint until the next one starts. */
ArgandResult argand_timeline_sample(const ArgandTimeline *timeline, uint64_t channel,
                                    ArgandTimeUs elapsed_us, ArgandTimelineSample *out);

#ifdef __cplusplus
}
#endif
#endif
