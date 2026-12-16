#ifndef ARGAND_COMPONENT_H
#define ARGAND_COMPONENT_H

#include <argand/event.h>
#include <argand/paint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ArgandMeasureContext ArgandMeasureContext;
typedef struct ArgandLayoutContext ArgandLayoutContext;

typedef struct ArgandMountOptions { bool enabled, focusable, hit_testable; } ArgandMountOptions;
typedef struct ArgandRowSpan { ArgandCellPoint first; uint32_t columns; } ArgandRowSpan;
/* Child-local spans. Non-NULL with zero spans gives no coverage. */
typedef struct ArgandClipMask { const ArgandRowSpan *spans; size_t count; } ArgandClipMask;

typedef struct ArgandDeadline { bool scheduled; ArgandTimeUs at; } ArgandDeadline;
typedef struct ArgandUpdateInfo { ArgandTimeUs now, elapsed; ArgandMotionPolicy motion; } ArgandUpdateInfo;
typedef struct ArgandUpdateReply { ArgandInvalidation invalidate; ArgandDeadline next; } ArgandUpdateReply;

typedef struct ArgandComponentOps {
    ArgandResult (*measure)(const void *state, ArgandMeasureContext *context,
                            ArgandConstraints constraints, ArgandCellSize *preferred);
    ArgandResult (*layout)(const void *state, ArgandLayoutContext *context, ArgandCellSize assigned);
    ArgandResult (*update)(void *state, ArgandUpdateInfo info, ArgandUpdateReply *reply);
    ArgandResult (*paint)(const void *state, ArgandPaintContext *paint, ArgandCellSize assigned);
    ArgandResult (*event)(void *state, ArgandEventContext *context, const ArgandEvent *event,
                          ArgandEventReply *reply);
    void (*dispose)(void *state);
} ArgandComponentOps;

size_t argand_measure_child_count(const ArgandMeasureContext *context);
ArgandResult argand_measure_child_at(const ArgandMeasureContext *context, size_t index, ArgandNodeId *child);
/* Use a zero reference to start an insertion-order walk. A successful
 * result with a zero child marks the end. */
ArgandResult argand_measure_child_after(const ArgandMeasureContext *context, ArgandNodeId previous,
                               ArgandNodeId *child);
/* At most 128 synchronous child measures may be nested beneath the root
 * measure. Exceeding that depth fails the pending frame with OUT_OF_RANGE. */
ArgandResult argand_measure_child(ArgandMeasureContext *context, ArgandNodeId child,
                         ArgandConstraints constraints, ArgandCellSize *preferred);
size_t argand_layout_child_count(const ArgandLayoutContext *context);
ArgandResult argand_layout_child_at(const ArgandLayoutContext *context, size_t index, ArgandNodeId *child);
ArgandResult argand_layout_child_after(const ArgandLayoutContext *context, ArgandNodeId previous,
                              ArgandNodeId *child);
ArgandResult argand_layout_child_size(const ArgandLayoutContext *context, ArgandNodeId child, ArgandCellSize *preferred);
ArgandResult argand_layout_place(ArgandLayoutContext *context, ArgandNodeId child, ArgandCellRect bounds,
                                 int32_t z_index, const ArgandClipMask *mask);
/* Bounds and clip are both parent-local. Child geometry keeps the assigned
 * bounds while paint and hits are restricted to the intersected clip. */
ArgandResult argand_layout_place_clipped(ArgandLayoutContext *context, ArgandNodeId child, ArgandCellRect bounds,
                                         int32_t z_index, ArgandCellRect clip);

/* Zero-initialize an ArgandNodeId to address the root mount or clear focus.
 * A tree is serialized by its caller. Mutations during callbacks fail with
 * WRONG_PHASE. A destroy invoked during a callback has no effect. */
ArgandResult argand_tree_create(const ArgandAllocator *allocator, ArgandTree **out);
void argand_tree_destroy(ArgandTree *tree);
ArgandResult argand_tree_mount(ArgandTree *tree, ArgandNodeId parent, const ArgandComponentOps *ops,
                               void *state, ArgandMountOptions options, ArgandNodeId *out);
ArgandResult argand_tree_move(ArgandTree *tree, ArgandNodeId node, ArgandNodeId new_parent);
ArgandResult argand_tree_remove(ArgandTree *tree, ArgandNodeId node);
ArgandResult argand_tree_invalidate(ArgandTree *tree, ArgandNodeId node, ArgandInvalidation flags);
/* Install, change or clear (NULL) the paint hook of one node. The record
 * is copied and its user pointer must outlive the node or the hook. The
 * hook leaves measurement, layout, input and events with the component. */
