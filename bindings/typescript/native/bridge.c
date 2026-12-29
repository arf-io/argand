#include <argand/abi.h>
#include <argand/animation.h>
#include <argand/component.h>
#include <argand/layout.h>
#include <argand/scene.h>
#include <argand/scene_project.h>
#include <argand/text.h>
#include <argand/widgets.h>
#include <argand/window.h>
#include <stdlib.h>

#ifdef ARGAND_WASM_graph
#include <argand/graph.h>
#include <argand/scene_graph.h>
#endif
#ifdef ARGAND_WASM_spatial
#include <argand/scene_spatial.h>
#include <argand/spatial.h>
#endif
#ifdef ARGAND_WASM_simulation
#include <argand/scene_simulation.h>
#include <argand/simulation.h>
#endif

#define EXPORT_WASM(name) __attribute__((export_name(#name)))

typedef struct WasmView { const char *data; uint32_t count; } WasmView;
typedef struct WasmCluster { uint64_t id; uint32_t begin, end; } WasmCluster;
typedef struct WasmAnimationSample {
    double value, progress;
    uint64_t iteration;
    int32_t phase, direction;
} WasmAnimationSample;
typedef struct WasmNode { uint32_t slot, generation; } WasmNode;
typedef struct WasmCell {
    uint64_t owner;
    WasmView glyph;
    int32_t x, y;
    uint32_t columns;
    ArgandRgba foreground, background;
    WasmView link;
    uint32_t letters;
} WasmCell;

EXPORT_WASM(argand_wasm_abi_version)
uint32_t argand_wasm_abi_version(void)
{
    return argand_abi_version();
}

EXPORT_WASM(argand_wasm_result_name)
const char *argand_wasm_result_name(int32_t code)
{
    return argand_result_name(code);
}

EXPORT_WASM(argand_wasm_allocate)
void *argand_wasm_allocate(uint32_t count)
{
    return malloc(count);
}

EXPORT_WASM(argand_wasm_release)
void argand_wasm_release(void *address)
{
    free(address);
}

EXPORT_WASM(argand_wasm_tween_sample)
ArgandResult argand_wasm_tween_sample(double from, double to, uint64_t duration, uint64_t delay,
                                   uint32_t easing, uint32_t repeat, uint64_t elapsed,
                                   WasmAnimationSample *out)
{
    const ArgandTween tween = {from, to, duration, delay, (ArgandEasing)easing, (ArgandRepeat)repeat};
    ArgandAnimationSample sample;
    switch (argand_tween_sample(&tween, elapsed, &sample)) {
    case ARGAND_OK:
        *out = (WasmAnimationSample){sample.value, sample.progress, sample.iteration,
                                     (int32_t)sample.phase, (int32_t)sample.direction};
        return ARGAND_RESULT_OK;
    case ARGAND_INVALID_ARGUMENT:
        return ARGAND_RESULT_INVALID_ARGUMENT;
    case ARGAND_OUT_OF_RANGE:
        return ARGAND_RESULT_OUT_OF_RANGE;
    }
    return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
}

EXPORT_WASM(argand_wasm_text_create)
ArgandResult argand_wasm_text_create(const char *data, uint32_t count, ArgandText **out)
{
    return argand_text_create(NULL, (ArgandByteView){data, count}, out);
}

EXPORT_WASM(argand_wasm_text_destroy)
void argand_wasm_text_destroy(ArgandText *text)
{
    argand_text_destroy(text);
}

EXPORT_WASM(argand_wasm_text_value)
void argand_wasm_text_value(const ArgandText *text, WasmView *out)
{
    const ArgandByteView view = argand_text_bytes(text);
    *out = (WasmView){view.data, (uint32_t)view.count};
}

EXPORT_WASM(argand_wasm_text_count)
uint32_t argand_wasm_text_count(const ArgandText *text)
{
    return (uint32_t)argand_text_cluster_count(text);
}

