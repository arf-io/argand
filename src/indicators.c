#include <argand/paint_mix.h>

#include <string.h>

#include "controls_internal.h"
#include "property_internal.h"
#include "skin_internal.h"
#include "reading_internal.h"

typedef enum IndicatorKind { CURSOR, WAIT, PROGRESS, SCROLLBAR } IndicatorKind;
typedef union IndicatorOptions {
    ArgandCursorOptions cursor;
    ArgandWaitOptions wait;
    ArgandProgressOptions progress;
    ArgandScrollBarOptions scrollbar;
} IndicatorOptions;

typedef struct Indicator {
    ArgandAllocator allocator;
    ArgandNodeId node;
    IndicatorKind kind;
    IndicatorOptions options;
    ArgandControlPress press;
    unsigned phase;
    char *sequence;            /* Owned copy of options.wait.sequence. */
    size_t sequence_bytes;
    unsigned sequence_frames;
    ArgandGlyph *glyphs;       /* Owned copy of a bar's ramp steps or a wait mark's frames. */
    size_t glyph_count;
} Indicator;

typedef struct ScrollbarPaint {
    ArgandAllocator allocator;
    uint32_t limit;
    bool vertical;
} ScrollbarPaint;

ARGAND_DECLARE_ALIGNMENT(Indicator);
ARGAND_DECLARE_ALIGNMENT(ScrollbarPaint);
ARGAND_DECLARE_ALIGNMENT(ArgandGlyph);

static uint32_t scroll_limit(ArgandScrollBarOptions options)
{
    return options.content > options.viewport ? options.content - options.viewport : 0;
}

static unsigned count_clusters(ArgandByteView text)
{
    ArgandGraphemeIterator it;
    if (argand_grapheme_iterator_init(&it,text) != ARGAND_RESULT_OK) return 0;
    unsigned n = 0;
    ArgandByteSpan span;
    bool more;
    while (argand_grapheme_iterator_next(&it,&span,&more) == ARGAND_RESULT_OK && more) ++n;
    return n;
}

static unsigned wait_frames(const ArgandWaitOptions *wait)
{
    if (wait->sequence.count) return count_clusters(wait->sequence);
    return wait->frames.count ? wait->frames.count : 4u;
}

static ArgandByteView sequence_frame(ArgandByteView text, unsigned index)
{
    ArgandGraphemeIterator it;
    ArgandByteSpan span = {0,0};
    bool more = false;
    if (argand_grapheme_iterator_init(&it,text) != ARGAND_RESULT_OK) return (ArgandByteView){" ",1};
    for (unsigned i = 0; i <= index; ++i)
        if (argand_grapheme_iterator_next(&it,&span,&more) != ARGAND_RESULT_OK || !more) return (ArgandByteView){" ",1};
    return (ArgandByteView){text.data + span.begin,span.end - span.begin};
}

