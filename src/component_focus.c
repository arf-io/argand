#include <argand/focus.h>

#include "event_internal.h"
#include "focus_internal.h"
#include "frame_internal.h"
#include "reading_internal.h"
#include "terminal_internal.h"

#include <argand/color.h>
#include <argand/text.h>

#include <string.h>

ARGAND_DECLARE_ALIGNMENT(ArgandFocusStop);

/* What an ARGAND_STOP_KEY presses, the nth of its keys. */
static ArgandKeyInput key_of(const ArgandFocusStop *stop, uint32_t nth)
{
    return (ArgandKeyInput){.key = (uint32_t)stop->data + nth, .modifiers = (uint32_t)stop->id & 0xffff, .state = ARGAND_KEY_PRESS};
}
static uint32_t more_of(const ArgandFocusStop *stop) { return (uint32_t)stop->id >> 16; }

static bool key_known(const ArgandFocusStop *stop)
{
    if (stop->data <= 0 || stop->id < 0) return false;
    for (uint32_t i = 0; i < 2; ++i) {
        const ArgandEvent key = {.kind = ARGAND_EVENT_KEY, .data.key = key_of(stop, i ? more_of(stop) : 0)};
        if (argand_event_validate(&key) != ARGAND_RESULT_OK) return false;
    }
    return true;
}

ArgandResult argand_paint_stop(ArgandPaintContext *paint, const ArgandFocusStop *stop)
{
    if (!paint || !stop || (unsigned)stop->kind > ARGAND_STOP_KEY || (stop->kind == ARGAND_STOP_KEY && !key_known(stop))) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandPlacement *place = paint->placement;
    const ArgandAllocator *allocator = &place->id.tree->allocator;
    if (place->stop_count == place->stop_room) {
        if (place->stop_room > UINT32_MAX / 2) return ARGAND_RESULT_OUT_OF_RANGE;
        const uint32_t room = place->stop_room ? place->stop_room * 2 : 16;
        ArgandFocusStop *stops = argand_allocate(allocator, room * sizeof *stops, ARGAND_ALIGNMENT(ArgandFocusStop));
        if (!stops) return ARGAND_RESULT_ALLOCATION_FAILED;
        if (place->stop_count) memcpy(stops, place->stops, place->stop_count * sizeof *stops);
        argand_focus_release_stops(allocator, place);
        place->stops = stops;
        place->stop_room = room;
    }
    place->stops[place->stop_count] = *stop;
    /* Only what lies somewhere can be clicked or cover something. */
    if (stop->kind == ARGAND_STOP_ALONE || stop->kind == ARGAND_STOP_CHOSEN) place->stops[place->stop_count].bounds = (ArgandCellRect){0};
    ++place->stop_count;
    return ARGAND_RESULT_OK;
}

void argand_focus_release_stops(const ArgandAllocator *allocator, ArgandPlacement *place)
{
    argand_release(allocator, place->stops, place->stop_room * sizeof *place->stops, ARGAND_ALIGNMENT(ArgandFocusStop));
    place->stops = NULL;
    place->stop_room = 0;
}

/* ---- Which stops can be reached ------------------------------------------- */

static bool is_stop(const ArgandFocusStop *stop) { return stop->kind == ARGAND_STOP_CLICK || stop->kind == ARGAND_STOP_KEY; }

/* A key and something to click never are one, whatever their numbers. */
static bool same_stop(const ArgandFocusStop *a, const ArgandFocusStop *b)
{
    return a->section == b->section && a->id == b->id && a->data == b->data && (a->kind == ARGAND_STOP_KEY) == (b->kind == ARGAND_STOP_KEY);
}
bool argand_focus_same_stop(const ArgandFocusStop *a, const ArgandFocusStop *b) { return same_stop(a, b); }

/* The order of reading. */
static int compare(const ArgandFocusStop *a, const ArgandFocusStop *b)
{
    const int64_t apart[] = {(int64_t)a->section - b->section, (int64_t)a->bounds.origin.y - b->bounds.origin.y,
                             (int64_t)a->bounds.origin.x - b->bounds.origin.x, (int64_t)a->id - b->id, (int64_t)a->data - b->data};
    for (size_t i = 0; i < sizeof apart / sizeof *apart; ++i) if (apart[i]) return apart[i] < 0 ? -1 : 1;
    return 0;
}

static bool holds(ArgandCellRect rect, int64_t x, int64_t y)
{
    return x >= rect.origin.x && y >= rect.origin.y && x < (int64_t)rect.origin.x + rect.size.columns && y < (int64_t)rect.origin.y + rect.size.rows;
}

/* The part of a that is in b. */
static ArgandCellRect cut(ArgandCellRect a, ArgandCellRect b)
{
    const int64_t left = a.origin.x > b.origin.x ? a.origin.x : b.origin.x, top = a.origin.y > b.origin.y ? a.origin.y : b.origin.y;
    const int64_t a_right = (int64_t)a.origin.x + a.size.columns, b_right = (int64_t)b.origin.x + b.size.columns;
    const int64_t a_bottom = (int64_t)a.origin.y + a.size.rows, b_bottom = (int64_t)b.origin.y + b.size.rows;
    const int64_t right = a_right < b_right ? a_right : b_right, bottom = a_bottom < b_bottom ? a_bottom : b_bottom;
    if (right <= left || bottom <= top) return (ArgandCellRect){0};
    return (ArgandCellRect){{(int32_t)left, (int32_t)top}, {(uint32_t)(right - left), (uint32_t)(bottom - top)}};
}

/* A stop, or a node, in the cells of the frame, without what is outside the node. */
static ArgandCellRect in_frame(const ArgandPlacement *place, const ArgandFocusStop *stop)
{
    const ArgandCellRect node = place->surface.bounds;
    if (!stop) return node;
    const int64_t x = (int64_t)stop->bounds.origin.x + node.origin.x, y = (int64_t)stop->bounds.origin.y + node.origin.y;
    if (x < INT32_MIN || x > INT32_MAX || y < INT32_MIN || y > INT32_MAX) return (ArgandCellRect){0};
    return cut((ArgandCellRect){{(int32_t)x, (int32_t)y}, stop->bounds.size}, node);
}

/* Where what is said of the node begins to count: after the last dialog began. */
static uint32_t begins(const ArgandPlacement *place)
{
    for (uint32_t i = place->stop_count; i; --i) if (place->stops[i - 1].kind == ARGAND_STOP_ALONE) return i;
    return 0;
}

/* Whether a click at this cell of the frame is one on the stop. */
static bool open_at(const ArgandTree *tree, const ArgandPlacement *place, uint32_t index, int64_t x, int64_t y)
{
    const ArgandCellPoint origin = place->surface.bounds.origin;
    for (uint32_t i = index + 1; i < place->stop_count; ++i)
        if (holds(place->stops[i].bounds, x - origin.x, y - origin.y) && (!is_stop(&place->stops[i]) || !same_stop(&place->stops[i], &place->stops[index]))) return false;
    ArgandNodeId hit;
    return argand_tree_hit(tree, (ArgandCellPoint){(int32_t)x, (int32_t)y}, &hit) == ARGAND_RESULT_OK && argand_node_same(hit, place->id);
}

