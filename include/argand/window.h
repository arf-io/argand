#ifndef ARGAND_WINDOW_H
#define ARGAND_WINDOW_H

#include <argand/animation.h>
#include <argand/widgets.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The stock number of a workspace's windows, which a zero max_windows selects. */
enum { ARGAND_WINDOW_MAX_WINDOWS = 64 };

typedef enum ArgandWindowMode { ARGAND_WINDOW_NORMAL, ARGAND_WINDOW_MINIMIZED, ARGAND_WINDOW_MAXIMIZED } ArgandWindowMode;
typedef enum ArgandWindowDock {
    ARGAND_WINDOW_FLOAT, ARGAND_WINDOW_DOCK_LEFT, ARGAND_WINDOW_DOCK_RIGHT, ARGAND_WINDOW_DOCK_TOP, ARGAND_WINDOW_DOCK_BOTTOM
} ArgandWindowDock;

typedef struct ArgandWindowPlacement {
    ArgandCellRect floating;      /* Workspace-local, retained across dock and mode changes. */
    ArgandWindowMode mode;
    ArgandWindowDock dock;
    uint32_t dock_extent;
} ArgandWindowPlacement;
typedef struct ArgandWindowOptions {
    ArgandWindowPlacement placement;
    ArgandPanelOptions panel;     /* Copied title and body mask. One direct body child. */
    bool draggable, resizable;
} ArgandWindowOptions;
typedef struct ArgandWindowAnimation {
    ArgandCellRect destination;
    ArgandTimeUs start, duration;
    ArgandEasing easing;
} ArgandWindowAnimation;
typedef struct ArgandWindowState {
    ArgandWindowPlacement requested;
    ArgandNodeGeometry published;
    bool animating;
} ArgandWindowState;

ArgandWindowOptions argand_window_options_default(void);
/* A workspace owns up to max_windows direct window children (zero, as it
 * mounts: ARGAND_WINDOW_MAX_WINDOWS); one more is OUT_OF_RANGE.
 * Docks reserve space in insertion order; floating windows and maximized
 * windows are clipped to the remaining workspace. */
ArgandResult argand_window_workspace_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                    ArgandCellSize preferred, ArgandNodeId *out);
ArgandResult argand_window_workspace_set(ArgandTree *tree, ArgandNodeId node, ArgandCellSize preferred);
/* Its most windows; fewer than it holds is OUT_OF_RANGE and changes nothing. */
ArgandResult argand_window_workspace_set_max_windows(ArgandTree *tree, ArgandNodeId node, uint32_t max_windows);
ArgandResult argand_window_mount(ArgandTree *tree, ArgandNodeId workspace, ArgandMountOptions mount,
                          const ArgandWindowOptions *options, ArgandNodeId *out);
ArgandResult argand_window_set(ArgandTree *tree, ArgandNodeId node, ArgandWindowPlacement placement);
ArgandResult argand_window_set_panel(ArgandTree *tree, ArgandNodeId node, const ArgandPanelOptions *panel);
ArgandResult argand_window_set_behavior(ArgandTree *tree, ArgandNodeId node, bool draggable, bool resizable);
ArgandResult argand_window_get(const ArgandTree *tree, ArgandNodeId node, ArgandWindowState *out);
/* Raise a published window and transfer focus to the window (zero target)
 * or a published focusable descendant. The caller chooses the next focus
 * after removing or minimizing a window. */
ArgandResult argand_window_focus(ArgandTree *tree, ArgandNodeId node, ArgandNodeId target);
/* Begin or retarget from the current requested rectangle. Floating normal
 * windows animate from explicit tree ticks. Reduced motion settles at the
 * destination on or after the start time. */
ArgandResult argand_window_animate(ArgandTree *tree, ArgandNodeId node, ArgandWindowAnimation animation);

typedef struct ArgandPanelContentProvider {
    void *context;
    ArgandCellSize preferred;
    ArgandResult (*paint)(const void *context, ArgandPaintContext *paint, ArgandCellSize assigned);
    ArgandResult (*update)(void *context, ArgandUpdateInfo info, ArgandUpdateReply *reply);
    ArgandResult (*event)(void *context, ArgandEventContext *event_context,
                          const ArgandEvent *event, ArgandEventReply *reply);
    void (*dispose)(void *context);
} ArgandPanelContentProvider;
/* A leaf for caller-authored content inside an ordinary panel or window.
 * On success a non-NULL dispose callback takes ownership of context.
 * A failed mount leaves ownership with the caller. */
ArgandResult argand_panel_content_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                 const ArgandPanelContentProvider *provider, ArgandNodeId *out);
/* Replace the provider in place: the old one is disposed and the new one
 * owned on success and updated at the next tick. Both must have update and event present alike (they
 * decide the node's routing); otherwise INVALID_ARGUMENT changes nothing. */
ArgandResult argand_panel_content_set(ArgandTree *tree, ArgandNodeId node, const ArgandPanelContentProvider *provider);

#ifdef __cplusplus
}
#endif
#endif
