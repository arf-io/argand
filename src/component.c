#include "glyphs_internal.h"
#include "property_internal.h"
#include "canvas_internal.h"
#include "heap_internal.h"
#include "key_hold.h"

#include <string.h>

ARGAND_DECLARE_ALIGNMENT(ArgandTree);
ARGAND_DECLARE_ALIGNMENT(ArgandNode);
ARGAND_DECLARE_ALIGNMENT(ArgandNodeMove);

ArgandResult argand_tree_create(const ArgandAllocator *allocator, ArgandTree **out)
{
    ArgandAllocator selected;
    if (!out || !argand_allocator_get(allocator, &selected)) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandTree *tree = argand_allocate(&selected, sizeof(*tree), ARGAND_ALIGNMENT(ArgandTree));
    if (!tree) return ARGAND_RESULT_ALLOCATION_FAILED;
    *tree = (ArgandTree){.allocator = selected, .root = ARGAND_NO_SLOT, .vacancy = ARGAND_NO_SLOT,
                    .dirty = ARGAND_INVALIDATE_LAYOUT};
    argand_links_init(&tree->links, &selected);
    argand_pictures_init(&tree->pictures, &selected);
    *out = tree;
    return ARGAND_RESULT_OK;
}

uint32_t argand_tree_preorder(const ArgandTree *tree, uint32_t root, uint32_t slot, bool descend)
{
    if (descend && tree->nodes[slot].first != ARGAND_NO_SLOT) return tree->nodes[slot].first;
    while (slot != root && tree->nodes[slot].next == ARGAND_NO_SLOT)
        slot = tree->nodes[slot].parent;
    return slot == root ? ARGAND_NO_SLOT : tree->nodes[slot].next;
}

static void append(ArgandTree *tree, uint32_t parent, uint32_t slot)
{
    ArgandNode *node = &tree->nodes[slot];
    node->parent = parent;
    if (parent == ARGAND_NO_SLOT) {
        tree->root = slot;
        return;
    }
    ArgandNode *container = &tree->nodes[parent];
    node->previous = container->last;
    if (container->last == ARGAND_NO_SLOT) container->first = slot;
    else tree->nodes[container->last].next = slot;
    container->last = slot;
    ++container->children;
}

static void unlink(ArgandTree *tree, uint32_t slot)
{
    ArgandNode *node = &tree->nodes[slot];
    if (node->parent == ARGAND_NO_SLOT) tree->root = ARGAND_NO_SLOT;
    else {
        ArgandNode *parent = &tree->nodes[node->parent];
        if (node->previous != ARGAND_NO_SLOT) tree->nodes[node->previous].next = node->next;
        else parent->first = node->next;
        if (node->next != ARGAND_NO_SLOT) tree->nodes[node->next].previous = node->previous;
        else parent->last = node->previous;
        --parent->children;
    }
    node->parent = node->previous = node->next = ARGAND_NO_SLOT;
}

