#include <argand/window.h>

#include "animation_internal.h"
#include "controls_internal.h"
#include "widgets_internal.h"
#include "wide_product_internal.h"
#include "reading_internal.h"

#include <math.h>

typedef struct WindowWorkspace {
    ArgandAllocator allocator;
    ArgandCellSize preferred;
    ArgandNodeId *order;            /* back to front, from the allocator, capacity entries */
    size_t count, capacity;
    uint32_t max_windows;           /* Zero: ARGAND_WINDOW_MAX_WINDOWS. */
} WindowWorkspace;

static size_t most_windows(const WindowWorkspace *workspace)
{
    return workspace->max_windows ? workspace->max_windows : ARGAND_WINDOW_MAX_WINDOWS;
}

typedef enum DragKind { DRAG_NONE, DRAG_MOVE, DRAG_RESIZE } DragKind;
typedef struct WindowDrag { DragKind kind; ArgandPointerId id; ArgandCellPoint pointer; ArgandCellRect base; } WindowDrag;
typedef struct WindowMotion { ArgandWindowAnimation timing; ArgandCellRect from; bool active; } WindowMotion;
typedef struct WindowState {
    ArgandAllocator allocator;
    ArgandNodeId mount;
    ArgandWindowPlacement placement;
    void *panel;
    WindowDrag drag;
    WindowMotion motion;
    bool framed, draggable, resizable;
} WindowState;
typedef struct WindowPaint { ArgandAllocator allocator; bool move, resize; } WindowPaint;

ARGAND_DECLARE_ALIGNMENT(ArgandNodeId);
ARGAND_DECLARE_ALIGNMENT(WindowWorkspace);
ARGAND_DECLARE_ALIGNMENT(WindowState);
ARGAND_DECLARE_ALIGNMENT(WindowPaint);

static const ArgandComponentOps workspace_ops, window_ops;

static bool valid_rect(ArgandCellRect bounds)
{
    const uint32_t limit = (uint32_t)INT32_MAX + 1;
    return bounds.size.columns && bounds.size.rows && bounds.size.columns <= limit && bounds.size.rows <= limit;
}

static bool valid_placement(ArgandWindowPlacement place)
{
    return valid_rect(place.floating) && place.mode >= ARGAND_WINDOW_NORMAL && place.mode <= ARGAND_WINDOW_MAXIMIZED &&
           place.dock >= ARGAND_WINDOW_FLOAT && place.dock <= ARGAND_WINDOW_DOCK_BOTTOM &&
           (place.dock == ARGAND_WINDOW_FLOAT || place.dock_extent != 0);
}

ArgandWindowOptions argand_window_options_default(void)
{
    return (ArgandWindowOptions){
        .placement={.floating={{0,0},{24,8}}},
        .panel={.fill={25,32,45,255},.framed=true,.border={.foreground={188,207,236,255}},
                .title={.style={.width={.ambiguous=ARGAND_WIDTH_ONE,.emoji=ARGAND_WIDTH_TWO},.tab_stop=4,
                                .color={.foreground={230,240,252,255}}}}},
        .draggable=true,.resizable=true
    };
}

static WindowState *window_child(const ArgandTree *tree, ArgandNodeId node)
{
    return tree->nodes[node.slot].ops.measure == window_ops.measure ? tree->nodes[node.slot].state : NULL;
}

static WindowWorkspace *workspace_parent(const ArgandTree *tree, ArgandNodeId node)
{
    const uint32_t parent = tree->nodes[node.slot].parent;
    if (parent == ARGAND_NO_SLOT || tree->nodes[parent].ops.measure != workspace_ops.measure) return NULL;
    return tree->nodes[parent].state;
}