/* A cell of the frame where a click is one on the stop: the middle, or the first there is. */
static bool open_cell(const ArgandTree *tree, const ArgandPlacement *place, uint32_t index, ArgandCellPoint *out)
{
    const ArgandCellRect seen = cut(in_frame(place, &place->stops[index]), place->surface.clip);
    if (!seen.size.columns || !seen.size.rows) return false;
    ArgandCellPoint at = {seen.origin.x + (int32_t)(seen.size.columns / 2), seen.origin.y + (int32_t)(seen.size.rows / 2)};
    bool found = open_at(tree, place, index, at.x, at.y);
    for (uint32_t y = 0; y < seen.size.rows && !found; ++y)
        for (uint32_t x = 0; x < seen.size.columns && !found; ++x) {
            at = (ArgandCellPoint){seen.origin.x + (int32_t)x, seen.origin.y + (int32_t)y};
            found = open_at(tree, place, index, at.x, at.y);
        }
    if (found && out) *out = at;
    return found;
}

/* Bring a rectangle into every viewport it is in, or only see whether that can be done. */
static bool bring(ArgandTree *tree, const ArgandPlacement *place, ArgandCellRect rect, bool move)
{
    for (ArgandNodeId at = place->parent; at.tree;) {
        ArgandCellPoint by = {0};
        const ArgandPlacement *holder = argand_tree_placement(tree, at);
        if (!holder) return false;
        if (argand_viewport_bring(tree, at.slot, rect, move, &by)) {
            rect.origin.x += by.x;
            rect.origin.y += by.y;
        }
        const ArgandCellRect inside = cut(rect, holder->surface.bounds);
        if (!inside.size.columns || !inside.size.rows) return false;
        at = holder->parent;
    }
    return true;
}

static bool can_bring(const ArgandTree *tree, const ArgandPlacement *place, const ArgandFocusStop *stop)
{
    const ArgandCellRect rect = in_frame(place, stop);
    return rect.size.columns && rect.size.rows && !place->surface.masked && bring((ArgandTree *)tree, place, rect, false);
}

static bool reachable(const ArgandTree *tree, const ArgandPlacement *place, uint32_t index)
{
    const ArgandFocusStop *stop = &place->stops[index];
    if (!is_stop(stop) || index < begins(place)) return false;
    const ArgandCellRect rect = in_frame(place, stop), seen = cut(rect, place->surface.clip);
    if (seen.size.columns && seen.size.rows) return open_cell(tree, place, index, NULL);
    return tree->nodes[place->id.slot].options.hit_testable && can_bring(tree, place, stop);
}

/* Its first part that can be reached. */
static bool find_stop(const ArgandTree *tree, const ArgandPlacement *place, const ArgandFocusStop *like, uint32_t *out)
{
    bool found = false;
    for (uint32_t i = begins(place); i < place->stop_count; ++i)
        if (is_stop(&place->stops[i]) && same_stop(&place->stops[i], like) &&
            (!found || compare(&place->stops[i], &place->stops[*out]) < 0) && reachable(tree, place, i)) {
            *out = i;
            found = true;
        }
    return found;
}

static bool said(const ArgandPlacement *place, const ArgandFocusStop *like)
{
    for (uint32_t i = 0; i < place->stop_count; ++i)
        if (is_stop(&place->stops[i]) && same_stop(&place->stops[i], like)) return true;
    return false;
}

/* ---- Where Tab goes ------------------------------------------------------- */

static ArgandFocusState *state_of(ArgandTree *tree) { return &tree->tab; }

/* What has the focus is drawn otherwise while the focus is outside (argand_tree_focus). */
static void set_outside(ArgandTree *tree, bool outside)
{
    if (tree->tab.outside != outside && !argand_node_null(tree->focus)) argand_tree_dirty(tree, ARGAND_INVALIDATE_PAINT);
    tree->tab.outside = outside;
}

static bool here(const ArgandTree *tree)
{
    return !argand_node_null(tree->focus) && argand_node_same(tree->tab.node, tree->focus);
}

/* A place the focus can go to. */
typedef struct Spot {
    bool stop, waits;           /* Neither: the node itself. */
    ArgandFocusStop at;
    int32_t section;
} Spot;

/* The next stop of a node after one, NULL when Tab comes to the node, and in what section it is when that is not shown.
 * past: after everything of from's section. */
static bool next_stop(ArgandTree *tree, const ArgandPlacement *place, const ArgandFocusStop *from, bool past, bool reverse, bool asking, Spot *out)
{
    const ArgandFocusStop *best = NULL;
    for (uint32_t i = begins(place); i < place->stop_count; ++i) {
        const ArgandFocusStop *stop = &place->stops[i];
        if (!is_stop(stop)) continue;
        if (from && (same_stop(stop, from) || (past && stop->section == from->section) || (compare(stop, from) < 0) != reverse)) continue;
        if (best && (compare(stop, best) < 0) == reverse) continue;
        uint32_t first;
        if (find_stop(tree, place, stop, &first) && first == i) best = stop;
    }
    const ArgandNode *node = &tree->nodes[place->id.slot];
    *out = (Spot){.stop = best != NULL};
    if (best) out->at = *best;
    const int32_t left = from ? from->section : reverse ? INT32_MAX : INT32_MIN;
    if (!node->reveal || (best && from && best->section == left)) return best != NULL;
    int32_t section = 0;
    ArgandFocusReveal reveal = {.from = left, .reverse = reverse, .asking = true};
    if (!node->reveal(node->reveal_user, &reveal, &section)) return best != NULL;
    if (best && (reverse ? section < best->section : section > best->section)) return true;
    reveal.asking = false;
    if (!asking && !node->reveal(node->reveal_user, &reveal, &section)) return best != NULL;
    if (best && section == best->section) return true;
    *out = (Spot){.waits = true, .section = section};
    return true;
}

/* The first stop of a section, or the last. */
static bool stop_in(const ArgandTree *tree, const ArgandPlacement *place, int32_t section, bool reverse, ArgandFocusStop *out)
{
    const ArgandFocusStop *best = NULL;
    for (uint32_t i = begins(place); i < place->stop_count; ++i) {
        const ArgandFocusStop *stop = &place->stops[i];
        uint32_t first;
        if (!is_stop(stop) || stop->section != section || (best && (compare(stop, best) < 0) == reverse)) continue;
        if (find_stop(tree, place, stop, &first) && first == i) best = stop;
    }
    if (best) *out = *best;
    return best != NULL;
}

static bool takes_part(const ArgandTree *tree, ArgandNodeId id, ArgandNodeId scope)
{
    const ArgandPlacement *place = argand_tree_placement(tree, id);
    if (!place || !place->enabled) return false;
    const ArgandNode *node = &tree->nodes[id.slot];
    if (!node->options.focusable || node->tab == ARGAND_TAB_PASSED) return false;
    if (!argand_node_null(scope) && !argand_input_within(tree, id, scope)) return false;
    return argand_input_visible(place) || can_bring(tree, place, NULL);
}

