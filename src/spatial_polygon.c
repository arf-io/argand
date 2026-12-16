#include "spatial_mesh_internal.h"
#include "spatial_geometry_internal.h"

#include <math.h>
#include <string.h>

static int orient(ArgandPoint a, ArgandPoint b, ArgandPoint c)
{
    ArgandSpatialExact x, y, u, v, area;
    argand_exact_difference(b.x, a.x, &x);
    argand_exact_difference(b.y, a.y, &y);
    argand_exact_difference(c.x, a.x, &u);
    argand_exact_difference(c.y, a.y, &v);
    argand_exact_determinant(&x, &y, &u, &v, &area);
    return argand_spatial_exact_sign(&area);
}

static void normal(ArgandVec3 a, ArgandVec3 b, ArgandVec3 c, ArgandSpatialExact out[3])
{
    ArgandSpatialExact u[3], v[3];
    argand_exact_displacement(b,a,u);
    argand_exact_displacement(c,a,v);
    argand_exact_cross(u,v,out);
}

static bool on_plane(ArgandVec3 a, ArgandVec3 b, const ArgandSpatialExact n[3])
{
    ArgandSpatialExact delta[3], total;
    argand_exact_displacement(b,a,delta);
    argand_exact_dot(delta,n,&total);
    return !total.count;
}

static bool flatten(const ArgandSpatialVertex *points, size_t count, ArgandPoint *flat)
{
    ArgandSpatialExact n[3];
    unsigned axis = 3;
    const ArgandVec3 a = points[0].position, b = points[1].position;
    for (size_t i = 2; i < count && axis == 3; ++i) {
        normal(a, b, points[i].position, n);
        for (unsigned j = 0; j < 3; ++j) {
            if (n[j].count) { axis = j; break; }
        }
    }
    if (axis == 3) return false;
    for (size_t i = 0; i < count; ++i) {
        const ArgandVec3 p = points[i].position;
        if (!on_plane(a, p, n)) return false;
        flat[i] = axis == 0 ? (ArgandPoint){p.y,p.z} : axis == 1 ? (ArgandPoint){p.z,p.x} : (ArgandPoint){p.x,p.y};
    }
    return true;
}

static bool overlap(double a, double b, double c, double d)
{
    return fmin(a, b) <= fmax(c, d) && fmin(c, d) <= fmax(a, b);
}

static bool edges_cross(ArgandPoint a, ArgandPoint b, ArgandPoint c, ArgandPoint d)
{
    return overlap(a.x,b.x,c.x,d.x) && overlap(a.y,b.y,c.y,d.y) &&
        orient(a,b,c)*orient(a,b,d) <= 0 && orient(c,d,a)*orient(c,d,b) <= 0;
}

static bool simple(const ArgandPoint *points, size_t count)
{
    for (size_t i = 0; i < count; ++i) {
        const ArgandPoint a = points[i], b = points[(i+1)%count];
        if (a.x == b.x && a.y == b.y) return false;
        for (size_t j = i+2; j < count; ++j) {
            if (i == 0 && j+1 == count) continue;
            if (edges_cross(a, b, points[j], points[(j+1)%count])) return false;
        }
    }
    return true;
}

static int winding(const ArgandPoint *points, size_t count)
{
    ArgandSpatialExact area;
    argand_spatial_exact_number(&area, 0, 0);
    for (size_t i = 0; i < count; ++i) {
        const ArgandPoint a = points[i], b = points[(i+1)%count];
        ArgandSpatialExact x, y, u, v, cross, sum;
        argand_spatial_exact_number(&x,a.x,0);
        argand_spatial_exact_number(&y,a.y,0);
        argand_spatial_exact_number(&u,b.x,0);
        argand_spatial_exact_number(&v,b.y,0);
        argand_exact_determinant(&x,&y,&u,&v,&cross);
        argand_spatial_exact_add(&sum,&area,&cross);
        argand_spatial_exact_copy(&area,&sum);
    }
    return argand_spatial_exact_sign(&area);
}