static ArgandResult normalize(IndicatorKind kind, IndicatorOptions *options)
{
    if (kind == PROGRESS && (!options->progress.maximum || options->progress.value > options->progress.maximum))
        return ARGAND_RESULT_OUT_OF_RANGE;
    if (kind == PROGRESS && !argand_glyph_ramp_valid(&options->progress.ramp)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (kind == CURSOR && !argand_glyph_valid(options->cursor.glyph)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (kind == WAIT && !argand_glyph_pattern_valid(&options->wait.frames)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (kind == WAIT && ((options->wait.sequence.count && !options->wait.sequence.data) ||
                         argand_utf8_validate(options->wait.sequence,NULL) != ARGAND_RESULT_OK ||
                         !(options->wait.ink_alpha >= 0 && options->wait.ink_alpha <= 1)))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (kind == WAIT && options->wait.sequence.count) {
        const ArgandByteView text = options->wait.sequence;
        ArgandGraphemeIterator it;
        ArgandByteSpan span;
        bool more;
        ArgandGlyphMetrics metrics;
        argand_grapheme_iterator_init(&it,text);
        while (argand_grapheme_iterator_next(&it,&span,&more) == ARGAND_RESULT_OK && more)
            if (argand_glyph_measure((ArgandByteView){text.data + span.begin,span.end - span.begin},
                                     (ArgandWidthPolicy){.ambiguous=ARGAND_WIDTH_ONE,.emoji=ARGAND_WIDTH_TWO},&metrics) != ARGAND_RESULT_OK ||
                metrics.columns != 1)
                return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    if (kind == SCROLLBAR) {
        const ArgandScrollBarOptions *bar = &options->scrollbar;
        if (!argand_glyph_valid(bar->thumb_glyph) || !argand_glyph_valid(bar->track_glyph) ||
            !argand_glyph_valid(bar->focused_thumb_glyph) || !argand_glyph_valid(bar->focused_track_glyph))
            return ARGAND_RESULT_INVALID_ARGUMENT;
        const uint32_t limit = scroll_limit(options->scrollbar);
        if (options->scrollbar.offset > limit) options->scrollbar.offset = limit;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult measure_indicator(const void *value, ArgandMeasureContext *context, ArgandConstraints bounds,
                                      ArgandCellSize *out)
{
    if (argand_measure_child_count(context)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const Indicator *state = value;
    ArgandCellSize preferred = {1,1};
    if (state->kind == PROGRESS || state->kind == SCROLLBAR) {
        const bool vertical = state->kind == PROGRESS ? state->options.progress.vertical :
            state->options.scrollbar.vertical;
        preferred = vertical ? (ArgandCellSize){1,8} : (ArgandCellSize){8,1};
    }
    *out = argand_control_fit(preferred,bounds);
    return ARGAND_RESULT_OK;
}

static ArgandResult update_indicator(void *value, ArgandUpdateInfo info, ArgandUpdateReply *reply)
{
    Indicator *state = value;
    const ArgandTimeUs interval = state->kind == CURSOR ? state->options.cursor.phase_us :
        state->options.wait.phase_us;
    unsigned phase = 0;
    if (interval && (state->kind != CURSOR || state->options.cursor.visible)) {
        if (info.motion == ARGAND_MOTION_FULL)
            phase = (unsigned)((info.now / interval) %
                (state->kind == CURSOR ? 2u : wait_frames(&state->options.wait)));
        const ArgandTimeUs until_next = interval - info.now % interval;
        if (until_next <= UINT64_MAX - info.now) reply->next = (ArgandDeadline){.scheduled=true,.at=info.now + until_next};
    }
    if (state->phase != phase) {
        state->phase = phase;
        reply->invalidate = ARGAND_INVALIDATE_PAINT;
    }
    return ARGAND_RESULT_OK;
}

static void dispose_scrollbar_paint(void *value)
{
    ScrollbarPaint *snapshot = value;
    const ArgandAllocator allocator = snapshot->allocator;
    argand_release(&allocator,snapshot,sizeof(*snapshot),ARGAND_ALIGNMENT(ScrollbarPaint));
}

static ArgandGlyphRamp progress_ramp(const ArgandProgressOptions *progress)
{
    if (progress->ramp.count) return progress->ramp;
    if (progress->ascii) return argand_glyph_ramp(ARGAND_RAMP_ASCII);
    if (!progress->vertical && !progress->reversed) return argand_glyph_ramp(ARGAND_RAMP_EIGHTHS_RIGHT);
    if (progress->vertical && progress->reversed) return argand_glyph_ramp(ARGAND_RAMP_EIGHTHS_UP);
    return argand_glyph_ramp(ARGAND_RAMP_SOLID);
}

static ArgandResult paint_progress(const ArgandProgressOptions *progress, ArgandPaintContext *paint, ArgandCellSize size)
{
    const ArgandGlyphRamp ramp = progress_ramp(progress);
    const uint32_t length = progress->vertical ? size.rows : size.columns;
    const uint64_t steps = ramp.count - 1u;
    /* Whole ramp steps covered along the bar, rounded down so that only a
     * finished bar draws its last cell full: length * steps * value /
     * maximum, split so that no product passes 64 bits (value <= maximum). */
    const uint64_t span = (uint64_t)length * steps, maximum = progress->maximum, value = progress->value;
    const uint64_t covered = span / maximum * value + span % maximum * value / maximum;
    const ArgandCellRect clip = argand_paint_clip(paint);
    const int64_t right = (int64_t)clip.origin.x + clip.size.columns;
    const int64_t bottom = (int64_t)clip.origin.y + clip.size.rows;
    for (int64_t y = clip.origin.y; y < bottom; ++y) {
        for (int64_t x = clip.origin.x; x < right; ++x) {
            const uint64_t along = (uint64_t)(progress->vertical ? y : x);
            const uint64_t cell = progress->reversed ? length - 1u - along : along;
            const uint64_t before = cell * steps;
            const uint64_t step = covered <= before ? 0 : covered - before >= steps ? steps : covered - before;
            const ArgandCellStyle colors = !step ? progress->remaining : step == steps ? progress->filled :
                (ArgandCellStyle){.foreground=progress->filled.foreground,.background=progress->remaining.background};
            const ArgandGlyph *glyph = &ramp.steps[step];
            const ArgandResult result = argand_paint_glyph(paint,(ArgandCellPoint){(int32_t)x,(int32_t)y},
                                                           (ArgandByteView){glyph->utf8,glyph->length},1,colors);
            if (result != ARGAND_RESULT_OK) return result;
        }
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult paint_bar(const Indicator *state, ArgandPaintContext *paint, ArgandCellSize size)
{
    if (state->kind == PROGRESS) return paint_progress(&state->options.progress,paint,size);
    const ArgandScrollBarOptions bar = state->options.scrollbar;
    const bool vertical = bar.vertical;
    const uint32_t length = vertical ? size.rows : size.columns;
    uint32_t start = 0, count = length;
    const uint32_t limit = scroll_limit(bar);
    ScrollbarPaint *snapshot = argand_allocate(&state->allocator,sizeof(*snapshot),ARGAND_ALIGNMENT(ScrollbarPaint));
    if (!snapshot) return ARGAND_RESULT_ALLOCATION_FAILED;
    *snapshot = (ScrollbarPaint){state->allocator,limit,vertical};
    argand_component_attach_paint_data(paint,snapshot,dispose_scrollbar_paint);
    if (limit) {
        count = argand_control_ratio(length,bar.viewport,bar.content);
        if (!count) count = 1;
        start = argand_control_ratio(length-count,bar.offset,limit);
    }
    const bool focused = argand_node_same(argand_tree_focus(state->node.tree),state->node);
    const ArgandGlyph *thumb = focused && bar.focused_thumb_glyph.length ? &bar.focused_thumb_glyph : &bar.thumb_glyph;
    const ArgandGlyph *track = focused && bar.focused_track_glyph.length ? &bar.focused_track_glyph : &bar.track_glyph;
    const char *stock_thumb = bar.ascii ? (focused ? "@" : "#") : "█";
    const char *stock_track = bar.ascii ? "." : vertical ? (focused ? "┃" : "│") : (focused ? "━" : "─");
    const ArgandCellRect clip = argand_paint_clip(paint);
    const int64_t right = (int64_t)clip.origin.x + clip.size.columns;
    const int64_t bottom = (int64_t)clip.origin.y + clip.size.rows;
    for (int64_t y = clip.origin.y; y < bottom; ++y) {
        for (int64_t x = clip.origin.x; x < right; ++x) {
            const uint32_t cell = (uint32_t)(vertical ? y : x);
            const bool fill = cell >= start && cell - start < count;
            const ArgandResult result = argand_paint_glyph(paint,(ArgandCellPoint){(int32_t)x,(int32_t)y},
                fill ? argand_glyph_view(thumb,stock_thumb) : argand_glyph_view(track,stock_track),1,
                fill ? bar.thumb : bar.track);
            if (result != ARGAND_RESULT_OK) return result;
        }
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult paint_indicator(const void *value, ArgandPaintContext *paint, ArgandCellSize size)
{
    if (!size.columns || !size.rows) return ARGAND_RESULT_OK;
    const Indicator *state = value;
    if (state->kind == PROGRESS || state->kind == SCROLLBAR) return paint_bar(state,paint,size);
    if (state->kind == CURSOR) {
        if (!state->options.cursor.visible || state->phase) return ARGAND_RESULT_OK;
        return argand_paint_glyph(paint,(ArgandCellPoint){0,0},argand_glyph_view(&state->options.cursor.glyph,"█"),1,
                                  state->options.cursor.style);
    }
    const ArgandWaitOptions *wait = &state->options.wait;
    const char *ascii = "|/-\\";
    static const char *const unicode[] = {"⠋","⠙","⠹","⠸"};
    if (wait->sequence.count) {
        const ArgandByteView frame = sequence_frame(wait->sequence,state->phase);
        if (wait->ink_alpha > 0) return argand_paint_mix_glyph(paint,(ArgandCellPoint){0,0},frame,wait->ink,wait->ink_alpha,NULL);
        return argand_paint_glyph(paint,(ArgandCellPoint){0,0},frame,1,wait->style);
    }
    const ArgandByteView glyph = wait->frames.count ?
        argand_glyph_view(&wait->frames.glyphs[state->phase % wait->frames.count]," ") :
        wait->ascii ? (ArgandByteView){ascii+state->phase,1} : (ArgandByteView){unicode[state->phase],3};
    if (wait->ink_alpha > 0) return argand_paint_mix_glyph(paint,(ArgandCellPoint){0,0},glyph,wait->ink,wait->ink_alpha,NULL);
    return argand_paint_glyph(paint,(ArgandCellPoint){0,0},glyph,1,wait->style);
}

static ArgandResult change_offset(Indicator *state, ArgandEventContext *context, ArgandEventReply *reply, int64_t next)
{
    ArgandScrollBarOptions *bar = &state->options.scrollbar;
    const uint32_t limit = scroll_limit(*bar);
    const uint32_t offset = next <= 0 ? 0 : next >= limit ? limit : (uint32_t)next;
    if (offset != bar->offset) {
        const ArgandResult result = argand_control_emit(context,ARGAND_CONTROL_SCROLL_CHANGED,offset);
        if (result != ARGAND_RESULT_OK) return result;
        bar->offset = offset;
        reply->invalidate = ARGAND_INVALIDATE_PAINT;
    }
    reply->consume = true;
    return ARGAND_RESULT_OK;
}

static ArgandResult event_scroll(void *value, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    if (argand_event_phase(context) != ARGAND_EVENT_TARGET) return ARGAND_RESULT_OK;
    Indicator *state = value;
    const ArgandScrollBarOptions bar = state->options.scrollbar;
    (void)argand_control_press(state->node,&state->press,event,reply);
    const bool down = event->kind == ARGAND_EVENT_POINTER_DOWN && reply->capture == ARGAND_CAPTURE_TAKE;
    if (down || (event->kind == ARGAND_EVENT_POINTER_MOVE && reply->consume)) {
        const ArgandPlacement *placement = argand_tree_placement(state->node.tree,state->node);
        const ScrollbarPaint *snapshot = placement ? placement->paint_data : NULL;
        const uint32_t limit = scroll_limit(bar);
        if (!snapshot || snapshot->vertical != bar.vertical || snapshot->limit != limit) {
            if (down) {
                reply->capture = ARGAND_CAPTURE_KEEP;
                state->press.tracking = false;
            }
            return ARGAND_RESULT_OK;
        }
        ArgandLocalPosition point;
        if (!argand_component_local_position(context,&point)) return ARGAND_RESULT_OK;
        const ArgandCellSize size = placement->surface.bounds.size;
        const uint32_t length = bar.vertical ? size.rows : size.columns;
        const int64_t cell = bar.vertical ? point.y : point.x;
        if (length > 1) {
            const uint32_t bounded = cell <= 0 ? 0 : cell >= length ? length-1 : (uint32_t)cell;
            return change_offset(state,context,reply,argand_control_ratio(limit,bounded,length-1));
        }
        return ARGAND_RESULT_OK;
    }
    int64_t next = bar.offset;
    if (event->kind == ARGAND_EVENT_WHEEL) {
        const int32_t delta = bar.vertical || !event->data.wheel.dx ?
            event->data.wheel.dy : event->data.wheel.dx;
        if (!delta) return ARGAND_RESULT_OK;
        next += delta;
    } else {
        const uint32_t key = argand_control_key(event,true);
        if (key == (bar.vertical ? ARGAND_KEY_UP : ARGAND_KEY_LEFT)) --next;
        else if (key == (bar.vertical ? ARGAND_KEY_DOWN : ARGAND_KEY_RIGHT)) ++next;
        else if (key == ARGAND_KEY_PAGE_UP) next -= bar.viewport;
        else if (key == ARGAND_KEY_PAGE_DOWN) next += bar.viewport;
        else if (key == ARGAND_KEY_HOME) next = 0;
        else if (key == ARGAND_KEY_END) next = scroll_limit(bar);
        else return ARGAND_RESULT_OK;
    }
    return change_offset(state,context,reply,next);
}

static void dispose_indicator(void *value)
{
    Indicator *state = value;
    const ArgandAllocator allocator = state->allocator;
    if (state->sequence) argand_release(&allocator,state->sequence,state->sequence_bytes,1);
    if (state->glyphs) argand_release(&allocator,state->glyphs,state->glyph_count * sizeof(*state->glyphs),ARGAND_ALIGNMENT(ArgandGlyph));
    argand_release(&allocator,state,sizeof(*state),ARGAND_ALIGNMENT(Indicator));
}

static ArgandResult describe_indicator(const void *value, ReadingContext *context, ArgandCellSize size)
{
    (void)size;
    const Indicator *state = value;
    char percent[8];
    switch (state->kind) {
    case WAIT: return argand_reading_say(context,&(ReadingPart){.role=ARGAND_ROLE_STATUS,.state=ARGAND_READING_BUSY});
    case PROGRESS:
        return argand_reading_say(context,&(ReadingPart){.role=ARGAND_ROLE_PROGRESS,
            .value=argand_reading_percent(state->options.progress.value,state->options.progress.maximum,percent)});
    case SCROLLBAR:
        return argand_reading_say(context,&(ReadingPart){.role=ARGAND_ROLE_SCROLLBAR,
            .value=argand_reading_percent(state->options.scrollbar.offset,scroll_limit(state->options.scrollbar),percent)});
    default: return ARGAND_RESULT_OK;
    }
}

static const ArgandComponentOps animated_ops = {
    .measure=measure_indicator,.layout=argand_control_leaf,.update=update_indicator,.paint=paint_indicator,.event=NULL,.dispose=dispose_indicator
};
static const ArgandComponentOps progress_ops = {
    .measure=measure_indicator,.layout=argand_control_leaf,.update=NULL,.paint=paint_indicator,.event=NULL,.dispose=dispose_indicator
};
static const ArgandComponentOps scrollbar_ops = {
    .measure=measure_indicator,.layout=argand_control_leaf,.update=NULL,.paint=paint_indicator,.event=event_scroll,.dispose=dispose_indicator
};

static ArgandResult read_indicator_value(const void *value, ArgandValue *out)
{
    const Indicator *state = value;
    *out = (ArgandValue){.kind = ARGAND_VALUE_U64,
        .as.u64 = state->kind == PROGRESS ? state->options.progress.value : state->options.scrollbar.offset};
    return ARGAND_RESULT_OK;
}

static ArgandResult prepare_indicator_value(const void *value, ArgandValue number, void **prepared)
{
    (void)prepared;
    const Indicator *state = value;
    const uint32_t limit = state->kind == PROGRESS ? state->options.progress.maximum :
        scroll_limit(state->options.scrollbar);
    return number.as.u64 <= limit ? ARGAND_RESULT_OK : ARGAND_RESULT_OUT_OF_RANGE;
}

static void finish_indicator_value(void *value, ArgandValue number, void *prepared, bool commit)
{
    (void)prepared;
    Indicator *state = value;
    if (commit) {
        if (state->kind == PROGRESS) state->options.progress.value = (uint32_t)number.as.u64;
        else state->options.scrollbar.offset = (uint32_t)number.as.u64;
    }
}

static const ArgandPropertyDescriptor progress_property = {
    .id = ARGAND_PROPERTY_VALUE, .kind = ARGAND_VALUE_U64, .invalidation = ARGAND_INVALIDATE_PAINT,
    .read = read_indicator_value, .prepare = prepare_indicator_value, .finish = finish_indicator_value
};
static const ArgandPropertyDescriptor scrollbar_property = {
    .id = ARGAND_PROPERTY_OFFSET, .kind = ARGAND_VALUE_U64, .invalidation = ARGAND_INVALIDATE_PAINT,
    .read = read_indicator_value, .prepare = prepare_indicator_value, .finish = finish_indicator_value
};

/* How many glyphs a kind's options borrow: a bar's ramp steps, a wait mark's frames. */
static size_t borrowed_count(IndicatorKind kind, const IndicatorOptions *options)
{
    return kind == PROGRESS ? options->progress.ramp.count : kind == WAIT ? options->wait.frames.count : 0;
}

/* Copy the glyphs the options borrow and point the options at the copy.
 * The previous copy is the caller's to release once nothing can fail. */
static ArgandResult own_glyphs(Indicator *state, IndicatorKind kind, IndicatorOptions *options, ArgandGlyph **out)
{
    const size_t count = borrowed_count(kind,options);
    *out = NULL;
    if (!count) return ARGAND_RESULT_OK;
    const ArgandGlyph *glyphs = kind == PROGRESS ? options->progress.ramp.steps : options->wait.frames.glyphs;
    if (count > SIZE_MAX / sizeof(*glyphs)) return ARGAND_RESULT_ALLOCATION_FAILED;
    ArgandGlyph *copy = argand_allocate(&state->allocator,count * sizeof(*copy),ARGAND_ALIGNMENT(ArgandGlyph));
    if (!copy) return ARGAND_RESULT_ALLOCATION_FAILED;
    memcpy(copy,glyphs,count * sizeof(*copy));
    if (kind == PROGRESS) options->progress.ramp.steps = copy;
    else options->wait.frames.glyphs = copy;
    *out = copy;
    return ARGAND_RESULT_OK;
}

static void keep_glyphs(Indicator *state, ArgandGlyph *copy, size_t count)
{
    if (state->glyphs) argand_release(&state->allocator,state->glyphs,state->glyph_count * sizeof(*state->glyphs),ARGAND_ALIGNMENT(ArgandGlyph));
    state->glyphs = copy;
    state->glyph_count = copy ? count : 0;
}

/* Give the state an owned copy of a wait sequence and point its options at it. */
static ArgandResult own_sequence(Indicator *state, IndicatorKind kind, IndicatorOptions *options)
{
    if (kind != WAIT || !options->wait.sequence.count) return ARGAND_RESULT_OK;
    const ArgandByteView text = options->wait.sequence;
    char *copy = argand_allocate(&state->allocator,text.count,1);
    if (!copy) return ARGAND_RESULT_ALLOCATION_FAILED;
    memcpy(copy,text.data,text.count);
    if (state->sequence) argand_release(&state->allocator,state->sequence,state->sequence_bytes,1);
    state->sequence = copy;
    state->sequence_bytes = text.count;
    options->wait.sequence = (ArgandByteView){copy,text.count};
    return ARGAND_RESULT_OK;
}

static ArgandResult mount_indicator(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount, IndicatorKind kind,
                                    IndicatorOptions options, ArgandNodeId *out)
{
    ArgandResult result = argand_control_validate_mount(tree,parent,out);
    if (result != ARGAND_RESULT_OK) return result;
    result = normalize(kind,&options);
    if (result != ARGAND_RESULT_OK) return result;
    tree->busy = true;
    Indicator *state = argand_allocate(&tree->allocator,sizeof(*state),ARGAND_ALIGNMENT(Indicator));
    tree->busy = false;
    if (!state) return ARGAND_RESULT_ALLOCATION_FAILED;
    *state = (Indicator){.allocator=tree->allocator,.kind=kind};
    ArgandGlyph *glyphs;
    result = own_glyphs(state,kind,&options,&glyphs);
    if (result == ARGAND_RESULT_OK) {
        keep_glyphs(state,glyphs,borrowed_count(kind,&options));
        result = own_sequence(state,kind,&options);
    }
    if (result != ARGAND_RESULT_OK) {
        dispose_indicator(state);
        return result;
    }
    state->options = options;
    const ArgandComponentOps *ops = kind == SCROLLBAR ? &scrollbar_ops :
        kind == PROGRESS ? &progress_ops : &animated_ops;
    result = argand_tree_mount(tree,parent,ops,state,mount,&state->node);
    if (result == ARGAND_RESULT_OK) {
        tree->nodes[state->node.slot].closed = kind == PROGRESS || kind == SCROLLBAR;
        argand_tree_describes(tree,state->node,describe_indicator);
        if (kind == PROGRESS || kind == SCROLLBAR)
            argand_property_stock_table(tree, state->node,
                                        kind == PROGRESS ? &progress_property : &scrollbar_property, 1);
        *out = state->node;
    } else {
        tree->busy = true;
        dispose_indicator(state);
        tree->busy = false;
    }
    return result;
}

static ArgandResult get_indicator(const ArgandTree *tree, ArgandNodeId node, IndicatorKind kind, Indicator **out)
{
    void *value;
    const ArgandResult result = argand_control_lookup(tree,node,&progress_ops,&value);
    if (result != ARGAND_RESULT_OK) return result;
    Indicator *state = value;
    if (state->kind != kind) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = state;
    return ARGAND_RESULT_OK;
}

/* Bars only: giving a cursor or a wait mark its options starts its phase again. */
static bool same_bar(IndicatorKind kind, const IndicatorOptions *now, const IndicatorOptions *next)
{
    if (kind == PROGRESS) {
        const ArgandProgressOptions *a = &now->progress, *b = &next->progress;
        return a->value == b->value && a->maximum == b->maximum && argand_cell_style_same(a->filled,b->filled) &&
            argand_cell_style_same(a->remaining,b->remaining) && a->vertical == b->vertical && a->reversed == b->reversed &&
            a->ascii == b->ascii && a->ramp.count == b->ramp.count &&
            (!a->ramp.count || !memcmp(a->ramp.steps,b->ramp.steps,a->ramp.count * sizeof(*a->ramp.steps)));
    }
    if (kind != SCROLLBAR) return false;
    const ArgandScrollBarOptions *a = &now->scrollbar, *b = &next->scrollbar;
    return a->content == b->content && a->viewport == b->viewport && a->offset == b->offset &&
        argand_cell_style_same(a->thumb,b->thumb) && argand_cell_style_same(a->track,b->track) && a->vertical == b->vertical &&
        a->ascii == b->ascii && !memcmp(&a->thumb_glyph,&b->thumb_glyph,sizeof(a->thumb_glyph)) &&
        !memcmp(&a->track_glyph,&b->track_glyph,sizeof(a->track_glyph)) &&
        !memcmp(&a->focused_thumb_glyph,&b->focused_thumb_glyph,sizeof(a->focused_thumb_glyph)) &&
        !memcmp(&a->focused_track_glyph,&b->focused_track_glyph,sizeof(a->focused_track_glyph));
}

static ArgandResult set_indicator(ArgandTree *tree, ArgandNodeId node, IndicatorKind kind, IndicatorOptions options)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    Indicator *state;
    ArgandResult result = get_indicator(tree,node,kind,&state);
    if (result != ARGAND_RESULT_OK) return result;
    result = normalize(kind,&options);
    if (result != ARGAND_RESULT_OK) return result;
    if (same_bar(kind,&state->options,&options)) return ARGAND_RESULT_OK;
    const bool rotates = kind == PROGRESS ? state->options.progress.vertical != options.progress.vertical :
        kind == SCROLLBAR && state->options.scrollbar.vertical != options.scrollbar.vertical;
    ArgandGlyph *glyphs;
    result = own_glyphs(state,kind,&options,&glyphs);
    if (result != ARGAND_RESULT_OK) return result;
    result = own_sequence(state,kind,&options);
    if (result != ARGAND_RESULT_OK) {
        if (glyphs) argand_release(&state->allocator,glyphs,borrowed_count(kind,&options) * sizeof(*glyphs),ARGAND_ALIGNMENT(ArgandGlyph));
        return result;
    }
    keep_glyphs(state,glyphs,borrowed_count(kind,&options));
    if (kind == WAIT && !options.wait.sequence.count && state->sequence) {
        argand_release(&state->allocator,state->sequence,state->sequence_bytes,1);
        state->sequence = NULL;
    }
    if (kind == CURSOR || kind == WAIT) {
        tree->nodes[node.slot].updated = false;
        state->phase = 0;
    }
    state->options = options;
    argand_tree_dirty_stock(tree,node.slot,rotates ? ARGAND_INVALIDATE_LAYOUT : ARGAND_INVALIDATE_PAINT);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_cursor_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                 ArgandCursorOptions options, ArgandNodeId *out)
{
    return mount_indicator(tree,parent,mount,CURSOR,(IndicatorOptions){.cursor=options},out);
}

ArgandResult argand_cursor_set(ArgandTree *tree, ArgandNodeId node, ArgandCursorOptions options)
{
    return set_indicator(tree,node,CURSOR,(IndicatorOptions){.cursor=options});
}

ArgandResult argand_wait_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount, ArgandWaitOptions options, ArgandNodeId *out)
{
    return mount_indicator(tree,parent,mount,WAIT,(IndicatorOptions){.wait=options},out);
}

ArgandResult argand_wait_set(ArgandTree *tree, ArgandNodeId node, ArgandWaitOptions options)
{
    return set_indicator(tree,node,WAIT,(IndicatorOptions){.wait=options});
}

ArgandResult argand_progress_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount, ArgandProgressOptions options,
                                   ArgandNodeId *out)
{
    return mount_indicator(tree,parent,mount,PROGRESS,(IndicatorOptions){.progress=options},out);
}

ArgandResult argand_progress_set(ArgandTree *tree, ArgandNodeId node, ArgandProgressOptions options)
{
    return set_indicator(tree,node,PROGRESS,(IndicatorOptions){.progress=options});
}

ArgandResult argand_progress_get(const ArgandTree *tree, ArgandNodeId node, ArgandProgressOptions *out)
{
    if (!out) return ARGAND_RESULT_INVALID_ARGUMENT;
    Indicator *state;
    const ArgandResult result = get_indicator(tree,node,PROGRESS,&state);
    if (result == ARGAND_RESULT_OK) *out = state->options.progress;
    return result;
}

ArgandResult argand_scrollbar_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount, ArgandScrollBarOptions options,
                                    ArgandNodeId *out)
{
    return mount_indicator(tree,parent,mount,SCROLLBAR,(IndicatorOptions){.scrollbar=options},out);
}

ArgandResult argand_scrollbar_set(ArgandTree *tree, ArgandNodeId node, ArgandScrollBarOptions options)
{
    return set_indicator(tree,node,SCROLLBAR,(IndicatorOptions){.scrollbar=options});
}

ArgandResult argand_scrollbar_get(const ArgandTree *tree, ArgandNodeId node, ArgandScrollBarOptions *out)
{
    if (!out) return ARGAND_RESULT_INVALID_ARGUMENT;
    Indicator *state;
    const ArgandResult result = get_indicator(tree,node,SCROLLBAR,&state);
    if (result == ARGAND_RESULT_OK) *out = state->options.scrollbar;
    return result;
}
