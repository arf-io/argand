#ifndef ARGAND_PAINT_VIEW_H
#define ARGAND_PAINT_VIEW_H

#include <argand/component.h>
#include <argand/panel_mesh.h>
#include <argand/shade.h>
#include <argand/text_effect.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Leaves that run one paint capability over their assigned cells, so a
 * component tree, and a scene document, can draw what otherwise takes
 * painting a frame by hand. Each measures to preferred on an axis its
 * parent leaves unbounded (zero: nothing on that axis) and fills a bounded
 * one. Callbacks, their contexts and borrowed inputs must outlive the node
 * or the next set; set replaces every option and keeps the node. */

/* Text through a text effect. The text and the span and alphabet arrays
 * are copied. The layout is built at paint from layout (a zero tab stop
 * selects 4) and placed at position; elapsed_us is the tree time minus
 * start_us, and the motion policy is the tree's. Under full motion the
 * node repaints every frame_us (zero: 16 ms) until done_us after start.
 * With a zero done_us that is when the last cluster and the trail behind it
 * have settled: at once for text without an effect, and never for a
 * transform of settled clusters (transform_all). */
typedef struct ArgandTextEffectViewOptions {
    ArgandByteView text;
    ArgandTextLayoutOptions layout;
    ArgandCellPoint position;
    ArgandTextPaintOptions paint;
    ArgandTextEffect effect;
    ArgandTimeUs start_us, done_us, frame_us;
    ArgandCellSize preferred;
} ArgandTextEffectViewOptions;

ArgandResult argand_text_effect_view_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                           const ArgandTextEffectViewOptions *options, ArgandNodeId *out);
ArgandResult argand_text_effect_view_set(ArgandTree *tree, ArgandNodeId node, const ArgandTextEffectViewOptions *options);

/* A shade over a region of the node (zero size: the whole node), rewriting
 * what lies beneath: glass, dims, procedural fills. With a NULL shade the
 * subcell paint is used (argand_shade_subcells). Repaints every repaint_us
 * under full motion when nonzero. */
typedef struct ArgandShadeViewOptions {
    ArgandCellShade shade;
    void *context;
    ArgandSubcellPaint subcells;
    ArgandCellRect region;
    ArgandTimeUs repaint_us;
    ArgandCellSize preferred;
} ArgandShadeViewOptions;

ArgandResult argand_shade_view_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                     const ArgandShadeViewOptions *options, ArgandNodeId *out);
ArgandResult argand_shade_view_set(ArgandTree *tree, ArgandNodeId node, const ArgandShadeViewOptions *options);

/* Panel meshes projected over the node (argand_paint_project_meshes), in array
 * order, sharing one depth buffer of the node's size when depth is set.
 * The mesh array is copied; sources and callbacks are borrowed. */
typedef struct ArgandMeshViewOptions {
    const ArgandPanelMesh *meshes;
    size_t count;
    bool depth;
    double depth_tolerance;
    ArgandTimeUs repaint_us;
    ArgandCellSize preferred;
} ArgandMeshViewOptions;

ArgandResult argand_mesh_view_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                    const ArgandMeshViewOptions *options, ArgandNodeId *out);
ArgandResult argand_mesh_view_set(ArgandTree *tree, ArgandNodeId node, const ArgandMeshViewOptions *options);

#ifdef __cplusplus
}
#endif
#endif
