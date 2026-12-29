#include "component_internal.h"
#include "frame_internal.h"
#include "render_wire.h"

#include <string.h>

ARGAND_DECLARE_ALIGNMENT(FrameCell);

/* The background owner put, while a node is painted again alone, on the cells that held its background. The node
 * has to write each of them again: one that is left over has lost the background that lay beneath it. */
#define REPAINT_PENDING UINT64_MAX

static uint32_t next_paint(const ArgandSnapshot *snapshot, uint32_t slot)
{
    const ArgandPlacement *placements = snapshot->placements;
    if (placements[slot].paint_first != ARGAND_NO_SLOT) return placements[slot].paint_first;
    while (placements[slot].parent.tree && placements[slot].paint_next == ARGAND_NO_SLOT)
        slot = placements[slot].parent.slot;
    return placements[slot].paint_next;
}

static bool empty(ArgandCellRect rect)
{
    return !rect.size.columns || !rect.size.rows;
}

/* The part of a clip the frame holds. */
static ArgandCellRect within(ArgandCellRect clip, ArgandCellSize size)
{
    const int64_t left = clip.origin.x < 0 ? 0 : clip.origin.x, top = clip.origin.y < 0 ? 0 : clip.origin.y;
    int64_t right = (int64_t)clip.origin.x + clip.size.columns, bottom = (int64_t)clip.origin.y + clip.size.rows;
    if (right > size.columns) right = size.columns;
    if (bottom > size.rows) bottom = size.rows;
    if (right <= left || bottom <= top) return (ArgandCellRect){0};
    return (ArgandCellRect){{(int32_t)left, (int32_t)top}, {(uint32_t)(right - left), (uint32_t)(bottom - top)}};
}

ArgandCellRect argand_render_clip(const ArgandPlacement *place, ArgandCellSize size)
{
    return within(place->surface.clip, size);
}

static bool overlap(ArgandCellRect a, ArgandCellRect b)
{
    return !empty(a) && !empty(b) && a.origin.x < b.origin.x + (int64_t)b.size.columns &&
           b.origin.x < a.origin.x + (int64_t)a.size.columns && a.origin.y < b.origin.y + (int64_t)b.size.rows &&
           b.origin.y < a.origin.y + (int64_t)a.size.rows;
}

/* A node's clip and one column to each side: removing a wide glyph at the clip's edge clears its other half. */
static ArgandCellRect kept(ArgandCellRect clip, ArgandCellSize size)
{
    if (empty(clip)) return clip;
    if (clip.origin.x > 0) { --clip.origin.x; ++clip.size.columns; }
    if ((uint32_t)clip.origin.x + clip.size.columns < size.columns) ++clip.size.columns;
    return clip;
}

static ArgandCellRect both(ArgandCellRect a, ArgandCellRect b)
{
    const int32_t left = a.origin.x < b.origin.x ? a.origin.x : b.origin.x, top = a.origin.y < b.origin.y ? a.origin.y : b.origin.y;
    const int64_t a_right = (int64_t)a.origin.x + a.size.columns, b_right = (int64_t)b.origin.x + b.size.columns;
    const int64_t a_bottom = (int64_t)a.origin.y + a.size.rows, b_bottom = (int64_t)b.origin.y + b.size.rows;
    return (ArgandCellRect){{left, top}, {(uint32_t)((a_right > b_right ? a_right : b_right) - left),
                                          (uint32_t)((a_bottom > b_bottom ? a_bottom : b_bottom) - top)}};
}

void argand_tree_dirty_part(ArgandTree *tree, uint32_t slot, ArgandCellRect part)
{
    ArgandNode *node = &tree->nodes[slot];
    if (empty(part) || (node->dirty && !node->part_count)) return;
    if (tree->dirty < ARGAND_INVALIDATE_PAINT) tree->dirty = ARGAND_INVALIDATE_PAINT;
    if (!node->dirty) {
        node->dirty = true;
        node->part_count = 0;
        ++tree->dirty_nodes;
    }
    for (uint8_t i = 0; i < node->part_count;) {
        const ArgandCellRect one = both(node->parts[i], part);
        const uint64_t sum = (uint64_t)node->parts[i].size.columns * node->parts[i].size.rows +
                             (uint64_t)part.size.columns * part.size.rows;
        if (node->part_count < ARGAND_NODE_PARTS && !overlap(node->parts[i], part) &&
            (uint64_t)one.size.columns * one.size.rows != sum) {
            ++i;
            continue;
        }
        /* Together they may lie over one that was passed. */
        part = one;
        node->parts[i] = node->parts[--node->part_count];
        i = 0;
    }
    node->parts[node->part_count++] = part;
}

