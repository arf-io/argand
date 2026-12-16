#ifndef ARGAND_PANEL_TRANSFORM_H
#define ARGAND_PANEL_TRANSFORM_H

#include <argand/motion.h>
#include <argand/paint.h>
#include <argand/surface.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ArgandPanelPose {
    ArgandPoint anchor, offset, scale; /* Cell coordinates. Identity scale is {1,1}. */
    double turns, opacity;        /* Positive turns rotate clockwise in the display. */
} ArgandPanelPose;

typedef struct ArgandPanelTransition {
    ArgandPanelPose from, to;
    ArgandTimeUs delay_us, duration_us;
    ArgandEasing easing;
} ArgandPanelTransition;

/* Scale around anchor, rotate around anchor, then translate by offset. */
ArgandResult argand_panel_project_point(const ArgandPanelPose *pose, ArgandPoint source, ArgandPoint *out);
/* Sample a caller-owned clock. Reduced motion selects the authored target. */
ArgandResult argand_panel_pose_at(const ArgandPanelTransition *transition, ArgandTimeUs elapsed_us,
                         ArgandMotionPolicy motion, ArgandPanelPose *out);

typedef struct ArgandPanelSample {
    ArgandPoint destination, source; /* Viewport-local center and inverse-mapped region-local point. */
    ArgandCellSize viewport_size, region_size;
    ArgandTimeUs elapsed_us;
} ArgandPanelSample;

typedef struct ArgandPanelPixel {
    ArgandPoint source;          /* Region-local sample position, before rounding down. */
    double opacity;              /* In [0,1]. Zero skips the cell. */
} ArgandPanelPixel;

typedef ArgandResult (*ArgandPanelRemap)(void *context, const ArgandPanelSample *sample, ArgandPanelPixel *pixel);

typedef struct ArgandPanelLayer {
    const ArgandFrame *source;
    ArgandCellRect region;       /* Source-frame crop. */
    ArgandCellRect viewport;     /* Destination view-local placement and fixed clip. */
    ArgandPanelPose pose;
    ArgandTimeUs elapsed_us;
    const ArgandSurfaceMask *mask;  /* Viewport-local fixed mask. */
    ArgandPanelRemap remap;
    void *remap_context;
    ArgandSurfaceOwnerPolicy owners;
    ArgandSurfaceMapOwner map_owner;
    void *owner_context;
} ArgandPanelLayer;

/* Sample layers in array order and publish atomically. Borrow all sources and
 * callbacks for the call. A source may alias the destination, reading its
 * pre-call state. Keep all inputs stable while callbacks run. */
ArgandResult argand_surface_project_panels(const ArgandSurfaceView *view, const ArgandPanelLayer *layers, size_t count);

/* The mounted node owns every contribution. Layout and hit geometry are
 * controlled by the component's layout callback. */
ArgandResult argand_paint_project_panels(ArgandPaintContext *paint, const ArgandPanelLayer *layers, size_t count);

#ifdef __cplusplus
}
#endif
#endif