/* The next node that takes part, or none at the end. */
static ArgandNodeId next_node(const ArgandTree *tree, ArgandNodeId from, ArgandNodeId scope, bool reverse)
{
    const ArgandSnapshot *snapshot = &tree->committed;
    ArgandNodeId last = {0};
    bool seen = argand_node_null(from);
    uint32_t slot = snapshot->count ? snapshot->order[0].slot : ARGAND_NO_SLOT;
    while (slot != ARGAND_NO_SLOT) {
        const ArgandPlacement *place = &snapshot->placements[slot];
        slot = place->traversal_next;
        if (argand_node_same(place->id, from)) {
            if (reverse) return last;
            seen = true;
            continue;
        }
        if ((!reverse && !seen) || !takes_part(tree, place->id, scope)) continue;
        if (!reverse) return place->id;
        last = place->id;
    }
    return reverse && argand_node_null(from) ? last : (ArgandNodeId){0};
}

static bool has_others(const ArgandTree *tree, ArgandNodeId scope)
{
    const ArgandNodeId first = next_node(tree, (ArgandNodeId){0}, scope, false);
    return !argand_node_same(first, scope) || !argand_node_null(next_node(tree, scope, scope, false));
}

static void take(ArgandTree *tree, ArgandNodeId node, const Spot *spot, bool reverse, ArgandTimeUs at)
{
    ArgandFocusState *state = state_of(tree);
    /* A hint of keys in a node of its own is about what the reader came from, also after a second hint. */
    if (!spot->stop || spot->at.kind != ARGAND_STOP_KEY) state->before = (ArgandNodeId){0};
    else if (!(here(tree) && state->placed && state->stop.kind == ARGAND_STOP_KEY) && !argand_node_same(tree->focus, node)) state->before = tree->focus;
    argand_input_focus(tree, node, at);
    const bool shown = state->framed || spot->stop || spot->waits;
    state->node = node;
    state->by_key = true;
    set_outside(tree, false);
    state->inside = state->clicked = false;
    state->placed = state->shown = spot->stop;
    state->waits = spot->waits;
    state->reverse = reverse;
    state->section = spot->section;
    if (spot->stop) state->stop = spot->at;
    if (shown) argand_tree_dirty(tree, ARGAND_INVALIDATE_PAINT);
    const ArgandPlacement *place = argand_tree_placement(tree, node);
    if (!place || spot->waits) return;
    const ArgandCellRect rect = in_frame(place, spot->stop ? &spot->at : NULL);
    state->coming = !argand_input_visible(place) || (spot->stop && !cut(rect, place->surface.clip).size.columns);
    (void)bring(tree, place, rect, true);
}

/* Offer Tab to a component that shows a tree of its own. */
static ArgandResult enter(ArgandTree *tree, ArgandNodeId node, bool reverse, ArgandTimeUs at, bool *used)
{
    *used = false;
    const ArgandPlacement *place = argand_tree_placement(tree, node);
    if (!place || !argand_input_visible(place)) return ARGAND_RESULT_OK;
    argand_input_focus(tree, node, at);
    const ArgandEvent event = {.kind = ARGAND_EVENT_KEY, .at = at, .data.key = {.key = ARGAND_KEY_TAB, .modifiers = reverse ? ARGAND_MOD_SHIFT : 0, .state = ARGAND_KEY_PRESS}};
    const ArgandResult result = argand_input_offer(tree, node, &event, used);
    if (result != ARGAND_RESULT_OK || !*used) return result;
    ArgandFocusState *state = state_of(tree);
    if (state->framed) argand_tree_dirty(tree, ARGAND_INVALIDATE_PAINT);
    state->node = node;
    state->by_key = state->inside = true;
    set_outside(tree, false);
    state->placed = state->shown = state->waits = false;
    return ARGAND_RESULT_OK;
}