/* Whether a placed node is painted again as it is, for the time it read or for what a stock component may have changed
 * beside it: all of it then. */
static bool all_again(const ArgandTree *tree, uint32_t slot)
{
    const ArgandNode *node = &tree->nodes[slot];
    return (tree->watermark != tree->published_at && tree->committed.placements[slot].marks & ARGAND_PAINT_READ_TIME) ||
           (tree->dirty_stock && (!node->closed || node->hooked));
}

size_t argand_render_parts(const ArgandTree *tree, const uint32_t *slots, size_t count, ArgandRepaintPart parts[ARGAND_DAMAGE_RECTS])
{
    const ArgandSnapshot *shown = &tree->committed;
    const ArgandCellSize size = shown->frame->size;
    bool cut = true;
    for (;;) {
        size_t made = 0;
        bool room = true;
        for (uint32_t k = 0; k < count && room; ++k) {
            const ArgandNode *node = &tree->nodes[slots[k]];
            const ArgandSurfaceView *surface = &shown->placements[slots[k]].surface;
            const ArgandCellRect clip = within(surface->clip, size);
            const uint8_t named = cut && !all_again(tree, slots[k]) ? node->part_count : 0;
            if (!named) {
                room = made < ARGAND_DAMAGE_RECTS;
                if (room) parts[made++] = (ArgandRepaintPart){clip, k, true};
            }
            for (uint8_t i = 0; i < named && room; ++i) {
                const ArgandCellRect part = node->parts[i];
                const int64_t left = (int64_t)surface->bounds.origin.x + part.origin.x, top = (int64_t)surface->bounds.origin.y + part.origin.y;
                const int64_t right = left + part.size.columns, bottom = top + part.size.rows;
                const int64_t x = left > clip.origin.x ? left : clip.origin.x, y = top > clip.origin.y ? top : clip.origin.y;
                const int64_t x_end = right < (int64_t)clip.origin.x + clip.size.columns ? right : (int64_t)clip.origin.x + clip.size.columns;
                const int64_t y_end = bottom < (int64_t)clip.origin.y + clip.size.rows ? bottom : (int64_t)clip.origin.y + clip.size.rows;
                if (x_end <= x || y_end <= y) continue;
                room = made < ARGAND_DAMAGE_RECTS;
                if (room) parts[made++] = (ArgandRepaintPart){{{(int32_t)x, (int32_t)y}, {(uint32_t)(x_end - x), (uint32_t)(y_end - y)}}, k, false};
            }
        }
        if (room) return made;
        cut = false;   /* Never more nodes than rectangles, so this time there is room. */
    }
}

