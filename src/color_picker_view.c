/* The color picker as a component: one node that holds an ArgandColorPicker, and the intent its changes are sent as. */
#include "clipboard_internal.h"
#include "color_picker_internal.h"
#include "controls_internal.h"
#include "reading_internal.h"

#include <argand/color_map.h>

#include <string.h>

typedef struct PickerView { ArgandAllocator allocator; ArgandNodeId node; ArgandColorPicker *picker; } PickerView;
ARGAND_DECLARE_ALIGNMENT(PickerView);

static ArgandResult measure_view(const void *value, ArgandMeasureContext *context, ArgandConstraints bounds, ArgandCellSize *out)
{
    const PickerView *state = value;
    if (argand_measure_child_count(context)) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = argand_control_fit(argand_color_picker_preferred(state->picker), bounds);
    return ARGAND_RESULT_OK;
}

static ArgandResult paint_view(const void *value, ArgandPaintContext *paint, ArgandCellSize size)
{
    const PickerView *state = value;
    const ArgandTree *tree = state->node.tree;
    ArgandColorPicker *const p = state->picker;
    /* The tree shows this node in its own colors (argand_tree_set_own_colors), for those a person chooses from. Those of the
     * picker's page are the program's, and follow its map. */
    ArgandRgba page[ARGAND_PAGE_ROLES];
    memcpy(page, p->role, sizeof page);
    for (int i = 0; tree->map && i < ARGAND_PAGE_ROLES; ++i) p->role[i] = argand_color_map_apply(tree->map, page[i]);
    const ArgandResult result = argand_color_picker_paint(p, paint, (ArgandCellRect){{0, 0}, size}, argand_node_same(argand_tree_focus(tree), state->node));
    memcpy(p->role, page, sizeof page);
    return result;
}

/* changes, palette, space, four channels and the alpha, then the text: little-endian, so a recorded intent is the same
 * everywhere. */
enum { FIXED = 4 + 4 + 1 + 5 * 8 };

static void put_number(char *at, uint64_t value, int bytes) { for (int k = 0; k < bytes; ++k) at[k] = (char)(uint8_t)(value >> (8 * k)); }
static uint64_t get_number(const char *at, int bytes)
{
    uint64_t value = 0;
    for (int k = 0; k < bytes; ++k) value |= (uint64_t)(uint8_t)at[k] << (8 * k);
    return value;
}

static ArgandResult emit(const PickerView *state, ArgandEventContext *context, const ArgandColorPickerReply *reply)
{
    enum { TOLD = ARGAND_COLOR_PICKER_CHANGED | ARGAND_COLOR_PICKER_KEPT | ARGAND_COLOR_PICKER_LEFT | ARGAND_COLOR_PICKER_COPIED | ARGAND_COLOR_PICKER_GIVEN };
    const ArgandColor color = argand_color_picker_color(state->picker);
    char bytes[FIXED + ARGAND_COLOR_TEXT_BYTES];
    const size_t text = reply->changes & ARGAND_COLOR_PICKER_COPIED && reply->text.count < ARGAND_COLOR_TEXT_BYTES ? reply->text.count : 0;
    if (!(reply->changes & TOLD)) return ARGAND_RESULT_OK;
    put_number(bytes, reply->changes & TOLD, 4);
    put_number(bytes + 4, reply->palette, 4);
    bytes[8] = (char)color.space;
    for (int k = 0; k < 5; ++k) {
        uint64_t bits;
        memcpy(&bits, k < 4 ? &color.channel[k] : &color.alpha, sizeof bits);
        put_number(bytes + 9 + 8 * k, bits, 8);
    }
    if (text) memcpy(bytes + FIXED, reply->text.data, text);
    return argand_event_emit(context, ARGAND_INTENT_COLOR, (ArgandByteView){bytes, FIXED + text});
}

ArgandResult argand_color_picker_event_decode(ArgandIntentView intent, ArgandColorPickerEvent *out)
{
    if (!out || intent.kind != ARGAND_INTENT_COLOR || !intent.payload.data || intent.payload.count < FIXED || intent.payload.count >= FIXED + ARGAND_COLOR_TEXT_BYTES) return ARGAND_RESULT_INVALID_ARGUMENT;
    const char *bytes = intent.payload.data;
    ArgandColorPickerEvent event = {.changes = (uint32_t)get_number(bytes, 4), .palette = (uint32_t)get_number(bytes + 4, 4)};
    if ((uint8_t)bytes[8] > ARGAND_COLOR_CMYK) return ARGAND_RESULT_INVALID_ARGUMENT;
    event.color.space = (ArgandColorSpace)bytes[8];
    for (int k = 0; k < 5; ++k) {
        const uint64_t bits = get_number(bytes + 9 + 8 * k, 8);
        memcpy(k < 4 ? &event.color.channel[k] : &event.color.alpha, &bits, sizeof bits);
    }
    ArgandRgba shown;
    if (argand_color_to_rgba(event.color, ARGAND_GAMUT_CLIP, &shown) != ARGAND_RESULT_OK) return ARGAND_RESULT_INVALID_ARGUMENT;
    memcpy(event.text, bytes + FIXED, intent.payload.count - FIXED);
    *out = event;
    return ARGAND_RESULT_OK;
}