ArgandResult argand_tree_set_paint_hook(ArgandTree *tree, ArgandNodeId node, const ArgandPaintHook *hook);
/* Change a node's mount options in place; a focused node that stops being
 * focusable or enabled loses focus. */
ArgandResult argand_tree_set_mount_options(ArgandTree *tree, ArgandNodeId node, ArgandMountOptions options);
ArgandResult argand_tree_mount_options(const ArgandTree *tree, ArgandNodeId node, ArgandMountOptions *out);
/* A post-process runs on each frame a publish has painted, before it
 * becomes the published frame: palette reduction, a tint, a dim, a custom
 * pass over every cell. It may only change the frame it is given. A
 * failure fails the publish and keeps the last frame. NULL clears it. */
typedef ArgandResult (*ArgandFramePostProcess)(void *user, ArgandFrame *frame, ArgandTimeUs now, ArgandMotionPolicy motion);
ArgandResult argand_tree_set_post_process(ArgandTree *tree, ArgandFramePostProcess process, void *user);
/* The glyph style everything that is sampled is drawn in: 3D views,
 * simulations, plots, big digits, layers, backdrops, skies, stages, window
 * backgrounds and sub-cell shades. Text, borders and drawn characters stay,
 * and so does a picture that was turned into cells before it was mounted.
 * Under a style other than AS_DRAWN a mix over block characters reads each
 * by the share of its cell that it fills (ARGAND_FLATTEN_SHAPES). The next
 * publish paints every node once. An unknown style is INVALID_ARGUMENT. */
ArgandResult argand_tree_set_glyph_style(ArgandTree *tree, ArgandGlyphStyle style);
ArgandGlyphStyle argand_tree_glyph_style(const ArgandTree *tree);
ArgandResult argand_tree_tick(ArgandTree *tree, ArgandTimeUs now, ArgandMotionPolicy motion);
ArgandDeadline argand_tree_next_update(const ArgandTree *tree);
ArgandResult argand_tree_publish(ArgandTree *tree, ArgandCellSize size);
const ArgandFrame *argand_tree_frame(const ArgandTree *tree);
ArgandResult argand_tree_set_focus(ArgandTree *tree, ArgandNodeId node);
ArgandNodeId argand_tree_focus(const ArgandTree *tree);
ArgandResult argand_tree_focus_advance(ArgandTree *tree, bool reverse);
ArgandNodeId argand_tree_capture(const ArgandTree *tree, ArgandPointerId pointer);
/* Pointer state for styling. hover is the node hit by the latest pointer
 * event that had a position, or zero when it hit nothing; pressed is the
 * node the first button of a still-held press went down on, zero after the
 * last button is released or the press is cancelled. Either may name a
 * node removed since. */
ArgandNodeId argand_tree_hover(const ArgandTree *tree);
ArgandNodeId argand_tree_pressed(const ArgandTree *tree);

/* Route one normalized event using committed geometry. A key can carry
 * associated UTF-8 text. Reserved keys omit both routes. NULL policy
 * selects no reserved chords or default traversal. Invalid input leaves
 * out unchanged. After admission, out describes delivery even on failure. */
ArgandResult argand_tree_dispatch(ArgandTree *tree, const ArgandEvent *event, ArgandByteView key_text,
                           const ArgandDispatchPolicy *policy, ArgandDispatchResult *out);

typedef struct ArgandNodeGeometry {
    ArgandNodeId parent;
    ArgandCellRect bounds, clip; /* Frame coordinates. The rectangular clip may contain mask holes. */
    bool placed, enabled;
} ArgandNodeGeometry;

/* Queries borrow the last successful snapshot, even during a callback. */
ArgandResult argand_tree_geometry(const ArgandTree *tree, ArgandNodeId node, ArgandNodeGeometry *out);
ArgandResult argand_tree_hit(const ArgandTree *tree, ArgandCellPoint frame_position, ArgandNodeId *out);
ArgandInvalidation argand_tree_pending(const ArgandTree *tree);
ArgandOwnerToken argand_node_owner(ArgandNodeId node);

/* A peeked payload remains live until pop or tree destruction. Typed
 * intents have an empty byte view. See <argand/event_rules.h>. */
bool argand_tree_peek_intent(const ArgandTree *tree, ArgandIntentView *out);
void argand_tree_pop_intent(ArgandTree *tree);

#ifdef __cplusplus
}
#endif
#endif
