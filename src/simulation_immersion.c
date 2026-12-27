#include "simulation_hull_internal.h"
#include <stdlib.h>
#include <string.h>

enum { HULL_CUTS = 4 };

typedef struct ClipPlane {
    ArgandSpatialExact normal[3], bias;
} ClipPlane;

typedef struct HullWorkspace HullWorkspace;
typedef struct HullClip {
    const ArgandHull *hull;
    const ClipPlane *planes;
    HullWorkspace *workspace;
} HullClip;
typedef struct HullQuery {
    const ArgandHull *hull;
    const ArgandSpatialTransform *pose;
    const ArgandWaterPlane *plane;
    const ArgandWaterTriangle *triangles;
    const int *orientation;
    size_t count;
    HullWorkspace *workspace;
} HullQuery;
typedef struct PolyLine { uint32_t first, last; bool original; } PolyLine;
typedef struct VertexSource { PolyLine line; uint32_t cut; } VertexSource;
typedef struct PolyCorner { uint32_t point; PolyLine outgoing; } PolyCorner;
typedef struct PolyFace { uint32_t begin, count, support; } PolyFace;
typedef struct PolyBoundary {
    PolyFace *faces;
    PolyCorner *corners;
    size_t face_count, corner_count;
} PolyBoundary;

typedef struct Polyhedron {
    VertexSource *sources;
    size_t point_count;
    PolyBoundary boundary;
    bool changed;
} Polyhedron;

typedef struct CuttingEdge { uint32_t first, last, at; } CuttingEdge;
typedef struct CapEdge { uint32_t first, last; PolyLine line; } CapEdge;

/* One block: the record, then the lists, each with room for this hull cut HULL_CUTS times. A cut adds a face, a
 * vertex to each face at most, and a corner to each. */
struct HullWorkspace {
    size_t face_capacity, point_capacity, corner_capacity;
    CuttingEdge *cutting;          /* face_capacity */
    CapEdge *cap;                  /* corner_capacity */
    signed char *side;             /* point_capacity */
    Polyhedron poly;
    PolyBoundary clipped;
    ClipPlane planes[HULL_CUTS];
    ArgandHullExactVertex vertices[4];
    ClipPlane supports[2];
    ArgandSpatialExact crosses[3][3];
    ArgandHullTetraScratch tetrahedron;
};

static ArgandResult measure_query(const HullQuery *query, ArgandHullMeasure *measure, ArgandHullRefinement *refinement);

static HullWorkspace *workspace_create(const ArgandHull *hull)
{
    /* Wide enough for any hull that its 32-bit limits let through. */
    const uint64_t triangles = hull->triangle_count, faces = triangles+HULL_CUTS;
    const uint64_t points = hull->vertex_count+HULL_CUTS*faces;
    const uint64_t corners = (3+HULL_CUTS)*triangles+HULL_CUTS*(faces+HULL_CUTS);
    const uint64_t bytes = sizeof(HullWorkspace)+corners*(2*sizeof(PolyCorner)+sizeof(CapEdge))+
        faces*(2*sizeof(PolyFace)+sizeof(CuttingEdge))+points*(sizeof(VertexSource)+sizeof(signed char));
    if (corners>UINT32_MAX || (uint64_t)(size_t)bytes!=bytes) return NULL;
    HullWorkspace *w = malloc((size_t)bytes);
    if (!w) return NULL;
    w->face_capacity = (size_t)faces;
    w->point_capacity = (size_t)points;
    w->corner_capacity = (size_t)corners;
    /* Every list but the last holds 32-bit words and flags, so each ends where the next may begin. */
    w->poly.boundary.corners = (PolyCorner *)(w+1);
    w->clipped.corners = w->poly.boundary.corners+corners;
    w->cap = (CapEdge *)(w->clipped.corners+corners);
    w->poly.boundary.faces = (PolyFace *)(w->cap+corners);
    w->clipped.faces = w->poly.boundary.faces+faces;
    w->cutting = (CuttingEdge *)(w->clipped.faces+faces);
    w->poly.sources = (VertexSource *)(w->cutting+faces);
    w->side = (signed char *)(w->poly.sources+points);
    return w;
}

