#ifndef ARGAND_INTERNAL_COMPONENT_H
#define ARGAND_INTERNAL_COMPONENT_H

#include <argand/component.h>
#include <argand/shader.h>
#include <argand/surface.h>
#include <argand/text_paint.h>

#include "allocator.h"
#include "render_list.h"

#define ARGAND_NO_SLOT UINT32_MAX

/* A size a leaf answered, and the limits it answered for. */
typedef struct ArgandMeasured { ArgandConstraints limits; ArgandCellSize size; } ArgandMeasured;

typedef struct ArgandNode {
    ArgandComponentOps ops;
    ArgandMountOptions options;
    void *state;
    uint32_t generation, parent, first, last, previous, next;
    size_t children;
    ArgandDeadline deadline;
    ArgandTimeUs updated_at;
    bool live, updated;
    const struct ArgandPropertyDescriptor *properties;
    struct ArgandPropertyProviderTable *property_provider;
    size_t property_count;
    bool owns_properties;
    ArgandPaintHook hook;
    ArgandDeadline hook_deadline;
    bool hooked;
    bool focus_scope;            /* Focus and traversal stay inside while this is the top scope. */
    ArgandNodeId focus_restore;  /* Focus to restore when the scope is removed. */
    bool own_colors;             /* It and what is in it are shown as they were painted, whatever the tree's color map. */
    bool dirty;                  /* A paint invalidation named this node since the last successful publish. */
    bool closed;                 /* What it paints comes from what its own calls were given and from the focus, and
                                  * from nothing else. Stock components that were read for it, with no callback of the
                                  * application's, say so; see argand_tree_dirty_stock. What it measures comes only from
                                  * there too, so a closed leaf's last answers are kept until it asks for a layout. */
    uint8_t measures;            /* How many answers are kept, the newest first. */
    ArgandMeasured measured[2];
} ArgandNode;

typedef struct ArgandPlacement {
    ArgandNodeId id, parent;
    ArgandSurfaceView surface;
    ArgandCellSize preferred;
    void *paint_data;
    void (*dispose_paint_data)(void *);
    size_t measured_by, measurement;
    uint32_t paint_first, paint_next, traversal_next;
    int32_t z;
    bool placed, enabled;
    uint8_t marks;              /* ARGAND_PAINT_*: what the node's paint into this snapshot did. */
} ArgandPlacement;

struct ArgandPaintContext {
    const ArgandSurfaceView *surface;
    ArgandOwnerToken owner;
    ArgandPlacement *placement;
    ArgandCellSize assigned;
    ArgandTimeUs now;
    ArgandMotionPolicy motion;
    bool *read_time;   /* Set when this paint reads the time, so a later time must paint again. */
    const struct ArgandSnapshot *snapshot;   /* The arrangement painted: where this publication places every node. */
};

typedef struct ArgandPaintOrder {
    uint32_t slot, parent;
    int32_t z;
    size_t insertion;
} ArgandPaintOrder;

typedef struct ArgandSnapshot {
    ArgandFrame *frame;
    ArgandPlacement *placements;
    ArgandPaintOrder *order;
    size_t slots, count;
    ArgandRenderList list;
} ArgandSnapshot;

typedef struct ArgandIntent ArgandIntent;
typedef struct ArgandGesture ArgandGesture;
typedef struct ArgandSchedule ArgandSchedule;
typedef struct ArgandLocalPosition { int64_t x, y; } ArgandLocalPosition;
/* What holds something of a scene's shader painter: told when it is about to change. */
typedef struct ArgandPainterUser {
    struct ArgandPainterUser *next, **link;
    void (*change)(struct ArgandPainterUser *user, const ArgandShaderPainter *painter);
} ArgandPainterUser;
typedef struct ArgandTreeAttachment {
    ArgandTree *tree;
    struct ArgandTreeAttachment *next;
} ArgandTreeAttachment;

