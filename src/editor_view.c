#include "clipboard_internal.h"
#include "controls_internal.h"
#include "editor_internal.h"
#include "reading_internal.h"

#include <string.h>

typedef struct EditorView {
    ArgandAllocator allocator;
    ArgandNodeId node;
    ArgandEditor *editor;
    ArgandEditorKeyMap keys;
    ArgandEditorBinding *bindings;
    ArgandControlStyle style;
    ArgandWrapMode wrap;
    ArgandCellSize requested;
    ArgandControlPress press;
    bool follow_caret, following, show_caret, submit, scroll_keys;
} EditorView;

typedef struct EditorPaint {
    ArgandAllocator allocator;
    ArgandTextLayout *layout;
    ArgandCellSize offset, limit, window;
} EditorPaint;

ARGAND_DECLARE_ALIGNMENT(EditorView);
ARGAND_DECLARE_ALIGNMENT(EditorPaint);
ARGAND_DECLARE_ALIGNMENT(ArgandEditorBinding);

static uint32_t min_extent(uint32_t a, uint32_t b) { return a < b ? a : b; }
static uint32_t limit_offset(uint32_t extent, uint32_t window) { return extent > window ? extent - window : 0; }

static ArgandResult measure_editor(const void *value, ArgandMeasureContext *context, ArgandConstraints bounds,
                                   ArgandCellSize *out)
{
    if (argand_measure_child_count(context)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const EditorView *view = value;
    if (bounds.columns.bounded && !bounds.columns.max) {
        *out = argand_control_fit((ArgandCellSize){0,1},bounds);
        return ARGAND_RESULT_OK;
    }
    ArgandTextLayout *layout;
    ArgandConstraints text_bounds = {.columns={.min=1}};
    if (view->wrap != ARGAND_WRAP_NONE) {
        text_bounds.columns.max = bounds.columns.max;
        text_bounds.columns.bounded = bounds.columns.bounded;
    }
    const ArgandResult result = argand_control_text_layout(&view->allocator,argand_editor_text(view->editor),
                                                  view->style.width,view->wrap,text_bounds,false,&layout);
    if (result != ARGAND_RESULT_OK) return result;
    *out = argand_control_fit(argand_text_layout_size(layout),bounds);
    argand_text_layout_destroy(layout);
    return ARGAND_RESULT_OK;
}

static void dispose_editor_paint(void *value)
{
    EditorPaint *snapshot = value;
    const ArgandAllocator allocator = snapshot->allocator;
    argand_text_layout_destroy(snapshot->layout);
    argand_release(&allocator,snapshot,sizeof(*snapshot),ARGAND_ALIGNMENT(EditorPaint));
}

static uint32_t follow_offset(uint32_t offset, uint32_t window, uint32_t cell)
{
    if (cell < offset) return cell;
    return cell - offset >= window ? cell - window + 1 : offset;
}

static ArgandResult paint_editor(const void *value, ArgandPaintContext *paint, ArgandCellSize size)
{
    const EditorView *view = value;
    if (!size.columns || !size.rows) return ARGAND_RESULT_OK;
    const ArgandCellSize window = {min_extent(size.columns,INT32_MAX),min_extent(size.rows,INT32_MAX)};
    const bool wrapped = view->wrap != ARGAND_WRAP_NONE;
    const ArgandConstraints bounds = {.columns={.min=window.columns,.max=window.columns,.bounded=wrapped}};
    EditorPaint *snapshot = argand_allocate(&view->allocator,sizeof(*snapshot),ARGAND_ALIGNMENT(EditorPaint));
    if (!snapshot) return ARGAND_RESULT_ALLOCATION_FAILED;
    *snapshot = (EditorPaint){.allocator=view->allocator,.window=window};
    argand_component_attach_paint_data(paint,snapshot,dispose_editor_paint);
    ArgandResult result = argand_control_text_layout(&view->allocator,argand_editor_text(view->editor),view->style.width,
                                            view->wrap,bounds,true,&snapshot->layout);
    if (result != ARGAND_RESULT_OK) return result;

    ArgandCellPoint caret;
    const bool has_caret = (view->following || view->show_caret) &&
        argand_editor_caret_position(view->editor,snapshot->layout,&caret) == ARGAND_RESULT_OK;
    const ArgandCellSize extent = argand_text_layout_size(snapshot->layout);
    /* An edge at the end of a full wrapped row highlights its last cell. */
    if (has_caret && wrapped && (uint32_t)caret.x == window.columns) --caret.x;
    const uint32_t columns = has_caret && view->show_caret && !wrapped &&
        (uint32_t)caret.x == extent.columns ? extent.columns+1 : extent.columns;
    const ArgandCellSize limit = {limit_offset(columns,window.columns),limit_offset(extent.rows,window.rows)};
    ArgandCellSize offset = {min_extent(view->requested.columns,limit.columns),
                             min_extent(view->requested.rows,limit.rows)};
    if (has_caret && view->following) {
        /* Keep the published origin until the caret crosses an edge. */
        const ArgandPlacement *previous = argand_tree_placement(view->node.tree,view->node);
        const EditorPaint *prior = previous ? previous->paint_data : NULL;
        if (prior) {
            offset.columns = min_extent(prior->offset.columns,limit.columns);
            offset.rows = min_extent(prior->offset.rows,limit.rows);
        }
        offset.columns = min_extent(follow_offset(offset.columns,window.columns,(uint32_t)caret.x),limit.columns);
        offset.rows = min_extent(follow_offset(offset.rows,window.rows,(uint32_t)caret.y),limit.rows);
    }
    snapshot->offset = offset;
    snapshot->limit = limit;
    const ArgandCellStyle colors = argand_control_colors(view->node,view->style,false);
    result = argand_paint_fill(paint,(ArgandCellRect){{0,0},size},colors.background);
    if (result != ARGAND_RESULT_OK) return result;

    const ArgandEditorSelection selection = argand_editor_selection(view->editor);
    const size_t anchor = selection.anchor.offset, active = selection.active.offset;
    const size_t first = anchor < active ? anchor : active;
    const size_t end = anchor < active ? active : anchor;
    const ArgandTextPaintSpan span = {.source={first,end},.style={.color=view->style.engaged}};
    const ArgandTextPaintOptions paint_options = {.base={.color=colors},.spans=&span,.count=end > first};
    result = argand_component_paint_text(paint,(ArgandCellPoint){-(int32_t)offset.columns,-(int32_t)offset.rows},
                                         snapshot->layout,&paint_options);
    if (result != ARGAND_RESULT_OK || !has_caret || !view->show_caret ||
        !argand_node_same(argand_tree_focus(view->node.tree),view->node)) return result;
    const int64_t x = (int64_t)caret.x - offset.columns, y = (int64_t)caret.y - offset.rows;
    if (x < 0 || y < 0 || x >= window.columns || y >= window.rows) return ARGAND_RESULT_OK;
    return argand_paint_fill(paint,(ArgandCellRect){{(int32_t)x,(int32_t)y},{1,1}},view->style.engaged.background);
}

static const EditorPaint *editor_snapshot(ArgandNodeId node)
{
    const ArgandPlacement *placement = argand_tree_placement(node.tree,node);
    return placement ? placement->paint_data : NULL;
}

static uint32_t visible_cell(int64_t cell, uint32_t last)
{
    return cell <= 0 ? 0 : cell >= last ? last : (uint32_t)cell;
}

static ArgandResult editor_pointer(EditorView *view, ArgandEventContext *context, const ArgandEvent *event,
                                   ArgandEventReply *reply)
{
    (void)argand_control_press(view->node,&view->press,event,reply);
    const bool down = event->kind == ARGAND_EVENT_POINTER_DOWN && reply->capture == ARGAND_CAPTURE_TAKE;
    const bool drag = event->kind == ARGAND_EVENT_POINTER_MOVE && reply->consume;
    const bool up = event->kind == ARGAND_EVENT_POINTER_UP && reply->capture == ARGAND_CAPTURE_RELEASE;
    if (!down && !drag && !up) return ARGAND_RESULT_OK;
    if (down) reply->yield = ARGAND_PRESS_YIELDS_TWO;
    ArgandLocalPosition point;
    const EditorPaint *snapshot = editor_snapshot(view->node);
    if (!snapshot || !argand_component_local_position(context,&point)) return ARGAND_RESULT_OK;
    const ArgandCellSize extent = argand_text_layout_size(snapshot->layout);
    const uint32_t x = visible_cell(point.x,snapshot->window.columns) + snapshot->offset.columns;
    const uint32_t y = visible_cell(point.y,snapshot->window.rows-1) + snapshot->offset.rows;
    const ArgandCellPoint cell = {(int32_t)min_extent(x,extent.columns),(int32_t)min_extent(y,extent.rows-1)};
    const bool extend = !down || (event->data.pointer.modifiers & ARGAND_MOD_SHIFT);
    const ArgandResult result = argand_editor_select_at(view->editor,snapshot->layout,cell,extend);
    if (result == ARGAND_RESULT_STALE_REFERENCE || result == ARGAND_RESULT_OUT_OF_RANGE) {
        if (down) {
            reply->capture = ARGAND_CAPTURE_KEEP;
            view->press.tracking = false;
        }
        if (result == ARGAND_RESULT_STALE_REFERENCE) reply->invalidate = ARGAND_INVALIDATE_LAYOUT;
        return ARGAND_RESULT_OK;
    }
    if (result == ARGAND_RESULT_OK) {
        view->following = view->follow_caret;
        reply->invalidate = ARGAND_INVALIDATE_PAINT;
    }
    return result;
}

static uint32_t scroll_axis(uint32_t origin, int32_t delta, uint32_t limit)
{
    const int64_t next = (int64_t)origin + delta;
    return next <= 0 ? 0 : next >= limit ? limit : (uint32_t)next;
}

static void editor_scroll_input(EditorView *view, const ArgandEvent *event, ArgandEventReply *reply)
{
    const EditorPaint *snapshot = editor_snapshot(view->node);
    if (!snapshot) return;
    const ArgandCellSize from = view->following ? snapshot->offset : view->requested;
    const ArgandCellSize offset = {min_extent(from.columns,snapshot->limit.columns),
                                   min_extent(from.rows,snapshot->limit.rows)};
    ArgandCellSize next = offset;
    if (event->kind == ARGAND_EVENT_WHEEL) {
        const ArgandWheelInput wheel = event->data.wheel;
        next.columns = scroll_axis(offset.columns,wheel.dx,snapshot->limit.columns);
        next.rows = scroll_axis(offset.rows,wheel.dy,snapshot->limit.rows);
    } else {
        const int32_t page = (int32_t)snapshot->window.rows;
        switch (argand_control_key(event,true)) {
            case ARGAND_KEY_UP: next.rows = scroll_axis(offset.rows,-1,snapshot->limit.rows); break;
            case ARGAND_KEY_DOWN: next.rows = scroll_axis(offset.rows,1,snapshot->limit.rows); break;
            case ARGAND_KEY_LEFT: next.columns = scroll_axis(offset.columns,-1,snapshot->limit.columns); break;
            case ARGAND_KEY_RIGHT: next.columns = scroll_axis(offset.columns,1,snapshot->limit.columns); break;
            case ARGAND_KEY_PAGE_UP: next.rows = scroll_axis(offset.rows,-page,snapshot->limit.rows); break;
            case ARGAND_KEY_PAGE_DOWN: next.rows = scroll_axis(offset.rows,page,snapshot->limit.rows); break;
            case ARGAND_KEY_HOME: next.rows = 0; break;
            case ARGAND_KEY_END: next.rows = snapshot->limit.rows; break;
            default: return;
        }
        reply->consume = true;
    }
    if (next.columns != offset.columns || next.rows != offset.rows) {
        view->requested = next;
        view->following = false;
        reply->invalidate = ARGAND_INVALIDATE_PAINT;
        reply->consume = true;
    }
}

static ArgandResult editor_input(EditorView *view, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply);

/* A paste as the clipboard's: text, whatever it holds. A paste of nothing leaves what is selected, and is used. */
static ArgandResult editor_paste(EditorView *view, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    ArgandEvent paste = *event;
    char *owned;
    ArgandResult result = argand_clipboard_clean(&view->allocator,argand_editor_is_single_line(view->editor),
                                                 event->data.text,&paste.data.text,&owned);
    if (result != ARGAND_RESULT_OK) return result;
    if (!paste.data.text.count) reply->consume = !argand_editor_is_read_only(view->editor);
    else result = editor_input(view,context,&paste,reply);
    argand_release(&view->allocator,owned,event->data.text.count,1);
    return result;
}

static ArgandResult event_editor(void *value, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    if (argand_event_phase(context) != ARGAND_EVENT_TARGET) return ARGAND_RESULT_OK;
    EditorView *view = value;
    if (event->kind == ARGAND_EVENT_COPY || event->kind == ARGAND_EVENT_CUT || event->kind == ARGAND_EVENT_SELECT_ALL) {
        ArgandClipboardEdit edit;
        const ArgandResult result = argand_clipboard_edit(context,view->editor,NULL,event,reply,&edit);
        if (edit.changed) view->following = view->follow_caret;
        return result;
    }
    if (event->kind == ARGAND_EVENT_PASTE && argand_event_clipboard(context)) return editor_paste(view,context,event,reply);
    return editor_input(view,context,event,reply);
}

static ArgandResult editor_input(EditorView *view, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    if (event->kind == ARGAND_EVENT_WHEEL) {
        editor_scroll_input(view,event,reply);
        return ARGAND_RESULT_OK;
    }
    if (event->kind != ARGAND_EVENT_KEY && event->kind != ARGAND_EVENT_TEXT && event->kind != ARGAND_EVENT_PASTE)
        return editor_pointer(view,context,event,reply);
    if (view->submit && argand_control_key(event,true) == ARGAND_KEY_ENTER) {
        reply->consume = true;
        return event->data.key.state == ARGAND_KEY_PRESS ?
            argand_control_emit(context,ARGAND_CONTROL_EDITOR_SUBMITTED,0) : ARGAND_RESULT_OK;
    }
    const ArgandEditorBinding *binding = event->kind == ARGAND_EVENT_KEY ? argand_editor_match_key(&view->keys,event->data.key) : NULL;
    if (event->kind == ARGAND_EVENT_KEY && !binding && view->scroll_keys) {
        ArgandKeyInput press = event->data.key;
        press.state = ARGAND_KEY_PRESS;
        if (!argand_editor_match_key(&view->keys,press)) editor_scroll_input(view,event,reply);
        return ARGAND_RESULT_OK;
    }
    const bool edit = event->kind != ARGAND_EVENT_KEY || (binding && binding->action != ARGAND_EDITOR_ACTION_MOVE &&
                      binding->action != ARGAND_EDITOR_ACTION_REGISTER_COPY);
    if (edit && argand_editor_is_read_only(view->editor)) return ARGAND_RESULT_OK;
    if (edit) {
        const ArgandResult result = argand_control_emit(context,ARGAND_CONTROL_EDITOR_CHANGED,0);
        if (result != ARGAND_RESULT_OK) return result;
    }
    const uint64_t before = argand_editor_change_serial(view->editor);
    bool handled;
    const ArgandResult result = argand_editor_input(view->editor,event,&view->keys,&handled);
    if (result == ARGAND_RESULT_UNSUPPORTED_CAPABILITY || result == ARGAND_RESULT_INVALID_ARGUMENT) {
        if (edit) argand_component_discard_pending_intents(context);
        return ARGAND_RESULT_OK;
    }
    if (result != ARGAND_RESULT_OK) return result;
    const bool changed = before != argand_editor_change_serial(view->editor);
    if (edit && !changed) argand_component_discard_pending_intents(context);
    if (handled) {
        view->following = view->follow_caret;
        reply->consume = true;
        reply->invalidate = changed ? ARGAND_INVALIDATE_LAYOUT : ARGAND_INVALIDATE_PAINT;
    }
    return ARGAND_RESULT_OK;
}

static void dispose_editor(void *value)
{
    EditorView *view = value;
    const ArgandAllocator allocator = view->allocator;
    argand_release(&allocator,view->bindings,view->keys.count*sizeof(*view->bindings),ARGAND_ALIGNMENT(ArgandEditorBinding));
    argand_release(&allocator,view,sizeof(*view),ARGAND_ALIGNMENT(EditorView));
}

/* The text of the editor, or the rows of it that are in view when there are more. */
static ArgandResult describe_editor(const void *value, ReadingContext *context, ArgandCellSize size)
{
    const EditorView *view = value;
    const EditorPaint *paint = argand_reading_paint_data(context);
    ReadingPart part = argand_reading_document(view->editor);
    if (paint && paint->limit.rows && !part.state) {   /* Only the rows that show, of more than fit. */
        const ArgandResult result = argand_reading_shown(context,(ArgandCellRect){{0,0},size},&part.value);
        if (result != ARGAND_RESULT_OK) return result;
    }
    return argand_reading_say(context,&part);
}

static const ArgandComponentOps editor_ops = {.measure=measure_editor,.layout=argand_control_leaf,.update=NULL,.paint=paint_editor,.event=event_editor,.dispose=dispose_editor};

static ArgandResult validate_bindings(const ArgandEditorKeyMap *keys)
{
    if (!keys) return ARGAND_RESULT_OK;
    if (keys->count && !keys->bindings) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (keys->count > SIZE_MAX / sizeof(*keys->bindings)) return ARGAND_RESULT_OUT_OF_RANGE;
    for (size_t i = 0; i < keys->count; ++i) {
        const ArgandEditorBinding b = keys->bindings[i];
        const ArgandEvent key = {.kind=ARGAND_EVENT_KEY,.data.key={.key=b.chord.key,.modifiers=b.chord.modifiers,.state=ARGAND_KEY_PRESS}};
        if (argand_event_validate(&key) != ARGAND_RESULT_OK || b.action < ARGAND_EDITOR_ACTION_MOVE ||
            b.action > ARGAND_EDITOR_ACTION_DELETE_WORD_NEXT ||
            (b.action == ARGAND_EDITOR_ACTION_MOVE && b.move != ARGAND_TEXT_MOVE_WORD_NEXT && b.move != ARGAND_TEXT_MOVE_WORD_PREVIOUS &&
             (b.move < ARGAND_TEXT_MOVE_PREVIOUS_CLUSTER || b.move > ARGAND_TEXT_MOVE_DOCUMENT_END)))
            return ARGAND_RESULT_INVALID_ARGUMENT;
        if (b.action == ARGAND_EDITOR_ACTION_REGISTER_PASTE || b.action == ARGAND_EDITOR_ACTION_REGISTER_COPY) {
            if (!keys->registers) return ARGAND_RESULT_INVALID_ARGUMENT;
            ArgandEditorRegisterValue ignored;
            const ArgandResult result = argand_editor_register_read(keys->registers,b.slot,&ignored);
            if (result != ARGAND_RESULT_OK) return result;
        }
    }
    return ARGAND_RESULT_OK;
}

ArgandResult argand_editor_view_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                      const ArgandEditorViewOptions *options, ArgandNodeId *out)
{
    ArgandResult result = argand_control_validate_mount(tree,parent,out);
    if (result != ARGAND_RESULT_OK) return result;
    if (!options || !options->editor || options->wrap < ARGAND_WRAP_NONE || options->wrap > ARGAND_WRAP_CLUSTER)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandControlStyle style = options->style ? *options->style : argand_control_style_default();
    if (!argand_control_style_valid(style)) return ARGAND_RESULT_INVALID_ARGUMENT;
    result = validate_bindings(options->keys);
    if (result != ARGAND_RESULT_OK) return result;
    tree->busy = true;
    EditorView *view = argand_allocate(&tree->allocator,sizeof(*view),ARGAND_ALIGNMENT(EditorView));
    if (!view) {
        tree->busy = false;
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    *view = (EditorView){.allocator=tree->allocator,.editor=options->editor,.style=style,.wrap=options->wrap,
                        .follow_caret=options->follow_caret,.following=options->follow_caret,
                        .show_caret=options->show_caret,.submit=options->submit_on_enter,
                        .scroll_keys=options->scroll_keys};
    if (options->keys && options->keys->count) {
        const size_t bytes = options->keys->count*sizeof(*view->bindings);
        view->bindings = argand_allocate(&view->allocator,bytes,ARGAND_ALIGNMENT(ArgandEditorBinding));
        if (!view->bindings) {
            dispose_editor(view);
            tree->busy = false;
            return ARGAND_RESULT_ALLOCATION_FAILED;
        }
        memcpy(view->bindings,options->keys->bindings,bytes);
        view->keys = (ArgandEditorKeyMap){.bindings=view->bindings,.count=options->keys->count,.registers=options->keys->registers};
    }
    tree->busy = false;
    result = argand_tree_mount(tree,parent,&editor_ops,view,mount,&view->node);
    if (result == ARGAND_RESULT_OK) {
        argand_tree_describes(tree,view->node,describe_editor);
        *out = view->node;
    } else {
        tree->busy = true;
        dispose_editor(view);
        tree->busy = false;
    }
    return result;
}

ArgandResult argand_editor_view_configure(ArgandTree *tree, ArgandNodeId node, const ArgandEditorViewOptions *options)
{
    if (!tree || !options || !options->editor || options->wrap < ARGAND_WRAP_NONE || options->wrap > ARGAND_WRAP_CLUSTER)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    void *state;
    ArgandResult result = argand_control_lookup(tree,node,&editor_ops,&state);
    if (result != ARGAND_RESULT_OK) return result;
    EditorView *view = state;
    const ArgandControlStyle style = options->style ? *options->style : argand_control_style_default();
    if (!argand_control_style_valid(style)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if ((result = validate_bindings(options->keys)) != ARGAND_RESULT_OK) return result;
    ArgandEditorBinding *bindings = NULL;
    const size_t count = options->keys ? options->keys->count : 0;
    if (count) {
        tree->busy = true;
        bindings = argand_allocate(&view->allocator,count*sizeof(*bindings),ARGAND_ALIGNMENT(ArgandEditorBinding));
        tree->busy = false;
        if (!bindings) return ARGAND_RESULT_ALLOCATION_FAILED;
        memcpy(bindings,options->keys->bindings,count*sizeof(*bindings));
    }
    argand_release(&view->allocator,view->bindings,view->keys.count*sizeof(*view->bindings),ARGAND_ALIGNMENT(ArgandEditorBinding));
    view->bindings = bindings;
    view->keys = count ? (ArgandEditorKeyMap){.bindings=bindings,.count=count,.registers=options->keys->registers} :
                         (ArgandEditorKeyMap){.bindings=NULL,.count=0,.registers=options->keys ? options->keys->registers : NULL};
    view->editor = options->editor;
    view->style = style;
    view->wrap = options->wrap;
    view->following = options->follow_caret && (!view->follow_caret || view->following);
    view->follow_caret = options->follow_caret;
    view->show_caret = options->show_caret;
    view->submit = options->submit_on_enter;
    view->scroll_keys = options->scroll_keys;
    argand_tree_dirty(tree,ARGAND_INVALIDATE_LAYOUT);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_editor_view_scroll(ArgandTree *tree, ArgandNodeId node, ArgandCellSize requested)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    void *state;
    const ArgandResult result = argand_control_lookup(tree,node,&editor_ops,&state);
    if (result != ARGAND_RESULT_OK) return result;
    EditorView *view = state;
    view->requested = requested;
    view->following = false;
    argand_tree_dirty(tree,ARGAND_INVALIDATE_PAINT);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_editor_view_offset(const ArgandTree *tree, ArgandNodeId node, ArgandCellSize *out)
{
    if (!out) return ARGAND_RESULT_INVALID_ARGUMENT;
    void *state;
    const ArgandResult result = argand_control_lookup(tree,node,&editor_ops,&state);
    if (result != ARGAND_RESULT_OK) return result;
    const EditorPaint *snapshot = editor_snapshot(node);
    if (!snapshot) return ARGAND_RESULT_WRONG_PHASE;
    *out = snapshot->offset;
    return ARGAND_RESULT_OK;
}
