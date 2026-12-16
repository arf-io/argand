#ifndef ARGAND_SPATIAL_H
#define ARGAND_SPATIAL_H

#include <argand/animation.h>
#include <argand/base.h>
#include <argand/motion.h>

#ifdef __cplusplus
extern "C" {
#endif

ArgandResult argand_spatial_vec_add(ArgandVec3 a, ArgandVec3 b, ArgandVec3 *out);
ArgandResult argand_spatial_vec_subtract(ArgandVec3 a, ArgandVec3 b, ArgandVec3 *out);
ArgandResult argand_spatial_vec_scale(ArgandVec3 vector, double factor, ArgandVec3 *out);
ArgandResult argand_spatial_vec_dot(ArgandVec3 a, ArgandVec3 b, double *out);
ArgandResult argand_spatial_vec_cross(ArgandVec3 a, ArgandVec3 b, ArgandVec3 *out);
ArgandResult argand_spatial_vec_length(ArgandVec3 vector, double *out);
ArgandResult argand_spatial_vec_normalize(ArgandVec3 vector, ArgandVec3 *out);

/* Right-handed Cartesian coordinates. The row-major linear matrix acts on
 * column vectors. Points receive translation and directions do not. */
typedef struct ArgandSpatialTransform {
    double linear[3][3];
    ArgandVec3 translation;
} ArgandSpatialTransform;

typedef struct ArgandSpatialTransformOptions {
    ArgandVec3 translation, pivot, scale, rotation_axis;
    double rotation_radians;
} ArgandSpatialTransformOptions;

ArgandSpatialTransform argand_spatial_transform_identity(void);
ArgandSpatialTransformOptions argand_spatial_transform_options_default(void);
/* Scale, then rotate about the pivot, then translate. */
ArgandResult argand_spatial_transform_create(const ArgandSpatialTransformOptions *options, ArgandSpatialTransform *out);
/* The result applies inner first and outer second. All outputs may alias inputs. */
ArgandResult argand_spatial_transform_compose(const ArgandSpatialTransform *outer,
                                              const ArgandSpatialTransform *inner, ArgandSpatialTransform *out);
ArgandResult argand_spatial_transform_inverse(const ArgandSpatialTransform *transform, ArgandSpatialTransform *out);
ArgandResult argand_spatial_transform_point(const ArgandSpatialTransform *transform, ArgandVec3 point, ArgandVec3 *out);
ArgandResult argand_spatial_transform_direction(const ArgandSpatialTransform *transform, ArgandVec3 direction, ArgandVec3 *out);

typedef struct ArgandSpatialPath ArgandSpatialPath;
typedef struct ArgandSpatialPathOptions {
    const ArgandVec3 *points;
    size_t count;
    bool closed;
    ArgandRepeat boundary;
} ArgandSpatialPathOptions;
typedef struct ArgandSpatialPathSample {
    ArgandVec3 position, tangent;
    double distance, length;
} ArgandSpatialPathSample;

/* Copy an immutable polyline. Samples use signed distance in world units. */
ArgandResult argand_spatial_path_create(const ArgandAllocator *allocator, const ArgandSpatialPathOptions *options,
                                 ArgandSpatialPath **out);
void argand_spatial_path_destroy(ArgandSpatialPath *path);
ArgandResult argand_spatial_path_length(const ArgandSpatialPath *path, double *out);
ArgandResult argand_spatial_path_sample(const ArgandSpatialPath *path, double distance, ArgandSpatialPathSample *out);

/* Camera pose in world space. right, up and backward are a right-handed
 * orthonormal basis. Visible points in front of the camera have negative
 * view z. Camera vectors stand apart from terminal rows and columns. */
/* tolerance bounds how far the basis may be from orthonormal (each unit
 * length, pairwise dot product and handedness); zero selects 64 machine
 * epsilons. A basis built from tabulated or polynomial sines can need
 * more, and is then used as given rather than renormalized. */
typedef struct ArgandSpatialCamera { ArgandVec3 position, right, up, backward; double tolerance; } ArgandSpatialCamera;

ArgandResult argand_spatial_camera_look_at(ArgandVec3 position, ArgandVec3 target, ArgandVec3 up_hint, ArgandSpatialCamera *out);
/* Orbit world +Y. At zero azimuth and elevation the camera is on +Z. */
ArgandResult argand_spatial_camera_orbit(ArgandVec3 target, double radius, double azimuth,
                                double elevation, ArgandSpatialCamera *out);
/* Translate in the starting local basis, then rotate orientation by the
 * local matrix Ry(yaw) * Rx(pitch) * Rz(roll). Negative local z moves forward. */
ArgandResult argand_spatial_camera_fly(const ArgandSpatialCamera *camera, ArgandVec3 local_translation,
                              double yaw, double pitch, double roll, ArgandSpatialCamera *out);
ArgandResult argand_spatial_camera_to_view(const ArgandSpatialCamera *camera, ArgandVec3 world_point, ArgandVec3 *out);

typedef enum ArgandSpatialProjectionKind {
    ARGAND_SPATIAL_PERSPECTIVE,
    ARGAND_SPATIAL_ORTHOGRAPHIC
} ArgandSpatialProjectionKind;

/* In perspective mode the half extents are slopes at depth one. In
 * orthographic mode they are view-space distances. Depth is -view.z. */
typedef struct ArgandSpatialProjection {
    ArgandSpatialProjectionKind kind;
    double half_width, half_height;
    double near_depth, far_depth;
} ArgandSpatialProjection;

/* Normalized screen coordinates increase right and up, from -1 to +1. */
typedef struct ArgandSpatialScreen { double x, y; } ArgandSpatialScreen;
typedef struct ArgandSpatialProjected {
    ArgandSpatialScreen screen;
    double depth;
} ArgandSpatialProjected;

typedef struct ArgandSpatialClipVertex {
    ArgandVec3 view, weights;
    ArgandSpatialProjected projected;
} ArgandSpatialClipVertex;
typedef struct ArgandSpatialClippedSegment {
    ArgandSpatialClipVertex first, last;
} ArgandSpatialClippedSegment;
enum { ARGAND_SPATIAL_CLIP_MAX_VERTICES = 9 };
typedef struct ArgandSpatialClippedPolygon {
    size_t count;
    ArgandSpatialClipVertex vertices[ARGAND_SPATIAL_CLIP_MAX_VERTICES];
} ArgandSpatialClippedPolygon;

/* Project only points inside all six closed frustum planes. A successful
 * miss writes visible=false and leaves the projected value untouched. */
ArgandResult argand_spatial_project(const ArgandSpatialProjection *projection, ArgandVec3 view,
                                    bool *visible, ArgandSpatialProjected *out);
/* The screen coordinate and any two in-range depths define a view ray.
 * Depth remains in view units and is never normalized. */
ArgandResult argand_spatial_unproject(const ArgandSpatialProjection *projection, ArgandSpatialScreen screen,
                                      double depth, ArgandVec3 *out);
/* Segment weights refer to its first and last endpoints, with z zero. */
ArgandResult argand_spatial_clip_segment(const ArgandSpatialProjection *projection, ArgandVec3 first, ArgandVec3 last,
                                  bool *visible, ArgandSpatialClippedSegment *out);
/* Preserve the triangle's winding and return original-vertex weights.
 * An empty intersection or boundary contact with zero parameter area
 * publishes a polygon with count zero. */
ArgandResult argand_spatial_clip_triangle(const ArgandSpatialProjection *projection, const ArgandVec3 view[3],
                                   ArgandSpatialClippedPolygon *out);

typedef struct ArgandSpatialPickTriangle {
    ArgandVec3 view[3];
    uint64_t object_id, primitive_id;
} ArgandSpatialPickTriangle;
typedef struct ArgandSpatialHit {
    uint64_t object_id, primitive_id;
    size_t triangle_index;
    ArgandVec3 view, weights;
    double depth;
} ArgandSpatialHit;

/* Intersect the screen ray with caller-owned view-space triangles.
 * Return the nearest hit between near and far, in input order on exact
 * depth ties. Parallel or degenerate triangles contribute no hit. */
ArgandResult argand_spatial_pick(const ArgandSpatialProjection *projection, ArgandSpatialScreen screen,
                                 const ArgandSpatialPickTriangle *triangles, size_t count,
                                 bool *hit, ArgandSpatialHit *out);

#ifdef __cplusplus
}
#endif
#endif
