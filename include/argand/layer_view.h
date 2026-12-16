#ifndef ARGAND_LAYER_VIEW_H
#define ARGAND_LAYER_VIEW_H

#include <argand/backdrop.h>
#include <argand/component.h>

#ifdef __cplusplus
extern "C" {
#endif

/* A leaf that draws a picture with the spatial layer machinery and writes it
 * into its assigned cells, so a tree (and a scene document) can hold a
 * weather field or a simulated surface beside ordinary components (a sky
 * alone is argand_backdrop_mount).
 * Each measures to preferred on an unbounded axis and fills a bounded one.
 * Arrays are copied; callbacks, their users and borrowed inputs must
 * outlive the node or the next set. Under full motion the node repaints
 * every frame_us when it is nonzero. */

/* What a formula sees: the node's cells, the tree time and motion. */
typedef struct ArgandLayerViewFrame {
    ArgandCellSize cells;
    ArgandTimeUs now;
    ArgandMotionPolicy motion;
} ArgandLayerViewFrame;

/* Sample-stage geometry into the raster, before cells are resolved. */
typedef struct ArgandLayerViewDraw {
    ArgandResult (*draw)(void *user, ArgandLayerRaster *raster, const ArgandLayerViewFrame *frame);
    void *user;
} ArgandLayerViewDraw;

/* Cell-stage painting over the resolved cells. */
typedef struct ArgandLayerViewPaint {
    ArgandResult (*paint)(void *user, ArgandCellLayer *cells, const ArgandLayerViewFrame *frame);
    void *user;
} ArgandLayerViewPaint;

/* A layer raster of the node's size (raster.cells is ignored) cleared to
 * background; the backdrop's sample-stage layers drawn into it as their
 * target (backdrop_view.size and time are the node's); then draws in
 * order; every cell resolved by resolve (NULL: the stock rule) into a cell
 * layer; then paints in order. Each cell is written as its background,
 * and its scalar in its foreground unless skip_spaces is set and the
 * scalar is a space. */
typedef struct ArgandLayerViewOptions {
    ArgandLayerRasterOptions raster;
    ArgandRgba background;
    const ArgandBackdropLayer *backdrop;
    size_t backdrop_count;
    ArgandBackdropView backdrop_view;
    const ArgandLayerViewDraw *draws;
    size_t draw_count;
    ArgandLayerResolve resolve;
    void *resolve_user;
    const ArgandLayerViewPaint *paints;
    size_t paint_count;
    bool skip_spaces;
    ArgandTimeUs frame_us;
    ArgandCellSize preferred;
} ArgandLayerViewOptions;

ArgandResult argand_layer_view_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                     const ArgandLayerViewOptions *options, ArgandNodeId *out);
ArgandResult argand_layer_view_set(ArgandTree *tree, ArgandNodeId node, const ArgandLayerViewOptions *options);

#ifdef __cplusplus
}
#endif
#endif
