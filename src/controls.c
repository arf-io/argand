#include "controls_internal.h"
#include "property_internal.h"
#include "skin_internal.h"
#include "reading_internal.h"

#include <string.h>

static const ArgandControlMarks stock_marks = {
    .button_open = {.utf8="[",.length=1}, .button_close = {.utf8="]",.length=1},
    .item_off = {.utf8="[ ] ",.length=4}, .item_on = {.utf8="[*] ",.length=4},
    .checkbox_off = {.utf8="[ ] ",.length=4}, .checkbox_on = {.utf8="[x] ",.length=4},
    .radio_off = {.utf8="( ) ",.length=4}, .radio_on = {.utf8="(*) ",.length=4},
    .list_off = {.utf8="    ",.length=4}, .list_on = {.utf8=" >  ",.length=4},
    .choice_disabled = {.utf8=" -  ",.length=4},
    .select_closed = {.utf8="v ",.length=2}, .select_open = {.utf8="^ ",.length=2},
};

ArgandControlMarks argand_control_marks_default(void)
{
    return stock_marks;
}

ArgandControlStyle argand_control_style_default(void)
{
    return (ArgandControlStyle){
        .normal = {.foreground={230,234,241,255},.background={31,37,48,255}},
        .focused = {.foreground={250,251,255,255},.background={55,70,102,255}},
        .engaged = {.foreground={19,26,35,255},.background={147,214,255,255}},
        .width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO},
        .marks = stock_marks,
    };
}

/* Count the scalars of a mark, or return UINT32_MAX when one is malformed
 * or does not occupy exactly one column. */
static uint32_t mark_scan(const char *utf8, size_t length)
{
    const ArgandByteView text = {utf8,length};
    size_t offset = 0;
    uint32_t columns = 0;
    while (offset < length) {
        const size_t first = offset;
        uint32_t scalar;
        if (argand_utf8_decode(text,&offset,&scalar) != ARGAND_RESULT_OK ||
            !argand_glyph_utf8((ArgandByteView){utf8 + first,offset - first}).length) return UINT32_MAX;
        ++columns;
    }
    return columns;
}

ArgandMark argand_mark_text(const char *utf8)
{
    ArgandMark mark = {0};
    const size_t length = utf8 ? strlen(utf8) : 0;
    if (!length || length > ARGAND_MARK_BYTES || mark_scan(utf8,length) == UINT32_MAX) return mark;
    memcpy(mark.utf8,utf8,length);
    mark.length = (uint8_t)length;
    return mark;
}

static bool mark_valid(const ArgandMark *mark)
{
    return mark->length <= ARGAND_MARK_BYTES && mark_scan(mark->utf8,mark->length) != UINT32_MAX;
}

uint32_t argand_mark_columns(const ArgandMark *mark)
{
    return mark_scan(mark->utf8,mark->length);
}

const ArgandControlMarks *argand_control_marks(const ArgandControlStyle *style)
{
    return style->custom_marks ? &style->marks : &stock_marks;
}

ArgandResult argand_mark_paint(ArgandPaintContext *paint, const ArgandMark *mark, uint32_t x, uint32_t y,
                               uint32_t limit, ArgandCellStyle colors)
{
    const ArgandByteView text = {mark->utf8,mark->length};
    size_t offset = 0;
    for (uint32_t column = 0; offset < mark->length && column < limit; ++column) {
        const size_t first = offset;
        uint32_t scalar;
        ArgandResult result = argand_utf8_decode(text,&offset,&scalar);
        if (result == ARGAND_RESULT_OK)
            result = argand_paint_glyph(paint,(ArgandCellPoint){(int32_t)(x + column),(int32_t)y},
                                        (ArgandByteView){mark->utf8 + first,offset - first},1,colors);
        if (result != ARGAND_RESULT_OK) return result;
    }
    return ARGAND_RESULT_OK;
}

bool argand_control_style_valid(ArgandControlStyle style)
{
    if (style.custom_marks) {
        const ArgandMark *marks = &style.marks.button_open;
        for (size_t i = 0; i < sizeof(style.marks) / sizeof(ArgandMark); ++i)
            if (!mark_valid(&marks[i])) return false;
    }
    return (style.width.ambiguous == ARGAND_WIDTH_ONE || style.width.ambiguous == ARGAND_WIDTH_TWO) &&
           (style.width.emoji == ARGAND_WIDTH_ONE || style.width.emoji == ARGAND_WIDTH_TWO) &&
           style.wrap >= ARGAND_WRAP_NONE && style.wrap <= ARGAND_WRAP_CLUSTER;
}