ArgandDamageReason argand_render_plan(const ArgandTree *tree, ArgandCellSize size, uint32_t slots[ARGAND_DAMAGE_RECTS], size_t *count)
{
    const ArgandSnapshot *shown = &tree->committed;
    *count = 0;
    if (!shown->frame) return ARGAND_DAMAGE_FIRST;
    if (shown->frame->size.columns != size.columns || shown->frame->size.rows != size.rows) return ARGAND_DAMAGE_RESIZE;
    if (tree->dirty == ARGAND_INVALIDATE_LAYOUT) return ARGAND_DAMAGE_LAYOUT;
    if (tree->post_process) return ARGAND_DAMAGE_POST_PROCESS;
    if (tree->motion != tree->published_motion) return ARGAND_DAMAGE_MOTION;
    if (tree->glyphs != shown->frame->glyphs || tree->terminal_turn != shown->frame->terminal_turn) return ARGAND_DAMAGE_GLYPHS;
    if (tree->map_identity != tree->published_map) return ARGAND_DAMAGE_COLORS;
    if (tree->dirty == ARGAND_INVALIDATE_NONE) return ARGAND_DAMAGE_EXPLICIT;
    if (tree->dirty_whole || tree->tab.framed || tree->moving) return ARGAND_DAMAGE_UNNAMED;
    if (!shown->placements || shown->slots != tree->slots) return ARGAND_DAMAGE_LAYOUT;
    /* In paint order: the invalidated nodes; those that read a time that has since moved; and, where a stock component
     * named itself, those that may draw from what changed with it. */
    size_t at[ARGAND_DAMAGE_RECTS] = {0};
    bool read_after = false;
    for (size_t i = 0; i < shown->count; ++i) {
        const uint32_t slot = shown->order[i].slot;
        const ArgandPlacement *place = &shown->placements[slot];
        if (*count && place->marks & ARGAND_PAINT_READ_FRAME) read_after = true;
        const ArgandNode *node = &tree->nodes[slot];
        if (!node->dirty && !all_again(tree, slot)) continue;
        if (node->hooked) return ARGAND_DAMAGE_HOOK;
        if (place->marks & ARGAND_PAINT_ENTANGLED || place->surface.masked) return ARGAND_DAMAGE_BENEATH;
        if (*count == ARGAND_DAMAGE_RECTS) return ARGAND_DAMAGE_MANY;
        at[*count] = i;
        slots[(*count)++] = slot;
    }
    /* A node painted after an invalidated one, and over what changes of it or from what the frame held, would differ too. */
    if (read_after) return ARGAND_DAMAGE_OVERLAP;
    ArgandRepaintPart parts[ARGAND_DAMAGE_RECTS];
    const size_t made = argand_render_parts(tree, slots, *count, parts);
    for (size_t k = 0; k < made; ++k)
        for (size_t i = at[parts[k].of] + 1; i < shown->count; ++i)
            if (overlap(within(shown->placements[shown->order[i].slot].surface.clip, size), parts[k].clip)) return ARGAND_DAMAGE_OVERLAP;
    return ARGAND_DAMAGE_PARTIAL;
}

ArgandResult argand_render_record_cpu(const ArgandTree *tree, ArgandSnapshot *candidate, ArgandCellSize size,
                                      const uint32_t *slots, size_t count)
{
    if (candidate->slots > (UINT32_MAX - ARGAND_LIST_HEADER) / ARGAND_LIST_NODE_BYTES)
        return ARGAND_RESULT_OUT_OF_RANGE;
    const size_t capacity = ARGAND_LIST_HEADER + candidate->slots * ARGAND_LIST_NODE_BYTES;
    ArgandRenderList *list = &candidate->list;
    if (capacity > list->capacity) {
        unsigned char *buffer = argand_allocate(&tree->allocator, capacity, 8);
        if (!buffer) return ARGAND_RESULT_ALLOCATION_FAILED;
        argand_release(&tree->allocator, list->bytes, list->capacity, 8);
        list->capacity = capacity;
        list->bytes = buffer;
    }
    unsigned char *header = list->bytes;
    const uint64_t generation = tree->render.publishes + 1;
    uint32_t written = 0, slot = slots || !candidate->placements[tree->root].placed ? ARGAND_NO_SLOT : tree->root;
    for (;;) {
        if (slots && written < count) slot = slots[written];
        if (slot == ARGAND_NO_SLOT || (slots && written == count)) break;
        unsigned char *cmd = header + ARGAND_LIST_HEADER + (size_t)written * ARGAND_LIST_NODE_BYTES;
        argand_wire_put32(cmd, ARGAND_LIST_PAINT_NODE | ARGAND_LIST_NODE_BYTES << 16);
        argand_wire_put32(cmd + 4, slot);
        argand_wire_put32(cmd + 8, candidate->placements[slot].id.generation);
        argand_wire_put32(cmd + 12, 0);
        ++written;
        if (!slots) slot = next_paint(candidate, slot);
    }
    list->length = ARGAND_LIST_HEADER + (size_t)written * ARGAND_LIST_NODE_BYTES;
    argand_wire_header(header, generation, size, written, (uint32_t)list->length, 0);
    if (slots) argand_wire_put32(header + 24, argand_wire_get32(header + 24) | (uint32_t)ARGAND_LIST_SOME << 16);
    return ARGAND_RESULT_OK;
}

/* One node's paint with the frame watching what it does. The placement's marks are the result. The frame the tree
 * shows is watched with it: a node may draw from that one too, and then cannot be painted alone in it. */
