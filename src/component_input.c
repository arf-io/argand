#include "event_internal.h"
#include "finger_wheel.h"
#include "focus_internal.h"
#include "key_hold.h"
#include "reading_internal.h"
#include "surface_internal.h"

#include <argand/clipboard.h>
#include <argand/text.h>

static const ArgandPlacement *find_placement(const ArgandTree *tree, ArgandNodeId id)
{
    const ArgandSnapshot *snapshot = &tree->committed;
    if (id.slot >= snapshot->slots || !argand_node_live(tree, id)) return NULL;
    const ArgandPlacement *place = &snapshot->placements[id.slot];
    return place->placed && argand_node_same(place->id, id) ? place : NULL;
}

const ArgandPlacement *argand_tree_placement(const ArgandTree *tree, ArgandNodeId id)
{
    const ArgandPlacement *place = find_placement(tree, id);
    for (const ArgandPlacement *ancestor = place; ancestor && ancestor->parent.tree;) {
        ancestor = find_placement(tree, ancestor->parent);
        if (!ancestor) return NULL;
    }
    return place;
}

ArgandResult argand_tree_geometry(const ArgandTree *tree, ArgandNodeId id, ArgandNodeGeometry *out)
{
    if (!tree || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandResult result = argand_node_validate(tree, id);
    if (result != ARGAND_RESULT_OK) return result;
    const ArgandPlacement *place = argand_tree_placement(tree, id);
    *out = place ? (ArgandNodeGeometry){.parent = place->parent, .bounds = place->surface.bounds, .clip = place->surface.clip,
                                        .placed = true, .enabled = place->enabled} : (ArgandNodeGeometry){0};
    return ARGAND_RESULT_OK;
}

ArgandResult argand_tree_hit(const ArgandTree *tree, ArgandCellPoint position, ArgandNodeId *out)
{
    if (!tree || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandSnapshot *snapshot = &tree->committed;
    for (size_t i = snapshot->count; i; --i) {
        const uint32_t slot = snapshot->order[i-1].slot;
        const ArgandPlacement *place = &snapshot->placements[slot];
        if (place->enabled && tree->nodes[slot].options.hit_testable &&
            argand_surface_contains_frame(&place->surface, position) && argand_tree_placement(tree, place->id) &&
            !argand_tree_going(tree, slot)) {
            *out = place->id;
            return ARGAND_RESULT_OK;
        }
    }
    *out = (ArgandNodeId){0};
    return ARGAND_RESULT_OK;
}

static bool visible(const ArgandSurfaceView *surface)
{
    const ArgandCellRect clip = surface->clip;
    if (!clip.size.columns || !clip.size.rows) return false;
    const ArgandSurfaceView *ancestor = surface;
    while (ancestor && !ancestor->masked) ancestor = ancestor->parent;
    if (!ancestor) return true;
    for (int64_t y = clip.origin.y; y < (int64_t)clip.origin.y + clip.size.rows; ++y)
        for (int64_t x = clip.origin.x; x < (int64_t)clip.origin.x + clip.size.columns; ++x)
            if (argand_surface_contains_frame(surface, (ArgandCellPoint){(int32_t)x, (int32_t)y})) return true;
    return false;
}

bool argand_input_visible(const ArgandPlacement *place) { return visible(&place->surface); }

static bool eligible(const ArgandTree *tree, ArgandNodeId id)
{
    const ArgandPlacement *place = argand_tree_placement(tree, id);
    return place && place->enabled && !argand_tree_going(tree, id.slot) && visible(&place->surface);
}

static bool focusable(const ArgandTree *tree, ArgandNodeId id)
{
    return eligible(tree, id) && tree->nodes[id.slot].options.focusable;
}

ArgandEventPhase argand_event_phase(const ArgandEventContext *context)
{
    return context ? context->phase : ARGAND_EVENT_TARGET;
}

bool argand_event_local_position(const ArgandEventContext *context, ArgandCellPoint *out)
{
    ArgandLocalPosition position;
    if (!out || !argand_component_local_position(context, &position) ||
        position.x < INT32_MIN || position.x > INT32_MAX ||
        position.y < INT32_MIN || position.y > INT32_MAX) return false;
    *out = (ArgandCellPoint){(int32_t)position.x,(int32_t)position.y};
    return true;
}

bool argand_component_local_position(const ArgandEventContext *context, ArgandLocalPosition *out)
{
    if (!context || !context->has_position) return false;
    *out = context->local;
    return true;
}

struct ArgandGesture {
    ArgandGesture *next;
    bool finger;                /* Another finger's press elsewhere leaves it alone. */
    ArgandPointerId id;
    ArgandNodeId capture, cancelled;
    ArgandCancelReason reason;
    uint32_t pressed;
    bool suppressed;
    bool keyed;                  /* It is suppressed because it came down on a key to press: */
    ArgandNodeId key_node;
    ArgandFocusStop key;
    ArgandPressYield yield;     /* Of its capture, when fingers scroll. */
};

ARGAND_DECLARE_ALIGNMENT(ArgandGesture);

typedef const ArgandPlacement *ArgandRouteEntry;
ARGAND_DECLARE_ALIGNMENT(ArgandRouteEntry);

typedef struct RouteAction {
    ArgandEventReply target_reply;
    bool consumed, target_completed;
} RouteAction;

static ArgandResult finish_callback(ArgandEventContext *context, ArgandEventReply reply, ArgandResult result)
{
    ArgandTree *tree = context->tree;
    if (result == ARGAND_RESULT_OK) result = context->failure;
    if (result == ARGAND_RESULT_OK &&
        (reply.invalidate < ARGAND_INVALIDATE_NONE || reply.invalidate > ARGAND_INVALIDATE_LAYOUT ||
         reply.capture < ARGAND_CAPTURE_KEEP || reply.capture > ARGAND_CAPTURE_RELEASE ||
         reply.yield < ARGAND_PRESS_KEEPS || reply.yield > ARGAND_PRESS_YIELDS))
        result = ARGAND_RESULT_INVALID_ARGUMENT;
    argand_component_end_copy(context, result == ARGAND_RESULT_OK);
    if (result != ARGAND_RESULT_OK) {
        argand_component_discard_pending_intents(context);
        return result;
    }
    argand_tree_dirty_stock(tree, context->source.slot, reply.invalidate);
    ArgandNode *node = &tree->nodes[context->source.slot];
    if (reply.next.scheduled && (!node->deadline.scheduled || reply.next.at < node->deadline.at)) node->deadline = reply.next;
    argand_component_commit_pending_intents(context);
    return ARGAND_RESULT_OK;
}

static bool is_pointer(ArgandEventKind kind)
{
    return kind == ARGAND_EVENT_POINTER_DOWN || kind == ARGAND_EVENT_POINTER_MOVE ||
           kind == ARGAND_EVENT_POINTER_UP;
}

static void localize(ArgandEventContext *context, const ArgandPlacement *place, const ArgandEvent *event)
{
    ArgandCellPoint point;
    if (event->kind == ARGAND_EVENT_WHEEL) point = event->data.wheel.position;
    else if (is_pointer(event->kind) && event->data.pointer.has_position)
        point = event->data.pointer.position;
    else return;
    context->local = (ArgandLocalPosition){(int64_t)point.x - place->surface.bounds.origin.x,
                                           (int64_t)point.y - place->surface.bounds.origin.y};
    context->has_position = true;
}

static void notify(ArgandTree *tree, ArgandNodeId id, ArgandEvent event)
{
    if (argand_node_null(id)) return;
    const ArgandNode *node = &tree->nodes[id.slot];
    if (!node->ops.event) return;
    ArgandEventContext context = {.tree=tree,.source=id,.event=&event,.phase=ARGAND_EVENT_TARGET};
    const ArgandPlacement *place = argand_tree_placement(tree, id);
    if (place) localize(&context, place, &event);
    ArgandEventReply reply = {0};
    const ArgandResult result = node->ops.event(node->state, &context, &event, &reply);
    (void)finish_callback(&context, reply, result);
}

static ArgandGesture **gesture_link(ArgandTree *tree, ArgandPointerId id)
{
    ArgandGesture **link = &tree->gestures;
    while (*link && (*link)->id < id) link = &(*link)->next;
    return link;
}

static void release_gesture(ArgandTree *tree, ArgandGesture **link)
{
    ArgandGesture *gesture = *link;
    *link = gesture->next;
    argand_release(&tree->allocator, gesture, sizeof(*gesture), ARGAND_ALIGNMENT(ArgandGesture));
}

void argand_tree_release_gestures(ArgandTree *tree)
{
    while (tree->gestures) release_gesture(tree, &tree->gestures);
    argand_finger_groups_release(tree);
}

ArgandNodeId argand_tree_hover(const ArgandTree *tree) { return tree ? tree->hover : (ArgandNodeId){0}; }
ArgandNodeId argand_tree_pressed(const ArgandTree *tree) { return tree ? tree->pressed : (ArgandNodeId){0}; }

ArgandNodeId argand_tree_capture(const ArgandTree *tree, ArgandPointerId pointer)
{
    const ArgandGesture *gesture = tree ? tree->gestures : NULL;
    while (gesture && gesture->id < pointer) gesture = gesture->next;
    return gesture && gesture->id == pointer ? gesture->capture : (ArgandNodeId){0};
}

static void mark_cancelled(ArgandGesture *gesture, ArgandCancelReason reason)
{
    gesture->cancelled = gesture->capture;
    gesture->capture = (ArgandNodeId){0};
    gesture->reason = reason;
    gesture->suppressed = gesture->pressed != 0;
}

static void notify_cancelled(ArgandTree *tree, ArgandGesture *gesture, ArgandTimeUs time)
{
    const ArgandNodeId cancelled = gesture->cancelled;
    gesture->cancelled = (ArgandNodeId){0};
    notify(tree, cancelled, (ArgandEvent){.kind=ARGAND_EVENT_POINTER_CANCEL,.at=time,
                                     .data.pointer_cancel={.id=gesture->id,.reason=gesture->reason}});
}

static ArgandResult route(ArgandTree *tree, ArgandNodeId target, const ArgandEvent *event,
                          const ArgandGesture *gesture, RouteAction *action);

/* A release that no host sent, for a component that had the focus, and on the way that its press came. */
static void release_key(ArgandTree *tree, ArgandNodeId target, ArgandHeldKey key, ArgandTimeUs time)
{
    const ArgandEvent event = {.kind=ARGAND_EVENT_KEY,.at=time,
                               .data.key={.key=key.key,.state=ARGAND_KEY_RELEASE,.place=key.place}};
    RouteAction action = {0};
    if (argand_tree_placement(tree, target)) (void)route(tree, target, &event, NULL, &action);
    else notify(tree, target, event);
}

static void let_go(ArgandTree *tree, ArgandNodeId target, ArgandTimeUs time)
{
    ArgandHeldKey keys[ARGAND_KEYS_DOWN_LIMIT];
    const size_t count = argand_keys_take(&tree->keys, keys);
    for (size_t i = 0; i < count; ++i) release_key(tree, target, keys[i], time);
}

static void notify_focus(ArgandTree *tree, ArgandNodeId prior, ArgandCancelReason reason, ArgandTimeUs time)
{
    if (argand_node_same(prior, tree->focus)) return;
    if (!argand_node_null(prior)) let_go(tree, prior, time);
    notify(tree, prior, (ArgandEvent){.kind=ARGAND_EVENT_FOCUS_LOSS,.at=time,.data.reason=reason});
    notify(tree, tree->focus, (ArgandEvent){.kind=ARGAND_EVENT_FOCUS_GAIN,.at=time});
}

/* beside: a finger went down on what takes the focus, and the fingers that hold something go on holding it. */
static void change_focus(ArgandTree *tree, ArgandNodeId focus, ArgandTimeUs time, bool beside)
{
    const ArgandNodeId prior = tree->focus;
    if (argand_node_same(prior, focus)) return;
    tree->focus = focus;
    if (!argand_node_null(prior)) {
        for (ArgandGesture *g = tree->gestures; g; g = g->next)
            if (argand_node_same(g->capture, prior) && !(beside && g->finger)) mark_cancelled(g, ARGAND_CANCEL_FOCUS_LOSS);
        for (ArgandGesture *g = tree->gestures; g; g = g->next) notify_cancelled(tree, g, time);
    }
    notify_focus(tree, prior, ARGAND_CANCEL_FOCUS_LOSS, time);
}

static ArgandCancelReason loss_reason(const ArgandTree *tree, ArgandNodeId id)
{
    return argand_node_live(tree, id) ? ARGAND_CANCEL_INELIGIBLE : ARGAND_CANCEL_REMOVED;
}

static void settle_scope(ArgandTree *tree);
static ArgandNodeId active_scope(const ArgandTree *tree);
static bool within(const ArgandTree *tree, ArgandNodeId node, ArgandNodeId root);

/* Where focus goes from a part that was hidden: the next one that takes it in the order of Tab, or else the one before,
 * or else none. */
static ArgandNodeId beside(const ArgandTree *tree, ArgandNodeId gone)
{
    const ArgandNodeId scope = active_scope(tree);
    ArgandNodeId before = {0};
    bool past = false;
    for (uint32_t slot = tree->root; slot != ARGAND_NO_SLOT; slot = argand_tree_preorder(tree, tree->root, slot, true)) {
        const ArgandNodeId id = argand_node_ref(tree, slot);
        if (slot == gone.slot) past = true;
        if (!focusable(tree, id) || (!argand_node_null(scope) && !within(tree, id, scope))) continue;
        if (past) return id;
        before = id;
    }
    return before;
}

void argand_tree_prune_input_restoring(ArgandTree *tree, ArgandNodeId restore)
{
    const ArgandNodeId prior = tree->focus;
    /* What Tab just went to comes into view with the next publish. */
    const bool coming = tree->tab.coming && argand_node_same(prior, tree->tab.node) && argand_node_live(tree, prior) && tree->nodes[prior.slot].options.focusable && !argand_tree_unseen(tree, prior.slot);
    if (!argand_node_null(prior) && !coming && !focusable(tree, prior))
        tree->focus = argand_node_live(tree, prior) && (argand_tree_unseen(tree, prior.slot) || argand_tree_going(tree, prior.slot)) ? beside(tree, prior) : (ArgandNodeId){0};
    if (argand_node_null(tree->focus) && !argand_node_null(restore) && focusable(tree, restore)) {
        const ArgandNodeId scope = active_scope(tree);
        if (argand_node_null(scope) || within(tree, restore, scope)) tree->focus = restore;
    }
    settle_scope(tree);
    for (ArgandGesture *g = tree->gestures; g; g = g->next) {
        const ArgandNodeId owner = g->capture;
        if (argand_node_null(owner)) continue;
        if (!eligible(tree, owner)) mark_cancelled(g, loss_reason(tree, owner));
        else if (argand_node_same(owner, prior) && !argand_node_same(tree->focus, prior))
            mark_cancelled(g, ARGAND_CANCEL_FOCUS_LOSS);
    }
    for (ArgandGesture *g = tree->gestures; g; g = g->next) notify_cancelled(tree, g, tree->watermark);
    for (ArgandFingerGroup *group = tree->finger_groups, *next; group; group = next) {
        next = group->next;
        if (!eligible(tree, group->node)) argand_finger_group_drop(tree, group);
    }
    notify_focus(tree, prior, loss_reason(tree, prior), tree->watermark);
}

void argand_tree_prune_input(ArgandTree *tree)
{
    argand_tree_prune_input_restoring(tree, (ArgandNodeId){0});
}

ArgandResult argand_tree_set_focus(ArgandTree *tree, ArgandNodeId id)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    if (!argand_node_null(id)) {
        const ArgandResult result = argand_node_validate(tree, id);
        if (result != ARGAND_RESULT_OK) return result;
        if (!focusable(tree, id)) return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    argand_focus_given(tree, id);
    tree->busy = true;
    change_focus(tree, id, tree->watermark, false);
    tree->busy = false;
    return ARGAND_RESULT_OK;
}

ArgandNodeId argand_tree_focus(const ArgandTree *tree)
{
    /* What is drawn as focused while the focus is outside would be a second one on the screen. */
    return tree && !(tree->painting && tree->tab.outside) ? tree->focus : (ArgandNodeId){0};
}

/* Not when its press moved the focus: then it was let go already. */
static void release_made_key(ArgandTree *tree, ArgandNodeId target, const ArgandKeyInput *input, ArgandTimeUs at)
{
    ArgandHeldKey key;
    for (size_t i = 0; i < tree->keys.count; ++i)
        if (tree->keys.down[i].key == input->key && argand_keys_drop(&tree->keys, i, &key)) { release_key(tree, target, key, at); return; }
}

void argand_tree_expire_keys(ArgandTree *tree, ArgandTimeUs now)
{
    size_t at = 0;
    ArgandHeldKey key;
    for (ArgandDeadline next = argand_keys_deadline(&tree->keys, &at); next.scheduled && next.at <= now;
         next = argand_keys_deadline(&tree->keys, &at)) {
        if (!argand_keys_drop(&tree->keys, at, &key)) return;
        release_key(tree, tree->focus, key, now);
    }
}

ArgandResult argand_tree_let_go_keys(ArgandTree *tree, ArgandTimeUs at)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    tree->busy = true;
    let_go(tree, tree->focus, at);
    tree->busy = false;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_tree_set_key_releases(ArgandTree *tree, bool come)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    if (tree->keys.releases == come) return ARGAND_RESULT_OK;
    const ArgandResult result = argand_tree_let_go_keys(tree, tree->watermark);
    tree->keys.releases = come;
    tree->keys.gone_count = 0;
    return result;
}

ArgandResult argand_tree_set_key_hold(ArgandTree *tree, ArgandKeyHold hold)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    const bool ends = tree->keys.hold.repeats && !hold.repeats && !tree->keys.releases;
    const ArgandResult result = ends ? argand_tree_let_go_keys(tree, tree->watermark) : ARGAND_RESULT_OK;
    tree->keys.hold = hold;
    return result;
}

