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

ArgandDamageReason argand_render_plan(const ArgandTree *tree, ArgandCellSize size, uint32_t slots[ARGAND_DAMAGE_RECTS], size_t *count)
{
    const ArgandSnapshot *shown = &tree->committed;
    *count = 0;
    if (!shown->frame) return ARGAND_DAMAGE_FIRST;
    if (shown->frame->size.columns != size.columns || shown->frame->size.rows != size.rows) return ARGAND_DAMAGE_RESIZE;
    if (tree->dirty == ARGAND_INVALIDATE_LAYOUT) return ARGAND_DAMAGE_LAYOUT;
    if (tree->post_process) return ARGAND_DAMAGE_POST_PROCESS;
    if (tree->motion != tree->published_motion) return ARGAND_DAMAGE_MOTION;
    if (tree->glyphs != shown->frame->glyphs) return ARGAND_DAMAGE_GLYPHS;
    if (tree->map_identity != tree->published_map) return ARGAND_DAMAGE_COLORS;
    if (tree->dirty == ARGAND_INVALIDATE_NONE) return ARGAND_DAMAGE_EXPLICIT;
    if (tree->dirty_whole) return ARGAND_DAMAGE_UNNAMED;
    if (!shown->placements || shown->slots != tree->slots) return ARGAND_DAMAGE_LAYOUT;
    /* In paint order: the invalidated nodes; those that read a time that has since moved; and, where a stock component
     * named itself, those that may draw from what changed with it. */
    const bool later = tree->watermark != tree->published_at;
    ArgandDamageReason reason = ARGAND_DAMAGE_PARTIAL;
    for (size_t i = 0; i < shown->count; ++i) {
        const uint32_t slot = shown->order[i].slot;
        const ArgandPlacement *place = &shown->placements[slot];
        const ArgandCellRect clip = within(place->surface.clip, size);
        /* A node painted after an invalidated one, and over it or from what the frame held, would differ too. */
        if (*count && place->marks & ARGAND_PAINT_READ_FRAME) reason = ARGAND_DAMAGE_OVERLAP;
        for (size_t k = 0; k < *count; ++k)
            if (overlap(clip, within(shown->placements[slots[k]].surface.clip, size))) reason = ARGAND_DAMAGE_OVERLAP;
        const ArgandNode *node = &tree->nodes[slot];
        if (!node->dirty && !(later && place->marks & ARGAND_PAINT_READ_TIME) &&
            !(tree->dirty_stock && (!node->closed || node->hooked))) continue;
        if (node->hooked) return ARGAND_DAMAGE_HOOK;
        if (place->marks & ARGAND_PAINT_ENTANGLED || place->surface.masked) return ARGAND_DAMAGE_BENEATH;
        if (*count == ARGAND_DAMAGE_RECTS) return ARGAND_DAMAGE_MANY;
        slots[(*count)++] = slot;
    }
    return reason;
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
    uint32_t written = 0, slot = slots ? ARGAND_NO_SLOT : tree->root;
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
    ArgandCellRect clip, kept;  /* The node's clip in the frame, and the cells set aside for it. */
    ArgandPlacement painted;    /* The placement the node painted into: the shown one, with what this paint made. */
    bool done;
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
    }
}

/* Paint the listed nodes again in the frame the tree shows. Each is painted alone: its own glyphs are taken out,
 * its own backgrounds are marked to be written again, and it paints over what lies beneath it, which is still in
 * the frame. Its cells are set aside first, so that a paint that fails, or does what cannot be followed, leaves
 * the frame as it was. */
static ArgandResult repaint(ArgandTree *tree, ArgandSnapshot *shown, const unsigned char *cmd, uint32_t count, bool *replan)
{
    ArgandFrame *frame = shown->frame;
    Repaint nodes[ARGAND_DAMAGE_RECTS];
    size_t cells = 0;
    for (uint32_t k = 0; k < count; ++k) {
        const uint32_t slot = argand_wire_get32(cmd + (size_t)k * ARGAND_LIST_NODE_BYTES + 4);
        const ArgandPlacement *place = &shown->placements[slot];
        nodes[k] = (Repaint){.slot = slot, .clip = within(place->surface.clip, frame->size)};
        nodes[k].kept = kept(nodes[k].clip, frame->size);
        cells += area(nodes[k].kept);
        /* What the node did when it was last painted decides whether it can be painted alone at all. */
        if (tree->nodes[slot].hooked || place->marks & ARGAND_PAINT_ENTANGLED || place->surface.masked) {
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
    uint32_t expected = tree->root;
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
    for (uint32_t i = 0; i < count; ++i, cmd += ARGAND_LIST_NODE_BYTES) {
        const uint32_t slot = argand_wire_get32(cmd + 4);
        const ArgandResult result = paint_watched(tree, candidate, &candidate->placements[slot]);
        if (result != ARGAND_RESULT_OK) return result;
        candidate->order[candidate->count++].slot = slot;
    }
    return ARGAND_RESULT_OK;
}
