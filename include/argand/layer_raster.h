#ifndef ARGAND_LAYER_RASTER_H
#define ARGAND_LAYER_RASTER_H

#include <argand/canvas.h>
#include <argand/paint.h>
#include <argand/motion.h>
#include <argand/spatial.h>

#ifdef __cplusplus
extern "C" {
#endif

/* A layered sample raster. Each sample of a cells.columns * 2 by
 * cells.rows * 4 grid keeps a short depth-sorted list of fragments, every
 * one tagged with the object that drew it. A cell is resolved only after
 * all geometry has arrived: one owner is chosen for the cell, its
 * fragments decide the glyph mask, and every other object stays visible
 * in the mixed colors behind and around it. Different objects may use
 * different sampling modes in one picture.
 *
 * Fragments composite back to front, each mixing the encoded channels by
 * its alpha and rounding to nearest. */

typedef struct ArgandLayerRaster ArgandLayerRaster;

/* The role of a fragment within its object.
 *   FILL     the object's body.
 *   DETAIL   fine detail drawn over it: when the cell's owner is chosen
 *            from detail, only the owner's detail fragments set dots.
 *   BLADE    a braille body whose own dot gaps stay empty; its samples
 *            keep every fragment instead of the first kept_layers. */
typedef enum ArgandLayerRole { ARGAND_LAYER_FILL, ARGAND_LAYER_DETAIL, ARGAND_LAYER_BLADE } ArgandLayerRole;

/* owner zero draws but never owns a cell. Owners compete by priority
 * (larger first), then nearer depth, then the smaller owner. Fragments of
 * one owner, role, sampling and color within merge_depth of each other
 * are one fragment that keeps the larger alpha, so shared edges do not
 * blend twice. */
typedef struct ArgandLayerTag {
    uint32_t owner;
    ArgandLayerRole role;
    uint8_t priority;
    ArgandSamplingMode sampling;
} ArgandLayerTag;

typedef struct ArgandLayerFragment {
    ArgandCellPoint sample;
    double depth;                  /* View distance, nearer is smaller. */
    ArgandRgba color;              /* Alpha is ignored. */
    double alpha;                  /* 0 to 1. */
    ArgandLayerTag tag;
} ArgandLayerFragment;

/* Zero fields select the stock values in brackets.
 *   layers       fragments stored per sample [6]. Farther ones are dropped.
 *   kept_layers  fragments a sample without a blade keeps at resolve [3].
 *   depth_scale  depth units per view unit when stored [1024]. Depth is
 *                clamped to 0..100000 view units and truncated.
 *   merge_depth  stored-unit tolerance for merging duplicates [2].
 *   sampling     mode of cells that no owner claims. A claimed cell uses
 *                the sampling of its owner's chosen fragment. */
typedef struct ArgandLayerRasterOptions {
    ArgandCellSize cells;
    uint32_t layers, kept_layers;
    double depth_scale;
    uint32_t merge_depth;
    ArgandSamplingMode sampling;
    ArgandGlyphStyle glyphs;     /* Other than AS_DRAWN: the mode of every cell, whatever its layers ask for. */
} ArgandLayerRasterOptions;

ArgandResult argand_layer_raster_create(const ArgandAllocator *allocator, const ArgandLayerRasterOptions *options,
                                        ArgandLayerRaster **out);
void argand_layer_raster_destroy(ArgandLayerRaster *raster);
ArgandCellSize argand_layer_raster_samples(const ArgandLayerRaster *raster);

/* Remove every fragment and paint every sample's background. */
ArgandResult argand_layer_raster_clear(ArgandLayerRaster *raster, ArgandRgba background);
/* Replace one sample's background, beneath all fragments. */
ArgandResult argand_layer_raster_background(ArgandLayerRaster *raster, ArgandCellPoint sample, ArgandRgba color);
/* Read one sample's background, so a layer can blend into it. */
ArgandResult argand_layer_raster_background_at(const ArgandLayerRaster *raster, ArgandCellPoint sample, ArgandRgba *out);
/* Samples outside the grid and zero alpha are skipped. */
ArgandResult argand_layer_raster_fragment(ArgandLayerRaster *raster, const ArgandLayerFragment *fragment);

/* The nearest fragment stored at a sample: its depth in view units (the
 * stored depth over depth_scale) and its tag. found is false for an empty
 * sample. Picking reads what was drawn. */
ArgandResult argand_layer_raster_nearest(const ArgandLayerRaster *raster, ArgandCellPoint sample, bool *found, double *depth,
                                         ArgandLayerTag *tag);

/* A pinhole or orthographic view onto the sample grid. forward points
 * into the scene; right and up span the image plane, y down on screen.
 *   perspective   x = center.x + (d.right) * focal / depth
 *   orthographic  x = center.x + (d.right) * scale
 * Depth is d.forward. Geometry nearer than near_plane or beyond
 * far_plane is clipped. Triangles cover the samples whose centers lie
 * inside or on an edge, with perspective-correct depth. */
typedef struct ArgandLayerCamera {
    ArgandVec3 position, right, up, forward;
    ArgandPoint center;            /* Sample coordinates of the view axis. */
    double focal, scale;
    double near_plane, far_plane;
    bool orthographic;
} ArgandLayerCamera;

typedef struct ArgandLayerInk {
    ArgandRgba color;
    double alpha;
    ArgandLayerTag tag;
} ArgandLayerInk;

/* A world point in sample coordinates and view depth, as the drawing
 * functions place it. A point nearer than near_plane or beyond far_plane
 * writes only visible=false. */
ArgandResult argand_layer_camera_project(const ArgandLayerCamera *view, ArgandVec3 point, bool *visible, ArgandPoint *sample, double *depth);

ArgandResult argand_layer_raster_triangle(ArgandLayerRaster *raster, const ArgandLayerCamera *view,
                                          const ArgandVec3 points[3], ArgandLayerInk ink);
/* One sample per step along the longer screen axis, endpoints included. */
ArgandResult argand_layer_raster_line(ArgandLayerRaster *raster, const ArgandLayerCamera *view,
                                      ArgandVec3 first, ArgandVec3 last, ArgandLayerInk ink);
/* A disc of world radius size, at least 0.45 and at most 12 samples, with
 * a one-sample soft edge. */
ArgandResult argand_layer_raster_point(ArgandLayerRaster *raster, const ArgandLayerCamera *view,
                                       ArgandVec3 point, double size, ArgandLayerInk ink);

/* Resolve one cell, or the whole grid into a new frame. A cell of the
 * half-block mode writes U+2580 even where both halves match. */
ArgandResult argand_layer_raster_cell(const ArgandLayerRaster *raster, ArgandCellPoint cell, ArgandSampledCell *out);
ArgandResult argand_layer_raster_frame(const ArgandLayerRaster *raster, const ArgandAllocator *allocator, ArgandFrame **out);

/* A cell for an application's own resolve: each of its eight samples
 * (row-major, two per row) with its background and its fragments nearest
 * first, already cut to kept_layers unless a braille blade is among them.
 * Fragment depth is the stored depth over depth_scale and alpha the
 * stored 16-bit coverage over 65535. Borrowed for the callback. */
typedef struct ArgandLayerSampleView {
    ArgandRgba background;
    const ArgandLayerFragment *fragments;
    size_t count;
} ArgandLayerSampleView;
typedef struct ArgandLayerResolveCell {
    ArgandCellPoint cell;
    ArgandLayerSampleView samples[8];
    ArgandSamplingMode sampling;       /* The raster's mode for unclaimed cells. */
} ArgandLayerResolveCell;
typedef ArgandResult (*ArgandLayerResolve)(void *user, const ArgandLayerResolveCell *cell, ArgandSampledCell *out);
/* The same as argand_layer_raster_cell and argand_layer_raster_frame with the cell
 * rule replaced. A NULL resolve is the stock rule. */
ArgandResult argand_layer_raster_cell_with(const ArgandLayerRaster *raster, ArgandCellPoint cell, ArgandLayerResolve resolve,
                                           void *user, ArgandSampledCell *out);
ArgandResult argand_layer_raster_frame_with(const ArgandLayerRaster *raster, ArgandLayerResolve resolve, void *user,
                                            const ArgandAllocator *allocator, ArgandFrame **out);

/* Resolve the raster into a component: cell (0, 0) lands at the
 * component-local origin and only cells inside the paint clip are
 * written, each replacing the cell under it. A NULL resolve is the stock
 * rule. Use it from a component's paint callback or paint hook, so the
 * scene is a node of a tree with other components drawn over it. */
ArgandResult argand_layer_raster_paint(const ArgandLayerRaster *raster, ArgandPaintContext *paint, ArgandCellPoint origin,
                                       ArgandLayerResolve resolve, void *user);

#ifdef __cplusplus
}
#endif
#endif