/* One Tab. With asking nothing is changed, and *used only says whether it would stay in the tree. */
static ArgandResult step(ArgandTree *tree, bool reverse, bool asking, ArgandTimeUs at, bool *used)
{
    ArgandFocusState *state = state_of(tree);
    const ArgandNodeId scope = argand_tree_front(tree), focus = tree->focus;
    const bool leaves = state->options.leaves && argand_node_null(scope);
    ArgandNodeId node = {0};
    ArgandResult result = ARGAND_RESULT_OK;
    Spot spot;
    bool alone = false;          /* A dialog that is drawn within the node keeps the focus. */
    *used = true;
    if (!state->outside && takes_part(tree, focus, scope)) {
        const ArgandPlacement *place = argand_tree_placement(tree, focus);
        const bool inner = tree->nodes[focus.slot].tab == ARGAND_TAB_INNER, known = here(tree);
        const bool inside = known && state->inside, waits = known && state->waits, placed = known && state->placed;
        const ArgandFocusStop past = {.section = state->section};
        alone = begins(place) > 0;
        /* From nowhere it is asked first either way: the keys go to it, and it may have a focus of its own. */
        if (inner && (inside || (!waits && !placed))) {
            if (asking) return ARGAND_RESULT_OK;
            result = enter(tree, focus, reverse, at, used);
            if (result != ARGAND_RESULT_OK || *used) return result;
        }
        if (!(inside && reverse)) {
            if (next_stop(tree, place, waits ? &past : placed ? &state->stop : NULL, waits, reverse, asking, &spot)) {
                if (!asking) take(tree, focus, &spot, reverse, at);
                *used = true;
                return ARGAND_RESULT_OK;
            }
            if (inner && reverse) {
                if (asking) return ARGAND_RESULT_OK;
                result = enter(tree, focus, reverse, at, used);
                if (result != ARGAND_RESULT_OK || *used) return result;
            }
        }
        node = focus;
    }
    if (alone) {
        *used = true;
        if (next_stop(tree, argand_tree_placement(tree, focus), NULL, false, reverse, asking, &spot) && !asking) take(tree, focus, &spot, reverse, at);
        return ARGAND_RESULT_OK;
    }
    /* Each node once, and the one it began with once more, from its other end. */
    for (bool wrapped = argand_node_null(node);;) {
        node = next_node(tree, node, scope, reverse);
        if (argand_node_null(node)) {
            if (wrapped || leaves) break;
            wrapped = true;
            continue;
        }
        /* A window has the focus itself only while there is nothing in it to go to. */
        if (argand_node_same(node, scope) && has_others(tree, scope)) continue;
        const ArgandPlacement *place = argand_tree_placement(tree, node);
        const bool inner = tree->nodes[node.slot].tab == ARGAND_TAB_INNER;
        if (inner && asking) return ARGAND_RESULT_OK;
        if (inner && !reverse) {
            result = enter(tree, node, reverse, at, used);
            if (result != ARGAND_RESULT_OK || *used) return result;
        }
        bool found = next_stop(tree, place, NULL, false, reverse, asking, &spot);
        if (!found && inner && reverse) {
            result = enter(tree, node, reverse, at, used);
            if (result != ARGAND_RESULT_OK || *used) return result;
        }
        if (!found && !inner && !place->stop_count) {
            spot = (Spot){0};
            found = true;
        }
        if (found) {
            if (!asking) take(tree, node, &spot, reverse, at);
            *used = true;
            return ARGAND_RESULT_OK;
        }
        if (wrapped && argand_node_same(node, focus)) break;
    }
    *used = !leaves;
    if (asking) return ARGAND_RESULT_OK;
    if (state->framed) argand_tree_dirty(tree, ARGAND_INVALIDATE_PAINT);
    if (argand_node_live(tree, focus)) argand_input_focus(tree, focus, at);
    state->placed = state->shown = state->waits = state->inside = false;
    set_outside(tree, leaves);
    if (leaves) state->by_key = false;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_focus_step(ArgandTree *tree, bool reverse, ArgandTimeUs at, bool *used)
{
    return step(tree, reverse, false, at, used);
}

bool argand_focus_typing(ArgandTree *tree)
{
    const ArgandEvent empty = {.kind = ARGAND_EVENT_PASTE, .at = tree->watermark};
    const bool clipboard = tree->clipboard;
    bool typing = false;
    tree->clipboard = true;
    if (argand_input_offer(tree, tree->focus, &empty, &typing) != ARGAND_RESULT_OK) typing = false;
    tree->clipboard = clipboard;
    return typing;
}

bool argand_focus_takes_tab(ArgandTree *tree)
{
    if (tree->tab.outside) return true;          /* It comes in, and is not typed into what had the focus last. */
    const ArgandPlacement *place = argand_tree_placement(tree, tree->focus);
    if (!place) return true;
    const ArgandNode *node = &tree->nodes[place->id.slot];
    if (node->tab != ARGAND_TAB_AUTOMATIC) return node->tab != ARGAND_TAB_KEPT;
    if (here(tree) && (tree->tab.shown || tree->tab.waits)) return true;
    return (place->stop_count || node->reveal) && !argand_focus_typing(tree);
}

static void hide(ArgandTree *tree)
{
    ArgandFocusState *state = state_of(tree);
    if (state->framed) argand_tree_dirty(tree, ARGAND_INVALIDATE_PAINT);
    state->shown = state->waits = false;
}

ArgandResult argand_focus_press(ArgandTree *tree, const ArgandEvent *event, bool *used)
{
    *used = false;
    const ArgandFocusState *state = state_of(tree);
    const ArgandKeyInput key = event->data.key;
    if (state->making || !here(tree) || !(state->shown || state->waits) || (key.key != ARGAND_KEY_ENTER && key.key != ' ') ||
        (key.modifiers & ~(ARGAND_MOD_NUM_LOCK | ARGAND_MOD_CAPS_LOCK)) || (key.key == ' ' && argand_focus_typing(tree))) return ARGAND_RESULT_OK;
    *used = true;
    const ArgandPlacement *place = argand_tree_placement(tree, tree->focus);
    uint32_t index;
    ArgandCellPoint at;
    if (key.state != ARGAND_KEY_PRESS || !state->shown || !place || !find_stop(tree, place, &state->stop, &index) || !open_cell(tree, place, index, &at)) return ARGAND_RESULT_OK;
    if (state->stop.kind == ARGAND_STOP_KEY) {
        argand_focus_press_stop(tree, &state->stop);
        return ARGAND_RESULT_OK;
    }
    const bool typing = argand_focus_typing(tree);
    const ArgandNodeId node = place->id;
    bool taken = false;
    const ArgandResult result = argand_input_click(tree, node, at, event->at, &taken);
    if (result == ARGAND_RESULT_OK && !taken) tree->tab.untaken_click = node;
    /* What it opened to type into has its own caret, and the next Enter. */
    if (result == ARGAND_RESULT_OK && !typing && here(tree) && argand_focus_typing(tree)) hide(tree);
    return result;
}

ArgandNodeId argand_focus_untaken(const ArgandTree *tree) { return tree->tab.untaken_click; }

void argand_focus_typed(ArgandTree *tree)
{
    set_outside(tree, false);
    tree->tab.clicked = false;
    if (here(tree) && !tree->tab.making) hide(tree);
}

/* A component that has a choice of its own moves it with these, or changes what is typed. */
static bool moves_choice(uint32_t key)
{
    switch (key) {
    case ARGAND_KEY_UP: case ARGAND_KEY_DOWN: case ARGAND_KEY_LEFT: case ARGAND_KEY_RIGHT: case ARGAND_KEY_HOME: case ARGAND_KEY_END:
    case ARGAND_KEY_PAGE_UP: case ARGAND_KEY_PAGE_DOWN: case ARGAND_KEY_BACKSPACE: case ARGAND_KEY_DELETE: return true;
    default: return false;
    }
}

/* The component took a key. Then Enter is about its own choice again, and no longer about the stop. */
void argand_focus_key_used(ArgandTree *tree, uint32_t key)
{
    ArgandFocusState *state = state_of(tree);
    set_outside(tree, false);
    state->clicked = false;
    if (!here(tree) || state->making) return;
    if (state->shown && moves_choice(key)) hide(tree);
    if (!state->waits) return;
    state->waits = false;
    state->placed = false;
}

void argand_focus_pointed(ArgandTree *tree, const ArgandPointerInput *input, bool key)
{
    ArgandFocusState *state = state_of(tree);
    hide(tree);
    set_outside(tree, false);
    state->by_key = state->inside = false;
    if (key) return;    /* A key that is pressed takes nobody's place. */
    ArgandNodeId hit = {0};
    if (!input->has_position || argand_tree_hit(tree, input->position, &hit) != ARGAND_RESULT_OK || argand_node_null(hit) || !argand_node_same(hit, tree->focus)) return;
    const ArgandPlacement *place = argand_tree_placement(tree, hit);
    if (!place) return;
    if (!here(tree)) state->placed = false;
    state->node = hit;
    for (uint32_t i = begins(place); i < place->stop_count; ++i) {
        const ArgandCellPoint origin = place->surface.bounds.origin;
        uint32_t first;
        if (is_stop(&place->stops[i]) && holds(place->stops[i].bounds, (int64_t)input->position.x - origin.x, (int64_t)input->position.y - origin.y) &&
            open_at(tree, place, i, input->position.x, input->position.y) && find_stop(tree, place, &place->stops[i], &first)) {
            state->placed = state->clicked = true;
            state->stop = place->stops[first];
            return;
        }
    }
}

/* ---- Keys that are pressed by a stop -------------------------------------- */

/* The part of the stop a finger has: as large as it needs, and all of it within the frame. */
static ArgandCellRect finger_part(const ArgandTree *tree, ArgandCellRect rect)
{
    const ArgandCellSize least = tree->tab.finger, all = tree->committed.frame->size;
    int64_t x = rect.origin.x, y = rect.origin.y, columns = rect.size.columns, rows = rect.size.rows;
    if (columns < least.columns) { x -= (least.columns - columns) / 2; columns = least.columns; }
    if (rows < least.rows) { y -= (least.rows - rows) / 2; rows = least.rows; }
    if (x + columns > all.columns) x = (int64_t)all.columns - columns;
    if (y + rows > all.rows) y = (int64_t)all.rows - rows;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    return (ArgandCellRect){{(int32_t)x, (int32_t)y}, {(uint32_t)columns, (uint32_t)rows}};
}

static int64_t apart(int64_t at, int64_t from, uint32_t size) { return at < from ? from - at : at >= from + size ? at - (from + size - 1) : 0; }

/* A finger means what is under it, when that is something to click of its own size. */
static bool small_control(const ArgandTree *tree, ArgandNodeId hit)
{
    const ArgandPlacement *place = argand_node_null(hit) ? NULL : argand_tree_placement(tree, hit);
    return place && tree->nodes[hit.slot].options.focusable && !place->stop_count && place->surface.bounds.size.rows <= tree->tab.finger.rows;
}

bool argand_focus_key_at(ArgandTree *tree, ArgandCellPoint at, bool near, ArgandNodeId *node, ArgandFocusStop *out)
{
    ArgandNodeId hit = {0};
    if (argand_tree_hit(tree, at, &hit) != ARGAND_RESULT_OK) return false;
    const ArgandPlacement *place = argand_node_null(hit) ? NULL : argand_tree_placement(tree, hit);
    for (uint32_t i = place ? begins(place) : 0; place && i < place->stop_count; ++i) {
        const ArgandCellPoint origin = place->surface.bounds.origin;
        if (!is_stop(&place->stops[i]) || !holds(place->stops[i].bounds, (int64_t)at.x - origin.x, (int64_t)at.y - origin.y) || !open_at(tree, place, i, at.x, at.y)) continue;
        *node = hit;
        *out = place->stops[i];
        return out->kind == ARGAND_STOP_KEY;
    }
    const ArgandCellSize least = tree->tab.finger;
    if (!near || (!least.columns && !least.rows) || !tree->committed.frame || small_control(tree, hit)) return false;
    const ArgandNodeId scope = argand_tree_front(tree);
    int64_t best = INT64_MAX;
    for (size_t k = 0; k < tree->committed.count; ++k) {
        const ArgandPlacement *other = argand_tree_placement(tree, tree->committed.placements[tree->committed.order[k].slot].id);
        if (!other || !other->enabled || !other->stop_count || (!argand_node_null(scope) && !argand_input_within(tree, other->id, scope))) continue;
        for (uint32_t i = begins(other); i < other->stop_count; ++i) {
            if (other->stops[i].kind != ARGAND_STOP_KEY || !open_cell(tree, other, i, NULL)) continue;
            const ArgandCellRect rect = cut(in_frame(other, &other->stops[i]), other->surface.clip);
            if (!holds(finger_part(tree, rect), at.x, at.y)) continue;
            const int64_t far = (apart(at.y, rect.origin.y, rect.size.rows) << 32) + apart(at.x, rect.origin.x, rect.size.columns);
            if (far >= best) continue;
            best = far;
            *node = other->id;
            *out = other->stops[i];
        }
    }
    return best != INT64_MAX;
}

void argand_focus_press_key(ArgandTree *tree, ArgandKeyInput key)
{
    ArgandFocusState *state = state_of(tree);
    key.state = ARGAND_KEY_PRESS;
    state->pressed = key;
    state->untaken = state->due = true;
    state->typed = 0;
    if (key.key >= ARGAND_KEY_ESCAPE || (key.modifiers & ~(uint32_t)(ARGAND_MOD_SHIFT | ARGAND_MOD_CAPS_LOCK | ARGAND_MOD_NUM_LOCK))) return;
    const bool upper = (key.modifiers & ARGAND_MOD_SHIFT) && key.key >= 'a' && key.key <= 'z';
    state->typed = (uint8_t)argand_term_encode(upper ? key.key - 'a' + 'A' : key.key, state->types);
}

void argand_focus_press_stop(ArgandTree *tree, const ArgandFocusStop *stop)
{
    ArgandFocusState *state = state_of(tree);
    const uint32_t more = more_of(stop);
    if (more) {
        state->turn = state->turned.kind == ARGAND_STOP_KEY && same_stop(&state->turned, stop) && state->turn < more ? state->turn + 1 : 0;
        state->turned = *stop;
    }
    argand_focus_press_key(tree, key_of(stop, more ? state->turn : 0));
}

bool argand_focus_making(ArgandTree *tree, const ArgandEvent *event)
{
    ArgandFocusState *state = state_of(tree);
    state->making = false;
    state->untaken_click = (ArgandNodeId){0};
    if (event->kind != ARGAND_EVENT_KEY && event->kind != ARGAND_EVENT_POINTER_DOWN) return false;
    const ArgandKeyInput key = event->data.key;
    state->making = state->due && event->kind == ARGAND_EVENT_KEY && key.state == ARGAND_KEY_PRESS && key.key == state->pressed.key && key.modifiers == state->pressed.modifiers;
    state->due = false;
    return state->making;
}

/* A node that has nothing but keys to press: the focus is no use to it. */
static bool only_keys(const ArgandTree *tree, ArgandNodeId node)
{
    const ArgandPlacement *place = argand_node_live(tree, node) ? argand_tree_placement(tree, node) : NULL;
    size_t keys = 0;
    for (size_t i = 0; place && i < place->stop_count; ++i) {
        if (place->stops[i].kind == ARGAND_STOP_CLICK) return false;
        keys += place->stops[i].kind == ARGAND_STOP_KEY;
    }
    return keys;
}

void argand_focus_given(ArgandTree *tree, ArgandNodeId node)
{
    if (only_keys(tree, node) && !only_keys(tree, tree->focus)) tree->tab.before = tree->focus;
}

ArgandNodeId argand_focus_key_target(const ArgandTree *tree)
{
    const ArgandFocusState *state = &tree->tab;
    const bool hint = (here(tree) && state->placed && state->stop.kind == ARGAND_STOP_KEY) || only_keys(tree, tree->focus);
    if (!state->making || !hint || !argand_node_live(tree, state->before)) return tree->focus;
    const ArgandPlacement *place = argand_tree_placement(tree, state->before);
    const ArgandNodeId scope = argand_tree_front(tree);
    return place && place->enabled && tree->nodes[state->before.slot].options.focusable && (argand_node_null(scope) || argand_input_within(tree, state->before, scope)) ? state->before : tree->focus;
}

bool argand_tree_take_pressed_key(ArgandTree *tree, ArgandKeyInput *key, ArgandByteView *text)
{
    if (!tree || !key || tree->busy || !tree->tab.untaken) return false;
    tree->tab.untaken = false;
    *key = tree->tab.pressed;
    if (text) *text = (ArgandByteView){tree->tab.types, tree->tab.typed};
    return true;
}

ArgandResult argand_event_press_key(ArgandEventContext *context, const ArgandKeyInput *key)
{
    const ArgandResult ready = argand_event_output_ready(context);
    if (ready != ARGAND_RESULT_OK) return ready;
    if (!key) return context->failure = ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandEvent press = {.kind = ARGAND_EVENT_KEY, .data.key = {.key = key->key, .modifiers = key->modifiers, .state = ARGAND_KEY_PRESS}};
    const ArgandResult valid = argand_event_validate(&press);
    if (valid != ARGAND_RESULT_OK) return context->failure = valid;
    context->presses = true;
    context->press = press.data.key;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_tree_set_finger_size(ArgandTree *tree, ArgandCellSize cells)
{
    if (!tree || cells.columns > 256 || cells.rows > 256) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    tree->tab.finger = cells;
    return ARGAND_RESULT_OK;
}

static uint32_t finger_cells(double pixels, double cell)
{
    const double cells = pixels > 0 && cell > 0 ? pixels / cell : 0;
    if (!(cells < 256)) return cells > 0 ? 256 : 0;
    return (uint32_t)cells + ((double)(uint32_t)cells < cells);
}

ArgandCellSize argand_finger_cells(double pixels, double cell_width, double cell_height)
{
    return (ArgandCellSize){finger_cells(pixels, cell_width), finger_cells(pixels, cell_height)};
}

ArgandCellSize argand_tree_finger_size(const ArgandTree *tree) { return tree ? tree->tab.finger : (ArgandCellSize){0}; }

/* ---- The mark ------------------------------------------------------------- */

static double contrast(ArgandRgba a, ArgandRgba b)
{
    a.alpha = b.alpha = 255;
    return argand_color_contrast(a, b);
}

/* What is seen where the frame has a color that lets the terminal's own through. */
static ArgandRgba ground(const ArgandTree *tree, const FrameCell *cell)
{
    return cell->background.color.alpha >= 128 ? cell->background.color : (ArgandRgba){tree->terminal.matte.red, tree->terminal.matte.green, tree->terminal.matte.blue, 255};
}

static ArgandRgba letters_on(ArgandRgba color, ArgandRgba wish)
{
    static const ArgandRgba white = {255, 255, 255, 255}, black = {0, 0, 0, 255};
    if (contrast(wish, color) >= 4.5) return (ArgandRgba){wish.red, wish.green, wish.blue, 255};
    return contrast(white, color) > contrast(black, color) ? white : black;
}

/* The cells of the mark and those around it. */
typedef struct MarkGround {
    const ArgandTree *tree;
    const ArgandFrame *frame;
    int64_t left, top, right, bottom;      /* right and bottom are outside */
} MarkGround;

static MarkGround ground_around(const ArgandTree *tree, const ArgandFrame *frame, ArgandCellRect rect)
{
    MarkGround on = {tree, frame, (int64_t)rect.origin.x - 1, (int64_t)rect.origin.y - 1, (int64_t)rect.origin.x + rect.size.columns + 1,
                     (int64_t)rect.origin.y + rect.size.rows + 1};
    if (on.left < 0) on.left = 0;
    if (on.top < 0) on.top = 0;
    if (on.right > frame->size.columns) on.right = frame->size.columns;
    if (on.bottom > frame->size.rows) on.bottom = frame->size.rows;
    return on;
}

/* How much a color stands out where it does so least, and in how many of a hundred cells it does so at least as much as asked. */
static double stands_out(const MarkGround *on, ArgandRgba color, double asked, uint32_t *clear)
{
    double least = 21;
    uint64_t seen = 0, all = 0;
    for (int64_t y = on->top; y < on->bottom; ++y)
        for (int64_t x = on->left; x < on->right; ++x, ++all) {
            const double here = contrast(color, ground(on->tree, &on->frame->cells[argand_frame_index(on->frame, (ArgandCellPoint){(int32_t)x, (int32_t)y})]));
            if (here < least) least = here;
            seen += here >= asked;
        }
    *clear = all ? (uint32_t)(seen * 100 / all) : 100;
    return least;
}

static bool same_color(ArgandRgba a, ArgandRgba b) { return a.red == b.red && a.green == b.green && a.blue == b.blue && a.alpha == b.alpha; }

/* What the program wishes, amber, blue on light: the first of these that stands out from what the mark is drawn on and from what is around it, but
 * for a few cells. Over a picture that moves it keeps its color for as long as it is seen at most places: one that changed
 * with each bright cell that comes by would flicker. */
static ArgandRgba mark_color(ArgandTree *tree, const ArgandFrame *frame, ArgandCellRect rect)
{
    static const ArgandRgba tries[] = {{255, 191, 0, 255}, {0, 96, 223, 255}, {0, 120, 240, 255}, {200, 60, 170, 255}, {255, 255, 255, 255}, {0, 0, 0, 255}};
    ArgandFocusState *state = state_of(tree);
    const bool same = state->dye.alpha && argand_node_same(state->dyed_node, tree->focus) && same_stop(&state->dyed, &state->stop);
    if (!same) state->lettered = false;
    const ArgandRgba wish = state->options.accent;
    if (state->options.color.alpha) {
        state->dyed_node = tree->focus;
        state->dyed = state->stop;
        return state->dye = state->options.color;
    }
    const MarkGround on = ground_around(tree, frame, rect);
    uint32_t clear;
    if (same && same_color(wish, state->wished)) {
        stands_out(&on, state->dye, 3, &clear);
        if (clear >= 50) return state->dye;
    }
    state->wished = wish;
    state->dyed_node = tree->focus;
    state->dyed = state->stop;
    if (wish.alpha) {
        stands_out(&on, wish, 3, &clear);
        if (clear >= 90) return state->dye = (ArgandRgba){wish.red, wish.green, wish.blue, 255};
    }
    ArgandRgba best = tries[0];
    double most = 0;
    for (size_t i = 0; i < sizeof tries / sizeof *tries; ++i) {
        const double least = stands_out(&on, tries[i], 4.5, &clear);
        if (clear >= 90) {
            best = tries[i];
            break;
        }
        if (least > most) {
            most = least;
            best = tries[i];
        }
    }
    return state->dye = best;
}

static bool blank(const FrameCell *cell) { return !cell->continuation && (!cell->bytes || (cell->bytes == 1 && cell->glyph.small[0] == ' ')); }

/* Blocks, sextants, octants and dots: pieces of a picture, of which half would be missing in the edge. */
static bool of_a_picture(const FrameCell *cell)
{
    size_t at = 0;
    uint32_t sign;
    if (cell->continuation || argand_utf8_decode(argand_frame_glyph_view(cell), &at, &sign) != ARGAND_RESULT_OK) return false;
    return (sign >= 0x2580 && sign <= 0x259f) || (sign >= 0x2800 && sign <= 0x28ff) || (sign >= 0x1fb00 && sign <= 0x1fbaf) || (sign >= 0x1cc00 && sign <= 0x1cebf);
}

static void mark_cell(const ArgandTree *tree, FrameCell *cell, ArgandRgba color)
{
    const ArgandRgba was = ground(tree, cell);
    /* What cannot be told from its ground (a page behind smoked glass) is not brought out by the mark. */
    const bool unseen = !blank(cell) && contrast(cell->foreground, was) < 1.1;
    cell->background.color = color;
    cell->foreground = unseen ? color : letters_on(color, was);
    cell->picture = 0;
}

/* Lines and corners: what the thin line may lie over, since it says the same. */
static bool of_a_line(const FrameCell *cell)
{
    size_t at = 0;
    uint32_t sign;
    if (cell->continuation || argand_utf8_decode(argand_frame_glyph_view(cell), &at, &sign) != ARGAND_RESULT_OK) return false;
    return sign >= 0x2500 && sign <= 0x257f;
}

static bool takes_line(const FrameCell *cell) { return cell->columns < 2 && cell->bytes <= 4 && (blank(cell) || of_a_picture(cell) || of_a_line(cell)); }

/* The cells of the edge, one after the other: false after the last. */
static bool next_of_edge(ArgandCellSize size, uint32_t *x, uint32_t *y)
{
    *x += !*y || *y == size.rows - 1 || *x == size.columns - 1 ? 1 : size.columns - 1;
    if (*x >= size.columns) { *x = 0; ++*y; }
    return *y < size.rows;
}

/* A thin line round what has three rows or more. False where most of the edge is letters, for the line would be seen too little;
 * it takes some more or fewer letters to change that again, so that a picture that moves does not make it flicker. */
static bool draw_line(ArgandTree *tree, ArgandFrame *frame, ArgandCellRect rect, ArgandRgba color)
{
    static const char *const line[2][6] = {{"\xe2\x94\x80", "\xe2\x94\x82", "\xe2\x95\xad", "\xe2\x95\xae", "\xe2\x95\xb0", "\xe2\x95\xaf"}, {"-", "|", "+", "+", "+", "+"}};
    ArgandFocusState *state = state_of(tree);
    uint64_t free = 0, all = 0;
    uint32_t x = 0, y = 0;
#define EDGE_CELL (&frame->cells[argand_frame_index(frame, (ArgandCellPoint){rect.origin.x + (int32_t)x, rect.origin.y + (int32_t)y})])
    do {
        free += takes_line(EDGE_CELL);
        ++all;
    } while (next_of_edge(rect.size, &x, &y));
    state->lettered = free * 100 < all * (state->lettered ? 60 : 40);
    if (state->lettered) return false;
    x = y = 0;
    do {
        FrameCell *cell = EDGE_CELL;
        const bool letters = !takes_line(cell), down = y && y < rect.size.rows - 1;
        const bool unseen = letters && contrast(cell->foreground, ground(tree, cell)) < 1.1;
        if (!unseen) cell->foreground = color;
        if (letters) continue;
        const char *glyph = line[state->options.ascii][down ? 1 : !x ? (y ? 4 : 2) : x == rect.size.columns - 1 ? (y ? 5 : 3) : 0];
        cell->bytes = (uint8_t)strlen(glyph);
        memcpy(cell->glyph.small, glyph, cell->bytes);
        cell->columns = 1;
        cell->glyph_owner = cell->background.owner;
        cell->link = 0;
        cell->letters = 0;
        cell->picture = 0;
    } while (next_of_edge(rect.size, &x, &y));
#undef EDGE_CELL
    return true;
}

static void draw_mark(ArgandTree *tree, ArgandFrame *frame, ArgandCellRect rect)
{
    const ArgandFocusMark mark = tree->tab.options.mark;
    const bool edge = mark == ARGAND_FOCUS_MARK_EDGE || (mark == ARGAND_FOCUS_MARK_AUTOMATIC && rect.size.rows > 1);
    const ArgandRgba color = mark_color(tree, frame, rect);
    const bool mono = tree->terminal.depth == ARGAND_DEPTH_MONO;
    if (!mono && mark == ARGAND_FOCUS_MARK_AUTOMATIC && rect.size.rows > 2 && rect.size.columns > 2 && draw_line(tree, frame, rect, color)) return;
    for (uint32_t y = 0; y < rect.size.rows; ++y)
        for (uint32_t x = 0; x < rect.size.columns; ++x) {
            const bool left = !x, right = x == rect.size.columns - 1;
            const bool line = !y || y == rect.size.rows - 1;
            const size_t index = argand_frame_index(frame, (ArgandCellPoint){rect.origin.x + (int32_t)x, rect.origin.y + (int32_t)y});
            FrameCell *cell = &frame->cells[index];
            if (mono) {
                if ((left || right) && blank(cell)) {
                    cell->glyph.small[0] = left ? '[' : ']';
                    cell->bytes = cell->columns = 1;
                    cell->glyph_owner = cell->background.owner;
                    cell->link = 0;
                    cell->letters = ARGAND_LETTERS_BOLD;
                } else if (!edge || line) cell->letters |= ARGAND_LETTERS_BOLD | ARGAND_LETTERS_UNDERLINE;
                continue;
            }
            if (edge && !line && !left && !right) continue;
            /* Both halves of a glyph of two columns look alike. */
            if (cell->continuation && left && index) mark_cell(tree, cell - 1, color);
            mark_cell(tree, cell, color);
            if (edge && rect.size.rows > 2 && cell->columns == 1 && of_a_picture(cell)) {
                cell->glyph.small[0] = ' ';
                cell->bytes = 1;
                cell->glyph_owner = cell->background.owner;
            }
            if (right && cell->columns == 2 && (index + 1) % frame->size.columns) mark_cell(tree, cell + 1, color);
        }
}

static void draw(ArgandTree *tree)
{
    ArgandFocusState *state = state_of(tree);
    state->framed = false;
    ArgandFrame *frame = tree->view ? tree->view : tree->committed.frame;
    const ArgandPlacement *place = argand_tree_placement(tree, tree->focus);
    if (!frame || !place || !here(tree) || !state->shown || state->options.mark == ARGAND_FOCUS_MARK_NONE) return;
    for (uint32_t i = begins(place); i < place->stop_count; ++i) {
        if (!same_stop(&place->stops[i], &state->stop) || !reachable(tree, place, i)) continue;
        const ArgandCellRect rect = cut(cut(in_frame(place, &place->stops[i]), place->surface.clip), (ArgandCellRect){{0, 0}, frame->size});
        if (!rect.size.columns || !rect.size.rows) continue;
        draw_mark(tree, frame, rect);
        state->framed = true;
    }
}

/* ---- After a publish ------------------------------------------------------ */

static void follow(ArgandTree *tree, const ArgandPlacement *place)
{
    ArgandFocusState *state = state_of(tree);
    uint32_t index;
    if (state->waits) {
        if (!stop_in(tree, place, state->section, state->reverse, &state->stop)) return;
        state->waits = false;
        state->placed = state->shown = true;
        return;
    }
    if (state->placed && find_stop(tree, place, &state->stop, &index)) {
        state->stop = place->stops[index];
        /* What opened a dialog that is gone, though what had the focus in it is not. */
        while (state->openers && find_stop(tree, place, &state->opener[state->openers - 1], &index)) --state->openers;
        return;
    }
    if (state->placed && said(place, &state->stop)) {
        /* Something lies over it. The focus comes back here when that is gone. */
        if (state->openers == ARGAND_FOCUS_OPENERS) memmove(state->opener, state->opener + 1, --state->openers * sizeof *state->opener);
        state->opener[state->openers++] = state->stop;
        state->placed = state->shown = false;
        return;
    }
    for (uint32_t i = state->openers; i; --i)
        if (find_stop(tree, place, &state->opener[i - 1], &index)) {
            state->stop = place->stops[index];
            state->placed = true;
            state->shown = state->by_key;
            state->openers = i - 1;
            return;
        }
    state->shown = false;       /* It is gone. Tab goes on from where it was. */
}

/* What the program has chosen by itself, when that is news. It counts for less than a stop that has the mark. */
static void choose(ArgandTree *tree, const ArgandPlacement *place)
{
    ArgandFocusState *state = state_of(tree);
    const ArgandFocusStop *chosen = NULL;
    for (uint32_t i = begins(place); i < place->stop_count; ++i) if (place->stops[i].kind == ARGAND_STOP_CHOSEN) chosen = &place->stops[i];
    if (chosen && !here(tree)) {
        state->node = place->id;
        state->openers = 0;
        state->placed = state->shown = state->waits = state->inside = state->by_key = state->chose = state->clicked = false;
    }
    if (!here(tree)) return;
    const bool news = chosen && !(state->chose && same_stop(chosen, &state->chosen));
    state->chose = chosen != NULL;
    if (chosen) state->chosen = *chosen;
    uint32_t index;
    /* What a click chose in passing is not where the reader is: that is what was clicked. */
    if (!news || state->shown || state->waits || (state->clicked && state->placed)) return;
    state->placed = find_stop(tree, place, chosen, &index);
    if (state->placed) state->stop = place->stops[index];
}

void argand_focus_settle(ArgandTree *tree)
{
    ArgandFocusState *state = state_of(tree);
    state->coming = false;
    const ArgandPlacement *focus = argand_tree_placement(tree, tree->focus);
    if (here(tree)) {
        if (focus && !state->inside) follow(tree, focus);
    } else if (!argand_node_live(tree, state->node)) {
        /* Where Tab was is gone. What a stop pressed is still to be taken, and the finger is as large as it was. */
        const ArgandFocusState was = *state;
        *state = (ArgandFocusState){.options = was.options, .outside = was.outside, .before = was.before, .turned = was.turned, .turn = was.turn,
                                    .pressed = was.pressed, .typed = was.typed, .untaken = was.untaken, .due = was.due, .finger = was.finger};
        memcpy(state->types, was.types, sizeof state->types);
    }
    if (focus && !(here(tree) && state->inside)) choose(tree, focus);
    draw(tree);
}

/* ---- What a program says and asks ----------------------------------------- */

ArgandResult argand_tree_set_tab(ArgandTree *tree, ArgandNodeId node, ArgandTabUse use)
{
    if (!tree || (unsigned)use > ARGAND_TAB_PASSED) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandResult result = argand_node_validate(tree, node);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandFocusState *state = state_of(tree);
    /* What begins to show a tree of its own is gone into first, wherever in it Tab or a click was before. */
    if (use == ARGAND_TAB_INNER && tree->nodes[node.slot].tab != ARGAND_TAB_INNER && argand_node_same(state->node, node)) {
        hide(tree);
        state->placed = state->inside = state->clicked = false;
    }
    tree->nodes[node.slot].tab = (uint8_t)use;
    return ARGAND_RESULT_OK;
}

ArgandTabUse argand_tree_tab(const ArgandTree *tree, ArgandNodeId node)
{
    return tree && argand_node_validate(tree, node) == ARGAND_RESULT_OK ? (ArgandTabUse)tree->nodes[node.slot].tab : ARGAND_TAB_AUTOMATIC;
}

ArgandResult argand_tree_set_focus_reveal(ArgandTree *tree, ArgandNodeId node, ArgandFocusRevealer reveal, void *user)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandResult result = argand_node_validate(tree, node);
    if (result != ARGAND_RESULT_OK) return result;
    tree->nodes[node.slot].reveal = reveal;
    tree->nodes[node.slot].reveal_user = user;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_tree_set_focus_options(ArgandTree *tree, const ArgandFocusOptions *options)
{
    if (!tree || (options && (unsigned)options->mark > ARGAND_FOCUS_MARK_NONE)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    const ArgandFocusOptions now = options ? *options : (ArgandFocusOptions){0};
    const ArgandFocusOptions was = tree->tab.options;
    const bool looks = now.mark != was.mark || now.ascii != was.ascii || !same_color(now.color, was.color) || !same_color(now.accent, was.accent);
    tree->tab.options = now;
    /* The next color is chosen anew: one that is taken back does not stay on what has the focus. */
    if (!same_color(now.color, was.color)) tree->tab.dye = (ArgandRgba){0};
    if (looks && tree->tab.shown) argand_tree_dirty(tree, ARGAND_INVALIDATE_PAINT);
    return ARGAND_RESULT_OK;
}

ArgandFocusOptions argand_tree_focus_options(const ArgandTree *tree) { return tree ? tree->tab.options : (ArgandFocusOptions){0}; }

bool argand_tree_focus_stop(const ArgandTree *tree, ArgandNodeId *node, ArgandFocusStop *stop)
{
    if (!tree || !here(tree) || !tree->tab.shown) return false;
    if (node) *node = tree->focus;
    if (stop) *stop = tree->tab.stop;
    return true;
}

bool argand_tree_stop_at(const ArgandTree *tree, ArgandCellPoint at, ArgandNodeId *node, ArgandFocusStop *stop)
{
    ArgandNodeId hit;
    if (!tree || argand_tree_hit(tree, at, &hit) != ARGAND_RESULT_OK || argand_node_null(hit)) return false;
    const ArgandPlacement *place = argand_tree_placement(tree, hit);
    if (!place) return false;
    ArgandFocusStop found = {0};
    if (place->stop_count) {
        uint32_t i = place->stop_count;
        const ArgandCellPoint origin = place->surface.bounds.origin;
        while (i > begins(place) && !holds(place->stops[i - 1].bounds, (int64_t)at.x - origin.x, (int64_t)at.y - origin.y)) --i;
        if (i <= begins(place) || !is_stop(&place->stops[i - 1])) return false;
        found = place->stops[i - 1];
    }
    if (node) *node = hit;
    if (stop) *stop = found;
    return true;
}

bool argand_tree_focus_by_key(const ArgandTree *tree) { return tree && here(tree) && tree->tab.by_key; }

bool argand_tree_tab_leaves(ArgandTree *tree, bool reverse)
{
    if (!tree || tree->busy || !tree->tab.options.leaves) return false;
    bool stays = true;
    tree->busy = true;
    const ArgandPlacement *place = tree->tab.outside ? NULL : argand_tree_placement(tree, tree->focus);
    const uint8_t use = place ? tree->nodes[place->id.slot].tab : ARGAND_TAB_AUTOMATIC;
    const bool asked = use == ARGAND_TAB_KEPT || (place && use == ARGAND_TAB_AUTOMATIC && !(here(tree) && (tree->tab.shown || tree->tab.waits)) && argand_focus_typing(tree));
    if (!asked && step(tree, reverse, true, tree->watermark, &stays) != ARGAND_RESULT_OK) stays = true;
    tree->busy = false;
    return !stays;
}

ArgandResult argand_tree_focus_outside(ArgandTree *tree)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    hide(tree);
    tree->tab.placed = tree->tab.inside = tree->tab.by_key = false;
    set_outside(tree, true);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_focus_mark_parse(const char *name, ArgandFocusMark *out)
{
    static const char *const names[] = {"automatic", "fill", "edge", "none"}, *const others[] = {"calm", "fill", "strong", "none"};
    if (!name || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    for (size_t i = 0; i < sizeof names / sizeof *names; ++i)
        if (!strcmp(name, names[i]) || !strcmp(name, others[i])) {
            *out = (ArgandFocusMark)i;
            return ARGAND_RESULT_OK;
        }
    return ARGAND_RESULT_INVALID_ARGUMENT;
}