static bool ear(const ArgandPoint *points, const unsigned *order, size_t count, size_t i, int sign)
{
    const unsigned a = order[(i+count-1)%count], b = order[i], c = order[(i+1)%count];
    if (orient(points[a], points[b], points[c]) != sign) return false;
    for (size_t j = 0; j < count; ++j) {
        const unsigned vertex = order[j];
        if (vertex == a || vertex == b || vertex == c) continue;
        const ArgandPoint p = points[vertex];
        if (sign*orient(points[a],points[b],p) >= 0 && sign*orient(points[b],points[c],p) >= 0 &&
            sign*orient(points[c],points[a],p) >= 0) return false;
    }
    return true;
}

static void face(ArgandSpatialMesh *mesh, size_t index, size_t base, unsigned a, unsigned b, unsigned c)
{
    mesh->faces[index] = (ArgandSpatialFace){.indices={(uint32_t)(base+a),(uint32_t)(base+b),(uint32_t)(base+c)},
                                        .primitive_id=(uint64_t)index};
}

/* Drop the axis the polygon faces most, by its Newell normal. */
static bool flatten_nearest(const ArgandSpatialVertex *points, size_t count, ArgandPoint *flat)
{
    double n[3] = {0,0,0};
    for (size_t i = 0; i < count; ++i) {
        const ArgandVec3 a = points[i].position, b = points[(i+1)%count].position;
        n[0] += (a.y-b.y)*(a.z+b.z);
        n[1] += (a.z-b.z)*(a.x+b.x);
        n[2] += (a.x-b.x)*(a.y+b.y);
    }
    unsigned axis = 0;
    for (unsigned j = 1; j < 3; ++j) if (fabs(n[j]) > fabs(n[axis])) axis = j;
    if (!(fabs(n[axis]) > 0) || !isfinite(n[axis])) return false;
    for (size_t i = 0; i < count; ++i) {
        const ArgandVec3 p = points[i].position;
        flat[i] = axis == 0 ? (ArgandPoint){p.y,p.z} : axis == 1 ? (ArgandPoint){p.z,p.x} : (ArgandPoint){p.x,p.y};
    }
    return true;
}

static bool clip_ears(ArgandSpatialMesh *mesh, const ArgandPoint *points, size_t base, size_t count, size_t first_face)
{
    unsigned order[ARGAND_SPATIAL_OBJ_MAX_FACE_VERTICES];
    if (!simple(points,count)) return false;
    const int sign = winding(points, count);
    if (!sign) return false;
    for (size_t i = 0; i < count; ++i) order[i] = (unsigned)i;
    while (count > 3) {
        size_t i = 0;
        while (i < count && !ear(points,order,count,i,sign)) ++i;
        if (i == count) return false;
        face(mesh, first_face++, base, order[(i+count-1)%count], order[i], order[(i+1)%count]);
        memmove(order+i, order+i+1, (count-i-1)*sizeof(order[0]));
        --count;
    }
    if (orient(points[order[0]],points[order[1]],points[order[2]]) != sign) return false;
    face(mesh, first_face, base, order[0], order[1], order[2]);
    return true;
}

/* Strict mode accepts simple planar polygons only. Otherwise a nonplanar
 * polygon is cut on the plane it faces most, and one that still cannot be
 * ear-clipped becomes a fan from its first vertex. Every polygon yields
 * count - 2 triangles; a degenerate one yields triangles of no area. */
bool argand_spatial_polygon_triangulate(ArgandSpatialMesh *mesh, size_t base, size_t count, size_t first_face,
                                        bool strict)
{
    ArgandPoint points[ARGAND_SPATIAL_OBJ_MAX_FACE_VERTICES];
    if (flatten(mesh->vertices+base, count, points) && clip_ears(mesh,points,base,count,first_face))
        return true;
    if (strict) return false;
    if (flatten_nearest(mesh->vertices+base, count, points) && clip_ears(mesh,points,base,count,first_face))
        return true;
    for (size_t i = 1; i+1 < count; ++i) face(mesh, first_face++, base, 0, (unsigned)i, (unsigned)(i+1));
    return true;
}