static void raise_window(WindowState *window)
{
    const ArgandNodeId mount = window->mount;
    ArgandTree *tree = (ArgandTree *)mount.tree;
    WindowWorkspace *workspace = workspace_parent(tree,mount);
    if (!workspace) return;
    const uint32_t parent = tree->nodes[mount.slot].parent;
    size_t remaining = 0;
    const bool already_top = workspace->count && argand_node_same(workspace->order[workspace->count-1],mount);
    for (size_t i = 0; i < workspace->count; ++i) {
        const ArgandNodeId other = workspace->order[i];
        if (!argand_node_same(other,mount) && argand_node_live(tree,other) && tree->nodes[other.slot].parent == parent)
            workspace->order[remaining++] = other;
    }
    if (remaining == workspace->capacity) return;   /* mount made room; nothing else adds */
    workspace->order[remaining++] = mount;
    workspace->count = remaining;
    if (!already_top) argand_tree_dirty(tree,ARGAND_INVALIDATE_LAYOUT);
}

static int32_t stack_position(const WindowWorkspace *workspace, ArgandNodeId window)
{
    for (size_t i = 0; i < workspace->count; ++i)
        if (argand_node_same(workspace->order[i],window)) return (int32_t)i+1;
    return 0;
}

static ArgandResult measure_workspace(const void *value, ArgandMeasureContext *context,
                                   ArgandConstraints bounds, ArgandCellSize *out)
{
    const WindowWorkspace *workspace = value;
    if (argand_measure_child_count(context) > most_windows(workspace)) return ARGAND_RESULT_OUT_OF_RANGE;
    ArgandNodeId child = {0};
    for (;;) {
        ArgandResult result = argand_measure_child_after(context,child,&child);
        if (result != ARGAND_RESULT_OK) return result;
        if (!child.tree) break;
        const WindowState *window = window_child(child.tree,child);
        if (!window) return ARGAND_RESULT_INVALID_ARGUMENT;
        if (window->placement.mode == ARGAND_WINDOW_MINIMIZED) continue;
        ArgandCellSize ignored;
        result = argand_measure_child(context,child,(ArgandConstraints){0},&ignored);
        if (result != ARGAND_RESULT_OK) return result;
    }
    *out = argand_control_fit(workspace->preferred,bounds);
    return ARGAND_RESULT_OK;
}

static ArgandCellRect dock_strip(ArgandCellRect *remaining, ArgandWindowDock dock, uint32_t request)
{
    ArgandCellRect strip = *remaining;
    const bool horizontal = dock == ARGAND_WINDOW_DOCK_LEFT || dock == ARGAND_WINDOW_DOCK_RIGHT;
    uint32_t *rest = horizontal ? &remaining->size.columns : &remaining->size.rows;
    uint32_t *extent = horizontal ? &strip.size.columns : &strip.size.rows;
    int32_t *rest_origin = horizontal ? &remaining->origin.x : &remaining->origin.y;
    int32_t *strip_origin = horizontal ? &strip.origin.x : &strip.origin.y;
    *extent = request < *rest ? request : *rest;
    *rest -= *extent;
    if (dock == ARGAND_WINDOW_DOCK_RIGHT || dock == ARGAND_WINDOW_DOCK_BOTTOM)
        *strip_origin = (int32_t)((int64_t)*strip_origin + *rest);
    else if (*rest)
        *rest_origin = (int32_t)((int64_t)*rest_origin + *extent);
    return strip;
}

static bool overlaps(ArgandCellRect a, ArgandCellRect b)
{
    return (int64_t)a.origin.x+a.size.columns > b.origin.x &&
           (int64_t)b.origin.x+b.size.columns > a.origin.x &&
           (int64_t)a.origin.y+a.size.rows > b.origin.y &&
           (int64_t)b.origin.y+b.size.rows > a.origin.y;
}

