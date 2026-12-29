#include "simulation_hull_internal.h"
#include "allocator.h"
#include <stdlib.h>
#include <string.h>

ARGAND_DECLARE_ALIGNMENT(ArgandHull);
ARGAND_DECLARE_ALIGNMENT(uint64_t);

int argand_hull_orientation_2d(ArgandPoint a, ArgandPoint b, ArgandPoint c)
{
    ArgandSpatialExact abx, aby, acx, acy, determinant;
    argand_exact_difference(b.x,a.x,&abx);
    argand_exact_difference(b.y,a.y,&aby);
    argand_exact_difference(c.x,a.x,&acx);
    argand_exact_difference(c.y,a.y,&acy);
    argand_exact_determinant(&abx,&aby,&acx,&acy,&determinant);
    return argand_spatial_exact_sign(&determinant);
}

static bool separated(const ArgandPoint a[3], const ArgandPoint b[3])
{
    const int inside = argand_hull_orientation_2d(a[0],a[1],a[2]);
    for (unsigned i=0;i<3;++i) {
        bool outside = true;
        for (unsigned j=0;j<3;++j) {
            if (argand_hull_orientation_2d(a[i],a[(i+1)%3],b[j])*inside>0) {
                outside = false;
                break;
            }
        }
        if (outside) return true;
    }
    return false;
}

bool argand_hull_overlap_2d(const ArgandPoint a[3], const ArgandPoint b[3])
{
    return !separated(a,b) && !separated(b,a);
}

static ArgandPoint project(ArgandVec3 v, unsigned component)
{
    const double coordinates[3] = {v.x,v.y,v.z};
    return (ArgandPoint){coordinates[(component+1)%3],coordinates[(component+2)%3]};
}

/* What checking a geometry needs: a flag for each vertex and the directed edges, three to a triangle. */
typedef struct HullScratch {
    bool *flags;
    uint64_t *edges;
} HullScratch;

static bool supporting_face(const ArgandHullGeometry *mesh, size_t face, bool *planar)
{
    const uint32_t *indices = mesh->triangles[face].indices;
    const ArgandVec3 a = mesh->vertices[indices[0]], b = mesh->vertices[indices[1]];
    const ArgandVec3 c = mesh->vertices[indices[2]];
    ArgandSpatialExact normal[3];
    argand_hull_normal(a,b,c,normal);
    bool has_inside = false;
    for (size_t i=0;i<mesh->vertex_count;++i) {
        ArgandSpatialExact offset[3], score;
        argand_exact_displacement(mesh->vertices[i],a,offset);
        argand_exact_dot(normal,offset,&score);
        const int sign = argand_spatial_exact_sign(&score);
        if (sign>0) return false;
        planar[i] = sign==0;
        has_inside = has_inside || sign<0;
    }
    if (!has_inside) return false;
    unsigned axis = 0;
    while (!normal[axis].count) ++axis;
    const ArgandPoint projection[3] = {project(a,axis),project(b,axis),project(c,axis)};
    for (size_t i=0;i<face;++i) {
        const uint32_t *v = mesh->triangles[i].indices;
        if (!planar[v[0]] || !planar[v[1]] || !planar[v[2]]) continue;
        const ArgandPoint other[3] = {
            project(mesh->vertices[v[0]],axis),project(mesh->vertices[v[1]],axis),
            project(mesh->vertices[v[2]],axis)
        };
        if (argand_hull_overlap_2d(projection,other)) return false;
    }
    return true;
}

static int compare_edges(const void *a, const void *b)
{
    const uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return (x>y)-(x<y);
}

static bool closed_boundary(const ArgandHullGeometry *mesh, const HullScratch *scratch)
{
    /* Each winding must traverse an edge once in each direction. */
    const size_t count = 3*mesh->triangle_count;
    uint64_t *edges = scratch->edges;
    bool *used = scratch->flags;
    memset(used,0,mesh->vertex_count*sizeof(*used));
    for (size_t i=0;i<mesh->triangle_count;++i) {
        const uint32_t *v = mesh->triangles[i].indices;
        for (unsigned j=0;j<3;++j) {
            const uint32_t a = v[j], b = v[(j+1)%3];
            if (a>=mesh->vertex_count || b>=mesh->vertex_count || a==b) return false;
            edges[3*i+j] = (uint64_t)a<<32|b;
            used[a] = true;
        }
    }
    for (size_t i=0;i<mesh->vertex_count;++i)
        if (!used[i]) return false;
    qsort(edges,count,sizeof(*edges),compare_edges);
    for (size_t i=0;i<count;++i) {
        if (i && edges[i]==edges[i-1]) return false;
        const uint64_t back = edges[i]<<32|edges[i]>>32;
        if (!bsearch(&back,edges,count,sizeof(*edges),compare_edges)) return false;
    }
    return true;
}