static void local_plane(const ArgandSpatialTransform *pose, ArgandVec3 origin, ArgandVec3 point,
                        const ArgandSpatialExact normal[3], ClipPlane *plane)
{
    for (unsigned i=0;i<3;++i) {
        ArgandSpatialExact column[3];
        argand_simulation_exact_vec((ArgandVec3){pose->linear[0][i],pose->linear[1][i],pose->linear[2][i]},column);
        argand_exact_dot(normal,column,&plane->normal[i]);
    }
    ArgandSpatialExact offset[3], shift[3], bias;
    argand_exact_displacement(pose->translation,point,offset);
    argand_exact_dot(normal,offset,&plane->bias);
    argand_simulation_exact_vec(origin,shift);
    argand_exact_dot(plane->normal,shift,&bias);
    argand_simulation_accumulate(&plane->bias,&bias);
}

static void plane_score(const ClipPlane *plane, ArgandVec3 point, ArgandSpatialExact *out)
{
    ArgandSpatialExact value[3], dot;
    argand_simulation_exact_vec(point,value);
    argand_exact_dot(plane->normal,value,&dot);
    argand_spatial_exact_add(out,&dot,&plane->bias);
}

static void hull_polyhedron(const ArgandHull *hull, Polyhedron *poly)
{
    poly->point_count = hull->vertex_count;
    poly->changed = false;
    poly->boundary.face_count = hull->triangle_count;
    poly->boundary.corner_count = 3*hull->triangle_count;
    for (size_t i=0;i<hull->triangle_count;++i) {
        poly->boundary.faces[i] = (PolyFace){(uint32_t)(3*i),3,(uint32_t)i};
        const uint32_t *v = hull->triangles[i].indices;
        for (unsigned j=0;j<3;++j) {
            const uint32_t first = (uint32_t)v[j], last = (uint32_t)v[(j+1)%3];
            poly->boundary.corners[3*i+j] = (PolyCorner){first,{first,last,true}};
        }
    }
}

static const ClipPlane *support_plane(const HullClip *clip, uint32_t index, ClipPlane *scratch)
{
    if (index>=clip->hull->triangle_count) return clip->planes+(index-clip->hull->triangle_count);
    const uint32_t *v = clip->hull->triangles[index].indices;
    const ArgandVec3 *p = clip->hull->vertices;
    argand_hull_normal(p[v[0]],p[v[1]],p[v[2]],scratch->normal);
    ArgandSpatialExact anchor[3];
    argand_simulation_exact_vec(p[v[0]],anchor);
    argand_exact_dot(scratch->normal,anchor,&scratch->bias);
    argand_spatial_exact_negate(&scratch->bias);
    return scratch;
}

static ARGAND_SIMULATION_NOINLINE bool original_edge_vertex(const HullClip *clip, VertexSource source,
                                 const ClipPlane *plane, ArgandHullExactVertex *out)
{
    const ArgandVec3 a = clip->hull->vertices[source.line.first];
    const ArgandVec3 b = clip->hull->vertices[source.line.last];
    ArgandSpatialExact first, last;
    plane_score(plane,a,&first);
    plane_score(plane,b,&last);
    if (argand_spatial_exact_sign(&first)*argand_spatial_exact_sign(&last)>0) return false;
    first.negative = false;
    last.negative = false;
    ArgandSpatialFraction position;
    argand_spatial_exact_copy(&position.numerator,&first);
    argand_spatial_exact_add(&position.divisor,&first,&last);
    if (!position.divisor.count) return false;

    ArgandSpatialExact from[3], to[3];
    argand_simulation_exact_vec(a,from);
    argand_simulation_exact_vec(b,to);
    argand_spatial_exact_copy(&out->divisor,&position.divisor);
    for (unsigned i=0;i<3;++i)
        argand_exact_mix(&from[i],&to[i],&position,&out->coordinate[i]);
    return true;
}

