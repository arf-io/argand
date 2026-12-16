#include "indicator.h"

#include <argand/animation.h>

#include <stdlib.h>

typedef struct Indicator {
    IndicatorStats *stats;
    char glyph;
    ArgandTimeUs elapsed;
} Indicator;

static uint32_t measure_cell(ArgandExtentRange range)
{
    if (range.bounded && range.max == 0) return 0;
    return range.min > 1 ? range.min : 1;
}

static ArgandResult measure(const void *state, ArgandMeasureContext *context,
                            ArgandConstraints constraints, ArgandCellSize *out)
{
    (void)state;
    if (argand_measure_child_count(context)) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = (ArgandCellSize){measure_cell(constraints.columns),measure_cell(constraints.rows)};
    return ARGAND_RESULT_OK;
}

static ArgandResult layout(const void *state, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    (void)state;
    (void)assigned;
    return argand_layout_child_count(context) ? ARGAND_RESULT_INVALID_ARGUMENT : ARGAND_RESULT_OK;
}

static ArgandResult tick(void *state, ArgandUpdateInfo time, ArgandUpdateReply *out)
{
    Indicator *indicator = state;
    ++indicator->stats->updates;
    indicator->elapsed += time.elapsed;
    const ArgandTween tween = {.from=0,.to=1,.duration_us=20,.delay_us=0,.easing=ARGAND_LINEAR,.repeat=ARGAND_ONCE};
    ArgandAnimationSample sample;
    const ArgandTimeUs elapsed = time.motion == ARGAND_MOTION_REDUCED ? 20 : indicator->elapsed;
    if (argand_tween_sample(&tween,elapsed,&sample) != ARGAND_OK) return ARGAND_RESULT_OUT_OF_RANGE;
    indicator->glyph = sample.value < .5 ? '-' : '+';
    *out = (ArgandUpdateReply){.invalidate=ARGAND_INVALIDATE_PAINT,.next={.scheduled=sample.phase != ARGAND_FINISHED,.at=time.now + 10}};
    return ARGAND_RESULT_OK;
}

static ArgandResult paint(const void *state, ArgandPaintContext *context, ArgandCellSize assigned)
{
    const Indicator *indicator = state;
    if (indicator->stats->defer_paint) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    if (!assigned.columns || !assigned.rows) return ARGAND_RESULT_OK;
    const ArgandCellStyle style = {.foreground={200,245,255,255},.background={12,18,38,255}};
    return argand_paint_glyph(context,(ArgandCellPoint){0,0},(ArgandByteView){&indicator->glyph,1},1,style);
}

static ArgandResult event(void *state, ArgandEventContext *context, const ArgandEvent *input, ArgandEventReply *out)
{
    IndicatorStats *stats = ((Indicator *)state)->stats;
    if (argand_event_phase(context) != ARGAND_EVENT_TARGET) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (input->kind == ARGAND_EVENT_FOCUS_GAIN) ++stats->focus_gains;
    if (input->kind == ARGAND_EVENT_FOCUS_LOSS) ++stats->focus_losses;
    *out = (ArgandEventReply){0};
    return ARGAND_RESULT_OK;
}

static void dispose(void *state)
{
    Indicator *indicator = state;
    ++indicator->stats->disposed;
    free(indicator);
}

ArgandResult indicator_mount(ArgandTree *tree, ArgandNodeId parent, IndicatorStats *stats, ArgandNodeId *out)
{
    const ArgandComponentOps ops = {.measure=measure,.layout=layout,.update=tick,.paint=paint,.event=event,.dispose=dispose};
    const ArgandMountOptions options = {.enabled=true,.focusable=true,.hit_testable=true};
    Indicator *state = malloc(sizeof(*state));
    if (!state) return ARGAND_RESULT_ALLOCATION_FAILED;
    *state = (Indicator){stats,'-',0};
    const ArgandResult result = argand_tree_mount(tree,parent,&ops,state,options,out);
    if (result != ARGAND_RESULT_OK) free(state);
    return result;
}
