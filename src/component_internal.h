#ifndef ARGAND_INTERNAL_COMPONENT_H
#define ARGAND_INTERNAL_COMPONENT_H

#include "part_move.h"
#include "links_internal.h"
#include "frame_pictures.h"
#include <argand/component.h>
#include <argand/focus.h>
#include <argand/shader.h>
#include <argand/surface.h>
#include <argand/text_paint.h>

#include "allocator.h"
#include "cell_fit_internal.h"
#include "render_list.h"

#define ARGAND_NO_SLOT UINT32_MAX

/* A size a leaf answered, and the limits it answered for. */
typedef struct ArgandMeasured { ArgandConstraints limits; ArgandCellSize size; } ArgandMeasured;

enum { ARGAND_NODE_PARTS = 4 };

struct ArgandPin;
struct PinSpot;
struct SeenLights;
struct ReadingContext;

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
    bool hidden;                 /* Not placed, whatever its parent does: argand_tree_set_shown. */
    bool closes;                 /* And a parent that skips (a box) leaves it no place while it is hidden. */
    bool skips;                  /* A parent that asks argand_tree_skipped before it measures and places a child. */
    struct ArgandNodeMove *move; /* While it comes or goes: argand_tree_set_move. */
    bool dirty;                  /* A paint invalidation named this node since the last successful publish. */
    uint8_t part_count;          /* With dirty: how many of these hold all that changed. None: any cell of it may have. */
    ArgandCellRect parts[ARGAND_NODE_PARTS]; /* In the node's own cells, none over another. */
    bool closed;                 /* What it paints comes from what its own calls were given and from the focus, and
                                  * from nothing else. Stock components that were read for it, with no callback of the
                                  * application's, say so; see argand_tree_dirty_stock. What it measures comes only from
                                  * there too, so a closed leaf's last answers are kept until it asks for a layout. */
    uint8_t measures;            /* How many answers are kept, the newest first. */
    ArgandMeasured measured[2];
    /* Of a view in space that can say where it sees a point (pins_internal.h). */
    ArgandResult (*spots)(const void *state, ArgandCellSize assigned, ArgandTimeUs now, ArgandMotionPolicy motion,
                          const struct ArgandPin *const *pins, struct PinSpot *const *spots, size_t count);
    /* Of a component whose lights a mirror can show (seen_lights_internal.h). */
    ArgandResult (*lights)(const void *state, struct SeenLights *seen);
    /* How a stock component tells what it shows (reading_internal.h). Without one its painted words are read. */
    ArgandResult (*describe)(const void *state, struct ReadingContext *context, ArgandCellSize assigned);
    uint8_t tab;                 /* ArgandTabUse. */
    ArgandFocusRevealer reveal;  /* Brings what is not shown of it (argand/focus.h), or NULL. */
    void *reveal_user;
    char *name;                  /* What the program calls it (argand_tree_set_name), a block of heap_internal.h, or NULL. */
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
    ArgandFocusStop *stops;     /* What it said can be clicked, as it painted. */
    uint32_t stop_count, stop_room;
} ArgandPlacement;

/* Of component_focus.c: the blocks of the stops go with the placement. */
void argand_focus_release_stops(const ArgandAllocator *allocator, ArgandPlacement *place);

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

enum { ARGAND_FOCUS_OPENERS = 4 };