static ArgandResult paint_watched(ArgandTree *tree, ArgandSnapshot *snapshot, ArgandPlacement *place)
{
    ArgandFrame *frame = snapshot->frame;
    ArgandPaintWatch watch = {.owner = argand_node_owner(place->id), .clip = within(place->surface.clip, frame->size),
                              .alone = snapshot == &tree->committed};
    const bool read = tree->painting_read_time;
    tree->painting_read_time = false;
    ArgandFrame *shown = tree->committed.frame;
    frame->watch = &watch;
    if (shown) shown->watch = &watch;
    if (tree->view) tree->view->watch = &watch;
    ++tree->render.nodes_painted;
    const ArgandResult result = argand_render_paint_node(tree, snapshot, place);
    frame->watch = NULL;
    if (shown) shown->watch = NULL;
    if (tree->view) tree->view->watch = NULL;
    place->marks = (uint8_t)(watch.marks | (tree->painting_read_time ? ARGAND_PAINT_READ_TIME : 0));
    tree->painting_read_time = tree->painting_read_time || read;
    return result;
}

typedef struct Repaint {
    uint32_t slot;
    ArgandCellRect clip, kept;  /* What is painted of the node, in the frame, and the cells set aside for it. */
    ArgandPlacement painted;    /* The placement the node painted into: the shown one, with what this paint made. */
    bool done, whole;           /* Whole: the clip is all the frame shows of the node. */
} Repaint;

static size_t area(ArgandCellRect rect)
{
    return (size_t)rect.size.columns * rect.size.rows;
}

/* Put the cells of every listed node back as they were, and release what their new paints made. */
static void undo(ArgandTree *tree, ArgandFrame *frame, Repaint *nodes, uint32_t count)
{
    const FrameCell *saved = tree->saved;
    for (uint32_t k = 0; k < count; ++k) {
        const ArgandCellRect rect = nodes[k].kept;
        for (uint32_t y = 0; y < rect.size.rows; ++y)
            for (uint32_t x = 0; x < rect.size.columns; ++x)
                argand_frame_restore_cell(frame, argand_frame_index(frame, (ArgandCellPoint){rect.origin.x + (int32_t)x,
                                          rect.origin.y + (int32_t)y}), saved++);
        if (nodes[k].done && nodes[k].painted.dispose_paint_data)
            nodes[k].painted.dispose_paint_data(nodes[k].painted.paint_data);
        if (nodes[k].done) argand_focus_release_stops(&tree->allocator, &nodes[k].painted);
    }
}

/* Whether one of the node's wide glyphs stands half in the clip of a part of it: such a part cannot be painted alone. */
static bool cuts_a_glyph(const ArgandFrame *frame, ArgandCellRect clip, ArgandOwnerToken owner)
{
    const uint32_t left = (uint32_t)clip.origin.x, right = left + clip.size.columns;
    for (uint32_t y = 0; y < clip.size.rows; ++y) {
        const FrameCell *row = &frame->cells[((size_t)clip.origin.y + y) * frame->size.columns];
        if (row[left].continuation && row[left - 1].glyph_owner == owner) return true;
        if (right < frame->size.columns && row[right].continuation && row[right - 1].glyph_owner == owner) return true;
    }
    return false;
}

/* Paint the listed nodes again in the frame the tree shows, or the parts named of them. Each is painted alone: its own glyphs are taken out,
 * its own backgrounds are marked to be written again, and it paints over what lies beneath it, which is still in
 * the frame. Its cells are set aside first, so that a paint that fails, or does what cannot be followed, leaves
 * the frame as it was. */