static bool exact_vertex(const HullClip *clip, VertexSource source, ArgandHullExactVertex *out)
{
    const ClipPlane *cut = clip->planes+source.cut;
    if (source.line.original) return original_edge_vertex(clip,source,cut,out);

    /* Cramer's rule on the two supports of the edge and the cutting plane.
     * Keep the rational vertex through all subsequent side tests. */
    HullWorkspace *workspace = clip->workspace;
    const ClipPlane *first = support_plane(clip,source.line.first,&workspace->supports[0]);
    const ClipPlane *last = support_plane(clip,source.line.last,&workspace->supports[1]);
    ArgandSpatialExact (*crosses)[3] = workspace->crosses;
    argand_exact_cross(last->normal,cut->normal,crosses[0]);
    argand_exact_cross(cut->normal,first->normal,crosses[1]);
    argand_exact_cross(first->normal,last->normal,crosses[2]);
    argand_exact_dot(first->normal,crosses[0],&out->divisor);
    const int sign = argand_spatial_exact_sign(&out->divisor);
    if (!sign) return false;
    if (sign<0) argand_spatial_exact_negate(&out->divisor);
    const ClipPlane *planes[3] = {first,last,cut};
    for (unsigned i=0;i<3;++i) {
        argand_spatial_exact_number(&out->coordinate[i],0,0);
        for (unsigned j=0;j<3;++j) {
            ArgandSpatialExact weighted;
            argand_spatial_exact_multiply(&weighted,&crosses[j][i],&planes[j]->bias);
            argand_simulation_accumulate(&out->coordinate[i],&weighted);
        }
        if (sign>0) argand_spatial_exact_negate(&out->coordinate[i]);
    }
    return true;
}

static bool vertex_side(const Polyhedron *poly, const HullClip *clip, uint32_t cut,
                        uint32_t at, signed char *side)
{
    const ClipPlane *plane = clip->planes+cut;
    ArgandSpatialExact score;
    if (at<clip->hull->vertex_count) {
        plane_score(plane,clip->hull->vertices[at],&score);
    } else {
        ArgandHullExactVertex vertex;
        if (!exact_vertex(clip,poly->sources[at],&vertex)) return false;
        ArgandSpatialExact bias;
        argand_exact_dot(plane->normal,vertex.coordinate,&score);
        argand_spatial_exact_multiply(&bias,&plane->bias,&vertex.divisor);
        argand_simulation_accumulate(&score,&bias);
    }
    *side = (signed char)argand_spatial_exact_sign(&score);
    return true;
}

static bool cut_edge(HullWorkspace *workspace, uint32_t cut, PolyCorner a,
                     uint32_t b, size_t *count, uint32_t *at)
{
    Polyhedron *poly = &workspace->poly;
    CuttingEdge *edges = workspace->cutting;
    const uint32_t first = a.point<b ? a.point : b, last = a.point<b ? b : a.point;
    for (size_t i=0;i<*count;++i) {
        if (edges[i].first==first && edges[i].last==last) {
            *at = edges[i].at;
            return true;
        }
    }
    if (*count>=workspace->face_capacity || poly->point_count>=workspace->point_capacity) return false;
    *at = (uint32_t)poly->point_count++;
    poly->sources[*at] = (VertexSource){a.outgoing,cut};
    edges[(*count)++] = (CuttingEdge){first,last,*at};
    return true;
}

static bool append_corner(HullWorkspace *workspace, PolyCorner corner)
{
    PolyBoundary *boundary = &workspace->clipped;
    if (boundary->corner_count>=workspace->corner_capacity) return false;
    boundary->corners[boundary->corner_count++] = corner;
    return true;
}

static bool finish_face(HullWorkspace *workspace, size_t start, uint32_t support)
{
    PolyBoundary *boundary = &workspace->clipped;
    const size_t count = boundary->corner_count-start;
    if (count<3) {
        boundary->corner_count = start;
        return true;
    }
    if (boundary->face_count>=workspace->face_capacity) return false;
    boundary->faces[boundary->face_count++] = (PolyFace){(uint32_t)start,(uint32_t)count,support};
    return true;
}