/* Where Tab is (component_focus.c). All of it is of node, and counts while that has the focus. */
typedef struct ArgandFocusState {
    ArgandFocusOptions options;
    ArgandNodeId node;
    ArgandFocusStop stop;        /* With placed: where Tab goes on from. With shown it has the focus. */
    ArgandFocusStop opener[ARGAND_FOCUS_OPENERS]; /* What had the focus when something was drawn over it, the last one last. */
    uint32_t openers;
    ArgandFocusStop chosen;      /* With chose: what the program said last it has chosen. */
    int32_t section;             /* With waits: the section that is on its way, */
    bool reverse;                /* of which the last stop is wanted and not the first. */
    bool placed, shown, waits, inside, by_key, outside, chose, clicked;
    bool framed;                 /* The frame that is shown has a mark, so it cannot be painted in parts. */
    bool coming;                 /* The focus is not in view before the next publish. */
    ArgandNodeId dyed_node;      /* What the mark's color was chosen for, */
    ArgandFocusStop dyed;
    ArgandRgba dye;              /* and that color; clear before the first mark. */
    ArgandRgba wished;           /* The accent it was chosen with. */
    bool lettered;               /* Most of the edge of what is dyed was letters, so that it is filled. */
    ArgandNodeId untaken_click;  /* What Enter or Space clicked just now, when no component took that. */
    /* Keys that are pressed by a stop. */
    ArgandNodeId before;         /* What had the focus when Tab went to a key in another node: the key is for that. */
    ArgandFocusStop turned;      /* The stop of several keys that was pressed last, */
    uint32_t turn;               /* and which of them it was. */
    ArgandKeyInput pressed;
    char types[4];               /* What that types, */
    uint8_t typed;               /* in so many bytes. */
    bool untaken;                /* pressed has not been taken by the host yet. */
    bool due;                    /* The next key, when it is that one, was pressed by a stop. */
    bool making;                 /* Such a key is being dispatched. */
    ArgandCellSize finger;
} ArgandFocusState;
/* The keys that are down, and those the tree let go of although they are. */
typedef struct ArgandKeysDown {
    ArgandHeldKey down[ARGAND_KEYS_DOWN_LIMIT], gone[ARGAND_KEYS_DOWN_LIMIT];
    ArgandTimeUs due[ARGAND_KEYS_DOWN_LIMIT];   /* When a key counts as let go, without releases. */
    size_t count, gone_count;
    ArgandKeyHold hold;
    bool releases;
} ArgandKeysDown;

/* The fingers on one node that scroll it, or may yet (finger_wheel.h). */
typedef struct ArgandFingerGroup ArgandFingerGroup;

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
    bool moves_again;              /* Full motion is back, and the nodes without a deadline have not all been asked yet. */
    ArgandGlyphStyle glyphs;
    ArgandCellSize cell_pixels;        /* How large a cell is where the tree is shown; zero when nobody said. */
    ArgandFitTerminal terminal;        /* What the terminal shows; zero is true color. */
    uint32_t terminal_turn;            /* Counts the times that changed. */
    ArgandPainterUser *painter_users;
    ArgandMotionPolicy published_motion;  /* The motion policy the committed snapshot was painted under. */
    ArgandTimeUs published_at;            /* The time the committed snapshot was painted at. */
    bool painting_read_time;              /* The paint under way read the time (argand_paint_time, a shade, a hook). */
    bool published_read_time;             /* The committed snapshot's paint read the time. */
    const struct ArgandColorMap *map;     /* What the tree is shown through, or NULL. */
    uint64_t map_identity, published_map; /* Its pairs (argand_color_map_identity), and those of the last publish. */
    size_t hidden;                     /* How many nodes are hidden by argand_tree_set_shown. */
    size_t moving;                     /* How many nodes have a move. */
    size_t own_colors;                 /* How many nodes keep their own colors under a map. */
    ArgandLinkTable links;             /* The addresses the cells of the tree's frames link to. */
    ArgandPictureTable pictures;       /* The pictures they show. */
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
    bool painting;                 /* A component draws itself just now (argand_tree_focus). */
    uint64_t parts;                /* Nodes mounted and paint hooks set so far. A scene counts the ones its own
                                    * operations made, and so sees a part an application added to its tree. */
    char *copied, *retired;        /* Copied text, and the text it replaced while a dispatch may still read it. */
    size_t copied_bytes, retired_bytes;
    bool copied_now;               /* Copied, and no dispatch or host has reported it yet. */
    bool clipboard;                /* The dispatch under way has ArgandDispatchPolicy.clipboard. */
    bool text_used;                /* The text of the last key dispatched was consumed, which its result does not say. */
    ArgandNodeId focus;
    ArgandFocusState tab;
    ArgandNodeId hover, pressed;   /* Latest positioned pointer hit; target of a held press. */
    ArgandCellPoint hover_at;      /* Where that pointer was, */
    bool hover_gone;               /* and that it has left since. */
    ArgandGesture *gestures;
    ArgandFingerWheel finger_wheel;
    ArgandFingerGroup *finger_groups, *spare_group;   /* The spare is there before a finger goes down, so that joining cannot fail. */
    ArgandKeysDown keys;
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