static ArgandResult arrange_workspace(const void *value, ArgandLayoutContext *context, ArgandCellSize size)
{
    const WindowWorkspace *workspace = value;
    if (!size.columns || !size.rows) return ARGAND_RESULT_OK;
    ArgandCellRect remaining = {{0,0},size};
    if (!valid_rect(remaining)) return ARGAND_RESULT_OUT_OF_RANGE;
    for (unsigned pass = 0; pass < 2; ++pass) {
        ArgandNodeId child = {0};
        for (;;) {
            ArgandResult result = argand_layout_child_after(context,child,&child);
            if (result != ARGAND_RESULT_OK) return result;
            if (!child.tree) break;
            const WindowState *window = window_child(child.tree,child);
            const ArgandWindowPlacement place = window->placement;
            if (place.mode == ARGAND_WINDOW_MINIMIZED) continue;
            const bool docked = place.mode == ARGAND_WINDOW_NORMAL && place.dock != ARGAND_WINDOW_FLOAT;
            if ((pass == 0) != docked) continue;
            if (!remaining.size.columns || !remaining.size.rows) return ARGAND_RESULT_OK;
            const int32_t z = stack_position(workspace,child);
            if (docked)
                result = argand_layout_place(context,child,dock_strip(&remaining,place.dock,place.dock_extent),z,NULL);
            else if (place.mode == ARGAND_WINDOW_MAXIMIZED)
                result = argand_layout_place(context,child,remaining,z,NULL);
            else if (overlaps(place.floating,remaining))
                result = argand_layout_place_clipped(context,child,place.floating,z,remaining);
            if (result != ARGAND_RESULT_OK) return result;
        }
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult paint_workspace(const void *value, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    (void)value;
    (void)paint;
    (void)assigned;
    return ARGAND_RESULT_OK;
}

static void dispose_workspace(void *value)
{
    WindowWorkspace *workspace = value;
    const ArgandAllocator allocator = workspace->allocator;
    if (workspace->order) argand_release(&allocator,workspace->order,workspace->capacity*sizeof(ArgandNodeId),ARGAND_ALIGNMENT(ArgandNodeId));
    argand_release(&allocator,workspace,sizeof(*workspace),ARGAND_ALIGNMENT(WindowWorkspace));
}

static const ArgandComponentOps workspace_ops = {
    .measure=measure_workspace,.layout=arrange_workspace,.update=NULL,.paint=paint_workspace,.event=NULL,.dispose=dispose_workspace
};

static ArgandResult measure_window(const void *value, ArgandMeasureContext *context,
                                   ArgandConstraints bounds, ArgandCellSize *out)
{
    const WindowState *window = value;
    return argand_panel_ops.measure(window->panel,context,bounds,out);
}

static ArgandResult arrange_window(const void *value, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    const WindowState *window = value;
    return argand_panel_ops.layout(window->panel,context,assigned);
}

static bool floating(const WindowState *window)
{
    return window->placement.mode == ARGAND_WINDOW_NORMAL && window->placement.dock == ARGAND_WINDOW_FLOAT;
}

static void dispose_window_paint(void *value)
{
    WindowPaint *info = value;
    const ArgandAllocator allocator = info->allocator;
    argand_release(&allocator,info,sizeof(*info),ARGAND_ALIGNMENT(WindowPaint));
}

static ArgandResult paint_window(const void *value, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    const WindowState *window = value;
    if (floating(window) && window->framed && (window->draggable || window->resizable)) {
        WindowPaint *info = argand_allocate(&window->allocator,sizeof(*info),ARGAND_ALIGNMENT(WindowPaint));
        if (!info) return ARGAND_RESULT_ALLOCATION_FAILED;
        *info = (WindowPaint){window->allocator,window->draggable,window->resizable};
        argand_component_attach_paint_data(paint,info,dispose_window_paint);
    }
    return argand_panel_ops.paint(window->panel,paint,assigned);
}

static int32_t move_axis(int32_t origin, int64_t delta)
{
    const int64_t value = origin + delta;
    return value < INT32_MIN ? INT32_MIN : value > INT32_MAX ? INT32_MAX : (int32_t)value;
}

static uint32_t resize_axis(uint32_t extent, int64_t delta)
{
    const int64_t value = extent + delta;
    const int64_t maximum = (int64_t)INT32_MAX + 1;
    return value < 1 ? 1 : value > maximum ? (uint32_t)maximum : (uint32_t)value;
}

static void suspend_animation(WindowState *window)
{
    window->motion.active = false;
    ArgandTree *tree = (ArgandTree *)window->mount.tree;
    tree->nodes[window->mount.slot].deadline = (ArgandDeadline){0};
}

static DragKind drag_hit(const WindowState *window, const ArgandPlacement *place, ArgandCellPoint local)
{
    const WindowPaint *painted = place->paint_data;
    if (!painted || !window->framed || !floating(window)) return DRAG_NONE;
    const ArgandCellSize size = place->surface.bounds.size;
    if (painted->resize && window->resizable &&
        local.x == (int64_t)size.columns-1 && local.y == (int64_t)size.rows-1) return DRAG_RESIZE;
    if (painted->move && window->draggable && local.y == 0) return DRAG_MOVE;
    return DRAG_NONE;
}

static void start_drag(WindowState *window, const ArgandPlacement *place, const ArgandPointerInput *pointer,
                        DragKind kind, ArgandEventReply *reply)
{
    const ArgandTree *tree = window->mount.tree;
    const ArgandPlacement *parent = argand_tree_placement(tree,place->parent);
    if (!parent) return;
    const ArgandCellRect bounds = place->surface.bounds;
    const ArgandCellPoint origin = parent->surface.bounds.origin;
    const ArgandCellRect local = {{(int32_t)((int64_t)bounds.origin.x-origin.x),
                                   (int32_t)((int64_t)bounds.origin.y-origin.y)},bounds.size};
    suspend_animation(window);
    window->placement.floating = local;
    window->drag = (WindowDrag){kind,pointer->id,pointer->position,local};
    reply->focus = tree->nodes[window->mount.slot].options.focusable;
    reply->capture = ARGAND_CAPTURE_TAKE;
    reply->consume = true;
    reply->invalidate = ARGAND_INVALIDATE_LAYOUT;
}

static ArgandResult event_window(void *value, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    WindowState *window = value;
    const ArgandTree *tree = window->mount.tree;
    const ArgandEventPhase phase = argand_event_phase(context);
    if (event->kind == ARGAND_EVENT_FOCUS_GAIN && phase == ARGAND_EVENT_TARGET) raise_window(window);
    if (event->kind == ARGAND_EVENT_POINTER_CANCEL && event->data.pointer_cancel.id == window->drag.id)
        window->drag = (WindowDrag){0};
    if (event->kind == ARGAND_EVENT_POINTER_DOWN) {
        if (phase == ARGAND_EVENT_BUBBLE || window->placement.mode == ARGAND_WINDOW_MINIMIZED) return ARGAND_RESULT_OK;
        raise_window(window);
        if (event->data.pointer.button != ARGAND_BUTTON_PRIMARY ||
            phase != ARGAND_EVENT_TARGET || window->drag.kind != DRAG_NONE) return ARGAND_RESULT_OK;
        const ArgandPlacement *place = argand_tree_placement(tree,window->mount);
        ArgandCellPoint local;
        if (place && argand_event_local_position(context,&local)) {
            const DragKind kind = drag_hit(window,place,local);
            if (kind != DRAG_NONE) start_drag(window,place,&event->data.pointer,kind,reply);
        }
        return ARGAND_RESULT_OK;
    }
    if (phase != ARGAND_EVENT_TARGET || window->drag.kind == DRAG_NONE ||
        (event->kind != ARGAND_EVENT_POINTER_MOVE && event->kind != ARGAND_EVENT_POINTER_UP)) return ARGAND_RESULT_OK;
    const ArgandPointerInput pointer = event->data.pointer;
    if (pointer.id != window->drag.id || !argand_node_same(argand_tree_capture(tree,pointer.id),window->mount))
        return ARGAND_RESULT_OK;
    if (event->kind == ARGAND_EVENT_POINTER_UP && pointer.button != ARGAND_BUTTON_PRIMARY) return ARGAND_RESULT_OK;
    reply->consume = true;
    if (pointer.has_position && floating(window)) {
        ArgandCellRect rect = window->drag.base;
        const int64_t dx = (int64_t)pointer.position.x-window->drag.pointer.x;
        const int64_t dy = (int64_t)pointer.position.y-window->drag.pointer.y;
        if (window->drag.kind == DRAG_MOVE)
            rect.origin = (ArgandCellPoint){move_axis(rect.origin.x,dx),move_axis(rect.origin.y,dy)};
        else
            rect.size = (ArgandCellSize){resize_axis(rect.size.columns,dx),resize_axis(rect.size.rows,dy)};
        window->placement.floating = rect;
        reply->invalidate = ARGAND_INVALIDATE_LAYOUT;
    }
    if (event->kind == ARGAND_EVENT_POINTER_UP) {
        window->drag = (WindowDrag){0};
        if (pointer.pressed) reply->capture = ARGAND_CAPTURE_RELEASE;
    }
    return ARGAND_RESULT_OK;
}

static uint64_t linear_steps(uint64_t delta, ArgandTimeUs elapsed, ArgandTimeUs duration, uint64_t *remainder)
{
    const ArgandWideProduct numerator = argand_wide_product(delta,elapsed);
    if (!numerator.high) {
        *remainder = numerator.low % duration;
        return numerator.low / duration;
    }
    uint64_t low = 0, high = delta;
    while (low < high) {
        const uint64_t middle = low+(high-low+1)/2;
        const ArgandWideProduct trial = argand_wide_product(middle,duration);
        if (trial.high < numerator.high || (trial.high == numerator.high && trial.low <= numerator.low))
            low = middle;
        else high = middle-1;
    }
    /* A remainder smaller than the 64-bit denominator is the difference
     * of the low words, including any borrow across their boundary. */
    *remainder = numerator.low-argand_wide_product(low,duration).low;
    return low;
}

static int64_t linear_cell(int64_t from, int64_t to, ArgandTimeUs elapsed, ArgandTimeUs duration)
{
    if (from == to) return from;
    const bool ascending = from < to;
    const uint64_t delta = (uint64_t)(ascending ? to-from : from-to);
    uint64_t remainder;
    const int64_t steps = (int64_t)linear_steps(delta,elapsed,duration,&remainder);
    const int64_t base = ascending ? from+steps : from-steps;
    const uint64_t other = duration-remainder;
    const bool away = ascending ? base >= 0 : base <= 0;
    if (remainder > other || (remainder == other && away))
        return ascending ? base+1 : base-1;
    return base;
}

/* A spring passes its end: no window has fewer cells than one, or stands outside what a cell can say. */
static double eased_cell(double from, double to, double progress, double least, double most)
{
    return fmin(fmax(round(argand_animation_mix(from,to,progress)),least),most);
}

static ArgandCellRect sample_window(ArgandCellRect from, ArgandCellRect to, ArgandWindowAnimation timing, ArgandTimeUs elapsed)
{
    if (timing.easing == ARGAND_LINEAR) {
        return (ArgandCellRect){
            {(int32_t)linear_cell(from.origin.x,to.origin.x,elapsed,timing.duration),
             (int32_t)linear_cell(from.origin.y,to.origin.y,elapsed,timing.duration)},
            {(uint32_t)linear_cell(from.size.columns,to.size.columns,elapsed,timing.duration),
             (uint32_t)linear_cell(from.size.rows,to.size.rows,elapsed,timing.duration)}
        };
    }
    const double extent = (double)INT32_MAX+1;
    double progress;
    (void)argand_ease(timing.easing,argand_animation_progress(elapsed,timing.duration),&progress);
    return (ArgandCellRect){
        {(int32_t)eased_cell(from.origin.x,to.origin.x,progress,INT32_MIN,INT32_MAX),
         (int32_t)eased_cell(from.origin.y,to.origin.y,progress,INT32_MIN,INT32_MAX)},
        {(uint32_t)eased_cell(from.size.columns,to.size.columns,progress,1,extent),
         (uint32_t)eased_cell(from.size.rows,to.size.rows,progress,1,extent)}
    };
}

static ArgandResult update_window(void *value, ArgandUpdateInfo info, ArgandUpdateReply *reply)
{
    WindowState *window = value;
    WindowMotion *motion = &window->motion;
    if (!motion->active) return ARGAND_RESULT_OK;
    const ArgandWindowAnimation timing = motion->timing;
    if (info.now < timing.start) {
        reply->next = (ArgandDeadline){.scheduled=true,.at=timing.start};
        return ARGAND_RESULT_OK;
    }
    const ArgandTimeUs elapsed = info.now-timing.start;
    const ArgandCellRect to = timing.destination;
    if (elapsed >= timing.duration || info.motion == ARGAND_MOTION_REDUCED) {
        window->placement.floating = to;
        motion->active = false;
    } else {
        window->placement.floating = sample_window(motion->from,to,timing,elapsed);
        const ArgandTimeUs remaining = timing.duration-elapsed;
        reply->next = (ArgandDeadline){.scheduled=true,.at=info.now+(remaining < 16000 ? remaining : 16000)};
    }
    reply->invalidate = ARGAND_INVALIDATE_LAYOUT;
    return ARGAND_RESULT_OK;
}

static void dispose_window(void *value)
{
    WindowState *window = value;
    const ArgandAllocator allocator = window->allocator;
    if (window->panel) argand_panel_ops.dispose(window->panel);
    argand_release(&allocator,window,sizeof(*window),ARGAND_ALIGNMENT(WindowState));
}

static const ArgandComponentOps window_ops = {
    .measure=measure_window,.layout=arrange_window,.update=update_window,.paint=paint_window,.event=event_window,.dispose=dispose_window
};

ArgandResult argand_window_workspace_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                    ArgandCellSize preferred, ArgandNodeId *out)
{
    ArgandResult result = argand_control_validate_mount(tree,parent,out);
    if (result != ARGAND_RESULT_OK) return result;
    tree->busy = true;
    WindowWorkspace *workspace = argand_allocate(&tree->allocator,sizeof(*workspace),ARGAND_ALIGNMENT(WindowWorkspace));
    tree->busy = false;
    if (!workspace) return ARGAND_RESULT_ALLOCATION_FAILED;
    *workspace = (WindowWorkspace){.allocator=tree->allocator,.preferred=preferred};
    result = argand_tree_mount(tree,parent,&workspace_ops,workspace,mount,out);
    if (result == ARGAND_RESULT_OK) argand_tree_describes(tree, *out, argand_reading_holder);
    if (result != ARGAND_RESULT_OK) {
        tree->busy = true;
        dispose_workspace(workspace);
        tree->busy = false;
    }
    return result;
}

ArgandResult argand_window_workspace_set(ArgandTree *tree, ArgandNodeId node, ArgandCellSize preferred)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    const ArgandResult result = argand_node_validate(tree,node);
    if (result != ARGAND_RESULT_OK) return result;
    if (tree->nodes[node.slot].ops.measure != workspace_ops.measure) return ARGAND_RESULT_INVALID_ARGUMENT;
    WindowWorkspace *workspace = tree->nodes[node.slot].state;
    workspace->preferred = preferred;
    argand_tree_dirty(tree,ARGAND_INVALIDATE_LAYOUT);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_window_workspace_set_max_windows(ArgandTree *tree, ArgandNodeId node, uint32_t max_windows)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    const ArgandResult result = argand_node_validate(tree,node);
    if (result != ARGAND_RESULT_OK) return result;
    if (tree->nodes[node.slot].ops.measure != workspace_ops.measure) return ARGAND_RESULT_INVALID_ARGUMENT;
    WindowWorkspace *workspace = tree->nodes[node.slot].state;
    if (tree->nodes[node.slot].children > (max_windows ? max_windows : ARGAND_WINDOW_MAX_WINDOWS)) return ARGAND_RESULT_OUT_OF_RANGE;
    workspace->max_windows = max_windows;
    return ARGAND_RESULT_OK;
}