struct ArgandTree {
    ArgandAllocator allocator;
    ArgandNode *nodes;
    size_t slots, capacity;
    uint32_t root, vacancy;
    ArgandRenderCounters render;
    ArgandSnapshot committed;
    ArgandSnapshot spare;          /* The snapshot before the committed one, kept for the next publish to reuse. */
    ArgandTimeUs watermark;
    ArgandMotionPolicy motion;
    ArgandGlyphStyle glyphs;
    ArgandPainterUser *painter_users;
    ArgandMotionPolicy published_motion;  /* The motion policy the committed snapshot was painted under. */
    ArgandTimeUs published_at;            /* The time the committed snapshot was painted at. */
    bool painting_read_time;              /* The paint under way read the time (argand_paint_time, a shade, a hook). */
    bool published_read_time;             /* The committed snapshot's paint read the time. */
    const struct ArgandColorMap *map;     /* What the tree is shown through, or NULL. */
    uint64_t map_identity, published_map; /* Its pairs (argand_color_map_identity), and those of the last publish. */
    size_t own_colors;                 /* How many nodes keep their own colors under a map. */
    ArgandFrame *view;                 /* With one: the committed frame in the map's colors, for everyone but the painter. */
    ArgandFramePostProcess post_process;
    void *post_user;
    ArgandInvalidation dirty;
    size_t dirty_nodes;            /* Nodes a paint invalidation has named since the last successful publish. */
    bool dirty_whole;              /* An invalidation since then named no node, or asked for layout. */
    bool dirty_stock;              /* A stock component named itself since then. */
    ArgandTreeDamage damage;       /* What the last successful publish changed. */
    struct FrameCell *saved;       /* Cells set aside while invalidated nodes are painted alone; kept to reuse. */
    size_t saved_capacity;
    bool busy;
    uint64_t parts;                /* Nodes mounted and paint hooks set so far. A scene counts the ones its own
                                    * operations made, and so sees a part an application added to its tree. */
    ArgandNodeId focus;
    ArgandNodeId hover, pressed;   /* Latest positioned pointer hit; target of a held press. */
    ArgandGesture *gestures;
    ArgandIntent *intent_first, *intent_last;
    ArgandTreeAttachment *attachments;
    ArgandSchedule *schedule;
};

static inline bool argand_node_same(ArgandNodeId a, ArgandNodeId b)
{
    return a.tree == b.tree && a.slot == b.slot && a.generation == b.generation;
}

static inline bool argand_node_null(ArgandNodeId id)
{
    return !id.tree && !id.slot && !id.generation;
}

static inline ArgandNodeId argand_node_ref(const ArgandTree *tree, uint32_t slot)
{
    return slot == ARGAND_NO_SLOT ? (ArgandNodeId){0} :
           (ArgandNodeId){.tree = tree, .slot = slot, .generation = tree->nodes[slot].generation};
}

static inline bool argand_node_live(const ArgandTree *tree, ArgandNodeId id)
{
    return id.tree == tree && id.slot < tree->slots && id.generation &&
           tree->nodes[id.slot].live && id.generation == tree->nodes[id.slot].generation;
}

static inline ArgandResult argand_node_validate(const ArgandTree *tree, ArgandNodeId id)
{
    if (id.tree != tree || !id.generation) return ARGAND_RESULT_INVALID_ARGUMENT;
    return argand_node_live(tree, id) ? ARGAND_RESULT_OK : ARGAND_RESULT_STALE_REFERENCE;
}

/* An invalidation that names no node: any node may have to be painted again. */
static inline void argand_tree_dirty(ArgandTree *tree, ArgandInvalidation flags)
{
    if (flags > tree->dirty) tree->dirty = flags;
    if (flags != ARGAND_INVALIDATE_NONE) tree->dirty_whole = true;
}

/* An invalidation that names its node. While every invalidation since the last publish is a paint invalidation of
 * a named node, the next publish paints those nodes alone where that gives the same frame (argand_tree_publish). */
static inline void argand_tree_dirty_node(ArgandTree *tree, uint32_t slot, ArgandInvalidation flags)
{
    if (flags != ARGAND_INVALIDATE_PAINT) {
        if (flags == ARGAND_INVALIDATE_LAYOUT) tree->nodes[slot].measures = 0;
        argand_tree_dirty(tree, flags);
        return;
    }
    if (flags > tree->dirty) tree->dirty = flags;
    if (!tree->nodes[slot].dirty) {
        tree->nodes[slot].dirty = true;
        ++tree->dirty_nodes;
    }
}

/* A component's own invalidation, from a setter, a property or an event reply. A closed one names its node. Before it did, every node
 * was painted, and a component or a callback of the application's could draw from the value the program had just set
 * without a word to the tree. So those are still painted with it: every node that is not closed, and every hooked one. */
static inline void argand_tree_dirty_stock(ArgandTree *tree, uint32_t slot, ArgandInvalidation flags)
{
    if (flags == ARGAND_INVALIDATE_PAINT && !tree->nodes[slot].closed) {
        argand_tree_dirty(tree, flags);
        return;
    }
    argand_tree_dirty_node(tree, slot, flags);
    if (flags == ARGAND_INVALIDATE_PAINT) tree->dirty_stock = true;
}

/* Make a node a focus scope that restores the given focus on removal.
 * The topmost eligible scope in paint order confines Tab traversal, and
 * focus outside it moves to its first focusable descendant (or itself)
 * whenever input is pruned. */
void argand_tree_set_focus_scope(ArgandTree *tree, ArgandNodeId node, ArgandNodeId restore);
/* Prune input after a change; when focus was lost, give it to restore if
 * that is focusable and inside the active scope, before the scope settles.
 * Focus changes are notified and the prior holder's captures cancelled. */
