#include "spatial_projection_internal.h"
#include "spatial_mesh_internal.h"

#include <string.h>

ARGAND_DECLARE_ALIGNMENT(ArgandSpatialMesh);
ARGAND_DECLARE_ALIGNMENT(ArgandSpatialVertex);
ARGAND_DECLARE_ALIGNMENT(ArgandSpatialFace);
ARGAND_DECLARE_ALIGNMENT(ArgandRgba);

bool argand_spatial_mesh_counts_valid(size_t vertices, size_t faces)
{
    return vertices <= UINT32_MAX && vertices <= SIZE_MAX/sizeof(ArgandSpatialVertex) &&
        faces <= SIZE_MAX/sizeof(ArgandSpatialFace);
}

ArgandResult argand_spatial_mesh_allocate(const ArgandAllocator *allocator, size_t vertices, size_t faces,
                                   ArgandSpatialMesh **out)
{
    if (!argand_spatial_mesh_counts_valid(vertices, faces)) return ARGAND_RESULT_OUT_OF_RANGE;
    ArgandSpatialMesh *mesh = argand_allocate(allocator, sizeof(*mesh), ARGAND_ALIGNMENT(ArgandSpatialMesh));
    if (!mesh) return ARGAND_RESULT_ALLOCATION_FAILED;
    *mesh = (ArgandSpatialMesh){.allocator=*allocator, .vertex_count=vertices, .face_count=faces};
    if (vertices) mesh->vertices = argand_allocate(allocator, vertices*sizeof(mesh->vertices[0]),
                                                ARGAND_ALIGNMENT(ArgandSpatialVertex));
    if (vertices && !mesh->vertices) {
        argand_spatial_mesh_destroy(mesh);
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    if (faces) mesh->faces = argand_allocate(allocator, faces*sizeof(mesh->faces[0]), ARGAND_ALIGNMENT(ArgandSpatialFace));
    if (faces && !mesh->faces) {
        argand_spatial_mesh_destroy(mesh);
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    *out = mesh;
    return ARGAND_RESULT_OK;
}

void argand_spatial_mesh_destroy(ArgandSpatialMesh *mesh)
{
    if (!mesh) return;
    const ArgandAllocator allocator = mesh->allocator;
    argand_release(&allocator, mesh->face_colors, mesh->face_count*sizeof(ArgandRgba), ARGAND_ALIGNMENT(ArgandRgba));
    argand_release(&allocator, mesh->vertex_colors, mesh->vertex_count*sizeof(ArgandRgba), ARGAND_ALIGNMENT(ArgandRgba));
    argand_release(&allocator, mesh->faces, mesh->face_count*sizeof(mesh->faces[0]), ARGAND_ALIGNMENT(ArgandSpatialFace));
    argand_release(&allocator, mesh->vertices, mesh->vertex_count*sizeof(mesh->vertices[0]), ARGAND_ALIGNMENT(ArgandSpatialVertex));
    argand_release(&allocator, mesh, sizeof(*mesh), ARGAND_ALIGNMENT(ArgandSpatialMesh));
}

/* Give the mesh an opaque white color per vertex. */
ArgandResult argand_spatial_mesh_color_vertices(ArgandSpatialMesh *mesh)
{
    if (mesh->vertex_colors || !mesh->vertex_count) return ARGAND_RESULT_OK;
    mesh->vertex_colors = argand_allocate(&mesh->allocator, mesh->vertex_count*sizeof(ArgandRgba), ARGAND_ALIGNMENT(ArgandRgba));
    if (!mesh->vertex_colors) return ARGAND_RESULT_ALLOCATION_FAILED;
    for (size_t i = 0; i < mesh->vertex_count; ++i) mesh->vertex_colors[i] = (ArgandRgba){255,255,255,255};
    return ARGAND_RESULT_OK;
}

static bool valid_geometry(const ArgandSpatialMeshData *data)
{
    for (size_t i = 0; i < data->vertex_count; ++i) {
        const ArgandSpatialVertex v = data->vertices[i];
        if (!argand_spatial_finite_vec(v.position) || !isfinite(v.uv.x) || !isfinite(v.uv.y)) return false;
    }
    for (size_t i = 0; i < data->face_count; ++i)
        for (unsigned j = 0; j < 3; ++j)
            if (data->faces[i].indices[j] >= data->vertex_count) return false;
    return true;
}

ArgandResult argand_spatial_mesh_create(const ArgandAllocator *allocator, const ArgandSpatialMeshData *data,
                                 ArgandSpatialMesh **out)
{
    ArgandAllocator resolved;
    if (!data || !out || !argand_allocator_get(allocator, &resolved) ||
        (data->vertex_count && !data->vertices) || (data->face_count && !data->faces))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!argand_spatial_mesh_counts_valid(data->vertex_count, data->face_count)) return ARGAND_RESULT_OUT_OF_RANGE;
    fenv_t saved;
    if (!argand_begin_standard_fp(&saved)) return ARGAND_RESULT_OUT_OF_RANGE;
    const bool valid = valid_geometry(data);
    if (!argand_finish_standard_fp(&saved)) return ARGAND_RESULT_OUT_OF_RANGE;
    if (!valid) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandSpatialMesh *mesh;
    const ArgandResult status = argand_spatial_mesh_allocate(&resolved, data->vertex_count, data->face_count, &mesh);
    if (status != ARGAND_RESULT_OK) return status;
    if (data->vertex_count) memcpy(mesh->vertices, data->vertices, data->vertex_count*sizeof(data->vertices[0]));
    if (data->face_count) memcpy(mesh->faces, data->faces, data->face_count*sizeof(data->faces[0]));
    if (data->vertex_colors && data->vertex_count) {
        if (argand_spatial_mesh_color_vertices(mesh) != ARGAND_RESULT_OK) {
            argand_spatial_mesh_destroy(mesh);
            return ARGAND_RESULT_ALLOCATION_FAILED;
        }
        memcpy(mesh->vertex_colors, data->vertex_colors, data->vertex_count*sizeof(ArgandRgba));
    }
    if (data->face_colors && data->face_count) {
        mesh->face_colors = argand_allocate(&resolved, data->face_count*sizeof(ArgandRgba), ARGAND_ALIGNMENT(ArgandRgba));
        if (!mesh->face_colors) {
            argand_spatial_mesh_destroy(mesh);
            return ARGAND_RESULT_ALLOCATION_FAILED;
        }
        memcpy(mesh->face_colors, data->face_colors, data->face_count*sizeof(ArgandRgba));
    }
    *out = mesh;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_spatial_mesh_data(const ArgandSpatialMesh *mesh, ArgandSpatialMeshData *out)
{
    if (!mesh || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = (ArgandSpatialMeshData){.vertices = mesh->vertices, .vertex_count = mesh->vertex_count, .faces = mesh->faces, .face_count = mesh->face_count,
                                   .vertex_colors = mesh->vertex_colors, .face_colors = mesh->face_colors};
    return ARGAND_RESULT_OK;
}