void argand_hull_measure_tetra(ArgandHullMeasure *measure, ArgandVec3 base, ArgandVec3 a, ArgandVec3 b, ArgandVec3 c)
{
    ArgandSpatialExact ab[3], ac[3], ad[3], cross[3], volume;
    argand_exact_displacement(a,base,ab);
    argand_exact_displacement(b,base,ac);
    argand_exact_displacement(c,base,ad);
    argand_exact_cross(ac,ad,cross);
    argand_exact_dot(ab,cross,&volume);
    if (!volume.count) return;
    argand_simulation_accumulate(&measure->six_volume,&volume);
    const double points[3][4] = {{base.x,a.x,b.x,c.x},{base.y,a.y,b.y,c.y},{base.z,a.z,b.z,c.z}};
    for (unsigned i=0;i<3;++i) {
        ArgandSpatialExact sum, coordinate, moment;
        argand_spatial_exact_number(&sum,points[i][0],0);
        for (unsigned j=1;j<4;++j) {
            argand_spatial_exact_number(&coordinate,points[i][j],0);
            argand_simulation_accumulate(&sum,&coordinate);
        }
        argand_spatial_exact_multiply(&moment,&sum,&volume);
        argand_simulation_accumulate(&measure->moment[i],&moment);
    }
}

static double centering_axis(double min, double max)
{
    /* Use only shifts whose subtraction is exact throughout the interval. */
    if (min>0 && max<=2*min) return min;
    if (max<0 && min>=2*max) return max;
    return 0;
}

static ArgandResult measure_geometry(const ArgandHullGeometry *mesh, const HullScratch *scratch,
                                     ArgandHullMeasure *measure, ArgandVec3 *origin)
{
    ArgandVec3 min = mesh->vertices[0], max = min;
    for (size_t i=0;i<mesh->vertex_count;++i) {
        const ArgandVec3 a = mesh->vertices[i];
        if (!argand_simulation_vector(a)) return ARGAND_RESULT_INVALID_ARGUMENT;
        min = (ArgandVec3){fmin(min.x,a.x),fmin(min.y,a.y),fmin(min.z,a.z)};
        max = (ArgandVec3){fmax(max.x,a.x),fmax(max.y,a.y),fmax(max.z,a.z)};
        for (size_t j=0;j<i;++j) {
            const ArgandVec3 b = mesh->vertices[j];
            if (a.x==b.x && a.y==b.y && a.z==b.z) return ARGAND_RESULT_INVALID_ARGUMENT;
        }
    }
    if (!closed_boundary(mesh,scratch)) return ARGAND_RESULT_INVALID_ARGUMENT;
    for (size_t i=0;i<mesh->triangle_count;++i) {
        if (!supporting_face(mesh,i,scratch->flags)) return ARGAND_RESULT_INVALID_ARGUMENT;
        const uint32_t *v = mesh->triangles[i].indices;
        argand_hull_measure_tetra(measure,mesh->vertices[0],mesh->vertices[v[0]],
                                  mesh->vertices[v[1]],mesh->vertices[v[2]]);
    }
    *origin = (ArgandVec3){centering_axis(min.x,max.x),centering_axis(min.y,max.y),centering_axis(min.z,max.z)};
    return argand_spatial_exact_sign(&measure->six_volume)>0 ? ARGAND_RESULT_OK : ARGAND_RESULT_INVALID_ARGUMENT;
}