EXPORT_WASM(argand_wasm_text_cluster)
ArgandResult argand_wasm_text_cluster(const ArgandText *text, uint32_t index, WasmCluster *out)
{
    ArgandTextCluster value;
    const ArgandResult result = argand_text_cluster(text, index, &value);
    if (result == ARGAND_RESULT_OK)
        *out = (WasmCluster){value.id, (uint32_t)value.source.begin, (uint32_t)value.source.end};
    return result;
}

EXPORT_WASM(argand_wasm_text_replace)
ArgandResult argand_wasm_text_replace(ArgandText *text, uint32_t begin, uint32_t end,
                                   const char *data, uint32_t count)
{
    return argand_text_replace(text, (ArgandByteSpan){begin, end}, (ArgandByteView){data, count});
}

static ArgandNodeId node_id(const ArgandTree *tree, uint32_t slot, uint32_t generation)
{
    return generation ? (ArgandNodeId){tree, slot, generation} : (ArgandNodeId){0};
}

static ArgandMountOptions mount_options(uint32_t flags)
{
    return (ArgandMountOptions){(flags & 1u) != 0, (flags & 2u) != 0, (flags & 4u) != 0};
}

static ArgandRgba color(uint32_t value)
{
    return (ArgandRgba){(uint8_t)value, (uint8_t)(value >> 8), (uint8_t)(value >> 16), (uint8_t)(value >> 24)};
}

static ArgandLabelOptions label_options(const char *data, uint32_t count, uint32_t foreground, uint32_t background)
{
    return (ArgandLabelOptions){.text = {data, count}, .style = {
        .width = {ARGAND_WIDTH_ONE, ARGAND_WIDTH_TWO}, .wrap = ARGAND_WRAP_NONE, .align = ARGAND_ALIGN_START,
        .direction = ARGAND_DIRECTION_AUTO, .tab_stop = 4, .color = {color(foreground), color(background)}
    }};
}

EXPORT_WASM(argand_wasm_tree_create)
ArgandResult argand_wasm_tree_create(ArgandTree **out)
{
    return argand_tree_create(NULL, out);
}

EXPORT_WASM(argand_wasm_tree_destroy)
void argand_wasm_tree_destroy(ArgandTree *tree)
{
    argand_tree_destroy(tree);
}

EXPORT_WASM(argand_wasm_tree_mount_box)
ArgandResult argand_wasm_tree_mount_box(ArgandTree *tree, uint32_t slot, uint32_t generation,
                                     uint32_t flags, uint32_t kind, uint32_t gap, WasmNode *out)
{
    const ArgandBoxLayout layout = {.kind = (ArgandBoxLayoutKind)kind, .gap = gap};
    ArgandNodeId node;
    const ArgandResult result = argand_box_layout_mount(tree, node_id(tree, slot, generation),
                                                 mount_options(flags), &layout, &node);
    if (result == ARGAND_RESULT_OK) *out = (WasmNode){node.slot, node.generation};
    return result;
}

EXPORT_WASM(argand_wasm_tree_mount_label)
ArgandResult argand_wasm_tree_mount_label(ArgandTree *tree, uint32_t slot, uint32_t generation,
                                       uint32_t flags, const char *data, uint32_t count,
                                       uint32_t foreground, uint32_t background, WasmNode *out)
{
    const ArgandLabelOptions label = label_options(data, count, foreground, background);
    ArgandNodeId node;
    const ArgandResult result = argand_label_mount(tree, node_id(tree, slot, generation), mount_options(flags), &label, &node);
    if (result == ARGAND_RESULT_OK) *out = (WasmNode){node.slot, node.generation};
    return result;
}

EXPORT_WASM(argand_wasm_tree_set_label)
ArgandResult argand_wasm_tree_set_label(ArgandTree *tree, uint32_t slot, uint32_t generation,
                                     const char *data, uint32_t count, uint32_t foreground, uint32_t background)
{
    const ArgandLabelOptions label = label_options(data, count, foreground, background);
    return argand_label_set(tree, node_id(tree, slot, generation), &label);
}