static bool within(const ArgandTree *tree, ArgandNodeId node, ArgandNodeId root)
{
    if (!argand_node_live(tree, node) || !argand_node_live(tree, root)) return false;
    for (uint32_t slot = node.slot; slot != ARGAND_NO_SLOT; slot = tree->nodes[slot].parent)
        if (slot == root.slot) return true;
    return false;
}

bool argand_input_within(const ArgandTree *tree, ArgandNodeId node, ArgandNodeId root) { return within(tree, node, root); }
bool argand_tree_has_focus_in(const ArgandTree *tree, uint32_t slot)
{
    return !argand_node_null(tree->focus) && within(tree, tree->focus, argand_node_ref(tree, slot));
}

/* The last eligible scope in traversal order, which paints above earlier ones. */
static ArgandNodeId active_scope(const ArgandTree *tree)
{
    const ArgandSnapshot *snapshot = &tree->committed;
    ArgandNodeId scope = {0};
    uint32_t slot = snapshot->count ? snapshot->order[0].slot : ARGAND_NO_SLOT;
    while (slot != ARGAND_NO_SLOT) {
        const ArgandPlacement *place = &snapshot->placements[slot];
        slot = place->traversal_next;
        if (argand_node_live(tree, place->id) && tree->nodes[place->id.slot].focus_scope && eligible(tree, place->id))
            scope = place->id;
    }
    return scope;
}