/* Hide a node with everything in it, or show it again. It is not removed: it keeps its state, its order and what the
 * program sets on it. While it is hidden it is not placed, so it gets no paint, no hit and no focus, and asks for no
 * frame. closes: in a box it leaves no empty place. Focus in it moves at the next publish. */
ArgandResult argand_tree_set_shown(ArgandTree *tree, ArgandNodeId node, bool shown, bool closes);
/* Whether the box this node is in leaves it out. */
static inline bool argand_tree_skipped(const ArgandTree *tree, uint32_t slot)
{
    return tree->nodes[slot].hidden && tree->nodes[slot].closes;
}
/* Whether the node or one it is in is hidden. */
static inline bool argand_tree_unseen(const ArgandTree *tree, uint32_t slot)
{
    if (tree->hidden)
        for (; slot != ARGAND_NO_SLOT; slot = tree->nodes[slot].parent) if (tree->nodes[slot].hidden) return true;
    return false;
}
/* A node that comes or goes by a transition: at the time since it stood at from, a share of the way in [0, 1], and since then
 * it nears its place (coming) or nothing. While it has one it and what is in it are painted as ever, and what they painted
 * is then laid by the transition over what was there before. It keeps its place in the layout. One that goes takes no
 * input; one that comes takes it at its place at rest. A move is taken off, and one that went hidden, by whoever set it. */
typedef struct ArgandNodeMove {
    ArgandMoveLook look;
    ArgandTimeUs since;
    double from;
    bool coming;
} ArgandNodeMove;
/* The share of the way at a time. Eased, it is what the transition draws. */
static inline double argand_move_way(const ArgandNodeMove *move, ArgandTimeUs now)
{
    const double gone = now > move->since ? (double)(now - move->since) / (double)move->look.length : 0;
    const double way = move->coming ? move->from + gone : move->from - gone;
    return way < 0 ? 0 : way > 1 ? 1 : way;
}
/* NULL takes the move off. */
ArgandResult argand_tree_set_move(ArgandTree *tree, ArgandNodeId node, const ArgandNodeMove *move);
/* Whether the node or one it is in is going. */
static inline bool argand_tree_going(const ArgandTree *tree, uint32_t slot)
{
    if (tree->moving)
        for (; slot != ARGAND_NO_SLOT; slot = tree->nodes[slot].parent)
            if (tree->nodes[slot].move && !tree->nodes[slot].move->coming) return true;
    return false;
}
/* Whether such an invalidation of the node changes nothing of the frame: its paint while it is hidden, and its size
 * where it leaves no place. */
static inline bool argand_tree_unnoticed(const ArgandTree *tree, uint32_t slot, ArgandInvalidation flags)
{
    if (flags != ARGAND_INVALIDATE_LAYOUT) return argand_tree_unseen(tree, slot);
    if (tree->hidden)
        for (; slot != ARGAND_NO_SLOT; slot = tree->nodes[slot].parent)
            if (argand_tree_skipped(tree, slot) && tree->nodes[slot].parent != ARGAND_NO_SLOT && tree->nodes[tree->nodes[slot].parent].skips)
                return true;
    return false;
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
    if (flags == ARGAND_INVALIDATE_LAYOUT) tree->nodes[slot].measures = 0;
    if (argand_tree_unnoticed(tree, slot, flags)) return;
    if (flags != ARGAND_INVALIDATE_PAINT) {
        argand_tree_dirty(tree, flags);
        return;
    }
    if (flags > tree->dirty) tree->dirty = flags;
    tree->nodes[slot].part_count = 0;
    if (!tree->nodes[slot].dirty) {
        tree->nodes[slot].dirty = true;
        ++tree->dirty_nodes;
    }
}

