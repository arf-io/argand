#ifndef ARGAND_VIEWPORT_H
#define ARGAND_VIEWPORT_H

#include <argand/layout.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ArgandViewportOptions {
    bool scroll_columns, scroll_rows;
    ArgandCellSize requested;   /* Nonnegative distances from the content origin. */
} ArgandViewportOptions;

typedef struct ArgandViewportView {
    bool placed;
    ArgandNodeId child;         /* Zero when no live content placement is published. */
    ArgandCellSize viewport, content, effective;
} ArgandViewportView;

/* Clamp each requested offset to the available scroll distance on an
 * enabled axis. Disabled axes always resolve to zero. */
ArgandCellSize argand_scroll_resolve(ArgandViewportOptions options, ArgandCellSize viewport,
                                     ArgandCellSize content);

/* Mount a clipped viewport with zero or one direct child. The tree owns a
 * copy of the options. Enabled axes measure the child without a maximum. */
ArgandResult argand_viewport_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions options,
                                   ArgandViewportOptions viewport, ArgandNodeId *out);
/* Request a new configuration. Effective scroll changes on publication. */
ArgandResult argand_viewport_set(ArgandTree *tree, ArgandNodeId node, ArgandViewportOptions viewport);
/* Read the committed placement and scroll, including during callbacks. */
ArgandResult argand_viewport_view(const ArgandTree *tree, ArgandNodeId node, ArgandViewportView *out);

/* Anchor an assigned child size in a parent, then translate in cells.
 * Center rounds toward the leading edge. Oversized children may have a
 * negative origin. Errors leave out unchanged. */
ArgandResult argand_anchor_rect(ArgandCellSize parent, ArgandCellSize child,
                                ArgandBoxAlign horizontal, ArgandBoxAlign vertical,
                                ArgandCellPoint offset, ArgandCellRect *out);

#ifdef __cplusplus
}
#endif
#endif
