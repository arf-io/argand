#include <argand/timeline.h>

#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"timeline line %d: %s\n",__LINE__,#condition); exit(EXIT_FAILURE); \
} } while (0)

static ArgandTimelineNode tween(uint64_t channel, ArgandTimeUs delay, ArgandTimeUs span, double from, double to)
{
    return (ArgandTimelineNode){.kind=ARGAND_TIMELINE_CLIP,.delay_us=delay,.data.clip={
        .channel=channel,.span_us=span,.source.tween={.from=from,.to=to,.duration_us=span,.delay_us=0,.easing=ARGAND_LINEAR,.repeat=ARGAND_ONCE}}};
}

static ArgandTimelineSample sample(const ArgandTimeline *timeline, uint64_t channel, ArgandTimeUs elapsed)
{
    ArgandTimelineSample out;
    CHECK(argand_timeline_sample(timeline,channel,elapsed,&out) == ARGAND_RESULT_OK);
    return out;
}

static void at(const ArgandTimeline *timeline, uint64_t channel, ArgandTimeUs elapsed,
               ArgandTimeUs playhead, ArgandTimeUs source, double value, ArgandPhase clip_phase)
{
    const ArgandTimelineSample found = sample(timeline,channel,elapsed);
    CHECK(found.playhead_us == playhead && found.source_us == source);
    CHECK(fabs(found.value-value) <= 1e-12 && found.clip_phase == clip_phase);
}