/* A paint invalidation of some of a node's cells, by a component that knows which: what it would paint anywhere else
 * is what the frame shows. The next publish paints the node with its clip cut to them where it can. Parts add up, and
 * grow together when there are more than the node keeps; an invalidation of the node takes their place. */
void argand_tree_dirty_part(ArgandTree *tree, uint32_t slot, ArgandCellRect part);

/* A component's own invalidation, from a setter, a property or an event reply. A closed one names its node. Before it did, every node
 * was painted, and a component or a callback of the application's could draw from the value the program had just set
 * without a word to the tree. So those are still painted with it: every node that is not closed, and every hooked one. */
static inline void argand_tree_dirty_stock(ArgandTree *tree, uint32_t slot, ArgandInvalidation flags)
{
    if (flags == ARGAND_INVALIDATE_PAINT && !tree->nodes[slot].closed && !argand_tree_unseen(tree, slot)) {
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

/* For a component that measures its children twice: what this child last answered, and whether there may be a second time.
 * Each such component within another doubles what is asked, so there is an end to it. */
ArgandCellSize argand_measure_child_answer(const ArgandMeasureContext *context, ArgandNodeId child);
bool argand_measure_again(const ArgandMeasureContext *context);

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
/* Write the glyph a cell of the paint's frame holds once more in another style. It leads where it did. */
ArgandResult argand_paint_glyph_again(ArgandPaintContext *paint, ArgandCellPoint at, const ArgandCellView *cell, ArgandByteView glyph,
                                      ArgandCellStyle style, ArgandOwnerToken owner);
/* Call one node's paint, with its hook, into the placement given, one of the snapshot's. */
ArgandResult argand_render_paint_node(ArgandTree *tree, const ArgandSnapshot *snapshot, ArgandPlacement *place);
/* Where the arrangement being painted places a node, or NULL when it does not: for a component that draws beside
 * another node, which the published placements (argand_tree_placement) show as it was one publication before. */
const ArgandPlacement *argand_paint_placement(const ArgandPaintContext *paint, ArgandNodeId node);
/* Where the arrangement being laid out has placed a node so far, or NULL: a node is placed when its parent's
 * layout has run, and the layout runs parents first and earlier children first. */
const ArgandPlacement *argand_layout_placement(const ArgandLayoutContext *context, ArgandNodeId node);
/* The time and motion of the picture being arranged. That a layout asked for the time does not have it arranged again
 * at another: the view in space that it asks about reads the time when it paints, and that does. */
ArgandTimeUs argand_layout_time(const ArgandLayoutContext *context);
ArgandMotionPolicy argand_layout_motion(const ArgandLayoutContext *context);
/* The part of a placement's clip that a frame of this size holds. */
ArgandCellRect argand_render_clip(const ArgandPlacement *place, ArgandCellSize size);
/* What a publish of these nodes, in paint order, paints of them: a rectangle of the frame each, or one for every part
 * that was named of it when all of them are no more than a damage record holds. of tells whose each one is, as an
 * index into slots. */
typedef struct ArgandRepaintPart { ArgandCellRect clip; uint32_t of; bool whole; } ArgandRepaintPart;
size_t argand_render_parts(const ArgandTree *tree, const uint32_t *slots, size_t count, ArgandRepaintPart parts[ARGAND_DAMAGE_RECTS]);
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
/* The tree a node is measured in. */
const ArgandTree *argand_measure_tree(const ArgandMeasureContext *context);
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
/* Commit or drop the text a callback copied; release the tree's copies. */
void argand_component_end_copy(ArgandEventContext *context, bool commit);
/* True once after text was copied: a dispatch reports it, and a host's step asks for the rest. */
bool argand_tree_take_copied(ArgandTree *tree);
void argand_tree_release_copied(ArgandTree *tree);
void argand_tree_release_retired(ArgandTree *tree);
void argand_component_discard_pending_intents(ArgandEventContext *context);

#endif