ArgandNodeId argand_tree_front(const ArgandTree *tree) { return active_scope(tree); }

static ArgandNodeId scope_entry(const ArgandTree *tree, ArgandNodeId scope)
{
    const ArgandSnapshot *snapshot = &tree->committed;
    uint32_t slot = snapshot->count ? snapshot->order[0].slot : ARGAND_NO_SLOT;
    while (slot != ARGAND_NO_SLOT) {
        const ArgandPlacement *place = &snapshot->placements[slot];
        slot = place->traversal_next;
        if (!argand_node_same(place->id, scope) && within(tree, place->id, scope) && focusable(tree, place->id))
            return place->id;
    }
    return focusable(tree, scope) ? scope : (ArgandNodeId){0};
}

static void settle_scope(ArgandTree *tree)
{
    const ArgandNodeId scope = active_scope(tree);
    if (argand_node_null(scope) || within(tree, tree->focus, scope)) return;
    const ArgandNodeId entry = scope_entry(tree, scope);
    if (!argand_node_null(entry)) tree->focus = entry;
}

void argand_tree_set_focus_scope(ArgandTree *tree, ArgandNodeId node, ArgandNodeId restore)
{
    tree->nodes[node.slot].focus_scope = true;
    tree->nodes[node.slot].focus_restore = restore;
}