const ArgandAllocator *argand_control_allocator(const ArgandAllocator *allocator)
{
    return allocator->allocate ? allocator : NULL;
}

ArgandResult argand_control_validate_mount(const ArgandTree *tree, ArgandNodeId parent, const ArgandNodeId *out)
{
    if (!tree || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    if (argand_node_null(parent)) return tree->root == ARGAND_NO_SLOT ? ARGAND_RESULT_OK : ARGAND_RESULT_INVALID_ARGUMENT;
    return argand_node_validate(tree, parent);
}

ArgandResult argand_control_lookup(const ArgandTree *tree, ArgandNodeId node, const ArgandComponentOps *ops, void **out)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandResult result = argand_node_validate(tree, node);
    if (result != ARGAND_RESULT_OK) return result;
    /* Components that measure alike differ in what they hold. */
    if (tree->nodes[node.slot].ops.measure != ops->measure || tree->nodes[node.slot].ops.dispose != ops->dispose) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = tree->nodes[node.slot].state;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_control_leaf(const void *state, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    (void)state;
    (void)assigned;
    return argand_layout_child_count(context) ? ARGAND_RESULT_INVALID_ARGUMENT : ARGAND_RESULT_OK;
}

static uint32_t fit(uint32_t extent, ArgandExtentRange bounds)
{
    if (extent < bounds.min) return bounds.min;
    return bounds.bounded && extent > bounds.max ? bounds.max : extent;
}

ArgandCellSize argand_control_fit(ArgandCellSize size, ArgandConstraints constraints)
{
    return (ArgandCellSize){fit(size.columns, constraints.columns), fit(size.rows, constraints.rows)};
}

ArgandCellStyle argand_control_colors(ArgandNodeId node, ArgandControlStyle style, bool engaged)
{
    if (argand_node_same(argand_tree_focus(node.tree), node)) return style.focused;
    return engaged ? style.engaged : style.normal;
}

ArgandResult argand_control_text_layout(const ArgandAllocator *allocator, const ArgandText *text, ArgandWidthPolicy width,
                                        ArgandWrapMode wrap, ArgandConstraints bounds, bool owned, ArgandTextLayout **out)
{
    if (bounds.columns.min > INT32_MAX) bounds.columns.min = INT32_MAX;
    if (bounds.columns.max > INT32_MAX) bounds.columns.max = INT32_MAX;
    if (bounds.rows.min > INT32_MAX) bounds.rows.min = INT32_MAX;
    if (bounds.rows.max > INT32_MAX) bounds.rows.max = INT32_MAX;
    const ArgandTextLayoutOptions options = {.width=width,.bounds=bounds,.wrap=wrap,
                                             .base_direction=ARGAND_DIRECTION_AUTO,.tab_stop=4};
    return owned ? argand_text_layout_create(argand_control_allocator(allocator), text, &options, out) :
        argand_text_layout_create_borrowed(argand_control_allocator(allocator), argand_text_bytes(text), &options, out);
}

ArgandResult argand_control_draw_label(const ArgandAllocator *allocator, const ArgandText *text, ArgandWidthPolicy width,
                                ArgandPaintContext *paint, uint32_t x, uint32_t y, uint32_t columns,
                                ArgandCellStyle colors)
{
    return argand_control_draw_wrapped(allocator,text,width,ARGAND_WRAP_NONE,paint,x,y,(ArgandCellSize){columns,1},colors);
}

ArgandResult argand_control_draw_wrapped(const ArgandAllocator *allocator, const ArgandText *text, ArgandWidthPolicy width,
                                         ArgandWrapMode wrap, ArgandPaintContext *paint, uint32_t x, uint32_t y,
                                         ArgandCellSize box, ArgandCellStyle colors)
{
    if (!box.columns || !box.rows || !argand_text_bytes(text).count) return ARGAND_RESULT_OK;
    if (x > INT32_MAX || y > INT32_MAX) return ARGAND_RESULT_OUT_OF_RANGE;
    ArgandTextLayout *layout;
    const ArgandConstraints bounds = {.columns={.min=0,.max=box.columns,.bounded=true},.rows={.min=0,.max=wrap == ARGAND_WRAP_NONE ? 1 : box.rows,.bounded=true}};
    ArgandResult result = argand_control_text_layout(allocator,text,width,wrap,bounds,false,&layout);
    if (result != ARGAND_RESULT_OK) return result;
    const ArgandTextPaintOptions options = {.base={.color=colors}};
    result = argand_component_paint_text(paint,(ArgandCellPoint){(int32_t)x,(int32_t)y},layout,&options);
    argand_text_layout_destroy(layout);
    return result;
}

ArgandResult argand_control_emit(ArgandEventContext *context, ArgandControlEventKind kind, uint64_t value)
{
    char bytes[9] = {(char)kind};
    for (unsigned i = 0; i < 8; ++i) bytes[i + 1] = (char)(uint8_t)(value >> (i * 8));
    return argand_event_emit(context, ARGAND_INTENT_CONTROL, (ArgandByteView){bytes,sizeof(bytes)});
}

ArgandResult argand_control_event_decode(ArgandIntentView intent, ArgandControlEvent *out)
{
    if (!out || intent.kind != ARGAND_INTENT_CONTROL || intent.payload.count != 9 || !intent.payload.data)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    const unsigned char *bytes = (const unsigned char *)intent.payload.data;
    if (bytes[0] > ARGAND_CONTROL_EDITOR_SUBMITTED) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandControlEventKind kind = (ArgandControlEventKind)bytes[0];
    uint64_t value = 0;
    for (unsigned i = 0; i < 8; ++i) value |= (uint64_t)bytes[i + 1] << (i * 8);
    if ((kind == ARGAND_CONTROL_CHECKBOX_CHANGED || kind == ARGAND_CONTROL_ITEM_CHANGED) && value > 1)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (kind == ARGAND_CONTROL_SCROLL_CHANGED && value > UINT32_MAX) return ARGAND_RESULT_INVALID_ARGUMENT;
    if ((kind == ARGAND_CONTROL_ACTIVATED || kind == ARGAND_CONTROL_EDITOR_CHANGED ||
         kind == ARGAND_CONTROL_EDITOR_SUBMITTED) && value) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = (ArgandControlEvent){.kind=kind,.value=value};
    return ARGAND_RESULT_OK;
}

bool argand_control_pointer_inside(ArgandNodeId node, const ArgandPointerInput *pointer)
{
    ArgandNodeId found;
    return pointer->has_position && argand_tree_hit(node.tree,pointer->position,&found) == ARGAND_RESULT_OK &&
           argand_node_same(found,node);
}

bool argand_control_pressed(ArgandNodeId node, ArgandControlPress press)
{
    return press.tracking && press.inside && argand_node_same(argand_tree_capture(node.tree,press.pointer), node);
}

uint32_t argand_control_key(const ArgandEvent *event, bool repeat)
{
    if (event->kind != ARGAND_EVENT_KEY) return 0;
    const ArgandKeyInput key = event->data.key;
    if (key.modifiers & ~(ARGAND_MOD_NUM_LOCK | ARGAND_MOD_CAPS_LOCK)) return 0;
    return key.state == ARGAND_KEY_PRESS || (repeat && key.state == ARGAND_KEY_REPEAT) ? key.key : 0;
}

static bool forget_finger(ArgandControlPress *press, ArgandPointerId id)
{
    for (uint32_t i = 0; i < press->more_count; ++i) if (press->more[i] == id) {
        press->more[i] = press->more[--press->more_count];
        return true;
    }
    return false;
}

/* The press goes on with another finger that is still on the control. */
static bool next_finger(ArgandNodeId node, ArgandControlPress *press)
{
    while (press->more_count) {
        press->pointer = press->more[--press->more_count];
        press->inside = true;
        if (argand_node_same(argand_tree_capture(node.tree,press->pointer),node)) return true;
    }
    return false;
}

bool argand_control_press(ArgandNodeId node, ArgandControlPress *press, const ArgandEvent *event, ArgandEventReply *reply)
{
    if (event->kind == ARGAND_EVENT_FOCUS_GAIN || event->kind == ARGAND_EVENT_FOCUS_LOSS) {
        /* A finger that went down elsewhere takes the focus and leaves this press as it is. */
        if (event->kind == ARGAND_EVENT_FOCUS_LOSS && !argand_node_same(argand_tree_capture(node.tree,press->pointer),node)) press->tracking = false;
        reply->invalidate = ARGAND_INVALIDATE_PAINT;
        return false;
    }
    if (event->kind == ARGAND_EVENT_POINTER_CANCEL) {
        const ArgandPointerId id = event->data.pointer_cancel.id;
        forget_finger(press,id);
        if (press->tracking && press->pointer == id && !next_finger(node,press)) {
            press->tracking = false;
            reply->invalidate = ARGAND_INVALIDATE_PAINT;
        }
        return false;
    }
    if (event->kind != ARGAND_EVENT_POINTER_DOWN && event->kind != ARGAND_EVENT_POINTER_MOVE &&
        event->kind != ARGAND_EVENT_POINTER_UP) return false;
    const ArgandPointerInput *pointer = &event->data.pointer;
    const bool owns = press->tracking && argand_node_same(argand_tree_capture(node.tree,press->pointer),node);
    if (event->kind == ARGAND_EVENT_POINTER_DOWN && pointer->button == ARGAND_BUTTON_PRIMARY && !owns &&
        argand_control_pointer_inside(node,pointer)) {
        *press = (ArgandControlPress){.pointer = pointer->id, .tracking = true, .inside = true};
        reply->capture = ARGAND_CAPTURE_TAKE;
        reply->focus = node.tree->nodes[node.slot].options.focusable;
        reply->consume = true;
        reply->invalidate = ARGAND_INVALIDATE_PAINT;
    } else if (event->kind == ARGAND_EVENT_POINTER_DOWN && pointer->button == ARGAND_BUTTON_PRIMARY && press->pointer != pointer->id &&
               pointer->kind == ARGAND_POINTER_FINGER && press->more_count < ARGAND_CONTROL_PRESS_MORE && argand_control_pointer_inside(node,pointer)) {
        press->more[press->more_count++] = pointer->id;
        reply->capture = ARGAND_CAPTURE_TAKE;
        reply->consume = true;
    } else if (event->kind == ARGAND_EVENT_POINTER_UP && press->pointer != pointer->id && forget_finger(press,pointer->id)) {
        reply->capture = ARGAND_CAPTURE_RELEASE;
        reply->consume = true;
    } else if (owns && press->pointer == pointer->id) {
        const bool inside = argand_control_pointer_inside(node,pointer);
        if (event->kind == ARGAND_EVENT_POINTER_MOVE) {
            if (inside != press->inside) reply->invalidate = ARGAND_INVALIDATE_PAINT;
            press->inside = inside;
            reply->consume = true;
        } else if (event->kind == ARGAND_EVENT_POINTER_UP && pointer->button == ARGAND_BUTTON_PRIMARY) {
            reply->capture = ARGAND_CAPTURE_RELEASE;
            reply->consume = true;
            if (next_finger(node,press)) return false;
            press->tracking = false;
            reply->invalidate = ARGAND_INVALIDATE_PAINT;
            return inside;
        }
    }
    return false;
}

typedef enum PressKind { BUTTON, ITEM, CHECKBOX } PressKind;
typedef struct PressControl {
    ArgandAllocator allocator;
    ArgandNodeId node;
    ArgandControlStyle style;
    ArgandText *label;
    ArgandControlPress press;
    PressKind kind;
    bool value;
} PressControl;

ARGAND_DECLARE_ALIGNMENT(PressControl);

/* The marks before and after the label, and the columns they reserve. A
 * two-state control reserves the wider state so its label stays put. */
typedef struct PressMarks { const ArgandMark *before, *after; uint32_t lead, trail; } PressMarks;

static PressMarks press_marks(const PressControl *state)
{
    const ArgandControlMarks *marks = argand_control_marks(&state->style);
    if (state->kind == BUTTON)
        return (PressMarks){&marks->button_open,&marks->button_close,
                            argand_mark_columns(&marks->button_open),argand_mark_columns(&marks->button_close)};
    const ArgandMark *off = state->kind == ITEM ? &marks->item_off : &marks->checkbox_off;
    const ArgandMark *on = state->kind == ITEM ? &marks->item_on : &marks->checkbox_on;
    const uint32_t a = argand_mark_columns(off), b = argand_mark_columns(on);
    return (PressMarks){state->value ? on : off,NULL,a > b ? a : b,0};
}

static ArgandResult measure_press(const void *value, ArgandMeasureContext *context,
                                  ArgandConstraints bounds, ArgandCellSize *out)
{
    if (argand_measure_child_count(context)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const PressControl *state = value;
    ArgandTextLayout *layout;
    const PressMarks marks = press_marks(state);
    const uint32_t chrome = marks.lead + marks.trail;
    const bool wrap = state->style.wrap != ARGAND_WRAP_NONE;
    /* A wrapping label measures at the widest columns it may take. */
    const ArgandConstraints text = wrap && bounds.columns.bounded ?
        (ArgandConstraints){.columns={.min=0,.max=bounds.columns.max > chrome ? bounds.columns.max - chrome : 0,.bounded=true},.rows={.min=0,.max=0,.bounded=false}} :
        (ArgandConstraints){.rows={.min=0,.max=1,.bounded=true}};
    const ArgandResult result = argand_control_text_layout(&state->allocator,state->label,state->style.width,
        wrap ? state->style.wrap : ARGAND_WRAP_NONE,text,false,&layout);
    if (result != ARGAND_RESULT_OK) return result;
    const ArgandCellSize label = argand_text_layout_size(layout);
    argand_text_layout_destroy(layout);
    /* Saturate so that a very long label cannot wrap the preferred width. */
    *out = argand_control_fit((ArgandCellSize){label.columns > UINT32_MAX - chrome ? UINT32_MAX : label.columns + chrome,
                                               wrap && label.rows > 1 ? label.rows : 1},bounds);
    return ARGAND_RESULT_OK;
}

static ArgandResult paint_press(const void *value, ArgandPaintContext *paint, ArgandCellSize size)
{
    if (!size.columns || !size.rows) return ARGAND_RESULT_OK;
    const PressControl *state = value;
    const ArgandCellStyle colors = argand_control_pressed(state->node,state->press) ? state->style.engaged :
        argand_control_colors(state->node,state->style,state->value);
    ArgandResult result = argand_paint_fill(paint,(ArgandCellRect){{0,0},size},colors.background);
    if (result != ARGAND_RESULT_OK) return result;
    const PressMarks marks = press_marks(state);
    result = argand_mark_paint(paint,marks.before,0,0,size.columns,colors);
    /* The closing mark keeps the far edge and yields to the opening one. */
    if (result == ARGAND_RESULT_OK && marks.after && size.columns > marks.lead) {
        const uint32_t room = size.columns - marks.lead;
        const uint32_t shown = marks.trail < room ? marks.trail : room;
        result = argand_mark_paint(paint,marks.after,size.columns - shown,0,shown,colors);
    }
    if (result != ARGAND_RESULT_OK || size.columns <= marks.lead + marks.trail) return result;
    return argand_control_draw_wrapped(&state->allocator,state->label,state->style.width,state->style.wrap,paint,
                                       marks.lead,0,(ArgandCellSize){size.columns - marks.lead - marks.trail,size.rows},colors);
}

static ArgandResult event_press(void *value, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    if (argand_event_phase(context) != ARGAND_EVENT_TARGET) return ARGAND_RESULT_OK;
    PressControl *state = value;
    const uint32_t key = argand_control_key(event,false);
    if (!argand_control_press(state->node,&state->press,event,reply) && key != ARGAND_KEY_ENTER && key != ' ')
        return ARGAND_RESULT_OK;
    const bool next = state->kind != BUTTON && !state->value;
    const ArgandControlEventKind kind = state->kind == BUTTON ? ARGAND_CONTROL_ACTIVATED :
        state->kind == ITEM ? ARGAND_CONTROL_ITEM_CHANGED : ARGAND_CONTROL_CHECKBOX_CHANGED;
    const ArgandResult result = argand_control_emit(context,kind,next);
    if (result != ARGAND_RESULT_OK) {
        /* A failed release still retires the pressed visual. */
        if (event->kind == ARGAND_EVENT_POINTER_UP) argand_tree_dirty_stock((ArgandTree *)state->node.tree,state->node.slot,ARGAND_INVALIDATE_PAINT);
        return result;
    }
    state->value = next;
    reply->consume = true;
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    return ARGAND_RESULT_OK;
}

static void dispose_press(void *value)
{
    PressControl *state = value;
    const ArgandAllocator allocator = state->allocator;
    argand_text_destroy(state->label);
    argand_release(&allocator,state,sizeof(*state),ARGAND_ALIGNMENT(PressControl));
}

static ArgandResult describe_press(const void *value, ReadingContext *context, ArgandCellSize assigned)
{
    (void)assigned;
    static const ArgandRole roles[] = {[BUTTON]=ARGAND_ROLE_BUTTON,[ITEM]=ARGAND_ROLE_LIST_ITEM,[CHECKBOX]=ARGAND_ROLE_CHECKBOX};
    const PressControl *state = value;
    const uint32_t on = state->kind == ITEM ? ARGAND_READING_SELECTED : ARGAND_READING_CHECKED;
    return argand_reading_say(context,&(ReadingPart){.role=roles[state->kind],.state=state->value ? on : 0,.name=argand_reading_of(state->label)});
}

static const ArgandComponentOps press_ops = {.measure=measure_press,.layout=argand_control_leaf,.update=NULL,.paint=paint_press,.event=event_press,.dispose=dispose_press};

static ArgandResult read_press_flag(const void *value, ArgandValue *out)
{
    const PressControl *state = value;
    *out = (ArgandValue){.kind = ARGAND_VALUE_BOOL, .as.flag = state->value};
    return ARGAND_RESULT_OK;
}

static void finish_press_flag(void *value, ArgandValue flag, void *prepared, bool commit)
{
    (void)prepared;
    PressControl *state = value;
    if (commit) state->value = flag.as.flag;
}

static const ArgandPropertyDescriptor item_property = {
    .id = ARGAND_PROPERTY_SELECTED, .kind = ARGAND_VALUE_BOOL, .invalidation = ARGAND_INVALIDATE_PAINT, .read = read_press_flag, .prepare = NULL, .finish = finish_press_flag
};
static const ArgandPropertyDescriptor checkbox_property = {
    .id = ARGAND_PROPERTY_CHECKED, .kind = ARGAND_VALUE_BOOL, .invalidation = ARGAND_INVALIDATE_PAINT, .read = read_press_flag, .prepare = NULL, .finish = finish_press_flag
};

static ArgandResult mount_press(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount, ArgandByteView label,
                                const ArgandControlStyle *style, PressKind kind, bool value, ArgandNodeId *out)
{
    ArgandResult result = argand_control_validate_mount(tree,parent,out);
    if (result != ARGAND_RESULT_OK) return result;
    const ArgandControlStyle colors = style ? *style : argand_control_style_default();
    if (!argand_control_style_valid(colors)) return ARGAND_RESULT_INVALID_ARGUMENT;
    tree->busy = true;
    PressControl *state = argand_allocate(&tree->allocator,sizeof(*state),ARGAND_ALIGNMENT(PressControl));
    if (!state) {
        tree->busy = false;
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    *state = (PressControl){.allocator=tree->allocator,.style=colors,.kind=kind,.value=value};
    result = argand_text_create(argand_control_allocator(&state->allocator),label,&state->label);
    tree->busy = false;
    if (result == ARGAND_RESULT_OK) result = argand_tree_mount(tree,parent,&press_ops,state,mount,&state->node);
    if (result != ARGAND_RESULT_OK) {
        tree->busy = true;
        dispose_press(state);
        tree->busy = false;
        return result;
    }
    tree->nodes[state->node.slot].closed = true;
    argand_tree_describes(tree,state->node,describe_press);
    if (kind != BUTTON)
        argand_property_stock_table(tree, state->node,
                                    kind == ITEM ? &item_property : &checkbox_property, 1);
    *out = state->node;
    return ARGAND_RESULT_OK;
}

static ArgandResult press_state(const ArgandTree *tree, ArgandNodeId node, PressKind kind, PressControl **out)
{
    void *state;
    const ArgandResult result = argand_control_lookup(tree,node,&press_ops,&state);
    if (result != ARGAND_RESULT_OK) return result;
    PressControl *control = state;
    if (control->kind != kind) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = control;
    return ARGAND_RESULT_OK;
}

static ArgandResult get_press(const ArgandTree *tree, ArgandNodeId node, PressKind kind, bool *out)
{
    if (!out) return ARGAND_RESULT_INVALID_ARGUMENT;
    PressControl *state;
    const ArgandResult result = press_state(tree,node,kind,&state);
    if (result == ARGAND_RESULT_OK)
        *out = kind == BUTTON ? argand_control_pressed(node,state->press) : state->value;
    return result;
}

static ArgandResult set_press(ArgandTree *tree, ArgandNodeId node, PressKind kind, bool value)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    PressControl *state;
    const ArgandResult result = press_state(tree,node,kind,&state);
    if (result == ARGAND_RESULT_OK && state->value != value) {
        state->value = value;
        argand_tree_dirty_stock(tree,node.slot,ARGAND_INVALIDATE_PAINT);
    }
    return result;
}

ArgandResult argand_button_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                 ArgandByteView label, const ArgandControlStyle *style, ArgandNodeId *out)
{
    return mount_press(tree,parent,mount,label,style,BUTTON,false,out);
}

ArgandResult argand_item_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                               ArgandByteView label, const ArgandControlStyle *style, bool selected, ArgandNodeId *out)
{
    return mount_press(tree,parent,mount,label,style,ITEM,selected,out);
}

