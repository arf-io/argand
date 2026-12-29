#ifndef ARGAND_MODEL_VIEW_H
#define ARGAND_MODEL_VIEW_H

#include <argand/component.h>
#include <argand/shader.h>
#include <argand/spatial_mesh.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum ArgandModelDraw {
    ARGAND_MODEL_FACES,           /* Shaded triangles. */
    ARGAND_MODEL_WIRE,            /* Edges only. */
    ARGAND_MODEL_FACES_AND_WIRE,  /* Shaded triangles with their edges drawn over them. */
    ARGAND_MODEL_POINTS           /* Vertices only. */
} ArgandModelDraw;

/* What a hand does with the orbit, to be added together. */
typedef enum ArgandModelGesture {
    ARGAND_MODEL_GESTURE_TURN = 1,    /* A finger drags the model round and tips it; two push and turn it. */
    ARGAND_MODEL_GESTURE_ZOOM = 2,    /* Two fingers going apart bring it nearer. */
    ARGAND_MODEL_GESTURE_RETURN = 4,  /* A long press puts it back as the options have it. */
    ARGAND_MODEL_GESTURE_MOUSE = 8    /* The mouse's first button does what one finger does. */
} ArgandModelGesture;

/* What hands have added to the orbit of the options. */
typedef struct ArgandModelOrbit {
    double azimuth, elevation;        /* Radians. */
    double zoom;                      /* Times as near, 1/8 to 8; 1 is as the options have it. */
} ArgandModelOrbit;

/* A surface that shows the stars of the backdrop the model stands in: each
 * point of it throws the line of sight back, and what the starfields have in
 * that direction is seen there, in its color and with its twinkle. Between
 * the stars it is as dark as the backdrop's background, and the light of the
 * view makes a soft glint. All of it is multiplied by the model's colors, so
 * a bright model is silver and a yellow one gold. Edges and vertices, where
 * they are drawn, reflect like the faces they belong to.
 *
 * It follows the stars by itself: when they twinkle or drift, or their camera
 * turns, the model is drawn again. Under reduced motion both stand still. The
 * backdrop's other layers and the model's own shape are not reflected.
 *
 *   strength   0 to 1: how much of the surface is mirror. The rest is lit as
 *              without one. Zero reflects nothing.
 *   backdrop   the backdrop to reflect, wherever it is in the tree. A null
 *              node takes the nearest one beneath: an earlier sibling of the
 *              model or of one that the model is in. Without one, or while
 *              it is not shown, the model is drawn as if strength were zero. */
typedef struct ArgandModelMirror {
    double strength;
    ArgandNodeId backdrop;
} ArgandModelMirror;

/* A mounted view of one mesh, with optional extra lines and points, drawn
 * through argand_spatial_rasterize. The mesh, texture and extra geometry are
 * borrowed and must outlive the node or the next argand_model_view_set.
 *
 * Every member is optional except the mesh. A zero record draws the mesh
 * unlit, one color per cell, framed by an orbit camera that fits its
 * bounds. argand_model_view_options returns the recommended starting point.
 *
 *   preferred      cells to ask for on an axis the parent leaves
 *                  unbounded; zero selects 40 by 20. A bounded axis fills.
 *   transform      model pose; an all-zero matrix is identity.
 *   tint           multiplies mesh colors; zero alpha selects opaque white.
 *   camera         used when custom_camera is set, with projection as
 *                  given. Otherwise the view orbits the mesh bounds:
 *   azimuth, elevation   orbit angles in radians.
 *   distance       orbit radius; zero fits the bounds to the view.
 *   field_of_view  vertical, in radians; zero selects 0.7.
 *   orthographic   fitted orthographic projection instead of perspective.
 *   turn_per_second  adds to the azimuth over time under full motion.
 *   frame_us       repaint cadence while turning; zero selects a frame (ARGAND_FRAME_US).
 *   light          flat light; a zero direction leaves colors unlit.
 *   wire           edge and point color for the wire and point modes;
 *                  zero alpha selects the mesh's vertex colors, or the
 *                  tint when it has none.
 *   point_radius   in samples, for ARGAND_MODEL_POINTS.
 *   layers, composite, shade, shade_user   as in ArgandSpatialRasterOptions.
 *   gestures       of ArgandModelGesture, for a node that is hit testable;
 *                  zero hears nothing. A custom camera and a scene's flight
 *                  are not moved by hand. Full width is half a turn.
 *   painter        draws the model where the glyph style or the sampling
 *                  is SHAPES: a graphics processor's, or, zeroed,
 *                  argand_model_painter. It draws 4 by 8 points a cell, with
 *                  light rounded over faces that meet at less than 50
 *                  degrees, and only cells that changed are looked at
 *                  again. Its context outlives the view. Faces with their
 *                  edges, textures, translucent colors, a shade callback
 *                  and extra lines or points are drawn as in every other
 *                  style, by argand_spatial_rasterize.
 *   mirror         reflects the stars behind the model; see ArgandModelMirror.
 *                  Such a model is drawn by argand_model_painter, whatever
 *                  painter is given. */