/* Room in the order for one window more, up to the workspace's limit: the order grows from the allocator before the
 * window goes in, so a window that is mounted always has its place. */
static ArgandResult room(ArgandTree *tree, WindowWorkspace *workspace, size_t windows)
{
    const size_t most = most_windows(workspace);
    if (windows >= most) return ARGAND_RESULT_OUT_OF_RANGE;
    if (windows < workspace->capacity) return ARGAND_RESULT_OK;
    size_t next = workspace->capacity ? workspace->capacity * 2 : 8;
    if (next > most) next = most;
    if (next > SIZE_MAX / sizeof(ArgandNodeId)) return ARGAND_RESULT_OUT_OF_RANGE;
    tree->busy = true;
    ArgandNodeId *grown = argand_allocate(&workspace->allocator,next*sizeof(ArgandNodeId),ARGAND_ALIGNMENT(ArgandNodeId));
    tree->busy = false;
    if (!grown) return ARGAND_RESULT_ALLOCATION_FAILED;
    for (size_t i = 0; i < workspace->count; ++i) grown[i] = workspace->order[i];
    tree->busy = true;
    if (workspace->order) argand_release(&workspace->allocator,workspace->order,workspace->capacity*sizeof(ArgandNodeId),ARGAND_ALIGNMENT(ArgandNodeId));
    tree->busy = false;
    workspace->order = grown;
    workspace->capacity = next;
    return ARGAND_RESULT_OK;
}