static ArgandResult repaint(ArgandTree *tree, ArgandSnapshot *shown, const unsigned char *cmd, uint32_t listed, bool *replan)
{
    ArgandFrame *frame = shown->frame;
    uint32_t slots[ARGAND_DAMAGE_RECTS];
    ArgandRepaintPart parts[ARGAND_DAMAGE_RECTS];
    Repaint nodes[ARGAND_DAMAGE_RECTS];
    size_t cells = 0;
    for (uint32_t k = 0; k < listed; ++k) slots[k] = argand_wire_get32(cmd + (size_t)k * ARGAND_LIST_NODE_BYTES + 4);
    const uint32_t count = (uint32_t)argand_render_parts(tree, slots, listed, parts);
    for (uint32_t k = 0; k < count; ++k) {
        const uint32_t slot = slots[parts[k].of];
        const ArgandPlacement *place = &shown->placements[slot];
        nodes[k] = (Repaint){.slot = slot, .clip = parts[k].clip, .whole = parts[k].whole};
        nodes[k].kept = kept(nodes[k].clip, frame->size);
        cells += area(nodes[k].kept);
        /* What the node did when it was last painted decides whether it can be painted alone at all. */
        if (tree->nodes[slot].hooked || place->marks & ARGAND_PAINT_ENTANGLED || place->surface.masked ||
            (!nodes[k].whole && cuts_a_glyph(frame, nodes[k].clip, argand_node_owner(place->id)))) {
            *replan = true;
            return ARGAND_RESULT_OK;
        }
    }
    if (cells > tree->saved_capacity) {
        if (cells > SIZE_MAX / sizeof(FrameCell)) return ARGAND_RESULT_OUT_OF_RANGE;
        FrameCell *buffer = argand_allocate(&tree->allocator, cells * sizeof(FrameCell), ARGAND_ALIGNMENT(FrameCell));
        if (!buffer) return ARGAND_RESULT_ALLOCATION_FAILED;
        argand_release(&tree->allocator, tree->saved, tree->saved_capacity * sizeof(FrameCell), ARGAND_ALIGNMENT(FrameCell));
        tree->saved = buffer;
        tree->saved_capacity = cells;
    }
    FrameCell *saved = tree->saved;
    ArgandResult result = ARGAND_RESULT_OK;
    for (uint32_t k = 0; k < count && result == ARGAND_RESULT_OK; ++k) {
        const ArgandCellRect rect = nodes[k].kept;
        for (uint32_t y = 0; y < rect.size.rows && result == ARGAND_RESULT_OK; ++y)
            for (uint32_t x = 0; x < rect.size.columns && result == ARGAND_RESULT_OK; ++x) {
                result = argand_frame_save_cell(frame, argand_frame_index(frame, (ArgandCellPoint){rect.origin.x + (int32_t)x,
                                                rect.origin.y + (int32_t)y}), saved);
                if (result == ARGAND_RESULT_OK) ++saved;
            }
    }
    if (result != ARGAND_RESULT_OK) {
        while (saved != tree->saved) argand_frame_drop_cell(frame, --saved);
        return result;
    }
    tree->render.cells_saved += cells;

    for (uint32_t k = 0; k < count && result == ARGAND_RESULT_OK && !*replan; ++k) {
        Repaint *node = &nodes[k];
        const ArgandPlacement *place = &shown->placements[node->slot];
        const ArgandOwnerToken owner = argand_node_owner(place->id);
        const ArgandCellRect clip = node->clip;
        for (uint32_t y = 0; y < clip.size.rows; ++y)
            for (uint32_t x = 0; x < clip.size.columns; ++x) {
                const size_t index = argand_frame_index(frame, (ArgandCellPoint){clip.origin.x + (int32_t)x,
                                                                                 clip.origin.y + (int32_t)y});
                FrameCell *cell = &frame->cells[index];
                if (cell->columns && cell->glyph_owner == owner) argand_frame_remove_glyph(frame, index, true);
                if (cell->background.owner == owner) cell->background = (ArgandCellBackground){.owner = REPAINT_PENDING};
            }
        /* The node paints into a copy of its placement, so that what it attached to the shown one stays readable
         * while it paints, as it does when the whole tree is painted into a new snapshot. */
        node->painted = *place;
        node->painted.paint_data = NULL;
        node->painted.dispose_paint_data = NULL;
        node->painted.stops = NULL;
        node->painted.stop_count = node->painted.stop_room = 0;
        if (!node->whole) node->painted.surface.clip = clip;
        node->done = true;
        result = paint_watched(tree, shown, &node->painted);
        if (node->painted.marks & ARGAND_PAINT_ENTANGLED) {
            /* Also when it failed: it may have read a frame without its own cells, so the tree's paint decides. */
            *replan = true;
            result = ARGAND_RESULT_OK;
        }
        if (result != ARGAND_RESULT_OK) break;
        for (uint32_t y = 0; y < clip.size.rows && !*replan; ++y)
            for (uint32_t x = 0; x < clip.size.columns && !*replan; ++x)
                *replan = frame->cells[argand_frame_index(frame, (ArgandCellPoint){clip.origin.x + (int32_t)x,
                                       clip.origin.y + (int32_t)y})].background.owner == REPAINT_PENDING;
    }
    if (result != ARGAND_RESULT_OK || *replan) {
        undo(tree, frame, nodes, count);
        /* The same cells as before, but a long glyph that was set aside now stands at another place. */
        for (uint32_t k = 0; k < count; ++k) argand_tree_view_refresh(tree, nodes[k].kept);
        return result;
    }
    for (saved = tree->saved; cells; --cells) argand_frame_drop_cell(frame, saved++);
    for (uint32_t k = 0; k < count; ++k) argand_tree_view_refresh(tree, nodes[k].kept);
    for (uint32_t k = 0; k < count; ++k) {
        ArgandPlacement *place = &shown->placements[nodes[k].slot];
        if (place->dispose_paint_data) place->dispose_paint_data(place->paint_data);
        /* A part's paint does not say what the rest of the node reads, or where its stops are. */
        ArgandPlacement *left = nodes[k].whole ? place : &nodes[k].painted;
        argand_focus_release_stops(&tree->allocator, left);
        if (!nodes[k].whole) {
            nodes[k].painted.marks |= place->marks;
            nodes[k].painted.stops = place->stops;
            nodes[k].painted.stop_count = place->stop_count;
            nodes[k].painted.stop_room = place->stop_room;
        }
        nodes[k].painted.surface.clip = place->surface.clip;
        *place = nodes[k].painted;
    }
    return ARGAND_RESULT_OK;
}