static ArgandResult event_view(void *value, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    PickerView *state = value;
    if (argand_event_phase(context) != ARGAND_EVENT_TARGET) return ARGAND_RESULT_OK;
    ArgandCellPoint at = {0, 0};
    const bool positioned = argand_event_local_position(context, &at);
    ArgandColorPickerReply answer;
    /* A menu's copy or cut is the picker's own key for it. */
    ArgandEvent key = *event;
    if (event->kind == ARGAND_EVENT_COPY || event->kind == ARGAND_EVENT_CUT) {
        key.kind = ARGAND_EVENT_KEY;
        key.data.key = (ArgandKeyInput){.key = event->kind == ARGAND_EVENT_COPY ? 'c' : 'x', .modifiers = ARGAND_MOD_CONTROL};
    }
    ArgandResult result = argand_color_picker_event(state->picker, &key, positioned ? &at : NULL, &answer);
    if (result == ARGAND_RESULT_OK && answer.changes & ARGAND_COLOR_PICKER_COPIED && argand_event_clipboard(context)) result = argand_event_copy(context, answer.text);
    if (result != ARGAND_RESULT_OK) return result;
    if (answer.paint) reply->invalidate = ARGAND_INVALIDATE_PAINT;
    reply->consume = answer.consume;
    reply->capture = answer.capture;
    if (event->kind == ARGAND_EVENT_POINTER_DOWN) reply->focus = state->node.tree->nodes[state->node.slot].options.focusable;
    return emit(state, context, &answer);
}

static void dispose_view(void *value)
{
    PickerView *state = value;
    const ArgandAllocator allocator = state->allocator;
    argand_color_picker_destroy(state->picker);
    argand_release(&allocator, state, sizeof *state, ARGAND_ALIGNMENT(PickerView));
}

/* The color, as it is written. */
static ArgandResult describe_view(const void *value, ReadingContext *context, ArgandCellSize assigned)
{
    (void)assigned;
    static const char hex[] = "0123456789abcdef";
    const PickerView *state = value;
    const ArgandRgba color = argand_picker_shown(argand_color_picker_color(state->picker), ARGAND_GAMUT_CLIP);
    const uint8_t channels[3] = {color.red, color.green, color.blue};
    char written[7] = "#";
    for (int i = 0; i < 3; ++i) {
        written[1 + 2 * i] = hex[channels[i] >> 4];
        written[2 + 2 * i] = hex[channels[i] & 15];
    }
    return argand_reading_say(context, &(ReadingPart){.role = ARGAND_ROLE_GROUP, .value = {written, sizeof written}});
}

static const ArgandComponentOps view_ops = {.measure = measure_view, .layout = argand_control_leaf, .paint = paint_view, .event = event_view, .dispose = dispose_view};

ArgandResult argand_color_picker_view_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount, const ArgandColorPickerOptions *options, ArgandColor color, ArgandNodeId *out)
{
    ArgandResult result = argand_control_validate_mount(tree, parent, out);
    if (result != ARGAND_RESULT_OK) return result;
    tree->busy = true;
    PickerView *state = argand_allocate(&tree->allocator, sizeof *state, ARGAND_ALIGNMENT(PickerView));
    if (state) {
        *state = (PickerView){.allocator = tree->allocator};
        result = argand_color_picker_create(argand_control_allocator(&state->allocator), options, color, &state->picker);
    } else result = ARGAND_RESULT_ALLOCATION_FAILED;
    tree->busy = false;
    if (result == ARGAND_RESULT_OK) result = argand_tree_mount(tree, parent, &view_ops, state, mount, &state->node);
    if (result != ARGAND_RESULT_OK) {
        tree->busy = true;
        if (state) dispose_view(state);
        tree->busy = false;
        return result;
    }
    tree->nodes[state->node.slot].closed = true;
    argand_tree_describes(tree, state->node, describe_view);
    (void)argand_tree_set_own_colors(tree, state->node, true);
    *out = state->node;
    return ARGAND_RESULT_OK;
}

static ArgandResult view_state(const ArgandTree *tree, ArgandNodeId node, PickerView **out)
{
    void *state;
    const ArgandResult result = argand_control_lookup(tree, node, &view_ops, &state);
    if (result == ARGAND_RESULT_OK) *out = state;
    return result;
}

ArgandResult argand_color_picker_view_configure(ArgandTree *tree, ArgandNodeId node, const ArgandColorPickerOptions *options)
{
    PickerView *state;
    ArgandResult result = view_state(tree, node, &state);
    if (result != ARGAND_RESULT_OK) return result;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    const ArgandCellSize before = argand_color_picker_preferred(state->picker);
    if ((result = argand_color_picker_configure(state->picker, options)) != ARGAND_RESULT_OK) return result;
    const ArgandCellSize after = argand_color_picker_preferred(state->picker);
    return argand_tree_invalidate(tree, node, before.columns == after.columns && before.rows == after.rows ? ARGAND_INVALIDATE_PAINT : ARGAND_INVALIDATE_LAYOUT);
}

ArgandResult argand_color_picker_view_get(const ArgandTree *tree, ArgandNodeId node, ArgandColor *out)
{
    PickerView *state;
    const ArgandResult result = out ? view_state(tree, node, &state) : ARGAND_RESULT_INVALID_ARGUMENT;
    if (result == ARGAND_RESULT_OK) *out = argand_color_picker_color(state->picker);
    return result;
}

ArgandResult argand_picker_view_take(ArgandTree *tree, ArgandNodeId node, ArgandColor color)
{
    PickerView *state;
    const ArgandResult result = view_state(tree, node, &state);
    if (result != ARGAND_RESULT_OK || !argand_picker_take(state->picker, color)) return result;
    return argand_tree_invalidate(tree, node, ARGAND_INVALIDATE_PAINT);
}

ArgandResult argand_color_picker_view_set(ArgandTree *tree, ArgandNodeId node, ArgandColor color)
{
    PickerView *state;
    ArgandResult result = view_state(tree, node, &state);
    if (result != ARGAND_RESULT_OK) return result;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    if ((result = argand_color_picker_set_color(state->picker, color)) != ARGAND_RESULT_OK) return result;
    return argand_tree_invalidate(tree, node, ARGAND_INVALIDATE_PAINT);
}
