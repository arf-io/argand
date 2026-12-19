#ifndef ARGAND_SPATIAL_MESH_H
#define ARGAND_SPATIAL_MESH_H

#include <argand/blend.h>
#include <argand/canvas.h>
#include <argand/content.h>
#include <argand/motion.h>
#include <argand/paint.h>
#include <argand/spatial.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ArgandSpatialMesh ArgandSpatialMesh;
typedef struct ArgandSpatialRaster ArgandSpatialRaster;

typedef struct ArgandSpatialVertex {
    ArgandVec3 position;
    ArgandPoint uv;
} ArgandSpatialVertex;

typedef struct ArgandSpatialFace {
    uint32_t indices[3];
    uint64_t primitive_id;
} ArgandSpatialFace;

/* The color arrays are optional. A fragment's color is the instance tint
 * multiplied by its face color and by its interpolated vertex colors, so
 * any of them can carry translucency. */
typedef struct ArgandSpatialMeshData {
    const ArgandSpatialVertex *vertices;
    size_t vertex_count;
    const ArgandSpatialFace *faces;
    size_t face_count;
    const ArgandRgba *vertex_colors;           /* One per vertex, or NULL. */
    const ArgandRgba *face_colors;             /* One per face, or NULL. */
} ArgandSpatialMeshData;

/* Own copies of finite vertices and indexed triangles. Borrowed mesh data
 * stays valid until destruction. */
ArgandResult argand_spatial_mesh_create(const ArgandAllocator *allocator, const ArgandSpatialMeshData *data,
                                 ArgandSpatialMesh **out);
void argand_spatial_mesh_destroy(ArgandSpatialMesh *mesh);
ArgandResult argand_spatial_mesh_data(const ArgandSpatialMesh *mesh, ArgandSpatialMeshData *out);

enum { ARGAND_SPATIAL_OBJ_MAX_FACE_VERTICES = 256, ARGAND_SPATIAL_OBJ_MAX_NUMBER_BYTES = 128 };

/* Decode the polygonal Wavefront OBJ subset described in the contracts.
 * The parser reads only the supplied bytes. Vertices written with the
 * common "v x y z r g b" extension keep their colors; channels run from 0
 * to 1, or from 0 to 255 in a file where any channel exceeds one. Simple planar
 * polygons triangulate exactly. A nonplanar polygon, as exporters commonly
 * write for curved quads, is cut on the plane it faces most; one that
 * crosses itself becomes a fan from its first vertex. strict_polygons
 * rejects both with INVALID_ARGUMENT instead. */
/* strict_polygons refuses nonplanar and self-crossing polygons in place of cutting them. max_number_bytes is the
 * longest number or index, in bytes (zero: ARGAND_SPATIAL_OBJ_MAX_NUMBER_BYTES); a longer one is OUT_OF_RANGE. A
 * number of any length rounds to the nearest double. max_face_vertices is the most corners of a face (zero:
 * ARGAND_SPATIAL_OBJ_MAX_FACE_VERTICES); a face with more is OUT_OF_RANGE. Cutting a face takes time that grows
 * with the square of its corners or faster, so a large limit is for files that need it. */
typedef struct ArgandSpatialObjOptions {
    bool strict_polygons;
    uint32_t max_number_bytes;
    uint32_t max_face_vertices;
} ArgandSpatialObjOptions;
ArgandResult argand_spatial_mesh_decode_obj(const ArgandAllocator *allocator, ArgandByteView source, ArgandSpatialMesh **out);
ArgandResult argand_spatial_mesh_decode_obj_with(const ArgandAllocator *allocator, ArgandByteView source,
                                                 const ArgandSpatialObjOptions *options, ArgandSpatialMesh **out);

typedef struct ArgandSpatialMeshInstance {
    const ArgandSpatialMesh *mesh;
    const ArgandSpatialTransform *transform;   /* NULL selects identity. */
    uint64_t object_id;
    ArgandOwnerToken owner;
    ArgandRgba tint;
    const ArgandImageView *texture;            /* Optional normalized UV texture. */
    ArgandImageSampling sampling;
} ArgandSpatialMeshInstance;

/* Depth-tested line segments. Points are consecutive pairs, or one
 * connected strip. Colors interpolate along each segment. */
typedef struct ArgandSpatialLines {
    const ArgandVec3 *points;
    size_t count;
    const ArgandRgba *colors;                  /* One per point, or NULL to use color. */
    ArgandRgba color;
    bool strip;
    double depth_bias;                         /* View units toward the camera. */
    const ArgandSpatialTransform *transform;   /* NULL selects identity. */
    uint64_t object_id;
    ArgandOwnerToken owner;
} ArgandSpatialLines;

/* Depth-tested points drawn as discs. radius is in samples and
 * world_radius in world units at the point's depth; they add. A total of
 * zero draws the single nearest sample. */
typedef struct ArgandSpatialPoints {
    const ArgandVec3 *points;
    size_t count;
    const ArgandRgba *colors;                  /* One per point, or NULL to use color. */
    ArgandRgba color;
    double radius, world_radius, depth_bias;
    const ArgandSpatialTransform *transform;
    uint64_t object_id;
    ArgandOwnerToken owner;
} ArgandSpatialPoints;