static void composed_playback(void)
{
    ArgandKeyframe keys[] = {{.at_us=0,.value=100,.easing=ARGAND_LINEAR},{.at_us=6,.value=160,.easing=ARGAND_LINEAR}};
    ArgandTrackEdit hold[] = {{.kind=ARGAND_TRACK_DWELL,.at_us=0,.length_us=1}};
    ArgandTimelineNode entries[] = {tween(9,0,10,0,10),tween(9,0,0,10,40),tween(9,2,5,50,75)};
    entries[2].data.clip.timing = (ArgandTrackTime){.edits=hold,.count=1,.quantum_us=2};
    const ArgandTimelineNode children[] = {
        {.kind=ARGAND_TIMELINE_SEQUENCE,.data.group={.children=entries,.count=3}},
        {.kind=ARGAND_TIMELINE_CLIP,.delay_us=3,.data.clip={
            .channel=3,.span_us=9,.kind=ARGAND_TRACK_KEYFRAMES,.source.keyframes={.keys=keys,.count=2,.delay_us=0,.repeat=ARGAND_ONCE}}},
    };
    const ArgandTimelineNode root = {.kind=ARGAND_TIMELINE_PARALLEL,.data.group={.children=children,.count=2}};
    ArgandTimeline *timeline;
    CHECK(argand_timeline_create(NULL,&root,&(ArgandTimelineOptions){.delay_us=5,.repeat=ARGAND_PING_PONG,.reverse=false},&timeline) == ARGAND_RESULT_OK);
    keys[1].value = -1234;
    hold[0].length_us = 900;
    entries[0].data.clip.source.tween.to = -999;
    CHECK(argand_timeline_duration(timeline) == 17 && argand_timeline_channel_count(timeline) == 2);
    uint64_t id;
    CHECK(argand_timeline_channel_at(timeline,0,&id) == ARGAND_RESULT_OK && id == 3);
    CHECK(argand_timeline_channel_at(timeline,1,&id) == ARGAND_RESULT_OK && id == 9);
    CHECK(argand_timeline_channel_at(timeline,2,&id) == ARGAND_RESULT_OUT_OF_RANGE && id == 9);
    ArgandTimelineSample sentinel = {.value=9000,.playhead_us=918};
    CHECK(argand_timeline_sample(timeline,333,5,&sentinel) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(sentinel.value == 9000 && sentinel.playhead_us == 918);

    at(timeline,3,4,0,0,100,ARGAND_DELAYED);
    CHECK(sample(timeline,9,4).phase == ARGAND_DELAYED);
    at(timeline,9,5,0,0,0,ARGAND_RUNNING);
    at(timeline,3,11,6,3,130,ARGAND_RUNNING);
    at(timeline,9,14,9,9,9,ARGAND_RUNNING);
    at(timeline,9,15,10,0,40,ARGAND_FINISHED);
    at(timeline,9,16,11,0,40,ARGAND_FINISHED);
    at(timeline,9,17,12,0,50,ARGAND_RUNNING);
    at(timeline,9,19,14,1,55,ARGAND_RUNNING);
    at(timeline,9,20,15,1,55,ARGAND_RUNNING);
    at(timeline,9,22,17,3,65,ARGAND_FINISHED);
    at(timeline,3,22,17,9,160,ARGAND_FINISHED);
    CHECK(sample(timeline,9,22).direction == -1 && sample(timeline,9,22).iteration == 1);
    at(timeline,9,29,10,0,40,ARGAND_FINISHED);
    CHECK(sample(timeline,9,39).direction == 1 && sample(timeline,9,39).iteration == 2);

    ArgandPlayback player;
    CHECK(argand_playback_init(&player,500) == ARGAND_OK);
    CHECK(argand_playback_seek(&player,501,14) == ARGAND_OK);
    CHECK(argand_playback_pause(&player,503) == ARGAND_OK);
    ArgandTimeUs elapsed;
    CHECK(argand_playback_elapsed(&player,600,&elapsed) == ARGAND_OK && elapsed == 16);
    at(timeline,9,elapsed,11,0,40,ARGAND_FINISHED);
    CHECK(argand_playback_resume(&player,601) == ARGAND_OK);
    CHECK(argand_playback_cancel(&player,605) == ARGAND_OK);
    CHECK(argand_playback_elapsed(&player,999,&elapsed) == ARGAND_OK && elapsed == 20);
    CHECK(argand_playback_seek(&player,1000,0) == ARGAND_INVALID_ARGUMENT);
    CHECK(argand_playback_resume(&player,1001) == ARGAND_INVALID_ARGUMENT);
    at(timeline,9,elapsed,15,1,55,ARGAND_RUNNING);
    argand_timeline_destroy(timeline);
    puts("sequence, parallel lanes, held gaps, copied source, repeat, seek, pause and cancel");
}

static void ownership_and_limits(void)
{
    ArgandTimelineNode nodes[] = {tween(8,0,8,0,8),tween(8,7,2,11,22)};
    ArgandTimelineNode root = {.kind=ARGAND_TIMELINE_PARALLEL,.data.group={.children=nodes,.count=2}};
    ArgandTimeline *timeline = NULL;
    CHECK(argand_timeline_create(NULL,&root,NULL,&timeline) == ARGAND_RESULT_INVALID_ARGUMENT && !timeline);
    nodes[1].delay_us = 8;
    CHECK(argand_timeline_create(NULL,&root,NULL,&timeline) == ARGAND_RESULT_OK);
    at(timeline,8,8,8,0,11,ARGAND_RUNNING);
    at(timeline,8,11,10,2,22,ARGAND_FINISHED);
    CHECK(sample(timeline,8,11).phase == ARGAND_FINISHED);
    argand_timeline_destroy(timeline);
    nodes[1] = tween(8,5,0,0,29);
    timeline = NULL;
    CHECK(argand_timeline_create(NULL,&root,NULL,&timeline) == ARGAND_RESULT_INVALID_ARGUMENT && !timeline);
    nodes[1].delay_us = 0;
    CHECK(argand_timeline_create(NULL,&root,NULL,&timeline) == ARGAND_RESULT_OK);
    at(timeline,8,0,0,0,0,ARGAND_RUNNING);
    at(timeline,8,1,1,1,1,ARGAND_RUNNING);
    argand_timeline_destroy(timeline);

    nodes[0].delay_us = nodes[1].delay_us = 3;
    CHECK(argand_timeline_create(NULL,&root,NULL,&timeline) == ARGAND_RESULT_OK);
    at(timeline,8,2,2,0,0,ARGAND_DELAYED);
    at(timeline,8,3,3,0,0,ARGAND_RUNNING);
    argand_timeline_destroy(timeline);
    nodes[0] = tween(8,3,0,0,5);
    CHECK(argand_timeline_create(NULL,&root,NULL,&timeline) == ARGAND_RESULT_OK);
    at(timeline,8,2,2,0,29,ARGAND_DELAYED);
    at(timeline,8,3,3,0,29,ARGAND_FINISHED);
    argand_timeline_destroy(timeline);

    nodes[0] = tween(8,0,0,0,5);
    nodes[1] = tween(8,0,0,0,9);
    CHECK(argand_timeline_create(NULL,&root,NULL,&timeline) == ARGAND_RESULT_OK);
    at(timeline,8,0,0,0,9,ARGAND_FINISHED);
    argand_timeline_destroy(timeline);
    timeline = NULL;
    CHECK(argand_timeline_create(NULL,&root,&(ArgandTimelineOptions){.delay_us=0,.repeat=ARGAND_LOOP,.reverse=false},&timeline) ==
          ARGAND_RESULT_INVALID_ARGUMENT && !timeline);

    root = tween(8,0,UINT64_MAX,10,20);
    CHECK(argand_timeline_create(NULL,&root,&(ArgandTimelineOptions){.delay_us=0,.repeat=ARGAND_LOOP,.reverse=true},&timeline) == ARGAND_RESULT_OK);
    const ArgandTimelineSample wrapped = sample(timeline,8,UINT64_MAX);
    CHECK(wrapped.playhead_us == UINT64_MAX && wrapped.iteration == 1 && wrapped.direction == -1);
    CHECK(wrapped.value == 20 && wrapped.phase == ARGAND_RUNNING);
    argand_timeline_destroy(timeline);
    timeline = NULL;
    CHECK(argand_timeline_create(NULL,&root,&(ArgandTimelineOptions){.delay_us=1,.repeat=ARGAND_ONCE,.reverse=false},&timeline) ==
          ARGAND_RESULT_OUT_OF_RANGE && !timeline);
    root.delay_us = 1;
    CHECK(argand_timeline_create(NULL,&root,NULL,&timeline) == ARGAND_RESULT_OUT_OF_RANGE && !timeline);

    root = (ArgandTimelineNode){.kind=ARGAND_TIMELINE_SEQUENCE,.data.group={.children=&root,.count=1}};
    CHECK(argand_timeline_create(NULL,&root,NULL,&timeline) == ARGAND_RESULT_OUT_OF_RANGE && !timeline);
    puts("channel ownership, same-start boundaries, zero spans, reversed loops and overflow");
}

static void clock_modifiers(void)
{
    const ArgandTrackEdit edits[] = {{.kind=ARGAND_TRACK_DWELL,.at_us=6,.length_us=4},{.kind=ARGAND_TRACK_SKIP,.at_us=6,.length_us=3},{.kind=ARGAND_TRACK_DWELL,.at_us=12,.length_us=2}};
    ArgandTrackTime timing = {.rate={.numerator=3,.denominator=2},.edits=edits,.count=3,.quantum_us=2};
    const ArgandTimeUs mapped[] = {0,0,2,4,6,6,6,9,11,11,12,13,15};
    for (size_t i=0; i<sizeof(mapped)/sizeof(*mapped); ++i) {
        ArgandTimeUs out;
        CHECK(argand_track_time(&timing,i,&out) == ARGAND_RESULT_OK && out == mapped[i]);
    }
    ArgandTrackRate rate = {.numerator=1,.denominator=1};
    CHECK(argand_track_rate_limit((ArgandTrackRate){.numerator=1000,.denominator=1001},(ArgandTrackRate){.numerator=1,.denominator=1},(ArgandTrackRate){.numerator=3,.denominator=2},&rate) ==
          ARGAND_RESULT_OK && rate.numerator == 1 && rate.denominator == 1);
    CHECK(argand_track_rate_limit((ArgandTrackRate){.numerator=UINT32_MAX,.denominator=1},(ArgandTrackRate){.numerator=1,.denominator=1},(ArgandTrackRate){.numerator=3,.denominator=2},&rate) ==
          ARGAND_RESULT_OK && rate.numerator == 3 && rate.denominator == 2);
    CHECK(argand_track_rate_limit((ArgandTrackRate){.numerator=1,.denominator=1},(ArgandTrackRate){.numerator=2,.denominator=1},(ArgandTrackRate){.numerator=1,.denominator=1},&rate) ==
          ARGAND_RESULT_INVALID_ARGUMENT && rate.numerator == 3);

    ArgandTimeUs out = 100;
    timing = (ArgandTrackTime){.rate={.numerator=2,.denominator=1}};
    CHECK(argand_track_time(&timing,UINT64_MAX,&out) == ARGAND_RESULT_OUT_OF_RANGE && out == 100);
    timing.rate = (ArgandTrackRate){.numerator=UINT32_MAX,.denominator=UINT32_MAX};
    CHECK(argand_track_time(&timing,UINT64_MAX,&out) == ARGAND_RESULT_OK && out == UINT64_MAX);
    timing.rate = (ArgandTrackRate){.numerator=0,.denominator=1};
    CHECK(argand_track_time(&timing,UINT64_MAX,&out) == ARGAND_RESULT_OK && out == 0);
    const ArgandTrackEdit wrong[] = {{.kind=ARGAND_TRACK_SKIP,.at_us=100,.length_us=10},{.kind=ARGAND_TRACK_DWELL,.at_us=109,.length_us=1}};
    timing = (ArgandTrackTime){.edits=wrong,.count=2};
    CHECK(argand_track_time(&timing,0,&out) == ARGAND_RESULT_INVALID_ARGUMENT && out == 0);
    const ArgandTrackEdit overflow[] = {{.kind=ARGAND_TRACK_SKIP,.at_us=UINT64_MAX,.length_us=1}};
    timing = (ArgandTrackTime){.edits=overflow,.count=1};
    CHECK(argand_track_time(&timing,0,&out) == ARGAND_RESULT_OUT_OF_RANGE && out == 0);
    puts("bounded exact rates, quantization, ordered dwells and skips");
}

static void wide_step_end(void)
{
    const ArgandTimeUs span = (UINT64_C(1) << 53) + 1;
    const ArgandKeyframe keys[] = {{.at_us=0,.value=2,.easing=ARGAND_STEP_END},{.at_us=span,.value=37,.easing=ARGAND_LINEAR}};
    ArgandTimelineNode sources[] = {tween(3,0,span,2,37),{
        .kind=ARGAND_TIMELINE_CLIP,.data.clip={.channel=5,.span_us=span,
            .kind=ARGAND_TRACK_KEYFRAMES,.source.keyframes={.keys=keys,.count=2,.delay_us=0,.repeat=ARGAND_ONCE}}}};
    sources[0].data.clip.source.tween.easing = ARGAND_STEP_END;
    const ArgandTimelineNode root = {.kind=ARGAND_TIMELINE_PARALLEL,.data.group={.children=sources,.count=2}};
    ArgandTimeline *timeline;
    CHECK(argand_timeline_create(NULL,&root,NULL,&timeline) == ARGAND_RESULT_OK);
    at(timeline,3,span-1,span-1,span-1,2,ARGAND_RUNNING);
    at(timeline,5,span-1,span-1,span-1,2,ARGAND_RUNNING);
    at(timeline,3,span,span,span,37,ARGAND_FINISHED);
    at(timeline,5,span,span,span,37,ARGAND_FINISHED);
    ArgandAnimationSample direct;
    CHECK(argand_tween_sample(&sources[0].data.clip.source.tween,span-1,&direct) == ARGAND_OK);
    CHECK(direct.progress < 1 && direct.phase == ARGAND_RUNNING);
    argand_timeline_destroy(timeline);
    puts("wide clock step-end changes on the exact integer boundary");
}

static void schedule_and_noise(void)
{
    ArgandTrackSchedule schedule = {.stagger_us=100,.jitter_us=0,.duration_variation_us=0,.batch_size=3,.seed=22};
    ArgandTrackSlot slot;
    CHECK(argand_track_schedule(&schedule,2,99,11,&slot) == ARGAND_RESULT_OK && slot.delay_us == 0 && slot.span_us == 11);
    CHECK(argand_track_schedule(&schedule,3,60,11,&slot) == ARGAND_RESULT_OK && slot.delay_us == 100);
    schedule.jitter_us = 13;
    schedule.duration_variation_us = 7;
    ArgandTrackSlot slots[128];
    bool differing = false;
    for (uint64_t i=0; i<128; ++i) {
        CHECK(argand_track_schedule(&schedule,i,4*i,15,&slots[i]) == ARGAND_RESULT_OK);
        CHECK(slots[i].delay_us >= i/3*100 && slots[i].delay_us <= i/3*100 + 13);
        CHECK(slots[i].span_us >= 8 && slots[i].span_us <= 22);
        differing |= slots[i].span_us != 15;
    }
    CHECK(differing);
    for (uint64_t i=128; i>0; --i) {
        CHECK(argand_track_schedule(&schedule,i-1,4*(i-1),15,&slot) == ARGAND_RESULT_OK);
        CHECK(slot.delay_us == slots[i-1].delay_us && slot.span_us == slots[i-1].span_us);
    }
    const ArgandTrackSlot saved = slot;
    CHECK(argand_track_schedule(&schedule,UINT64_MAX,0,7,&slot) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(slot.delay_us == saved.delay_us && slot.span_us == saved.span_us);

    ArgandRandomTrack track = {.from=-2,.to=6,.interval_us=8,.seed=18,.stream=44,.smooth=false};
    ArgandRandomTrack smooth = track;
    smooth.smooth = true;
    double stepped[130], smoothed[129];
    for (uint64_t i=0; i<130; ++i) {
        CHECK(argand_random_track_sample(&track,8*i,&stepped[i]) == ARGAND_RESULT_OK);
        CHECK(stepped[i] >= -2 && stepped[i] <= 6);
    }
    for (uint64_t i=0; i<129; ++i) {
        double at_start, at_end_of_step;
        CHECK(argand_random_track_sample(&track,8*i+7,&at_end_of_step) == ARGAND_RESULT_OK && at_end_of_step == stepped[i]);
        CHECK(argand_random_track_sample(&smooth,8*i,&at_start) == ARGAND_RESULT_OK && at_start == stepped[i]);
        CHECK(argand_random_track_sample(&smooth,8*i+4,&smoothed[i]) == ARGAND_RESULT_OK);
        CHECK(fabs(smoothed[i]-(stepped[i]+stepped[i+1])/2) <= 1e-12);
    }
    for (uint64_t i=129; i>0; --i) {
        double value;
        CHECK(argand_random_track_sample(&smooth,8*(i-1)+4,&value) == ARGAND_RESULT_OK && value == smoothed[i-1]);
    }
    double ceiling;
    smooth.interval_us = 1;
    smooth.from = -DBL_MAX;
    smooth.to = DBL_MAX;
    CHECK(argand_random_track_sample(&smooth,UINT64_MAX,&ceiling) == ARGAND_RESULT_OK && isfinite(ceiling));

    ArgandTimelineNode noise = {.kind=ARGAND_TIMELINE_CLIP,.delay_us=slot.delay_us,.data.clip={
        .channel=UINT64_MAX,.span_us=31,.kind=ARGAND_TRACK_RANDOM,.source.random=track}};
    ArgandTimeline *timeline;
    CHECK(argand_timeline_create(NULL,&noise,NULL,&timeline) == ARGAND_RESULT_OK);
    at(timeline,UINT64_MAX,slot.delay_us+17,slot.delay_us+17,17,stepped[2],ARGAND_RUNNING);
    argand_timeline_destroy(timeline);
    puts("rank and batch stagger, deterministic jitter and duration, random and smooth random");
}

typedef struct AllocationLog { size_t calls, live, refuse; } AllocationLog;

static void *allocate(void *context, size_t bytes, size_t alignment)
{
    AllocationLog *log = context;
    CHECK(bytes && alignment);
    if (++log->calls == log->refuse) return NULL;
    void *value = malloc(bytes);
    CHECK(value);
    ++log->live;
    return value;
}

static void release(void *context, void *address, size_t bytes, size_t alignment)
{
    AllocationLog *log = context;
    CHECK(log->live && address && bytes && alignment);
    --log->live;
    free(address);
}

static void refusal_is_atomic(void)
{
    const ArgandTrackEdit hold = {.kind=ARGAND_TRACK_DWELL,.at_us=2,.length_us=1};
    const ArgandKeyframe keys[] = {{.at_us=0,.value=1,.easing=ARGAND_LINEAR},{.at_us=10,.value=2,.easing=ARGAND_LINEAR}};
    const ArgandTimelineNode node = {.kind=ARGAND_TIMELINE_CLIP,.data.clip={
        .span_us=11,.timing={.edits=&hold,.count=1},.kind=ARGAND_TRACK_KEYFRAMES,
        .source.keyframes={.keys=keys,.count=2,.delay_us=0,.repeat=ARGAND_ONCE}}};
    ArgandTimeline *prior;
    CHECK(argand_timeline_create(NULL,&node,NULL,&prior) == ARGAND_RESULT_OK);
    size_t failures = 0;
    for (size_t refuse=1; ; ++refuse) {
        AllocationLog log = {.refuse=refuse};
        const ArgandAllocator allocator = {.context=&log,.allocate=allocate,.release=release};
        ArgandTimeline *out = prior;
        const ArgandResult status = argand_timeline_create(&allocator,&node,NULL,&out);
        if (status == ARGAND_RESULT_OK) {
            CHECK(out != prior && log.live);
            argand_timeline_destroy(out);
            CHECK(!log.live);
            break;
        }
        CHECK(status == ARGAND_RESULT_ALLOCATION_FAILED && out == prior && log.live == 0);
        ++failures;
        CHECK(failures < 32);
    }
    CHECK(failures >= 3);
    at(prior,0,11,11,10,2,ARGAND_FINISHED);
    argand_timeline_destroy(prior);
    puts("copied input and transactional allocation refusal");
}

int main(void)
{
    composed_playback();
    ownership_and_limits();
    clock_modifiers();
    wide_step_end();
    schedule_and_noise();
    refusal_is_atomic();
    return 0;
}