static ARGAND_SIMULATION_NOINLINE bool join_cap(HullWorkspace *workspace, uint32_t support)
{
    /* Each retained face contributes its on-plane edges. Cancel edges shared
     * by two faces and traverse the remaining boundary in reverse winding. */
    const PolyBoundary *boundary = &workspace->clipped;
    const signed char *side = workspace->side;
    CapEdge *edges = workspace->cap;
    size_t count = 0;
    for (size_t i=0;i<boundary->face_count;++i) {
        const PolyFace face = boundary->faces[i];
        const PolyCorner *v = boundary->corners+face.begin;
        for (unsigned j=0;j<face.count;++j) {
            const uint32_t a = v[j].point, b = v[(j+1)%face.count].point;
            if (side[a] || side[b]) continue;
            size_t k = 0;
            while (k<count && (edges[k].first!=a || edges[k].last!=b)) ++k;
            if (k<count) edges[k] = edges[--count];
            else edges[count++] = (CapEdge){b,a,v[j].outgoing};
        }
    }
    if (count<3) return false;
    const size_t start = boundary->corner_count;
    const uint32_t first = edges[count-1].first;
    uint32_t corner = first;
    do {
        size_t i = 0;
        while (i<count && edges[i].first!=corner) ++i;
        if (i==count || !append_corner(workspace,(PolyCorner){corner,edges[i].line})) return false;
        corner = edges[i].last;
        edges[i] = edges[--count];
    } while (corner!=first);
    return !count && boundary->corner_count-start>=3 && finish_face(workspace,start,support);
}

static bool clip_polyhedron(Polyhedron *poly, const HullClip *clip, uint32_t cut)
{
    HullWorkspace *workspace = clip->workspace;
    signed char *side = workspace->side;
    for (size_t i=0;i<poly->point_count;++i) side[i] = 2;
    bool inside = false, outside = false;
    for (size_t i=0;i<poly->boundary.corner_count;++i) {
        const uint32_t v = poly->boundary.corners[i].point;
        if (side[v]==2 && !vertex_side(poly,clip,cut,v,&side[v])) return false;
        inside = inside || side[v]<0;
        outside = outside || side[v]>0;
    }
    if (!inside) {
        poly->changed = true;
        poly->boundary.face_count = 0;
        poly->boundary.corner_count = 0;
        return true;
    }
    if (!outside) return true;
    poly->changed = true;

    PolyBoundary *clipped = &workspace->clipped;
    clipped->face_count = 0;
    clipped->corner_count = 0;
    size_t edge_count = 0;
    const uint32_t support = (uint32_t)clip->hull->triangle_count+cut;
    for (size_t i=0;i<poly->boundary.face_count;++i) {
        const PolyFace face = poly->boundary.faces[i];
        const PolyCorner *v = poly->boundary.corners+face.begin;
        const size_t start = clipped->corner_count;
        const PolyLine cap = {face.support,support,false};
        for (unsigned j=0;j<face.count;++j) {
            const PolyCorner a = v[j];
            const uint32_t b = v[(j+1)%face.count].point;
            const int first = side[a.point], last = side[b];
            if (first<=0) {
                const PolyLine outgoing = !first && last>0 ? cap : a.outgoing;
                if (!append_corner(workspace,(PolyCorner){a.point,outgoing})) return false;
            }
            if (first*last<0) {
                uint32_t at;
                const PolyLine outgoing = first>0 ? a.outgoing : cap;
                if (!cut_edge(workspace,cut,a,b,&edge_count,&at) ||
                    !append_corner(workspace,(PolyCorner){at,outgoing}))
                    return false;
                side[at] = 0;
            }
        }
        if (!finish_face(workspace,start,face.support)) return false;
    }
    if (!join_cap(workspace,support)) return false;
    poly->boundary.face_count = clipped->face_count;
    poly->boundary.corner_count = clipped->corner_count;
    memcpy(poly->boundary.faces,clipped->faces,clipped->face_count*sizeof(clipped->faces[0]));
    memcpy(poly->boundary.corners,clipped->corners,clipped->corner_count*sizeof(clipped->corners[0]));
    return true;
}