/* Flat lighting. A zero direction leaves colors unlit. Faces are lit on
 * the side that faces the viewer. intensity = ambient + (1 - ambient) *
 * max(0, normal . -direction), applied in linear light. */
typedef struct ArgandSpatialLight {
    ArgandVec3 direction;                      /* Travel direction of the light, in world space. */
    double ambient;                            /* 0 to 1. */
    bool view_space;                           /* The direction is relative to the camera and follows it. */
} ArgandSpatialLight;

typedef enum ArgandSpatialFragmentKind { ARGAND_SPATIAL_TRIANGLE, ARGAND_SPATIAL_LINE, ARGAND_SPATIAL_POINT } ArgandSpatialFragmentKind;
typedef struct ArgandSpatialFragment {
    ArgandSpatialFragmentKind kind;
    uint64_t object_id, primitive_id;
    ArgandCellPoint sample;
    double depth;
    ArgandVec3 view;                           /* View-space position. */
    ArgandVec3 normal;                         /* View-space unit normal toward the viewer; zero off triangles. */
    ArgandVec3 weights;                        /* Triangle or segment weights. */
    ArgandPoint uv;
    ArgandRgba color;                          /* Tint, mesh colors, texture and light applied. */
} ArgandSpatialFragment;

/* Translucent fragments are kept per sample, nearest first, and mixed
 * back to front over the nearest opaque fragment and the background.
 *   layers     translucent fragments kept per sample. Zero selects 4 and
 *              the largest value is 16; farther ones beyond it are dropped.
 *   composite  how each layer joins the color behind it. NULL is stock.
 *   shade      replaces the color of every fragment before it is layered.
 *              Returning alpha zero discards the fragment. */
typedef struct ArgandSpatialRasterOptions {
    ArgandSpatialProjection projection;
    const ArgandSpatialCamera *camera;         /* NULL treats transformed coordinates as view space. */
    ArgandCellSize samples;
    ArgandRgba background;
    size_t sample_limit, triangle_limit;      /* Zero selects the representable limit. */
    const ArgandSpatialLines *lines;
    size_t line_count;
    const ArgandSpatialPoints *points;
    size_t point_count;
    ArgandSpatialLight light;
    uint32_t layers;
    const ArgandCompositeOptions *composite;
    ArgandResult (*shade)(void *user, const ArgandSpatialFragment *fragment, ArgandRgba *color);
    void *shade_user;
} ArgandSpatialRasterOptions;

typedef struct ArgandSpatialRasterSample {
    ArgandRgba color;
    ArgandOwnerToken owner;
    bool covered;
    uint64_t object_id, primitive_id;
    double depth;
    ArgandPoint uv;
} ArgandSpatialRasterSample;

/* Shade every closed triangle, line and point at each sample center,
 * nearest first. The reported sample identity is the nearest fragment.
 * The snapshot owns its samples and needs no scene, camera or texture
 * after return. */
ArgandResult argand_spatial_rasterize(const ArgandAllocator *allocator, const ArgandSpatialRasterOptions *options,
                                      const ArgandSpatialMeshInstance *instances, size_t count, ArgandSpatialRaster **out);
void argand_spatial_raster_destroy(ArgandSpatialRaster *raster);
ArgandCellSize argand_spatial_raster_size(const ArgandSpatialRaster *raster);
ArgandResult argand_spatial_raster_sample(const ArgandSpatialRaster *raster, ArgandCellPoint position,
                                          ArgandSpatialRasterSample *out);
/* Reduce 2 by 4 sample tiles into an ordinary owned terminal frame. */
ArgandResult argand_spatial_raster_frame(const ArgandSpatialRaster *raster, ArgandGlyphStyle mode,
                                         const ArgandAllocator *allocator, ArgandFrame **out);
ArgandResult argand_spatial_raster_frame_with(const ArgandSpatialRaster *raster, ArgandSampleOptions options,
                                              const ArgandAllocator *allocator, ArgandFrame **out);

typedef struct ArgandSpatialCellHit {
    ArgandCellPoint sample_position;
    ArgandSpatialRasterSample sample;
} ArgandSpatialCellHit;

/* Cell dimensions for the same 2 by 4 reduction used by frame and paint. */
ArgandCellSize argand_spatial_raster_cell_size(const ArgandSpatialRaster *raster);
/* Pick the covered sample closest to the cell center, with row then column
 * order on ties. A successful miss writes only found=false. */
ArgandResult argand_spatial_raster_cell_hit(const ArgandSpatialRaster *raster, ArgandCellPoint cell,
                                            bool *found, ArgandSpatialCellHit *out);
/* Paint at a component-local cell origin through the caller's clipped context. */
ArgandResult argand_spatial_raster_paint(const ArgandSpatialRaster *raster, ArgandPaintContext *paint,
                                         ArgandCellPoint origin, ArgandGlyphStyle mode);
ArgandResult argand_spatial_raster_paint_with(const ArgandSpatialRaster *raster, ArgandPaintContext *paint,
                                              ArgandCellPoint origin, ArgandSampleOptions options);

#ifdef __cplusplus
}
#endif
#endif