ArgandResult argand_checkbox_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                   ArgandByteView label, const ArgandControlStyle *style, bool checked, ArgandNodeId *out)
{
    return mount_press(tree,parent,mount,label,style,CHECKBOX,checked,out);
}

bool argand_control_style_same(const ArgandControlStyle *a, const ArgandControlStyle *b)
{
    return argand_cell_style_same(a->normal,b->normal) && argand_cell_style_same(a->focused,b->focused) &&
        argand_cell_style_same(a->engaged,b->engaged) && a->width.ambiguous == b->width.ambiguous &&
        a->width.emoji == b->width.emoji && a->custom_marks == b->custom_marks && a->wrap == b->wrap &&
        !memcmp(&a->marks,&b->marks,sizeof(a->marks));
}

/* Replace label and style in place: the node, its focus, its value and a
 * press in progress are kept. */
static ArgandResult configure_press(ArgandTree *tree, ArgandNodeId node, PressKind kind, ArgandByteView label,
                                    const ArgandControlStyle *style)
{
    if (!tree || (!label.data && label.count)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    PressControl *state;
    ArgandResult result = press_state(tree,node,kind,&state);
    if (result != ARGAND_RESULT_OK) return result;
    const ArgandControlStyle colors = style ? *style : argand_control_style_default();
    if (!argand_control_style_valid(colors)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (argand_bytes_same(argand_text_bytes(state->label),label) && argand_control_style_same(&state->style,&colors)) return ARGAND_RESULT_OK;
    ArgandText *text;
    tree->busy = true;
    result = argand_text_create(argand_control_allocator(&state->allocator),label,&text);
    if (result == ARGAND_RESULT_OK) {
        argand_text_destroy(state->label);
        state->label = text;
        state->style = colors;
        argand_tree_dirty_stock(tree,node.slot,ARGAND_INVALIDATE_LAYOUT);
    }
    tree->busy = false;
    return result;
}

ArgandResult argand_button_configure(ArgandTree *tree, ArgandNodeId node, ArgandByteView label, const ArgandControlStyle *style)
{
    return configure_press(tree,node,BUTTON,label,style);
}
ArgandResult argand_item_configure(ArgandTree *tree, ArgandNodeId node, ArgandByteView label, const ArgandControlStyle *style)
{
    return configure_press(tree,node,ITEM,label,style);
}
ArgandResult argand_checkbox_configure(ArgandTree *tree, ArgandNodeId node, ArgandByteView label, const ArgandControlStyle *style)
{
    return configure_press(tree,node,CHECKBOX,label,style);
}

ArgandResult argand_button_pressed(const ArgandTree *tree, ArgandNodeId node, bool *out) { return get_press(tree,node,BUTTON,out); }
ArgandResult argand_item_get(const ArgandTree *tree, ArgandNodeId node, bool *out) { return get_press(tree,node,ITEM,out); }
ArgandResult argand_item_set(ArgandTree *tree, ArgandNodeId node, bool selected) { return set_press(tree,node,ITEM,selected); }
ArgandResult argand_checkbox_get(const ArgandTree *tree, ArgandNodeId node, bool *out) { return get_press(tree,node,CHECKBOX,out); }
ArgandResult argand_checkbox_set(ArgandTree *tree, ArgandNodeId node, bool checked) { return set_press(tree,node,CHECKBOX,checked); }