ArgandResult argand_hull_create(const ArgandAllocator *allocator, const ArgandHullGeometry *geometry, ArgandHull **out)
{
    ArgandAllocator resolved;
    if (!geometry || !out || !geometry->vertices || !geometry->triangles ||
        !argand_allocator_get(allocator,&resolved)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const size_t vertices = geometry->vertex_count, triangles = geometry->triangle_count;
    if (vertices>(geometry->max_vertices ? geometry->max_vertices : ARGAND_HULL_MAX_VERTICES) ||
        triangles>(geometry->max_triangles ? geometry->max_triangles : ARGAND_HULL_MAX_TRIANGLES))
        return ARGAND_RESULT_OUT_OF_RANGE;
    if (vertices<4 || triangles<4) return ARGAND_RESULT_INVALID_ARGUMENT;

    /* A closed boundary has an even number of triangles, and a convex one half as many vertices and two more.
     * Refusing far more of them here bounds the sizes below. */
    if (vertices>triangles+2 || triangles%2) return ARGAND_RESULT_INVALID_ARGUMENT;
    const size_t each = sizeof(ArgandVec3)+sizeof(ArgandHullTriangle)+3*sizeof(uint64_t)+sizeof(bool);
    if (triangles>(SIZE_MAX-sizeof(ArgandHull))/each-2) return ARGAND_RESULT_ALLOCATION_FAILED;
    uint64_t stock_edges[3*ARGAND_HULL_MAX_TRIANGLES];
    bool stock_flags[ARGAND_HULL_MAX_VERTICES];
    HullScratch scratch = {stock_flags,stock_edges};
    const bool large = vertices>ARGAND_HULL_MAX_VERTICES || triangles>ARGAND_HULL_MAX_TRIANGLES;
    const size_t scratch_bytes = 3*triangles*sizeof(uint64_t)+vertices*sizeof(bool);
    if (large) {
        scratch.edges = argand_allocate(&resolved,scratch_bytes,ARGAND_ALIGNMENT(uint64_t));
        if (!scratch.edges) return ARGAND_RESULT_ALLOCATION_FAILED;
        scratch.flags = (bool *)(scratch.edges+3*triangles);
    }
    fenv_t saved;
    ArgandResult status = argand_begin_standard_fp(&saved) ? ARGAND_RESULT_OK : ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    ArgandHullMeasure measure = {0};
    ArgandVec3 origin = {0};
    double volume = 0;
    if (status == ARGAND_RESULT_OK) {
        status = measure_geometry(geometry,&scratch,&measure,&origin);
        if (status == ARGAND_RESULT_OK) {
            ArgandSpatialExact six;
            argand_spatial_exact_number(&six,6,0);
            volume = argand_spatial_exact_quotient(&measure.six_volume,&six);
            if (!volume) status = ARGAND_RESULT_OUT_OF_RANGE;
        }
        status = argand_simulation_finish(&saved,status);
    }
    if (large) argand_release(&resolved,scratch.edges,scratch_bytes,ARGAND_ALIGNMENT(uint64_t));
    if (status != ARGAND_RESULT_OK) return status;

    const size_t bytes = sizeof(ArgandHull)+vertices*sizeof(ArgandVec3)+triangles*sizeof(ArgandHullTriangle);
    ArgandHull *hull = argand_allocate(&resolved,bytes,ARGAND_ALIGNMENT(ArgandHull));
    if (!hull) return ARGAND_RESULT_ALLOCATION_FAILED;
    hull->allocator = resolved;
    hull->bytes = bytes;
    hull->vertex_count = vertices;
    hull->triangle_count = triangles;
    hull->vertices = (ArgandVec3 *)(hull+1);
    hull->triangles = (ArgandHullTriangle *)(hull->vertices+vertices);
    hull->volume = volume;
    hull->origin = origin;
    argand_spatial_exact_copy(&hull->six_volume,&measure.six_volume);
    memcpy(hull->triangles,geometry->triangles,triangles*sizeof(hull->triangles[0]));
    status = ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    if (argand_begin_standard_fp(&saved)) {
        for (size_t i=0;i<vertices;++i) {
            const ArgandVec3 p = geometry->vertices[i];
            hull->vertices[i] = (ArgandVec3){p.x-origin.x,p.y-origin.y,p.z-origin.z};
        }
        status = argand_simulation_finish(&saved,ARGAND_RESULT_OK);
    }
    if (status != ARGAND_RESULT_OK) {
        argand_hull_destroy(hull);
        return status;
    }
    *out = hull;
    return ARGAND_RESULT_OK;
}

void argand_hull_destroy(ArgandHull *hull)
{
    if (!hull) return;
    const ArgandAllocator allocator = hull->allocator;
    argand_release(&allocator,hull,hull->bytes,ARGAND_ALIGNMENT(ArgandHull));
}

bool argand_simulation_valid_body(const ArgandFloatingBody *body)
{
    const ArgandVec3 inertia = body->principal_inertia;
    return argand_simulation_vector(body->position) && argand_simulation_vector(body->rotation_axis) &&
        argand_simulation_bounded(body->rotation_radians) && body->mass>0 && body->mass<=1e6 &&
        inertia.x>0 && inertia.x<=1e24 && inertia.y>0 && inertia.y<=1e24 &&
        inertia.z>0 && inertia.z<=1e24 && argand_simulation_vector(body->linear_velocity) &&
        argand_simulation_vector(body->angular_velocity) &&
        (body->rotation_radians==0 || body->rotation_axis.x!=0 || body->rotation_axis.y!=0 ||
         body->rotation_axis.z!=0);
}

ArgandResult argand_hull_body_transform(const ArgandFloatingBody *body, ArgandSpatialTransform *out)
{
    if (!argand_simulation_valid_body(body)) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandSpatialTransformOptions options = argand_spatial_transform_options_default();
    options.translation = body->position;
    options.rotation_axis = body->rotation_axis;
    options.rotation_radians = body->rotation_radians;
    return argand_spatial_transform_create(&options,out);
}

ArgandResult argand_floating_body_transform(const ArgandFloatingBody *body, ArgandSpatialTransform *out)
{
    if (!body || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    fenv_t saved;
    if (!argand_begin_standard_fp(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    ArgandSpatialTransform result;
    ArgandResult status = argand_hull_body_transform(body,&result);
    status = argand_simulation_finish(&saved,status);
    if (status == ARGAND_RESULT_OK) *out = result;
    return status;
}

ArgandResult argand_hull_buoyancy(const ArgandHullImmersion *immersion, const ArgandFloatingBody *body,
                                  double density, double gravity, ArgandBuoyancy *out)
{
    if (!immersion || !body || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    fenv_t saved;
    if (!argand_begin_standard_fp(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    const ArgandVec3 arm = immersion->center_offset;
    if (!argand_simulation_valid_body(body) || !(density>=0 && density<=1e6) || !(gravity>=0 && gravity<=1e6) ||
        !(immersion->full_volume>0 && immersion->full_volume<=8e18) ||
        !(immersion->displaced_volume>=0 && immersion->displaced_volume<=immersion->full_volume) ||
        !argand_spatial_finite_vec(immersion->center) || !argand_spatial_finite_vec(arm) ||
        fabs(arm.x)>2e6 || fabs(arm.y)>2e6 || fabs(arm.z)>2e6)
        return argand_simulation_finish(&saved,ARGAND_RESULT_INVALID_ARGUMENT);

    ArgandSpatialExact weighted, g, lift, weight, net, one;
    argand_simulation_product(&weighted,density,immersion->displaced_volume);
    argand_spatial_exact_number(&g,gravity,0);
    argand_spatial_exact_multiply(&lift,&weighted,&g);
    argand_simulation_product(&weight,-body->mass,gravity);
    argand_spatial_exact_add(&net,&lift,&weight);
    argand_spatial_exact_number(&one,1,0);

    ArgandSpatialExact lever, torque_x, torque_z;
    argand_spatial_exact_number(&lever,-arm.z,0);
    argand_spatial_exact_multiply(&torque_x,&lever,&lift);
    argand_spatial_exact_number(&lever,arm.x,0);
    argand_spatial_exact_multiply(&torque_z,&lever,&lift);
    const ArgandBuoyancy result = {
        .lift={0,argand_spatial_exact_quotient(&lift,&one),0},
        .weight={0,argand_spatial_exact_quotient(&weight,&one),0},
        .force={0,argand_spatial_exact_quotient(&net,&one),0},
        .torque={argand_spatial_exact_quotient(&torque_x,&one),0,argand_spatial_exact_quotient(&torque_z,&one)}
    };
    const ArgandResult status = argand_simulation_finish(&saved,ARGAND_RESULT_OK);
    if (status == ARGAND_RESULT_OK) *out = result;
    return status;
}