static ArgandResult grow_nodes(ArgandTree *tree)
{
    const size_t limit = SIZE_MAX / sizeof(ArgandNode) < UINT32_MAX ?
                         SIZE_MAX / sizeof(ArgandNode) : UINT32_MAX;
    if (tree->capacity == limit) return ARGAND_RESULT_OUT_OF_RANGE;
    size_t capacity = tree->capacity ? tree->capacity : 8;
    capacity = capacity > limit / 2 ? limit : capacity * 2;
    ArgandNode *nodes = argand_allocate(&tree->allocator, capacity * sizeof(*nodes), ARGAND_ALIGNMENT(ArgandNode));
    if (!nodes) return ARGAND_RESULT_ALLOCATION_FAILED;
    if (tree->slots) memcpy(nodes, tree->nodes, tree->slots * sizeof(*nodes));
    argand_release(&tree->allocator, tree->nodes, tree->capacity * sizeof(*nodes), ARGAND_ALIGNMENT(ArgandNode));
    tree->nodes = nodes;
    tree->capacity = capacity;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_tree_mount(ArgandTree *tree, ArgandNodeId parent, const ArgandComponentOps *ops,
                               void *state, ArgandMountOptions options, ArgandNodeId *out)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    if (!out || !ops || !ops->measure || !ops->layout || !ops->paint)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    const uint32_t parent_slot = argand_node_null(parent) ? ARGAND_NO_SLOT : parent.slot;
    if (!argand_node_null(parent)) {
        const ArgandResult result = argand_node_validate(tree, parent);
        if (result != ARGAND_RESULT_OK) return result;
    } else if (tree->root != ARGAND_NO_SLOT) return ARGAND_RESULT_INVALID_ARGUMENT;

    uint32_t slot = tree->vacancy, generation = 1;
    if (slot == ARGAND_NO_SLOT) {
        if (tree->slots == tree->capacity) {
            const ArgandResult result = grow_nodes(tree);
            if (result != ARGAND_RESULT_OK) return result;
        }
        slot = (uint32_t)tree->slots++;
    } else {
        generation = tree->nodes[slot].generation + 1;
        tree->vacancy = tree->nodes[slot].next;
    }
    tree->nodes[slot] = (ArgandNode){.ops = *ops, .options = options, .state = state,
        .generation = generation, .first = ARGAND_NO_SLOT, .last = ARGAND_NO_SLOT,
        .previous = ARGAND_NO_SLOT, .next = ARGAND_NO_SLOT, .live = true};
    append(tree, parent_slot, slot);
    ++tree->parts;
    argand_tree_dirty(tree, ARGAND_INVALIDATE_LAYOUT);
    *out = argand_node_ref(tree, slot);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_tree_move(ArgandTree *tree, ArgandNodeId id, ArgandNodeId parent)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    ArgandResult result = argand_node_validate(tree, id);
    if (result != ARGAND_RESULT_OK) return result;
    if (argand_node_null(parent))
        return id.slot == tree->root ? ARGAND_RESULT_OK : ARGAND_RESULT_INVALID_ARGUMENT;
    result = argand_node_validate(tree, parent);
    if (result != ARGAND_RESULT_OK) return result;
    if (id.slot == tree->root) return ARGAND_RESULT_INVALID_ARGUMENT;
    for (uint32_t ancestor = parent.slot; ancestor != ARGAND_NO_SLOT; ancestor = tree->nodes[ancestor].parent)
        if (ancestor == id.slot) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->nodes[id.slot].parent != parent.slot) {
        unlink(tree, id.slot);
        append(tree, parent.slot, id.slot);
        argand_tree_dirty(tree, ARGAND_INVALIDATE_LAYOUT);
    }
    return ARGAND_RESULT_OK;
}

static bool holds_focus(const ArgandTree *tree, uint32_t root)
{
    if (!argand_node_live(tree, tree->focus)) return false;
    for (uint32_t slot = tree->focus.slot; slot != ARGAND_NO_SLOT; slot = tree->nodes[slot].parent)
        if (slot == root) return true;
    return false;
}

static void retire_subtree(ArgandTree *tree, uint32_t root)
{
    /* The outermost removed scope holding focus names the focus to restore. */
    ArgandNodeId restore = {0};
    if (holds_focus(tree, root))
        for (uint32_t slot = root; slot != ARGAND_NO_SLOT; slot = argand_tree_preorder(tree, root, slot, true))
            if (tree->nodes[slot].focus_scope && holds_focus(tree, slot)) {
                restore = tree->nodes[slot].focus_restore;
                break;
            }
    for (uint32_t slot = root; slot != ARGAND_NO_SLOT; slot = argand_tree_preorder(tree, root, slot, true))
        tree->nodes[slot].live = false;
    unlink(tree, root);
    argand_tree_dirty(tree, ARGAND_INVALIDATE_LAYOUT);
    argand_tree_prune_schedule(tree);
    argand_tree_prune_input_restoring(tree, restore);

    uint32_t slot = root;
    while (tree->nodes[slot].first != ARGAND_NO_SLOT) slot = tree->nodes[slot].first;
    for (;;) {
        ArgandNode *node = &tree->nodes[slot];
        const uint32_t parent = node->parent, next = node->next;
        const uint32_t generation = node->generation;
        argand_property_release_provider(tree, node);
        if (node->ops.dispose) node->ops.dispose(node->state);
        argand_property_release_table(tree, node);
        tree->own_colors -= node->own_colors;
        tree->hidden -= node->hidden;
        if (node->move) {
            argand_release(&tree->allocator, node->move, sizeof *node->move, ARGAND_ALIGNMENT(ArgandNodeMove));
            node->move = NULL;
            --tree->moving;
        }
        argand_heap_free(&tree->allocator, node->name);
        *node = (ArgandNode){.generation = generation};
        if (generation != UINT32_MAX) {
            node->next = tree->vacancy;
            tree->vacancy = slot;
        }
        if (slot == root) break;
        if (next == ARGAND_NO_SLOT) slot = parent;
        else {
            slot = next;
            while (tree->nodes[slot].first != ARGAND_NO_SLOT) slot = tree->nodes[slot].first;
        }
    }
}

