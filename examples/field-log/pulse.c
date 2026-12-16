#include "pulse.h"

static ArgandResult pulse_measure(const void *state, ArgandMeasureContext *context,
                               ArgandConstraints limits, ArgandCellSize *out)
{
    (void)state;
    if (argand_measure_child_count(context)) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandCellSize size = {7, 1};
    if (limits.columns.bounded && size.columns > limits.columns.max) size.columns = limits.columns.max;
    if (limits.rows.bounded && size.rows > limits.rows.max) size.rows = limits.rows.max;
    if (size.columns < limits.columns.min) size.columns = limits.columns.min;
    if (size.rows < limits.rows.min) size.rows = limits.rows.min;
    *out = size;
    return ARGAND_RESULT_OK;
}

static ArgandResult pulse_layout(const void *state, ArgandLayoutContext *context, ArgandCellSize size)
{
    (void)state;
    (void)size;
    return argand_layout_child_count(context) ? ARGAND_RESULT_INVALID_ARGUMENT : ARGAND_RESULT_OK;
}

static ArgandResult pulse_tick(void *state, ArgandUpdateInfo time, ArgandUpdateReply *reply)
{
    Pulse *pulse = state;
    const ArgandTimeUs period = 120000;
    const unsigned phase = time.motion == ARGAND_MOTION_REDUCED ? 0 : (unsigned)(time.now / period % 4);
    if (phase != pulse->phase) {
        pulse->phase = phase;
        reply->invalidate = ARGAND_INVALIDATE_PAINT;
    }
    const ArgandTimeUs wait = period - time.now % period;
    if (time.motion == ARGAND_MOTION_FULL && wait <= UINT64_MAX - time.now)
        reply->next = (ArgandDeadline){.scheduled = true, .at = time.now + wait};
    return ARGAND_RESULT_OK;
}

static ArgandResult pulse_paint(const void *state, ArgandPaintContext *paint, ArgandCellSize size)
{
    const Pulse *pulse = state;
    const char title[] = {'P','u','l','s','e',' ',(char)('0' + pulse->phase)};
    for (uint32_t i = 0; size.rows && i < size.columns && i < sizeof(title); ++i) {
        const ArgandResult result = argand_paint_glyph(paint, (ArgandCellPoint){(int32_t)i,0},
                                             (ArgandByteView){title + i, 1}, 1, pulse->colors);
        if (result != ARGAND_RESULT_OK) return result;
    }
    return ARGAND_RESULT_OK;
}

const ArgandComponentOps pulse_ops = {
    .measure = pulse_measure, .layout = pulse_layout, .update = pulse_tick, .paint = pulse_paint,
};
