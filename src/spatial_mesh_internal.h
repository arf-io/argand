#ifndef ARGAND_INTERNAL_SPATIAL_MESH_H
#define ARGAND_INTERNAL_SPATIAL_MESH_H

#include <argand/spatial_mesh.h>
#include "allocator.h"
#include "inner_names.h"

struct ArgandSpatialMesh {
    ArgandAllocator allocator;
    ArgandSpatialVertex *vertices;
    ArgandSpatialFace *faces;
    ArgandRgba *vertex_colors, *face_colors;   /* Optional. */
    size_t vertex_count, face_count;
};

bool argand_spatial_mesh_counts_valid(size_t vertices, size_t faces);
ArgandResult argand_spatial_mesh_allocate(const ArgandAllocator *allocator, size_t vertices, size_t faces,
                                   ArgandSpatialMesh **out);
ArgandResult argand_spatial_mesh_color_vertices(ArgandSpatialMesh *mesh);
/* argand_spatial_mesh_decode_obj_with, and on refusal the 1-based line at fault
 * (0 when no one line is) and a sentence saying why (NULL when unknown). */
ArgandResult spatial_obj_decode(const ArgandAllocator *allocator, ArgandByteView source, const ArgandSpatialObjOptions *options,
                                ArgandSpatialMesh **out, size_t *line, const char **reason);
/* flat and order are the caller's room for count points and count indices. */
bool argand_spatial_polygon_triangulate(ArgandSpatialMesh *mesh, size_t base, size_t count, size_t first_face,
                                        bool strict, ArgandPoint *flat, unsigned *order);

#endif