static bool read_vertex(const Polyhedron *poly, const HullClip *clip, uint32_t at, ArgandHullExactVertex *out)
{
    if (at>=clip->hull->vertex_count) return exact_vertex(clip,poly->sources[at],out);
    argand_simulation_exact_vec(clip->hull->vertices[at],out->coordinate);
    argand_spatial_exact_number(&out->divisor,1,0);
    return true;
}

static bool measure_polyhedron(const Polyhedron *poly, const HullClip *clip, ArgandHullMeasure *measure,
                                ArgandHullRefinement *refinement)
{
    if (!poly->boundary.face_count) return true;
    const uint32_t anchor = poly->boundary.corners[0].point;
    if (!poly->changed) {
        if (refinement) return argand_hull_refine_add(refinement,&clip->hull->six_volume);
        const ArgandVec3 *points = clip->hull->vertices;
        for (size_t i=0;i<clip->hull->triangle_count;++i) {
            const uint32_t *v = clip->hull->triangles[i].indices;
            argand_hull_measure_tetra(measure,points[anchor],points[v[0]],points[v[1]],points[v[2]]);
        }
        return true;
    }
    ArgandHullExactVertex *vertices = clip->workspace->vertices;
    if (!read_vertex(poly,clip,anchor,&vertices[0])) return false;
    for (size_t i=0;i<poly->boundary.face_count;++i) {
        const PolyFace face = poly->boundary.faces[i];
        const PolyCorner *v = poly->boundary.corners+face.begin;
        if (v[0].point == anchor) continue;
        ArgandHullExactVertex *first = &vertices[1], *previous = &vertices[2], *next = &vertices[3];
        if (!read_vertex(poly,clip,v[0].point,first) || !read_vertex(poly,clip,v[1].point,previous))
            return false;
        for (unsigned j=2;j<face.count;++j) {
            if (!read_vertex(poly,clip,v[j].point,next)) return false;
            if (v[j-1].point != anchor && v[j].point != anchor) {
                const ArgandHullExactVertex *tetrahedron[4] = {first,previous,next,&vertices[0]};
                if (!argand_hull_measure_exact(measure,refinement,tetrahedron,&clip->workspace->tetrahedron))
                    return false;
            }
            ArgandHullExactVertex *swap = previous;
            previous = next;
            next = swap;
        }
    }
    return true;
}

typedef struct VolumeRounding {
    double lower, upper;
    ArgandSpatialExact midpoint, threshold;
} VolumeRounding;

static void volume_bounds(const ArgandSpatialExact *volume, const ArgandSpatialExact *six, VolumeRounding *out)
{
    ArgandSpatialExact relative, absolute, scaled, error, lo, hi;
    argand_spatial_exact_number(&relative,1,-200);
    argand_spatial_exact_number(&absolute,1,-4000);
    argand_spatial_exact_multiply(&scaled,&relative,volume);
    argand_spatial_exact_add(&error,&scaled,&absolute);
    argand_spatial_exact_subtract(&lo,volume,&error);
    argand_spatial_exact_add(&hi,volume,&error);
    out->lower = argand_spatial_exact_quotient(&lo,six);
    out->upper = argand_spatial_exact_quotient(&hi,six);
    if (out->lower==out->upper) return;

    /* The error interval is narrower than one output ULP. Determine
     * which side of the single midpoint the exact sum occupies. */
    ArgandSpatialExact a, b;
    argand_spatial_exact_number(&a,out->lower,-1);
    argand_spatial_exact_number(&b,out->upper,-1);
    argand_spatial_exact_add(&out->midpoint,&a,&b);
    argand_spatial_exact_multiply(&out->threshold,&out->midpoint,six);
}