typedef struct ArgandModelViewOptions {
    const ArgandSpatialMesh *mesh;
    ArgandCellSize preferred;
    ArgandSpatialTransform transform;
    ArgandRgba tint, background, wire;
    const ArgandImageView *texture;
    ArgandImageSampling texture_sampling;
    ArgandModelDraw draw;
    bool custom_camera, orthographic;
    ArgandSpatialCamera camera;
    ArgandSpatialProjection projection;
    double azimuth, elevation, distance, field_of_view, turn_per_second;
    ArgandTimeUs frame_us;
    ArgandSpatialLight light;
    double point_radius;
    ArgandSampleOptions sample;
    const ArgandSpatialLines *lines;
    size_t line_count;
    const ArgandSpatialPoints *points;
    size_t point_count;
    uint32_t layers;
    const ArgandCompositeOptions *composite;
    ArgandResult (*shade)(void *user, const ArgandSpatialFragment *fragment, ArgandRgba *color);
    void *shade_user;
    ArgandShaderPainter painter;
    uint32_t gestures;
    ArgandModelMirror mirror;
} ArgandModelViewOptions;

/* Braille sampling, a light that follows the camera from its upper left,
 * and a three-quarter orbit. */
ArgandModelViewOptions argand_model_view_options(const ArgandSpatialMesh *mesh);

/* The SDK's own painter of models: it draws them with the processor, needs
 * nothing, and gives the same picture everywhere. It has no shaders. NULL is
 * the stock allocator; one that is given outlives the painter. */
ArgandShaderPainter argand_model_painter(const ArgandAllocator *allocator);

/* A leaf that fills its assigned cells. Setters replace all options. */
ArgandResult argand_model_view_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                     const ArgandModelViewOptions *options, ArgandNodeId *out);
ArgandResult argand_model_view_set(ArgandTree *tree, ArgandNodeId node, const ArgandModelViewOptions *options);
/* What hands have added, which setting other options leaves as it is; and to put it elsewhere, or back with a zoom of 1.
 * INVALID_ARGUMENT for a number that is not finite or a zoom outside its range. */
ArgandResult argand_model_view_orbit(const ArgandTree *tree, ArgandNodeId node, ArgandModelOrbit *out);
ArgandResult argand_model_view_set_orbit(ArgandTree *tree, ArgandNodeId node, const ArgandModelOrbit *orbit);
/* The mesh fragment under a component-local cell of the last painted
 * frame. A successful miss writes only found=false. */
ArgandResult argand_model_view_hit(const ArgandTree *tree, ArgandNodeId node, ArgandCellPoint cell, bool *found,
                                   ArgandSpatialCellHit *out);

#ifdef __cplusplus
}
#endif
#endif