#ifdef ARGAND_WASM_graph
typedef struct WasmGraph {
    ArgandGraphData data;
    uint32_t layout, force_iterations;
    ArgandCellSize preferred;
} WasmGraph;

/* The TypeScript binding writes these records to wasm32 linear memory. */
typedef char WasmGraphLayout[
    sizeof(WasmGraph) == 32 && offsetof(WasmGraph, layout) == 16 &&
    sizeof(ArgandGraphNode) == 32 && offsetof(ArgandGraphNode, pinned) == 8 &&
    offsetof(ArgandGraphNode, position) == 16 && sizeof(ArgandGraphEdge) == 32 &&
    offsetof(ArgandGraphEdge, directed) == 24 ? 1 : -1];

static ArgandGraphViewOptions graph_options(const WasmGraph *graph)
{
    ArgandGraphViewOptions result = argand_graph_view_options_default();
    result.data = graph->data;
    result.layout = (ArgandGraphLayoutOptions){(ArgandGraphLayoutKind)graph->layout, graph->force_iterations};
    if (graph->preferred.columns || graph->preferred.rows) result.preferred = graph->preferred;
    return result;
}

EXPORT_WASM(argand_wasm_tree_mount_graph)
ArgandResult argand_wasm_tree_mount_graph(ArgandTree *tree, uint32_t slot, uint32_t generation,
                                       uint32_t flags, const WasmGraph *graph, WasmNode *out)
{
    const ArgandGraphViewOptions options = graph_options(graph);
    ArgandNodeId node;
    const ArgandResult result = argand_graph_view_mount(tree, node_id(tree, slot, generation),
                                               mount_options(flags), &options, &node);
    if (result == ARGAND_RESULT_OK) *out = (WasmNode){node.slot, node.generation};
    return result;
}

EXPORT_WASM(argand_wasm_tree_set_graph)
ArgandResult argand_wasm_tree_set_graph(ArgandTree *tree, uint32_t slot, uint32_t generation, const WasmGraph *graph)
{
    const ArgandGraphViewOptions options = graph_options(graph);
    return argand_graph_view_set(tree, node_id(tree, slot, generation), &options);
}
#endif

#ifdef ARGAND_WASM_spatial
EXPORT_WASM(argand_wasm_vector_cross)
ArgandResult argand_wasm_vector_cross(double ax, double ay, double az, double bx, double by, double bz, ArgandVec3 *out)
{
    return argand_spatial_vec_cross((ArgandVec3){ax, ay, az}, (ArgandVec3){bx, by, bz}, out);
}

EXPORT_WASM(argand_wasm_vector_normalize)
ArgandResult argand_wasm_vector_normalize(double x, double y, double z, ArgandVec3 *out)
{
    return argand_spatial_vec_normalize((ArgandVec3){x, y, z}, out);
}
#endif

#ifdef ARGAND_WASM_simulation
typedef char WasmWaveLayout[
    sizeof(ArgandWaterWave) == 40 && sizeof(ArgandWaterWaveSample) == 64 &&
    offsetof(ArgandWaterWaveSample, normal) == 24 && offsetof(ArgandWaterWaveSample, vertical_velocity) == 48 ? 1 : -1];

EXPORT_WASM(argand_wasm_water_sample)
ArgandResult argand_wasm_water_sample(const ArgandWaterWave *waves, uint32_t count,
                                      double x, double z, double seconds, ArgandWaterWaveSample *out)
{
    return argand_water_wave_sample(waves, count, (ArgandPoint){x, z}, seconds, out);
}
#endif

EXPORT_WASM(argand_wasm_tree_remove)
ArgandResult argand_wasm_tree_remove(ArgandTree *tree, uint32_t slot, uint32_t generation)
{
    return argand_tree_remove(tree, node_id(tree, slot, generation));
}

EXPORT_WASM(argand_wasm_tree_publish)
ArgandResult argand_wasm_tree_publish(ArgandTree *tree, uint32_t columns, uint32_t rows)
{
    return argand_tree_publish(tree, (ArgandCellSize){columns, rows});
}