static ArgandResult describe_window(const void *value, ReadingContext *context, ArgandCellSize assigned)
{
    (void)assigned;
    const WindowState *window = value;
    const ArgandResult result = argand_reading_say(context,&(ReadingPart){.role=ARGAND_ROLE_WINDOW,.name=argand_panel_state_title(window->panel)});
    argand_reading_in(context);
    return result;
}

ArgandResult argand_window_mount(ArgandTree *tree, ArgandNodeId workspace, ArgandMountOptions mount,
                          const ArgandWindowOptions *options, ArgandNodeId *out)
{
    if (!tree || !out || !options || !valid_placement(options->placement)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    ArgandResult result = argand_node_validate(tree,workspace);
    if (result != ARGAND_RESULT_OK) return result;
    const ArgandNode *parent = &tree->nodes[workspace.slot];
    if (parent->ops.measure != workspace_ops.measure) return ARGAND_RESULT_INVALID_ARGUMENT;
    if ((result = room(tree,parent->state,parent->children)) != ARGAND_RESULT_OK) return result;
    tree->busy = true;
    WindowState *window = argand_allocate(&tree->allocator,sizeof(*window),ARGAND_ALIGNMENT(WindowState));
    if (!window) {
        tree->busy = false;
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    *window = (WindowState){.allocator=tree->allocator,.placement=options->placement,.framed=options->panel.framed,
                             .draggable=options->draggable,.resizable=options->resizable};
    result = argand_panel_state_create(&tree->allocator,&options->panel,&window->panel);
    tree->busy = false;
    if (result == ARGAND_RESULT_OK) result = argand_tree_mount(tree,workspace,&window_ops,window,mount,out);
    if (result != ARGAND_RESULT_OK) {
        tree->busy = true;
        dispose_window(window);
        tree->busy = false;
        return result;
    }
    window->mount = *out;
    argand_tree_describes(tree,*out,describe_window);
    raise_window(window);
    return ARGAND_RESULT_OK;
}

static ArgandResult get_window(const ArgandTree *tree, ArgandNodeId node, WindowState **out)
{
    void *state;
    const ArgandResult result = argand_control_lookup(tree,node,&window_ops,&state);
    if (result == ARGAND_RESULT_OK) *out = state;
    return result;
}

ArgandResult argand_window_set(ArgandTree *tree, ArgandNodeId node, ArgandWindowPlacement placement)
{
    if (!tree || !valid_placement(placement)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    WindowState *window;
    const ArgandResult result = get_window(tree,node,&window);
    if (result != ARGAND_RESULT_OK) return result;
    window->placement = placement;
    suspend_animation(window);
    window->drag = (WindowDrag){0};
    if (placement.mode == ARGAND_WINDOW_MAXIMIZED) raise_window(window);
    argand_tree_dirty(tree,ARGAND_INVALIDATE_LAYOUT);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_window_set_panel(ArgandTree *tree, ArgandNodeId node, const ArgandPanelOptions *options)
{
    if (!tree || !options) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    WindowState *window;
    ArgandResult result = get_window(tree,node,&window);
    if (result != ARGAND_RESULT_OK) return result;
    tree->busy = true;
    void *panel;
    result = argand_panel_state_create(&tree->allocator,options,&panel);
    if (result == ARGAND_RESULT_OK) {
        argand_panel_ops.dispose(window->panel);
        window->panel = panel;
        window->framed = options->framed;
        argand_tree_dirty(tree,ARGAND_INVALIDATE_LAYOUT);
    }
    tree->busy = false;
    return result;
}

ArgandResult argand_window_set_behavior(ArgandTree *tree, ArgandNodeId node, bool draggable, bool resizable)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    WindowState *window;
    const ArgandResult result = get_window(tree,node,&window);
    if (result != ARGAND_RESULT_OK) return result;
    window->draggable = draggable;
    window->resizable = resizable;
    argand_tree_dirty(tree,ARGAND_INVALIDATE_PAINT);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_window_get(const ArgandTree *tree, ArgandNodeId node, ArgandWindowState *out)
{
    if (!out) return ARGAND_RESULT_INVALID_ARGUMENT;
    WindowState *window;
    ArgandResult result = get_window(tree,node,&window);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandNodeGeometry geometry;
    result = argand_tree_geometry(tree,node,&geometry);
    if (result == ARGAND_RESULT_OK) *out = (ArgandWindowState){.requested=window->placement,.published=geometry,.animating=window->motion.active};
    return result;
}

ArgandResult argand_window_focus(ArgandTree *tree, ArgandNodeId node, ArgandNodeId target)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    WindowState *window;
    ArgandResult result = get_window(tree,node,&window);
    if (result != ARGAND_RESULT_OK) return result;
    if (window->placement.mode == ARGAND_WINDOW_MINIMIZED) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (argand_node_null(target)) target = node;
    else {
        result = argand_node_validate(tree,target);
        if (result != ARGAND_RESULT_OK) return result;
        const ArgandPlacement *ancestor = argand_tree_placement(tree,target);
        while (ancestor && !argand_node_same(ancestor->id,node))
            ancestor = argand_node_null(ancestor->parent) ? NULL : argand_tree_placement(tree,ancestor->parent);
        if (!ancestor) return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    result = argand_tree_set_focus(tree,target);
    if (result == ARGAND_RESULT_OK) raise_window(window);
    return result;
}

ArgandResult argand_window_animate(ArgandTree *tree, ArgandNodeId node, ArgandWindowAnimation animation)
{
    if (!tree || !valid_rect(animation.destination) || !argand_easing_valid(animation.easing)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    if (animation.duration > UINT64_MAX-animation.start) return ARGAND_RESULT_OUT_OF_RANGE;
    WindowState *window;
    const ArgandResult result = get_window(tree,node,&window);
    if (result != ARGAND_RESULT_OK) return result;
    if (!floating(window) || window->drag.kind != DRAG_NONE) return ARGAND_RESULT_WRONG_PHASE;
    window->motion = (WindowMotion){animation,window->placement.floating,true};
    const ArgandTimeUs due = animation.start > tree->watermark ? animation.start : tree->watermark;
    tree->nodes[node.slot].deadline = (ArgandDeadline){.scheduled=true,.at=due};
    return ARGAND_RESULT_OK;
}