void argand_tree_prune_input_restoring(ArgandTree *tree, ArgandNodeId restore);

/* Preorder successor within the given subtree. */
uint32_t argand_tree_preorder(const ArgandTree *tree, uint32_t root, uint32_t slot, bool descend);
/* The list of every placed node of the candidate, in paint order; or, given slots (in paint order), of those. */
ArgandResult argand_render_record_cpu(const ArgandTree *tree, ArgandSnapshot *candidate, ArgandCellSize size,
                                      const uint32_t *slots, size_t count);
/* Check the whole list, then paint its nodes. A list of every node paints into the candidate, which is a new
 * snapshot. A list of some nodes (ARGAND_LIST_SOME) paints them again in the snapshot the tree shows, which the
 * candidate then is: each is painted alone over what lies beneath it, and all of them are put back as they were
 * when one fails. *replan is set, with everything put back, when a node did what cannot be followed and the tree
 * has to be painted instead. */
ArgandResult argand_render_execute_cpu(ArgandTree *tree, ArgandSnapshot *candidate,
                                       const unsigned char *bytes, size_t length, bool *replan);
/* Call one node's paint, with its hook, into the placement given, one of the snapshot's. */
ArgandResult argand_render_paint_node(ArgandTree *tree, const ArgandSnapshot *snapshot, ArgandPlacement *place);
/* Where the arrangement being painted places a node, or NULL when it does not: for a component that draws beside
 * another node, which the published placements (argand_tree_placement) show as it was one publication before. */
const ArgandPlacement *argand_paint_placement(const ArgandPaintContext *paint, ArgandNodeId node);
/* Where the arrangement being laid out has placed a node so far, or NULL: a node is placed when its parent's
 * layout has run, and the layout runs parents first and earlier children first. */
const ArgandPlacement *argand_layout_placement(const ArgandLayoutContext *context, ArgandNodeId node);
/* The part of a placement's clip that a frame of this size holds. */
ArgandCellRect argand_render_clip(const ArgandPlacement *place, ArgandCellSize size);
/* What the last successful publish changed (render_list.h). */
const ArgandTreeDamage *argand_tree_damage_record(const ArgandTree *tree);
/* A number that stands for the pairs of a map: zero for no map. */
uint64_t argand_color_map_identity(const struct ArgandColorMap *map);
/* The frame a tree shows through its color map (tree_view.c). ready gives the one there is, or a new one of this size,
 * which is the only step that can fail; commit shows it, or none without a map, after the committed frame changed as a
 * whole; refresh brings the cells of a rectangle inside the frame up to date. */
ArgandResult argand_tree_view_ready(ArgandTree *tree, ArgandCellSize size, ArgandFrame **out);
void argand_tree_view_commit(ArgandTree *tree, ArgandFrame *view);
void argand_tree_view_refresh(ArgandTree *tree, ArgandCellRect rect);
void argand_tree_view_release(ArgandTree *tree, ArgandFrame *view);
/* Whether a publish at size can paint the invalidated nodes alone: ARGAND_DAMAGE_PARTIAL and their slots in paint order,
 * or the reason every node has to be painted. */
ArgandDamageReason argand_render_plan(const ArgandTree *tree, ArgandCellSize size, uint32_t slots[ARGAND_DAMAGE_RECTS], size_t *count);
void argand_render_discard(ArgandTree *tree);
void argand_snapshot_destroy(const ArgandTree *tree, ArgandSnapshot *snapshot);
/* Whether the committed frame is what publishing at size now would paint: nothing invalidated since, the same size
 * and motion, no post-process (which may change a frame without an invalidation), and the same time unless the
 * paint that made it read no time. */
bool argand_tree_current(const ArgandTree *tree, ArgandCellSize size);
ArgandResult argand_component_paint_text(ArgandPaintContext *paint, ArgandCellPoint position,
                                  const ArgandTextLayout *layout, const ArgandTextPaintOptions *options);
/* A stock leaf can attach one owned value to the frame it is painting. */
void argand_component_attach_paint_data(ArgandPaintContext *paint, void *data, void (*dispose)(void *));

/* Input-state seam. Both entry points run while the mutation guard is held.
 * A retiring node keeps its descriptor until pruning and notifications finish. */
const ArgandPlacement *argand_tree_placement(const ArgandTree *tree, ArgandNodeId node);
void argand_tree_prune_input(ArgandTree *tree);
void argand_tree_release_intents(ArgandTree *tree);
void argand_tree_drop_intent(ArgandTree *tree);
void argand_tree_prune_schedule(ArgandTree *tree);
void argand_tree_release_schedule(ArgandTree *tree);
void argand_tree_release_gestures(ArgandTree *tree);
bool argand_component_local_position(const ArgandEventContext *context, ArgandLocalPosition *out);
void argand_component_discard_pending_intents(ArgandEventContext *context);

#endif