EXPORT_WASM(argand_wasm_tree_has_frame)
bool argand_wasm_tree_has_frame(const ArgandTree *tree)
{
    return argand_tree_frame(tree) != NULL;
}

EXPORT_WASM(argand_wasm_tree_frame_size)
void argand_wasm_tree_frame_size(const ArgandTree *tree, ArgandCellSize *out)
{
    *out = argand_frame_size(argand_tree_frame(tree));
}

EXPORT_WASM(argand_wasm_tree_frame_cell)
ArgandResult argand_wasm_tree_frame_cell(const ArgandTree *tree, int32_t x, int32_t y, WasmCell *out)
{
    ArgandCellView view;
    const ArgandResult result = argand_frame_cell(argand_tree_frame(tree), (ArgandCellPoint){x, y}, &view);
    if (result == ARGAND_RESULT_OK) {
        *out = (WasmCell){.owner = view.owner, .glyph = {view.glyph.data, (uint32_t)view.glyph.count},
            .x = view.lead.x, .y = view.lead.y, .columns = view.glyph_columns,
            .foreground = view.style.foreground, .background = view.style.background,
            .link = {view.link.data, (uint32_t)view.link.count}, .letters = view.letters};
    }
    return result;
}

#define IMPORT_HOST(symbol, name) __attribute__((import_module("argand"), import_name(#name))) symbol

typedef struct WasmComponent { uint32_t handle; } WasmComponent;

extern IMPORT_HOST(ArgandResult host_measure, measure)(uint32_t, ArgandMeasureContext *,
    uint32_t, uint32_t, bool, uint32_t, uint32_t, bool, ArgandCellSize *);
extern IMPORT_HOST(ArgandResult host_layout, layout)(uint32_t, ArgandLayoutContext *, uint32_t, uint32_t);
extern IMPORT_HOST(ArgandResult host_update, update)(uint32_t, ArgandTimeUs, ArgandTimeUs, ArgandMotionPolicy, const ArgandKeysView *,
    ArgandUpdateReply *);
extern IMPORT_HOST(ArgandResult host_paint, paint)(uint32_t, ArgandPaintContext *, uint32_t, uint32_t);
extern IMPORT_HOST(ArgandResult host_event, event)(uint32_t, ArgandEventContext *, const ArgandEvent *, ArgandEventReply *,
    ArgandEventKind, ArgandTimeUs);
extern IMPORT_HOST(void host_dispose, dispose)(uint32_t);

static ArgandResult component_measure(const void *state, ArgandMeasureContext *context,
                                      ArgandConstraints limits, ArgandCellSize *preferred)
{
    return host_measure(((const WasmComponent *)state)->handle, context,
        limits.columns.min, limits.columns.max, limits.columns.bounded,
        limits.rows.min, limits.rows.max, limits.rows.bounded, preferred);
}

static ArgandResult component_layout(const void *state, ArgandLayoutContext *context, ArgandCellSize size)
{
    return host_layout(((const WasmComponent *)state)->handle, context, size.columns, size.rows);
}

static ArgandResult component_update(void *state, ArgandUpdateInfo info, ArgandUpdateReply *reply)
{
    return host_update(((const WasmComponent *)state)->handle, info.now, info.elapsed, info.motion, info.keys.count ? &info.keys : NULL, reply);
}

static ArgandResult component_paint(const void *state, ArgandPaintContext *context, ArgandCellSize size)
{
    return host_paint(((const WasmComponent *)state)->handle, context, size.columns, size.rows);
}

static ArgandResult component_event(void *state, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    return host_event(((const WasmComponent *)state)->handle, context, event, reply, event->kind, event->at);
}

static void component_dispose(void *state)
{
    WasmComponent *component = state;
    host_dispose(component->handle);
    free(component);
}