void argand_render_discard(ArgandTree *tree)
{
    argand_release(&tree->allocator, tree->saved, tree->saved_capacity * sizeof(FrameCell), ARGAND_ALIGNMENT(FrameCell));
    tree->saved = NULL;
    tree->saved_capacity = 0;
}

/* Take out of the frame, after a node and what is in it were painted, every glyph and background that was there before. A
 * character that was tinted by a fill it is seen through is a part of the node's picture, as the color it is seen in is. */
static void leave_painted(ArgandFrame *painted, const ArgandFrame *beneath, ArgandCellRect rect)
{
    for (uint32_t y = 0; y < rect.size.rows; ++y)
        for (uint32_t x = 0; x < rect.size.columns; ++x) {
            const size_t i = argand_frame_index(painted, (ArgandCellPoint){rect.origin.x + (int32_t)x, rect.origin.y + (int32_t)y});
            FrameCell *cell = &painted->cells[i];
            const FrameCell *was = &beneath->cells[i];
            if (cell->columns && cell->glyph_owner == was->glyph_owner && !memcmp(&cell->foreground, &was->foreground, sizeof(ArgandRgba)))
                argand_frame_remove_glyph(painted, i, true);
            if (cell->background.owner == was->background.owner) cell->background = (ArgandCellBackground){0};
        }
}

typedef struct PaintRun { ArgandTree *tree; ArgandSnapshot *snapshot; const unsigned char *cmd; uint32_t count, next; } PaintRun;

static bool painted_in(const ArgandSnapshot *snapshot, uint32_t slot, uint32_t in)
{
    for (; slot != in; slot = snapshot->placements[slot].parent.slot) if (!snapshot->placements[slot].parent.tree) return false;
    return true;
}

/* Paint the listed nodes from the next one on: all of them, or, for a node that moves, it and what is in it, which are listed
 * one after another. */
static ArgandResult paint_listed(PaintRun *run, uint32_t of)
{
    ArgandTree *tree = run->tree;
    ArgandSnapshot *snapshot = run->snapshot;
    const ArgandNodeMove *move = of == ARGAND_NO_SLOT ? NULL : tree->nodes[of].move;
    ArgandFrame *frame = snapshot->frame, beneath;
    ArgandResult result = move ? argand_frame_stage(frame, &beneath) : ARGAND_RESULT_OK;
    if (result != ARGAND_RESULT_OK) return result;
    while (run->next < run->count && result == ARGAND_RESULT_OK) {
        const uint32_t slot = argand_wire_get32(run->cmd + (size_t)run->next * ARGAND_LIST_NODE_BYTES + 4);
        if (move && !painted_in(snapshot, slot, of)) break;
        if (slot != of && tree->nodes[slot].move) {
            result = paint_listed(run, slot);
            continue;
        }
        result = paint_watched(tree, snapshot, &snapshot->placements[slot]);
        if (result != ARGAND_RESULT_OK) break;
        snapshot->order[snapshot->count++].slot = slot;
        ++run->next;
    }
    if (!move) return result;
    const ArgandPlacement *place = &snapshot->placements[of];
    const ArgandCellRect full = {{0, 0}, frame->size}, clip = within(place->surface.bounds, frame->size);
    const double way = argand_move_way(move, tree->watermark);
    if (result == ARGAND_RESULT_OK && way < 1) {
        /* The frame gets what lay beneath again, and the node's cells are what the transition draws: of a node that
         * reaches over the frame's edge, those the frame holds. */
        FrameCell *cells = frame->cells;
        frame->cells = beneath.cells;
        beneath.cells = cells;
        leave_painted(&beneath, frame, full);
        ArgandSurfaceView over = place->parent.tree ? snapshot->placements[place->parent.slot].surface :
                                                      (ArgandSurfaceView){.frame = frame, .clip = full};
        /* What the parent's tap says of cells was said when they were painted. */
        over.frame = frame;
        over.tap = NULL;
        over.bounds = clip;
        if (!empty(clip) && way > 0)
            result = argand_move_draw(&tree->allocator, &move->look, way * way * (3 - 2 * way), &beneath, clip, &over, argand_node_owner(place->id));
        tree->painting_read_time = true;
    }
    argand_frame_discard(&beneath);
    return result;
}