static ArgandResult refine_volume(const HullQuery *query, const VolumeRounding *rounding, double *out)
{
    fenv_t saved;
    if (!argand_begin_standard_fp(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    ArgandHullRefinement refinement = {.allocator=query->hull->allocator};
    ArgandResult status = measure_query(query,NULL,&refinement);
    int order = 0;
    if (status==ARGAND_RESULT_OK && !argand_hull_refine_order(&refinement,&rounding->threshold,&order))
        status = refinement.status;
    if (refinement.status!=ARGAND_RESULT_OK) status = refinement.status;
    argand_hull_refine_clear(&refinement);
    status = argand_simulation_finish(&saved,status);
    if (status!=ARGAND_RESULT_OK) return status;
    if (order) *out = order<0 ? rounding->lower : rounding->upper;
    else {
        ArgandSpatialExact one;
        argand_spatial_exact_number(&one,1,0);
        *out = argand_spatial_exact_quotient(&rounding->midpoint,&one);
    }
    return ARGAND_RESULT_OK;
}

static ARGAND_SIMULATION_NOINLINE ArgandResult immersion_volume(const HullQuery *query,
                                                         const ArgandHullMeasure *measure, VolumeRounding *out)
{
    const ArgandHull *hull = query->hull;
    ArgandSpatialExact six, scale, tolerance;
    argand_spatial_exact_number(&six,6,0);
    argand_spatial_exact_number(&scale,1e-12,0);
    argand_spatial_exact_multiply(&tolerance,&hull->six_volume,&scale);

    ArgandSpatialExact excess;
    argand_spatial_exact_subtract(&excess,&measure->six_volume,&hull->six_volume);
    if (argand_spatial_exact_compare(&excess,&tolerance)>0) return ARGAND_RESULT_OUT_OF_RANGE;
    argand_spatial_exact_negate(&tolerance);
    if (argand_spatial_exact_compare(&measure->six_volume,&tolerance)<0) return ARGAND_RESULT_OUT_OF_RANGE;
    out->lower = out->upper = 0;
    if (argand_spatial_exact_sign(&measure->six_volume)>0) volume_bounds(&measure->six_volume,&six,out);
    return ARGAND_RESULT_OK;
}

static ARGAND_SIMULATION_NOINLINE void immersion_center(const HullQuery *query, const ArgandHullMeasure *measure,
                                                     ArgandHullImmersion *value)
{
    const ArgandSpatialTransform *pose = query->pose;
    ArgandSpatialExact four, denominator, local_origin[3];
    argand_spatial_exact_number(&four,4,0);
    argand_spatial_exact_multiply(&denominator,&measure->six_volume,&four);
    argand_simulation_exact_vec(query->hull->origin,local_origin);
    const double origin[3] = {pose->translation.x,pose->translation.y,pose->translation.z};
    double offset[3], center[3];
    for (unsigned i=0;i<3;++i) {
        const double *row = pose->linear[i];
        ArgandSpatialExact coefficients[3], moment, translation, shift, world;
        argand_simulation_exact_vec((ArgandVec3){row[0],row[1],row[2]},coefficients);
        argand_exact_dot(coefficients,measure->moment,&moment);
        argand_exact_dot(coefficients,local_origin,&translation);
        argand_spatial_exact_multiply(&shift,&translation,&denominator);
        argand_simulation_accumulate(&moment,&shift);
        offset[i] = argand_spatial_exact_quotient(&moment,&denominator);
        argand_spatial_exact_number(&translation,origin[i],0);
        argand_spatial_exact_multiply(&world,&denominator,&translation);
        argand_simulation_accumulate(&world,&moment);
        center[i] = argand_spatial_exact_quotient(&world,&denominator);
    }
    value->center = (ArgandVec3){center[0],center[1],center[2]};
    value->center_offset = (ArgandVec3){offset[0],offset[1],offset[2]};
}

static ArgandResult immerse_plane(const HullQuery *query, ArgandHullMeasure *measure, ArgandHullRefinement *refinement)
{
    const ArgandHull *hull = query->hull;
    const ArgandWaterPlane *plane = query->plane;
    HullWorkspace *workspace = query->workspace;
    ArgandSpatialExact normal[3];
    argand_simulation_exact_vec(plane->normal,normal);
    local_plane(query->pose,hull->origin,plane->point,normal,workspace->planes);
    Polyhedron *poly = &workspace->poly;
    hull_polyhedron(hull,poly);
    const HullClip clip = {hull,workspace->planes,workspace};
    return clip_polyhedron(poly,&clip,0) && measure_polyhedron(poly,&clip,measure,refinement) ?
        ARGAND_RESULT_OK : ARGAND_RESULT_OUT_OF_RANGE;
}

typedef struct WaterProjection { ArgandPoint points[3], low, high; } WaterProjection;

/* Triangles whose bounds do no more than touch have disjoint interiors: the exact test is for the rest. */
static bool bounds_meet(const WaterProjection *a, const WaterProjection *b)
{
    return a->low.x<b->high.x && b->low.x<a->high.x && a->low.y<b->high.y && b->low.y<a->high.y;
}

static bool valid_water(const ArgandWaterTriangle *triangles, size_t count, WaterProjection *projected, int *orientation)
{
    for (size_t i=0;i<count;++i) {
        for (unsigned j=0;j<3;++j) {
            const ArgandVec3 p = triangles[i].vertices[j];
            if (!argand_simulation_vector(p)) return false;
            projected[i].points[j] = (ArgandPoint){p.x,p.z};
        }
        const ArgandPoint *p = projected[i].points;
        projected[i].low = (ArgandPoint){fmin(p[0].x,fmin(p[1].x,p[2].x)),fmin(p[0].y,fmin(p[1].y,p[2].y))};
        projected[i].high = (ArgandPoint){fmax(p[0].x,fmax(p[1].x,p[2].x)),fmax(p[0].y,fmax(p[1].y,p[2].y))};
        orientation[i] = argand_hull_orientation_2d(p[0],p[1],p[2]);
        if (!orientation[i]) return false;
        for (size_t j=0;j<i;++j) {
            if (bounds_meet(&projected[i],&projected[j]) && argand_hull_overlap_2d(p,projected[j].points)) return false;
        }
    }
    return true;
}

static bool clip_water_column(const HullQuery *query, size_t index,
                              ArgandHullMeasure *measure, ArgandHullRefinement *refinement)
{
    HullWorkspace *workspace = query->workspace;
    Polyhedron *poly = &workspace->poly;
    ClipPlane *planes = workspace->planes;
    const ArgandHull *hull = query->hull;
    const HullClip clip = {hull,planes,workspace};
    const ArgandVec3 *v = query->triangles[index].vertices;
    const int orientation = query->orientation[index];
    hull_polyhedron(hull,poly);
    for (unsigned i=0;i<3;++i) {
        const ArgandVec3 a = v[i], b = v[(i+1)%3];
        ArgandSpatialExact normal[3];
        argand_exact_difference(b.z,a.z,&normal[0]);
        argand_spatial_exact_number(&normal[1],0,0);
        argand_exact_difference(a.x,b.x,&normal[2]);
        if (orientation<0) {
            argand_spatial_exact_negate(&normal[0]);
            argand_spatial_exact_negate(&normal[2]);
        }
        local_plane(query->pose,hull->origin,a,normal,planes+i);
        if (!clip_polyhedron(poly,&clip,(uint32_t)i)) return false;
        if (!poly->boundary.face_count) return true;
    }
    ArgandSpatialExact normal[3];
    argand_hull_normal(v[0],v[1],v[2],normal);
    if (orientation>0)
        for (unsigned i=0;i<3;++i) argand_spatial_exact_negate(&normal[i]);
    local_plane(query->pose,hull->origin,v[0],normal,planes+3);
    return clip_polyhedron(poly,&clip,3) && measure_polyhedron(poly,&clip,measure,refinement);
}

static ArgandResult measure_query(const HullQuery *query, ArgandHullMeasure *measure, ArgandHullRefinement *refinement)
{
    if (query->plane) return immerse_plane(query,measure,refinement);
    for (size_t i=0;i<query->count;++i) {
        if (!clip_water_column(query,i,measure,refinement)) return ARGAND_RESULT_OUT_OF_RANGE;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult query_immersion(HullQuery *query, ArgandHullImmersion *value)
{
    if (query->plane || query->count) {
        query->workspace = workspace_create(query->hull);
        if (!query->workspace) return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    ArgandHullMeasure measure = {0};
    ArgandHullImmersion result = {.full_volume=query->hull->volume};
    VolumeRounding rounding;
    ArgandResult status = measure_query(query,&measure,NULL);
    if (status == ARGAND_RESULT_OK) {
        status = immersion_volume(query,&measure,&rounding);
        if (status == ARGAND_RESULT_OK) {
            result.displaced_volume = rounding.lower;
            if (rounding.lower!=rounding.upper)
                status = refine_volume(query,&rounding,&result.displaced_volume);
        }
    }
    if (status == ARGAND_RESULT_OK) {
        result.displaced_volume = fmin(result.full_volume,result.displaced_volume);
        if (result.displaced_volume>0) immersion_center(query,&measure,&result);
        *value = result;
    }
    free(query->workspace);
    return status;
}

ArgandResult argand_hull_immerse_plane(const ArgandHull *hull, const ArgandFloatingBody *body,
                                       const ArgandWaterPlane *plane, ArgandHullImmersion *out)
{
    if (!hull || !body || !plane || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    fenv_t saved;
    if (!argand_begin_standard_fp(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    if (!argand_simulation_vector(plane->point) || !argand_simulation_vector(plane->normal) || plane->normal.y<=0)
        return argand_simulation_finish(&saved,ARGAND_RESULT_INVALID_ARGUMENT);
    ArgandSpatialTransform pose;
    ArgandHullImmersion value;
    ArgandResult status = argand_hull_body_transform(body,&pose);
    HullQuery query = {.hull=hull,.pose=&pose,.plane=plane};
    if (status == ARGAND_RESULT_OK) status = query_immersion(&query,&value);
    status = argand_simulation_finish(&saved,status);
    if (status == ARGAND_RESULT_OK) *out = value;
    return status;
}

ArgandResult argand_hull_immerse_water(const ArgandHull *hull, const ArgandFloatingBody *body,
                                       const ArgandWaterTriangle *triangles, size_t count, ArgandHullImmersion *out)
{
    if (!hull || !body || !out || (count && !triangles)) return ARGAND_RESULT_INVALID_ARGUMENT;
    WaterProjection stock_projected[ARGAND_WATER_MAX_TRIANGLES], *projected = stock_projected;
    int stock_orientation[ARGAND_WATER_MAX_TRIANGLES], *orientation = stock_orientation;
    if (count>ARGAND_WATER_MAX_TRIANGLES) {
        if (count>SIZE_MAX/(sizeof(*projected)+sizeof(*orientation))) return ARGAND_RESULT_ALLOCATION_FAILED;
        projected = malloc(count*(sizeof(*projected)+sizeof(*orientation)));
        if (!projected) return ARGAND_RESULT_ALLOCATION_FAILED;
        orientation = (int *)(projected+count);
    }
    fenv_t saved;
    ArgandHullImmersion value;
    ArgandResult status = ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    if (argand_begin_standard_fp(&saved)) {
        status = ARGAND_RESULT_INVALID_ARGUMENT;
        if (valid_water(triangles,count,projected,orientation)) {
            ArgandSpatialTransform pose;
            status = argand_hull_body_transform(body,&pose);
            HullQuery query = {.hull=hull,.pose=&pose,.triangles=triangles,.orientation=orientation,.count=count};
            if (status == ARGAND_RESULT_OK) status = query_immersion(&query,&value);
        }
        status = argand_simulation_finish(&saved,status);
    }
    if (projected!=stock_projected) free(projected);
    if (status == ARGAND_RESULT_OK) *out = value;
    return status;
}