EXPORT_WASM(argand_wasm_tree_mount_component)
ArgandResult argand_wasm_tree_mount_component(ArgandTree *tree, uint32_t slot, uint32_t generation,
                                          uint32_t flags, uint32_t handle, WasmNode *out)
{
    static const ArgandComponentOps ops = {
        component_measure, component_layout, component_update, component_paint, component_event, component_dispose
    };
    WasmComponent *component = malloc(sizeof(*component));
    if (!component) return ARGAND_RESULT_ALLOCATION_FAILED;
    *component = (WasmComponent){handle};
    ArgandNodeId node;
    const ArgandResult result = argand_tree_mount(tree, node_id(tree, slot, generation), &ops, component, mount_options(flags), &node);
    if (result == ARGAND_RESULT_OK) *out = (WasmNode){node.slot, node.generation};
    else free(component);
    return result;
}

EXPORT_WASM(argand_wasm_tree_mount_panel_content)
ArgandResult argand_wasm_tree_mount_panel_content(ArgandTree *tree, uint32_t slot, uint32_t generation,
                                              uint32_t flags, uint32_t handle, uint32_t columns, uint32_t rows,
                                              bool has_update, bool has_event, WasmNode *out)
{
    WasmComponent *component = malloc(sizeof(*component));
    if (!component) return ARGAND_RESULT_ALLOCATION_FAILED;
    *component = (WasmComponent){handle};
    const ArgandPanelContentProvider provider = {
        .context = component, .preferred = {columns, rows}, .paint = component_paint,
        .update = has_update ? component_update : NULL, .event = has_event ? component_event : NULL,
        .dispose = component_dispose
    };
    ArgandNodeId node;
    const ArgandResult result = argand_panel_content_mount(tree, node_id(tree, slot, generation), mount_options(flags),
                                                           &provider, &node);
    if (result == ARGAND_RESULT_OK) *out = (WasmNode){node.slot, node.generation};
    else free(component);
    return result;
}

EXPORT_WASM(argand_wasm_measure_count)
uint32_t argand_wasm_measure_count(const ArgandMeasureContext *context)
{
    return (uint32_t)argand_measure_child_count(context);
}

EXPORT_WASM(argand_wasm_measure_child)
ArgandResult argand_wasm_measure_child(ArgandMeasureContext *context, uint32_t index, uint32_t min_columns,
                                    uint32_t max_columns, bool columns_bounded, uint32_t min_rows,
                                    uint32_t max_rows, bool rows_bounded, ArgandCellSize *out)
{
    const ArgandConstraints limits = {{min_columns, max_columns, columns_bounded}, {min_rows, max_rows, rows_bounded}};
    ArgandNodeId child;
    const ArgandResult result = argand_measure_child_at(context, index, &child);
    return result == ARGAND_RESULT_OK ? argand_measure_child(context, child, limits, out) : result;
}

EXPORT_WASM(argand_wasm_layout_count)
uint32_t argand_wasm_layout_count(const ArgandLayoutContext *context)
{
    return (uint32_t)argand_layout_child_count(context);
}

EXPORT_WASM(argand_wasm_layout_size)
ArgandResult argand_wasm_layout_size(const ArgandLayoutContext *context, uint32_t index, ArgandCellSize *out)
{
    ArgandNodeId child;
    const ArgandResult result = argand_layout_child_at(context, index, &child);
    return result == ARGAND_RESULT_OK ? argand_layout_child_size(context, child, out) : result;
}

EXPORT_WASM(argand_wasm_layout_place)
ArgandResult argand_wasm_layout_place(ArgandLayoutContext *context, uint32_t index, int32_t x, int32_t y,
                                   uint32_t columns, uint32_t rows, int32_t depth)
{
    ArgandNodeId child;
    const ArgandResult result = argand_layout_child_at(context, index, &child);
    const ArgandCellRect bounds = {{x, y}, {columns, rows}};
    return result == ARGAND_RESULT_OK ? argand_layout_place(context, child, bounds, depth, NULL) : result;
}

EXPORT_WASM(argand_wasm_update_reply)
void argand_wasm_update_reply(ArgandUpdateReply *reply, uint32_t invalidate, bool scheduled, ArgandTimeUs next)
{
    *reply = (ArgandUpdateReply){(ArgandInvalidation)invalidate, {scheduled, next}};
}