ArgandResult argand_tree_focus_advance(ArgandTree *tree, bool reverse)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    tree->busy = true;
    bool used;
    const ArgandResult result = argand_focus_step(tree, reverse, tree->watermark, &used);
    tree->busy = false;
    return result;
}

static bool valid_route_reply(const ArgandTree *tree, ArgandNodeId id, ArgandEventPhase phase,
                               const ArgandEvent *event, const ArgandGesture *gesture, ArgandEventReply reply)
{
    if (phase != ARGAND_EVENT_TARGET) return !reply.focus && reply.capture == ARGAND_CAPTURE_KEEP;
    if (reply.focus && !focusable(tree, id)) return false;
    if (reply.capture == ARGAND_CAPTURE_KEEP) return true;
    if (!gesture || !is_pointer(event->kind)) return false;
    return reply.capture == ARGAND_CAPTURE_RELEASE ||
           (gesture->pressed && (argand_node_null(gesture->capture) || argand_node_same(gesture->capture, id)));
}

static ArgandResult deliver(ArgandTree *tree, const ArgandPlacement *place, ArgandEventPhase phase,
                            const ArgandEvent *event, const ArgandGesture *gesture, RouteAction *action)
{
    ArgandEventReply reply = {0};
    const ArgandNode *node = &tree->nodes[place->id.slot];
    if (node->ops.event) {
        ArgandEventContext context = {.tree=tree,.source=place->id,.event=event,.phase=phase};
        localize(&context, place, event);
        ArgandResult result = node->ops.event(node->state, &context, event, &reply);
        /* Nothing to let go of: the press went to a component that has gone since, or the release is of a second button. */
        if (phase == ARGAND_EVENT_TARGET && reply.capture == ARGAND_CAPTURE_RELEASE && !(gesture && argand_node_same(gesture->capture, place->id)))
            reply.capture = ARGAND_CAPTURE_KEEP;
        if (result == ARGAND_RESULT_OK && context.failure == ARGAND_RESULT_OK &&
            !valid_route_reply(tree, place->id, phase, event, gesture, reply))
            result = ARGAND_RESULT_INVALID_ARGUMENT;
        result = finish_callback(&context, reply, result);
        if (result != ARGAND_RESULT_OK) return result;
    }
    if (phase == ARGAND_EVENT_TARGET) {
        action->target_completed = node->ops.event != NULL;
        action->target_reply = reply;
    }
    action->consumed = reply.consume;
    return ARGAND_RESULT_OK;
}