ArgandResult argand_tree_remove(ArgandTree *tree, ArgandNodeId id)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    const ArgandResult result = argand_node_validate(tree, id);
    if (result != ARGAND_RESULT_OK) return result;
    tree->busy = true;
    retire_subtree(tree, id.slot);
    tree->busy = false;
    return ARGAND_RESULT_OK;
}

void argand_tree_destroy(ArgandTree *tree)
{
    if (!tree || tree->busy) return;
    tree->busy = true;
    if (tree->root != ARGAND_NO_SLOT) retire_subtree(tree, tree->root);
    while (tree->attachments) {
        ArgandTreeAttachment *attachment = tree->attachments;
        tree->attachments = attachment->next;
        *attachment = (ArgandTreeAttachment){0};
    }
    argand_tree_release_schedule(tree);
    argand_tree_release_intents(tree);
    argand_tree_release_gestures(tree);
    argand_tree_release_copied(tree);
    argand_tree_view_release(tree, tree->view);
    argand_snapshot_destroy(tree, &tree->committed);
    argand_snapshot_destroy(tree, &tree->spare);
    argand_render_discard(tree);
    argand_links_release(&tree->links);
    argand_pictures_release(&tree->pictures);
    const ArgandAllocator allocator = tree->allocator;
    argand_release(&allocator, tree->nodes, tree->capacity * sizeof(*tree->nodes), ARGAND_ALIGNMENT(ArgandNode));
    argand_release(&allocator, tree, sizeof(*tree), ARGAND_ALIGNMENT(ArgandTree));
}

ArgandOwnerToken argand_node_owner(ArgandNodeId node)
{
    return node.tree ? (uint64_t)node.generation << 32 | node.slot : 0;
}

ArgandInvalidation argand_tree_pending(const ArgandTree *tree)
{
    return tree ? tree->dirty : ARGAND_INVALIDATE_NONE;
}

ArgandResult argand_tree_invalidate(ArgandTree *tree, ArgandNodeId id, ArgandInvalidation flags)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    if (flags < ARGAND_INVALIDATE_NONE || flags > ARGAND_INVALIDATE_LAYOUT) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandResult result = argand_node_validate(tree, id);
    if (result == ARGAND_RESULT_OK) argand_tree_dirty_node(tree, id.slot, flags);
    return result;
}

static ArgandDeadline pending_update(const ArgandTree *tree, const ArgandNode *node)
{
    if (!node->ops.update) return (ArgandDeadline){0};
    return node->updated ? node->deadline : (ArgandDeadline){.scheduled = true, .at = tree->watermark};
}