EXPORT_WASM(argand_wasm_paint_glyph)
ArgandResult argand_wasm_paint_glyph(ArgandPaintContext *context, int32_t x, int32_t y, const char *data,
                                  uint32_t count, uint32_t columns, uint32_t foreground, uint32_t background)
{
    if (columns > UINT8_MAX) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandCellStyle style = {color(foreground), color(background)};
    return argand_paint_glyph(context, (ArgandCellPoint){x, y}, (ArgandByteView){data, count}, (uint8_t)columns, style);
}

EXPORT_WASM(argand_wasm_paint_fill)
ArgandResult argand_wasm_paint_fill(ArgandPaintContext *context, int32_t x, int32_t y, uint32_t columns,
                                 uint32_t rows, uint32_t fill)
{
    return argand_paint_fill(context, (ArgandCellRect){{x,y}, {columns, rows}}, color(fill));
}

EXPORT_WASM(argand_wasm_tree_tick)
ArgandResult argand_wasm_tree_tick(ArgandTree *tree, ArgandTimeUs now, ArgandMotionPolicy motion)
{
    return argand_tree_tick(tree, now, motion);
}

EXPORT_WASM(argand_wasm_tree_time)
ArgandTimeUs argand_wasm_tree_time(const ArgandTree *tree)
{
    return argand_tree_time(tree);
}

EXPORT_WASM(argand_wasm_tree_next_update)
ArgandTimeUs argand_wasm_tree_next_update(const ArgandTree *tree, uint32_t *scheduled)
{
    const ArgandDeadline next = argand_tree_next_update(tree);
    *scheduled = next.scheduled;
    return next.at;
}

EXPORT_WASM(argand_wasm_tree_set_focus)
ArgandResult argand_wasm_tree_set_focus(ArgandTree *tree, uint32_t slot, uint32_t generation)
{
    return argand_tree_set_focus(tree, node_id(tree, slot, generation));
}

typedef struct WasmInput {
    uint64_t at, pointer;
    uint32_t kind, key, state, modifiers, button, pressed, has_position;
    int32_t x, y, dx, dy;
    uint32_t columns, rows, reason;
    uint32_t place, device;
    float pressure, way_x, way_y;
    uint32_t cells;
} WasmInput;

typedef struct WasmDelivery {
    uint32_t admitted;
    WasmNode target;
    uint32_t reserved, consumed, text_delivered, copied;
} WasmDelivery;

typedef struct WasmIntent {
    WasmNode source;
    uint32_t kind;
    WasmView payload;
} WasmIntent;