static ArgandResult route(ArgandTree *tree, ArgandNodeId target, const ArgandEvent *event,
                          const ArgandGesture *gesture, RouteAction *action)
{
    const ArgandPlacement *leaf = argand_tree_placement(tree, target);
    if (!leaf) return ARGAND_RESULT_OK;
    const ArgandPlacement *storage[16];
    const ArgandPlacement **path = storage;
    size_t depth = 1;
    for (const ArgandPlacement *p = leaf; p->parent.tree;) {
        p = &tree->committed.placements[p->parent.slot];
        ++depth;
    }
    if (depth > sizeof(storage) / sizeof(storage[0])) {
        if (depth > SIZE_MAX / sizeof(*path)) return ARGAND_RESULT_OUT_OF_RANGE;
        path = argand_allocate(&tree->allocator, depth * sizeof(*path), ARGAND_ALIGNMENT(ArgandRouteEntry));
        if (!path) return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    path[0] = leaf;
    for (size_t i = 1; i < depth; ++i)
        path[i] = &tree->committed.placements[path[i-1]->parent.slot];
    ArgandResult result = ARGAND_RESULT_OK;
    for (size_t i = depth - 1; i && !action->consumed && result == ARGAND_RESULT_OK; --i)
        result = deliver(tree, path[i], ARGAND_EVENT_PREVIEW, event, gesture, action);
    if (!action->consumed && result == ARGAND_RESULT_OK)
        result = deliver(tree, leaf, ARGAND_EVENT_TARGET, event, gesture, action);
    for (size_t i = 1; i < depth && !action->consumed && result == ARGAND_RESULT_OK; ++i)
        result = deliver(tree, path[i], ARGAND_EVENT_BUBBLE, event, gesture, action);
    if (path != storage)
        argand_release(&tree->allocator, path, depth * sizeof(*path), ARGAND_ALIGNMENT(ArgandRouteEntry));
    return result;
}

static void apply_action(ArgandTree *tree, ArgandNodeId target, const RouteAction *action,
                          ArgandGesture *gesture, ArgandTimeUs time)
{
    if (gesture && action->target_reply.capture == ARGAND_CAPTURE_TAKE) {
        gesture->capture = target;
        gesture->yield = action->target_reply.yield;
    }
    if (gesture && action->target_reply.capture == ARGAND_CAPTURE_RELEASE) {
        if (gesture->pressed) {
            mark_cancelled(gesture, ARGAND_CANCEL_RELEASE);
            notify_cancelled(tree, gesture, time);
        } else gesture->capture = (ArgandNodeId){0};
    }
    if (action->target_reply.focus) change_focus(tree, target, time, gesture && gesture->finger);
}

static bool fingers_scroll(const ArgandTree *tree)
{
    return tree->finger_wheel.scroll != ARGAND_FINGER_SCROLL_OFF || tree->finger_wheel.pinch;
}

ArgandResult argand_tree_set_finger_wheel(ArgandTree *tree, ArgandFingerWheel wheel)
{
    if (!tree || wheel.scroll < ARGAND_FINGER_SCROLL_OFF || wheel.scroll > ARGAND_FINGER_SCROLL_ONE) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    if (tree->finger_wheel.scroll == wheel.scroll && tree->finger_wheel.pinch == wheel.pinch) return ARGAND_RESULT_OK;
    argand_finger_groups_release(tree);
    tree->finger_wheel = wheel;
    return ARGAND_RESULT_OK;
}

ArgandFingerWheel argand_tree_finger_wheel(const ArgandTree *tree)
{
    return tree ? tree->finger_wheel : (ArgandFingerWheel){0};
}

/* From here on the fingers of a group scroll, and what they pressed was no press. */
static void begin_scrolling(ArgandTree *tree, ArgandFingerGroup *group, ArgandTimeUs time)
{
    group->going = true;
    if (argand_node_same(tree->pressed, group->node)) tree->pressed = (ArgandNodeId){0};
    for (ArgandGesture *g = tree->gestures; g; g = g->next)
        if (argand_finger_group_has(group, g->id)) mark_cancelled(g, ARGAND_CANCEL_ROUTE_INTERRUPTED);
    for (ArgandGesture *g = tree->gestures; g; g = g->next) notify_cancelled(tree, g, time);
}

static bool presses(const ArgandTree *tree, const ArgandFingerGroup *group)
{
    for (const ArgandGesture *g = tree->gestures; g; g = g->next)
        if (!argand_node_null(g->capture) && argand_finger_group_has(group, g->id)) return true;
    return false;
}

static ArgandResult turn_wheel(ArgandTree *tree, ArgandNodeId node, const ArgandEvent *wheel, bool *used)
{
    RouteAction action = {0};
    const ArgandResult result = route(tree, node, wheel, NULL, &action);
    *used = *used || action.consumed;
    if (result == ARGAND_RESULT_OK) apply_action(tree, node, &action, NULL, wheel->at);
    return result;
}

/* A finger that may scroll moved. When it does, the gesture is suppressed. */
static ArgandResult scroll_by_finger(ArgandTree *tree, const ArgandEvent *event, ArgandGesture *gesture, ArgandDispatchResult *out)
{
    ArgandFingerGroup *group = argand_finger_group_of(tree, event->data.pointer.id);
    if (!group) return ARGAND_RESULT_OK;
    if (gesture->suppressed && !group->going) {
        /* Its press ended some other way, and what it does now is nothing. */
        argand_finger_group_leave(tree, gesture->id);
        return ARGAND_RESULT_OK;
    }
    const bool alone = argand_node_null(gesture->capture) || gesture->yield == ARGAND_PRESS_YIELDS;
    const ArgandFingerWay way = argand_finger_group_move(tree, group, event, alone);
    if (!way.columns && !way.rows && !way.notches) return ARGAND_RESULT_OK;
    if (!group->going && presses(tree, group)) begin_scrolling(tree, group, event->at);
    ArgandEvent wheel = {.kind = ARGAND_EVENT_WHEEL, .at = event->at, .data.wheel = {.position = group->at,
        .dx = way.columns, .dy = way.rows, .modifiers = event->data.pointer.modifiers & ~(uint32_t)ARGAND_MOD_CONTROL, .cells = true}};
    bool used = false;
    ArgandResult result = way.columns || way.rows ? turn_wheel(tree, group->node, &wheel, &used) : ARGAND_RESULT_OK;
    wheel.data.wheel = (ArgandWheelInput){.position = group->at, .dy = way.notches < 0 ? -1 : 1,
                                          .modifiers = event->data.pointer.modifiers | ARGAND_MOD_CONTROL};
    for (int32_t left = way.notches < 0 ? -way.notches : way.notches; left && result == ARGAND_RESULT_OK; --left)
        result = turn_wheel(tree, group->node, &wheel, &used);
    if (!group->going && used) begin_scrolling(tree, group, event->at);
    if (group->going) out->target = group->node;
    return result;
}

void argand_input_focus(ArgandTree *tree, ArgandNodeId node, ArgandTimeUs at) { change_focus(tree, node, at, false); }

ArgandResult argand_input_offer(ArgandTree *tree, ArgandNodeId node, const ArgandEvent *event, bool *consumed)
{
    RouteAction action = {0};
    const ArgandResult result = route(tree, node, event, NULL, &action);
    *consumed = action.consumed;
    if (result == ARGAND_RESULT_OK) apply_action(tree, node, &action, NULL, event->at);
    return result;
}

static ArgandResult admit_pointer(ArgandTree *tree, const ArgandEvent *event,
                                  ArgandGesture ***link_out, ArgandGesture **gesture_out)
{
    const ArgandPointerInput input = event->data.pointer;
    ArgandGesture **link = gesture_link(tree, input.id);
    ArgandGesture *gesture = *link && (*link)->id == input.id ? *link : NULL;
    const uint32_t old = gesture ? gesture->pressed : 0;
    uint32_t expected = old;
    if (event->kind == ARGAND_EVENT_POINTER_DOWN) {
        if (old & input.button) return ARGAND_RESULT_INVALID_ARGUMENT;
        expected |= input.button;
    } else if (event->kind == ARGAND_EVENT_POINTER_UP) {
        if (!(old & input.button)) return ARGAND_RESULT_INVALID_ARGUMENT;
        expected &= ~input.button;
    }
    if (expected != input.pressed) return ARGAND_RESULT_INVALID_ARGUMENT;
    const bool scrolls = event->kind == ARGAND_EVENT_POINTER_DOWN && input.kind == ARGAND_POINTER_FINGER && fingers_scroll(tree);
    if (scrolls && argand_finger_groups_reserve(tree) != ARGAND_RESULT_OK) return ARGAND_RESULT_ALLOCATION_FAILED;
    if (!gesture && expected) {
        gesture = argand_allocate(&tree->allocator, sizeof(*gesture), ARGAND_ALIGNMENT(ArgandGesture));
        if (!gesture) return ARGAND_RESULT_ALLOCATION_FAILED;
        *gesture = (ArgandGesture){.next=*link,.id=input.id,.finger=input.kind == ARGAND_POINTER_FINGER};
        *link = gesture;
    }
    if (gesture) gesture->pressed = expected;
    *link_out = link;
    *gesture_out = gesture;
    return ARGAND_RESULT_OK;
}

/* No host's: those number theirs from zero. */
#define KEYBOARD_POINTER ((ArgandPointerId)-1)

/* A key to press, where the pointer is. */
static bool key_at(ArgandTree *tree, const ArgandPointerInput *input, ArgandNodeId *node, ArgandFocusStop *stop)
{
    return input->has_position && argand_focus_key_at(tree, input->position, input->id != KEYBOARD_POINTER, node, stop);
}

/* A hint of a key takes the whole gesture. It is pressed when the pointer comes up where it went down. */
static void press_key(ArgandTree *tree, const ArgandEvent *event, ArgandGesture *gesture)
{
    const ArgandPointerInput *input = &event->data.pointer;
    if (gesture->suppressed ? !gesture->keyed : event->kind != ARGAND_EVENT_POINTER_DOWN || input->pressed != ARGAND_BUTTON_PRIMARY) return;
    if (!gesture->keyed) {
        gesture->keyed = gesture->suppressed = key_at(tree, input, &gesture->key_node, &gesture->key);
        return;
    }
    ArgandNodeId node;
    ArgandFocusStop stop;
    if (event->kind == ARGAND_EVENT_POINTER_UP && !input->pressed && input->button == ARGAND_BUTTON_PRIMARY && key_at(tree, input, &node, &stop) &&
        argand_node_same(node, gesture->key_node) && argand_focus_same_stop(&stop, &gesture->key)) argand_focus_press_stop(tree, &stop);
}

/* What a finger's press lets it do. */
static void note_press(ArgandTree *tree, const ArgandEvent *event, const ArgandGesture *gesture, const RouteAction *action)
{
    const ArgandNodeId node = argand_node_null(gesture->capture) ? tree->hover : gesture->capture;
    if (!argand_node_null(gesture->capture) && gesture->yield == ARGAND_PRESS_KEEPS) {
        if (action->target_reply.capture == ARGAND_CAPTURE_TAKE) argand_finger_group_leave(tree, gesture->id);
    } else if (event->kind == ARGAND_EVENT_POINTER_DOWN && !gesture->suppressed && !argand_node_null(node))
        argand_finger_group_join(tree, node, event);
}

static ArgandResult dispatch_pointer(ArgandTree *tree, const ArgandEvent *event, ArgandDispatchResult *out,
                                  bool *admitted)
{
    ArgandGesture **link;
    ArgandGesture *gesture;
    ArgandResult result = admit_pointer(tree, event, &link, &gesture);
    if (result != ARGAND_RESULT_OK) return result;
    *admitted = true;
    const ArgandPointerInput input = event->data.pointer;
    const bool final = gesture && !input.pressed;
    if (input.has_position) {
        if (argand_tree_hit(tree, input.position, &tree->hover) != ARGAND_RESULT_OK) tree->hover = (ArgandNodeId){0};
        tree->hover_at = input.position;
    }
    if (input.has_position) tree->hover_gone = false;
    else if (event->kind == ARGAND_EVENT_POINTER_MOVE) tree->hover_gone = true;
    const bool scrolls = gesture && gesture->finger && fingers_scroll(tree);
    if (scrolls && event->kind == ARGAND_EVENT_POINTER_DOWN && !argand_node_null(tree->hover)) {
        const ArgandFingerGroup *group = argand_finger_group_on(tree, tree->hover);
        if (group && group->going) {
            argand_finger_group_join(tree, tree->hover, event);
            gesture->suppressed = true;
            out->target = tree->hover;
        }
    } else if (scrolls && event->kind == ARGAND_EVENT_POINTER_MOVE) result = scroll_by_finger(tree, event, gesture, out);
    if (final) argand_finger_group_leave(tree, input.id);
    if (event->kind == ARGAND_EVENT_POINTER_DOWN && !(input.pressed & ~input.button) && !gesture->suppressed) tree->pressed = tree->hover;
    if (gesture) press_key(tree, event, gesture);
    if (final || (gesture && gesture->keyed)) tree->pressed = (ArgandNodeId){0};
    if (result != ARGAND_RESULT_OK) return result;
    if (gesture && gesture->suppressed) out->consumed = true;
    else {
        const ArgandNodeId before = gesture ? gesture->capture : (ArgandNodeId){0};
        out->target = before;
        if (argand_node_null(before) && input.has_position)
            (void)argand_tree_hit(tree, input.position, &out->target);
        RouteAction action = {0};
        result = route(tree, out->target, event, gesture, &action);
        out->consumed = action.consumed;
        if (gesture && event->kind == ARGAND_EVENT_POINTER_UP && !argand_node_null(before) && !action.target_completed) {
            mark_cancelled(gesture, ARGAND_CANCEL_ROUTE_INTERRUPTED);
            notify_cancelled(tree, gesture, event->at);
        } else if (final) {
            gesture->capture = (ArgandNodeId){0};
        }
        if (result == ARGAND_RESULT_OK) apply_action(tree, out->target, &action, gesture, event->at);
        if (scrolls && !final) note_press(tree, event, gesture, &action);
    }
    if (final) release_gesture(tree, link);
    return result;
}

ArgandResult argand_input_click(ArgandTree *tree, ArgandNodeId node, ArgandCellPoint at, ArgandTimeUs time, bool *taken)
{
    const ArgandNodeId hover = tree->hover;
    const ArgandCellPoint hover_at = tree->hover_at;
    const bool hover_gone = tree->hover_gone;
    ArgandEvent event = {.kind = ARGAND_EVENT_POINTER_MOVE, .at = time, .data.pointer = {.id = KEYBOARD_POINTER, .position = at, .has_position = true}};
    ArgandDispatchResult out = {0};
    bool admitted;
    ArgandResult result = dispatch_pointer(tree, &event, &out, &admitted);
    if (result == ARGAND_RESULT_OK) {
        event.kind = ARGAND_EVENT_POINTER_DOWN;
        event.data.pointer.button = event.data.pointer.pressed = ARGAND_BUTTON_PRIMARY;
        out.consumed = false;
        result = dispatch_pointer(tree, &event, &out, &admitted);
        *taken = out.consumed;
    }
    if (result == ARGAND_RESULT_OK) {
        event.kind = ARGAND_EVENT_POINTER_UP;
        event.data.pointer.pressed = 0;
        out.consumed = false;
        result = dispatch_pointer(tree, &event, &out, &admitted);
        *taken |= out.consumed;
    }
    ArgandGesture **link = gesture_link(tree, KEYBOARD_POINTER);
    if (*link && (*link)->id == KEYBOARD_POINTER) release_gesture(tree, link);   /* It failed between the two. */
    tree->hover = hover;
    tree->hover_at = hover_at;
    tree->hover_gone = hover_gone;
    /* The pointer of the keyboard is gone. Where the mouse rests on the component, it is still there. */
    if (argand_node_live(tree, node))
        notify(tree, node, (ArgandEvent){.kind = ARGAND_EVENT_POINTER_MOVE, .at = time, .data.pointer = {
            .id = KEYBOARD_POINTER, .position = hover_at, .has_position = !hover_gone && argand_node_same(hover, node)}});
    return result;
}

static void dispatch_cancel(ArgandTree *tree, const ArgandEvent *event)
{
    if (event->kind == ARGAND_EVENT_POINTER_CANCEL) {
        const ArgandPointerCancel cancel = event->data.pointer_cancel;
        ArgandGesture **link = gesture_link(tree, cancel.id);
        ArgandGesture *gesture = *link;
        if (gesture && gesture->id == cancel.id) {
            const ArgandNodeId capture = gesture->capture;
            argand_finger_group_leave(tree, cancel.id);
            release_gesture(tree, link);
            notify(tree, capture, *event);
        }
        return;
    }

    const ArgandNodeId prior = tree->focus;
    tree->focus = (ArgandNodeId){0};
    tree->pressed = (ArgandNodeId){0};
    for (ArgandGesture *g = tree->gestures; g; g = g->next) {
        mark_cancelled(g, event->data.reason);
        g->pressed = 0;
    }
    for (ArgandGesture *g = tree->gestures; g; g = g->next) notify_cancelled(tree, g, event->at);
    argand_tree_release_gestures(tree);
    notify_focus(tree, prior, event->data.reason, event->at);
    /* The keyboard is somewhere else now, and says nothing more of these. */
    tree->keys.count = tree->keys.gone_count = 0;
}

static bool traversal_key(const ArgandEvent *event)
{
    if (event->kind != ARGAND_EVENT_KEY) return false;
    const ArgandKeyInput key = event->data.key;
    const uint32_t allowed = ARGAND_MOD_SHIFT | ARGAND_MOD_NUM_LOCK | ARGAND_MOD_CAPS_LOCK;
    return key.key == ARGAND_KEY_TAB && key.state != ARGAND_KEY_RELEASE && !(key.modifiers & ~allowed);
}

/* A key no component used, as the clipboard event it asks for. A paste is the host's to send: it has the text. */
static ArgandResult clipboard_event(ArgandTree *tree, const ArgandEvent *event, const ArgandDispatchPolicy *policy,
                                    ArgandNodeId target, bool *consumed)
{
    ArgandEvent asked = {.at = event->at};
    if (!policy || !policy->clipboard || event->kind != ARGAND_EVENT_KEY ||
        !argand_clipboard_key(&event->data.key, &asked.kind) || asked.kind == ARGAND_EVENT_PASTE) return ARGAND_RESULT_OK;
    RouteAction action = {0};
    const ArgandResult result = route(tree, target, &asked, NULL, &action);
    *consumed = action.consumed;
    if (result == ARGAND_RESULT_OK) apply_action(tree, target, &action, NULL, event->at);
    return result;
}

/* A reserved copy key copies what is selected, and is the program's only when nothing is. */
static ArgandResult dispatch_reserved(ArgandTree *tree, const ArgandEvent *event, const ArgandDispatchPolicy *policy,
                                      ArgandDispatchResult *out)
{
    ArgandEventKind wanted;
    if (!argand_clipboard_key(&event->data.key, &wanted) || wanted != ARGAND_EVENT_COPY) return ARGAND_RESULT_OK;
    bool consumed = false;
    const ArgandNodeId target = argand_focus_key_target(tree);
    const ArgandResult result = clipboard_event(tree, event, policy, target, &consumed);
    if (consumed) *out = (ArgandDispatchResult){.target = target, .consumed = true};
    return result;
}

static ArgandResult dispatch_regular(ArgandTree *tree, const ArgandEvent *event, ArgandByteView key_text,
                                  const ArgandDispatchPolicy *policy, ArgandDispatchResult *out)
{
    if (event->kind == ARGAND_EVENT_WHEEL)
        (void)argand_tree_hit(tree, event->data.wheel.position, &out->target);
    else if (event->kind == ARGAND_EVENT_RESIZE) {
        const ArgandSnapshot *snapshot = &tree->committed;
        if (snapshot->count) {
            const ArgandPlacement *root = &snapshot->placements[snapshot->order[0].slot];
            if (root->enabled && argand_node_live(tree, root->id)) out->target = root->id;
        }
    } else out->target = event->kind == ARGAND_EVENT_KEY ? argand_focus_key_target(tree) : tree->focus;

    const bool tabs = policy && policy->traverse_focus && event->kind == ARGAND_EVENT_KEY, tab = tabs && traversal_key(event);
    const bool reverse = tab && (event->data.key.modifiers & ARGAND_MOD_SHIFT) != 0;
    if (tab && argand_focus_takes_tab(tree)) {
        const ArgandResult moved = argand_focus_step(tree, reverse, event->at, &out->consumed);
        out->target = tree->focus;
        return moved;
    }
    if (tabs && !tab) {
        const ArgandResult pressed = argand_focus_press(tree, event, &out->consumed);
        if (pressed != ARGAND_RESULT_OK || out->consumed) return pressed;
    }

    RouteAction action = {0};
    ArgandResult result = route(tree, out->target, event, NULL, &action);
    out->consumed = action.consumed;
    if (result != ARGAND_RESULT_OK) return result;
    apply_action(tree, out->target, &action, NULL, event->at);
    if (action.consumed) {
        if (event->kind == ARGAND_EVENT_KEY) argand_focus_key_used(tree, event->data.key.key);
        return ARGAND_RESULT_OK;
    }
    result = clipboard_event(tree, event, policy, argand_focus_key_target(tree), &out->consumed);
    if (result != ARGAND_RESULT_OK || out->consumed) return result;
    if (tab) result = argand_focus_step(tree, reverse, event->at, &out->consumed);
    else if (key_text.count) {
        const ArgandEvent text = {.kind=ARGAND_EVENT_TEXT,.at=event->at,.data.text=key_text};
        RouteAction text_action = {0};
        const ArgandNodeId target = argand_focus_key_target(tree);
        result = route(tree, target, &text, NULL, &text_action);
        out->text_delivered = text_action.target_completed;
        tree->text_used = text_action.consumed;
        if (result == ARGAND_RESULT_OK) apply_action(tree, target, &text_action, NULL, event->at);
        if (text_action.consumed) argand_focus_typed(tree);
    }
    return result;
}

ArgandResult argand_key_policy_check(const ArgandDispatchPolicy *policy, const ArgandKeyInput *input, bool *reserved)
{
    if (!policy || !policy->reserved_count) return ARGAND_RESULT_OK;
    if (!policy->reserved) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (policy->reserved_count > SIZE_MAX / sizeof(*policy->reserved))
        return ARGAND_RESULT_OUT_OF_RANGE;
    for (size_t i = 0; i < policy->reserved_count; ++i) {
        const ArgandKeyChord chord = policy->reserved[i];
        const ArgandEvent key = {.kind=ARGAND_EVENT_KEY,.data.key={.key=chord.key,.modifiers=chord.modifiers,.state=ARGAND_KEY_PRESS}};
        const ArgandResult result = argand_event_validate(&key);
        if (result != ARGAND_RESULT_OK) return result;
        if (input && input->key == chord.key && input->modifiers == chord.modifiers)
            *reserved = true;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult check_dispatch(const ArgandTree *tree, const ArgandEvent *event, ArgandByteView key_text,
                                   const ArgandDispatchPolicy *policy, bool *reserved)
{
    ArgandResult result = argand_event_validate(event);
    if (result != ARGAND_RESULT_OK) return result;
    if (event->kind == ARGAND_EVENT_FOCUS_GAIN || event->kind == ARGAND_EVENT_FOCUS_LOSS)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (key_text.count) {
        if (event->kind != ARGAND_EVENT_KEY || event->data.key.state == ARGAND_KEY_RELEASE)
            return ARGAND_RESULT_INVALID_ARGUMENT;
        result = argand_utf8_validate(key_text, NULL);
        if (result != ARGAND_RESULT_OK) return result;
    }
    if (event->kind != ARGAND_EVENT_KEY) return ARGAND_RESULT_OK;
    result = argand_key_policy_check(policy, &event->data.key, reserved);
    /* The press went to the tree, so the release does, whatever is held besides by now. */
    if (*reserved && event->data.key.state == ARGAND_KEY_RELEASE && argand_keys_is_down(&tree->keys, &event->data.key))
        *reserved = false;
    return result;
}

ArgandResult argand_tree_dispatch(ArgandTree *tree, const ArgandEvent *event, ArgandByteView key_text,
                           const ArgandDispatchPolicy *policy, ArgandDispatchResult *out)
{
    if (!tree || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    ArgandDispatchResult report = {0};
    ArgandResult result = check_dispatch(tree, event, key_text, policy, &report.reserved);
    if (result != ARGAND_RESULT_OK) return result;
    (void)argand_focus_making(tree, event);
    if (report.reserved && !policy->clipboard) {
        *out = report;
        return ARGAND_RESULT_OK;
    }
    ArgandEvent key;
    ArgandNodeId typed = {0};
    if (event->kind == ARGAND_EVENT_KEY && !report.reserved) {
        key = *event;
        /* No finger is on the key that a hint presses, and nobody says when it is let go. */
        if (tree->tab.making && tree->keys.releases && !argand_keys_is_down(&tree->keys, &key.data.key)) typed = argand_focus_key_target(tree);
        if (argand_keys_note(&tree->keys, &key.data.key, event->at) == ARGAND_KEY_WAS_GONE) {
            *out = (ArgandDispatchResult){.consumed = true};
            return ARGAND_RESULT_OK;
        }
        event = &key;
    }
    tree->busy = true;
    tree->text_used = false;
    tree->clipboard = policy && policy->clipboard;
    bool admitted = true;
    if (report.reserved) result = dispatch_reserved(tree, event, policy, &report);
    else if (is_pointer(event->kind)) {
        admitted = false;
        result = dispatch_pointer(tree, event, &report, &admitted);
        if (admitted && event->kind == ARGAND_EVENT_POINTER_DOWN) {
            const ArgandGesture *gesture = *gesture_link(tree, event->data.pointer.id);
            argand_focus_pointed(tree, &event->data.pointer, gesture && gesture->id == event->data.pointer.id && gesture->keyed);
        }
    } else if (event->kind == ARGAND_EVENT_HOST_CANCEL || event->kind == ARGAND_EVENT_POINTER_CANCEL) {
        dispatch_cancel(tree, event);
    } else result = dispatch_regular(tree, event, key_text, policy, &report);
    if (!argand_node_null(typed)) release_made_key(tree, typed, &event->data.key, event->at);
    argand_tree_release_retired(tree);
    tree->busy = tree->clipboard = tree->tab.making = false;
    if (admitted) {
        report.copied = argand_tree_take_copied(tree);
        *out = report;
    }
    return result;
}