ArgandResult argand_tree_set_post_process(ArgandTree *tree, ArgandFramePostProcess process, void *user)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    tree->post_process = process;
    tree->post_user = process ? user : NULL;
    argand_tree_dirty(tree, ARGAND_INVALIDATE_PAINT);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_tree_set_glyph_style(ArgandTree *tree, ArgandGlyphStyle style)
{
    if (!tree || !argand_glyphs_whole(style)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    if (style != tree->glyphs) argand_tree_dirty(tree, ARGAND_INVALIDATE_PAINT);
    tree->glyphs = style;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_tree_set_cell_pixels(ArgandTree *tree, ArgandCellSize pixels)
{
    if (!tree || !pixels.columns != !pixels.rows) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    if (pixels.columns > 4096 || pixels.rows > 4096) return ARGAND_RESULT_OUT_OF_RANGE;
    if (pixels.columns != tree->cell_pixels.columns || pixels.rows != tree->cell_pixels.rows) argand_tree_dirty(tree, ARGAND_INVALIDATE_LAYOUT);
    tree->cell_pixels = pixels;
    return ARGAND_RESULT_OK;
}

ArgandCellSize argand_tree_cell_pixels(const ArgandTree *tree)
{
    return tree ? tree->cell_pixels : (ArgandCellSize){0};
}

ArgandResult argand_tree_set_terminal_colors(ArgandTree *tree, const ArgandTerminalColors *colors)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    ArgandFitTerminal terminal;
    memset(&terminal, 0, sizeof terminal);      /* Its gaps too: it is compared as bytes. */
    if (colors) {
        const ArgandResult result = argand_fit_terminal(colors, ARGAND_FIT_OKLAB, &terminal);
        if (result != ARGAND_RESULT_OK) return result;
    }
    if (!memcmp(&terminal, &tree->terminal, sizeof terminal)) return ARGAND_RESULT_OK;
    memcpy(&tree->terminal, &terminal, sizeof terminal);
    ++tree->terminal_turn;
    argand_tree_dirty(tree, ARGAND_INVALIDATE_PAINT);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_tree_terminal_colors(const ArgandTree *tree, ArgandTerminalColors *out)
{
    if (!tree || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandFitTerminal *t = &tree->terminal;
    const bool palette = t->depth == ARGAND_DEPTH_PALETTE;
    *out = (ArgandTerminalColors){.depth = t->depth, .palette = {palette ? t->color : NULL, palette ? t->count : 0}, .matte = t->matte,
                                  .ascii = t->ascii, .width = t->width, .lacks = t->lacks};
    return ARGAND_RESULT_OK;
}

ArgandGlyphStyle argand_tree_glyph_style(const ArgandTree *tree)
{
    return tree ? tree->glyphs : ARGAND_GLYPHS_AS_DRAWN;
}

ArgandResult argand_tree_set_paint_hook(ArgandTree *tree, ArgandNodeId id, const ArgandPaintHook *hook)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    const ArgandResult result = argand_node_validate(tree, id);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandNode *node = &tree->nodes[id.slot];
    node->hooked = hook != NULL;
    node->hook = hook ? *hook : (ArgandPaintHook){0};
    node->hook_deadline = hook && hook->repaint_us ? (ArgandDeadline){.scheduled = true, .at = tree->watermark} : (ArgandDeadline){0};
    ++tree->parts;
    if (!argand_tree_unseen(tree, id.slot)) argand_tree_dirty(tree, ARGAND_INVALIDATE_PAINT);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_tree_mount_options(const ArgandTree *tree, ArgandNodeId id, ArgandMountOptions *out)
{
    if (!tree || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandResult result = argand_node_validate(tree, id);
    if (result == ARGAND_RESULT_OK) *out = tree->nodes[id.slot].options;
    return result;
}

ArgandResult argand_tree_set_mount_options(ArgandTree *tree, ArgandNodeId id, ArgandMountOptions options)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    const ArgandResult result = argand_node_validate(tree, id);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandNode *node = &tree->nodes[id.slot];
    if (node->options.enabled == options.enabled && node->options.focusable == options.focusable &&
        node->options.hit_testable == options.hit_testable) return ARGAND_RESULT_OK;
    node->options = options;
    argand_tree_dirty(tree, ARGAND_INVALIDATE_LAYOUT);
    if ((!options.focusable || !options.enabled) && argand_node_same(tree->focus, id))
        return argand_tree_set_focus(tree, (ArgandNodeId){0});
    return ARGAND_RESULT_OK;
}

ArgandTimeUs argand_tree_time(const ArgandTree *tree) { return tree ? tree->watermark : 0; }

ArgandResult argand_tree_set_shown(ArgandTree *tree, ArgandNodeId id, bool shown, bool closes)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    const ArgandResult result = argand_node_validate(tree, id);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandNode *node = &tree->nodes[id.slot];
    const bool moves = node->hidden == shown || (!shown && node->closes != closes);
    node->closes = closes;
    if (!moves) return ARGAND_RESULT_OK;
    tree->hidden += (size_t)!shown;
    tree->hidden -= (size_t)node->hidden;
    node->hidden = !shown;
    /* What it was told while it was hidden dirtied nothing, so this paints everything. */
    argand_tree_dirty(tree, ARGAND_INVALIDATE_LAYOUT);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_tree_set_move(ArgandTree *tree, ArgandNodeId id, const ArgandNodeMove *move)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    const ArgandResult result = argand_node_validate(tree, id);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandNode *node = &tree->nodes[id.slot];
    if (move) {
        if (!move->look.length || !(move->from >= 0 && move->from <= 1)) return ARGAND_RESULT_INVALID_ARGUMENT;
        if (!node->move) {
            node->move = argand_allocate(&tree->allocator, sizeof *node->move, ARGAND_ALIGNMENT(ArgandNodeMove));
            if (!node->move) return ARGAND_RESULT_ALLOCATION_FAILED;
            ++tree->moving;
        }
        else if (node->move->since == move->since && node->move->from == move->from && node->move->coming == move->coming &&
                 !memcmp(&node->move->look, &move->look, sizeof move->look)) return ARGAND_RESULT_OK;
        *node->move = *move;
    } else {
        if (!node->move) return ARGAND_RESULT_OK;
        argand_release(&tree->allocator, node->move, sizeof *node->move, ARGAND_ALIGNMENT(ArgandNodeMove));
        node->move = NULL;
        --tree->moving;
    }
    argand_tree_dirty(tree, ARGAND_INVALIDATE_PAINT);
    return ARGAND_RESULT_OK;
}

ArgandDeadline argand_tree_next_update(const ArgandTree *tree)
{
    ArgandDeadline next = {0};
    if (!tree) return next;
    for (size_t i = 0; i < tree->slots; ++i) {
        if (!tree->nodes[i].live || argand_tree_unseen(tree, (uint32_t)i)) continue;
        if (tree->nodes[i].move) {
            const ArgandTimeUs frame = tree->watermark <= UINT64_MAX - ARGAND_FRAME_US ? tree->watermark + ARGAND_FRAME_US : UINT64_MAX;
            if (!next.scheduled || frame < next.at) next = (ArgandDeadline){.scheduled = true, .at = frame};
        }
        const ArgandDeadline found = pending_update(tree, &tree->nodes[i]);
        if (found.scheduled && (!next.scheduled || found.at < next.at)) next = found;
        const ArgandDeadline repaint = tree->nodes[i].hook_deadline;
        if (repaint.scheduled && (!next.scheduled || repaint.at < next.at)) next = repaint;
    }
    const ArgandDeadline key = argand_keys_deadline(&tree->keys, NULL);
    if (key.scheduled && (!next.scheduled || key.at < next.at)) next = key;
    return next;
}

ArgandResult argand_tree_tick(ArgandTree *tree, ArgandTimeUs now, ArgandMotionPolicy motion)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    if (motion != ARGAND_MOTION_FULL && motion != ARGAND_MOTION_REDUCED) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (now < tree->watermark) return ARGAND_RESULT_OUT_OF_RANGE;
    /* With full motion back, what stood still for want of it is asked again: it has no deadline to wake up by. */
    if (motion != tree->motion) tree->moves_again = motion == ARGAND_MOTION_FULL;
    if (tree->moving && now != tree->watermark) argand_tree_dirty(tree, ARGAND_INVALIDATE_PAINT);
    tree->watermark = now;
    tree->motion = motion;
    tree->busy = true;
    argand_tree_expire_keys(tree, now);
    ArgandResult result = ARGAND_RESULT_OK;
    for (uint32_t slot = tree->root; slot != ARGAND_NO_SLOT;
         slot = argand_tree_preorder(tree, tree->root, slot, true)) {
        ArgandNode *node = &tree->nodes[slot];
        if (node->hook_deadline.scheduled && node->hook_deadline.at <= now) {
            /* Reduced motion holds a hooked node still until the policy changes. */
            const ArgandTimeUs step = node->hook.repaint_us;
            node->hook_deadline = motion == ARGAND_MOTION_FULL && step <= UINT64_MAX - now ?
                (ArgandDeadline){.scheduled = true, .at = now + step} : (ArgandDeadline){0};
            if (!argand_tree_unseen(tree, slot)) argand_tree_dirty(tree, ARGAND_INVALIDATE_PAINT);
        } else if (node->hooked && node->hook.repaint_us && !node->hook_deadline.scheduled &&
                   motion == ARGAND_MOTION_FULL) {
            node->hook_deadline = (ArgandDeadline){.scheduled = true, .at = now};
        }
        const ArgandDeadline pending = pending_update(tree, node);
        if (pending.scheduled ? pending.at > now : !tree->moves_again || !node->ops.update) continue;
        ArgandUpdateInfo info = {.now = now, .elapsed = node->updated ? now - node->updated_at : 0, .motion = motion};
        if (tree->keys.count && argand_tree_has_focus_in(tree, slot)) info.keys = argand_tree_keys_down(tree);
        ArgandUpdateReply reply = {0};
        result = node->ops.update(node->state, info, &reply);
        if (result != ARGAND_RESULT_OK) break;
        if (reply.invalidate < ARGAND_INVALIDATE_NONE || reply.invalidate > ARGAND_INVALIDATE_LAYOUT) {
            result = ARGAND_RESULT_INVALID_ARGUMENT;
            break;
        }
        node->updated = true;
        node->updated_at = now;
        node->deadline = reply.next.scheduled ? reply.next : (ArgandDeadline){0};
        if (!argand_tree_unnoticed(tree, slot, reply.invalidate)) argand_tree_dirty(tree, reply.invalidate);
    }
    if (result == ARGAND_RESULT_OK) tree->moves_again = false;
    tree->busy = false;
    return result;
}