EXPORT_WASM(argand_wasm_tree_dispatch)
ArgandResult argand_wasm_tree_dispatch(ArgandTree *tree, const WasmInput *input, const char *bytes, uint32_t count,
                                    const ArgandKeyChord *reserved, uint32_t reserved_count, bool traverse_focus, bool clipboard,
                                    WasmDelivery *delivery)
{
    ArgandEvent event = {.kind = (ArgandEventKind)input->kind, .at = input->at};
    const ArgandCellPoint position = {input->x, input->y};
    const ArgandByteView text = {bytes, count};
    ArgandByteView key_text = {0};
    switch (event.kind) {
    case ARGAND_EVENT_KEY:
        event.data.key = (ArgandKeyInput){.key = input->key, .modifiers = input->modifiers, .state = (ArgandKeyState)input->state,
                                           .place = input->place};
        key_text = text;
        break;
    case ARGAND_EVENT_TEXT:
    case ARGAND_EVENT_PASTE:
        event.data.text = text;
        break;
    case ARGAND_EVENT_POINTER_DOWN:
    case ARGAND_EVENT_POINTER_MOVE:
    case ARGAND_EVENT_POINTER_UP:
        event.data.pointer = (ArgandPointerInput){input->pointer, position, input->button,
            input->pressed, input->has_position != 0, input->modifiers, (ArgandPointerKind)input->device, input->pressure,
            input->way_x, input->way_y};
        break;
    case ARGAND_EVENT_WHEEL:
        event.data.wheel = (ArgandWheelInput){position, input->dx, input->dy, input->modifiers, input->cells != 0};
        break;
    case ARGAND_EVENT_POINTER_CANCEL:
        event.data.pointer_cancel = (ArgandPointerCancel){input->pointer, (ArgandCancelReason)input->reason};
        break;
    case ARGAND_EVENT_HOST_CANCEL:
        event.data.reason = (ArgandCancelReason)input->reason;
        break;
    case ARGAND_EVENT_RESIZE:
        event.data.resize = (ArgandCellSize){input->columns, input->rows};
        break;
    default:
        break;
    }
    const ArgandDispatchPolicy policy = {reserved, reserved_count, traverse_focus, clipboard};
    ArgandDispatchResult out = {.target = {.slot = UINT32_MAX}};
    const ArgandResult result = argand_tree_dispatch(tree, &event, key_text, &policy, &out);
    *delivery = (WasmDelivery){0};
    if (out.target.slot != UINT32_MAX) {
        *delivery = (WasmDelivery){1, {out.target.slot, out.target.generation},
            out.reserved, out.consumed, out.text_delivered, out.copied};
    }
    return result;
}

EXPORT_WASM(argand_wasm_event_key)
void argand_wasm_event_key(const ArgandEvent *event, uint32_t out[3])
{
    out[0] = event->data.key.key;
    out[1] = event->data.key.modifiers;
    out[2] = event->data.key.state;
}

EXPORT_WASM(argand_wasm_event_text)
void argand_wasm_event_text(const ArgandEvent *event, WasmView *out)
{
    *out = (WasmView){event->data.text.data, (uint32_t)event->data.text.count};
}

EXPORT_WASM(argand_wasm_event_local)
bool argand_wasm_event_local(const ArgandEventContext *context, ArgandCellPoint *out)
{
    return argand_event_local_position(context, out);
}

EXPORT_WASM(argand_wasm_event_emit)
ArgandResult argand_wasm_event_emit(ArgandEventContext *context, uint32_t kind, const char *data, uint32_t count)
{
    return argand_event_emit(context, kind, (ArgandByteView){data, count});
}

EXPORT_WASM(argand_wasm_event_consume)
void argand_wasm_event_consume(ArgandEventReply *reply)
{
    reply->consume = true;
}

EXPORT_WASM(argand_wasm_event_invalidate)
void argand_wasm_event_invalidate(ArgandEventReply *reply, uint32_t flags)
{
    reply->invalidate = (ArgandInvalidation)flags;
}

EXPORT_WASM(argand_wasm_event_capture)
void argand_wasm_event_capture(ArgandEventReply *reply, uint32_t capture)
{
    reply->capture = (ArgandCaptureRequest)capture;
}

EXPORT_WASM(argand_wasm_event_yield)
void argand_wasm_event_yield(ArgandEventReply *reply, uint32_t yield)
{
    reply->yield = (ArgandPressYield)yield;
}

EXPORT_WASM(argand_wasm_event_wake)
void argand_wasm_event_wake(ArgandEventReply *reply, bool scheduled, ArgandTimeUs next)
{
    reply->next = (ArgandDeadline){scheduled, next};
}

EXPORT_WASM(argand_wasm_tree_focus)
void argand_wasm_tree_focus(const ArgandTree *tree, WasmNode *out)
{
    const ArgandNodeId id = argand_tree_focus(tree);
    *out = (WasmNode){id.slot, id.generation};
}

EXPORT_WASM(argand_wasm_tree_capture)
void argand_wasm_tree_capture(const ArgandTree *tree, ArgandPointerId pointer, WasmNode *out)
{
    const ArgandNodeId id = argand_tree_capture(tree, pointer);
    *out = (WasmNode){id.slot, id.generation};
}