ArgandResult argand_render_execute_cpu(ArgandTree *tree, ArgandSnapshot *candidate,
                                       const unsigned char *bytes, size_t length, bool *replan)
{
    if (!tree || !candidate || !bytes || length < ARGAND_LIST_HEADER || memcmp(bytes, "NTRL", 4))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (argand_wire_get32(bytes + 4) != ARGAND_RENDER_LIST_VERSION) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    const uint32_t count = argand_wire_get32(bytes + 28);
    const uint64_t generation = (uint64_t)argand_wire_get32(bytes + 12) << 32 | argand_wire_get32(bytes + 8);
    const ArgandCellSize size = argand_frame_size(candidate->frame);
    const uint32_t words = argand_wire_get32(bytes + 24), flags = words >> 16;
    if (generation != tree->render.publishes + 1 || argand_wire_get32(bytes + 16) != size.columns ||
        argand_wire_get32(bytes + 20) != size.rows || (words & 0xffff) != (4u | 8u << 8) || flags > ARGAND_LIST_SOME ||
        argand_wire_get32(bytes + 32) != length || argand_wire_get32(bytes + 36) || count > candidate->slots ||
        (uint64_t)count * ARGAND_LIST_NODE_BYTES != length - ARGAND_LIST_HEADER)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    /* A list of every node paints into a snapshot nothing has painted yet. A list of some paints into the
     * snapshot the tree shows, and names no more nodes than a damage record holds. */
    const bool some = flags == ARGAND_LIST_SOME;
    if (some ? candidate != &tree->committed || count > ARGAND_DAMAGE_RECTS || !replan : candidate->count != 0)
        return ARGAND_RESULT_INVALID_ARGUMENT;

    /* Validate the complete list before invoking any application callback. */
    uint32_t expected = candidate->placements[tree->root].placed ? tree->root : ARGAND_NO_SLOT;   /* The root can be hidden. */
    size_t at = 0;
    const unsigned char *cmd = bytes + ARGAND_LIST_HEADER;
    for (uint32_t i = 0; i < count; ++i, cmd += ARGAND_LIST_NODE_BYTES) {
        const uint32_t tag = argand_wire_get32(cmd), slot = argand_wire_get32(cmd + 4);
        if ((tag & 0xffff) != ARGAND_LIST_PAINT_NODE) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
        if (tag >> 16 != ARGAND_LIST_NODE_BYTES || argand_wire_get32(cmd + 12)) return ARGAND_RESULT_INVALID_ARGUMENT;
        if (some) {
            /* Each named node is one the snapshot painted, later in its paint order than the one before. */
            while (at < candidate->count && candidate->order[at].slot != slot) ++at;
            if (at++ >= candidate->count) return ARGAND_RESULT_INVALID_ARGUMENT;
        } else {
            if (expected == ARGAND_NO_SLOT || slot != expected) return ARGAND_RESULT_INVALID_ARGUMENT;
            expected = next_paint(candidate, expected);
        }
        if (argand_wire_get32(cmd + 8) != candidate->placements[slot].id.generation) return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    cmd = bytes + ARGAND_LIST_HEADER;
    if (some) return repaint(tree, candidate, cmd, count, replan);
    if (expected != ARGAND_NO_SLOT) return ARGAND_RESULT_INVALID_ARGUMENT;
    return paint_listed(&(PaintRun){.tree = tree, .snapshot = candidate, .cmd = cmd, .count = count}, ARGAND_NO_SLOT);
}