EXPORT_WASM(argand_wasm_tree_intent)
bool argand_wasm_tree_intent(const ArgandTree *tree, WasmIntent *out)
{
    ArgandIntentView intent;
    if (!argand_tree_peek_intent(tree, &intent)) return false;
    *out = (WasmIntent){{intent.source.slot, intent.source.generation}, intent.kind,
        {intent.payload.data, (uint32_t)intent.payload.count}};
    return true;
}

EXPORT_WASM(argand_wasm_tree_pop_intent)
void argand_wasm_tree_pop_intent(ArgandTree *tree)
{
    argand_tree_pop_intent(tree);
}

/* Scene op trampolines. An op has one user pointer for apply, check,
 * collect, save and load, and the generated proxies identify a callback
 * only by its type, so apply, check and collect (all ArgandSceneApply) would be
 * indistinguishable. The host points user at a table holding the generated
 * proxy for each type and one host context per member; each trampoline
 * forwards to its member's context. */
typedef struct WasmSceneOp {
    ArgandSceneApply apply_proxy;
    ArgandSceneSave save_proxy;
    ArgandSceneLoad load_proxy;
    void *apply, *check, *collect, *save, *load;
} WasmSceneOp;

static ArgandResult scene_op_apply(ArgandSceneContext *context, const ArgandSceneArgs *args, void *user)
{
    const WasmSceneOp *op = user;
    return op->apply_proxy(context, args, op->apply);
}

static ArgandResult scene_op_check(ArgandSceneContext *context, const ArgandSceneArgs *args, void *user)
{
    const WasmSceneOp *op = user;
    return op->apply_proxy(context, args, op->check);
}

static ArgandResult scene_op_collect(ArgandSceneContext *context, const ArgandSceneArgs *args, void *user)
{
    const WasmSceneOp *op = user;
    return op->apply_proxy(context, args, op->collect);
}

static ArgandResult scene_op_save(ArgandSceneContext *context, ArgandJsonWriter *out, void *user)
{
    const WasmSceneOp *op = user;
    return op->save_proxy(context, out, op->save);
}

static ArgandResult scene_op_load(ArgandSceneContext *context, const ArgandJson *json, uint32_t token, void *user)
{
    const WasmSceneOp *op = user;
    return op->load_proxy(context, json, token, op->load);
}

EXPORT_WASM(argand_wasm_scene_op_size)
uint32_t argand_wasm_scene_op_size(void)
{
    return (uint32_t)sizeof(WasmSceneOp);
}

/* 0 apply, 1 check, 2 collect, 3 save, 4 load. */
EXPORT_WASM(argand_wasm_scene_op_trampoline)
uintptr_t argand_wasm_scene_op_trampoline(uint32_t kind)
{
    switch (kind) {
    case 0: return (uintptr_t)scene_op_apply;
    case 1: return (uintptr_t)scene_op_check;
    case 2: return (uintptr_t)scene_op_collect;
    case 3: return (uintptr_t)scene_op_save;
    case 4: return (uintptr_t)scene_op_load;
    }
    return 0;
}

/* Every screen of a project has the vocabularies of the module. */
static ArgandResult scene_project_prepare(void *context, ArgandScene *scene, const char *screen)
{
    (void)context;
    (void)screen;
    ArgandResult result = scene ? ARGAND_RESULT_OK : ARGAND_RESULT_INVALID_ARGUMENT;
#ifdef ARGAND_WASM_graph
    if (result == ARGAND_RESULT_OK) result = argand_scene_register_graph(scene);
#endif
#ifdef ARGAND_WASM_spatial
    if (result == ARGAND_RESULT_OK) result = argand_scene_register_spatial(scene);
#endif
#ifdef ARGAND_WASM_simulation
    if (result == ARGAND_RESULT_OK) result = argand_scene_register_simulation(scene);
#endif
    return result;
}

EXPORT_WASM(argand_wasm_scene_project_prepare)
uintptr_t argand_wasm_scene_project_prepare(void)
{
    return (uintptr_t)scene_project_prepare;
}
