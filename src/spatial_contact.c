#include "spatial_projection_internal.h"
#include "spatial_geometry_internal.h"
#include <argand/spatial_surface.h>
#include "argand_math.h"

typedef struct ContactGeometry {
    ArgandSpatialFraction time;
    ArgandSpatialWeights weights;
    ArgandSpatialExact normal[3], scale;
} ContactGeometry;

static unsigned dominant_axis(const ArgandSpatialExact vector[3], ArgandSpatialExact *scale)
{
    unsigned axis = 3;
    argand_spatial_exact_number(scale,0,0);
    for (unsigned i = 0; i < 3; ++i) {
        ArgandSpatialExact size;
        argand_spatial_exact_copy(&size,&vector[i]);
        size.negative = false;
        if (argand_spatial_exact_compare(&size,scale) > 0) {
            argand_spatial_exact_copy(scale,&size);
            axis = i;
        }
    }
    return axis;
}

static void endpoint_weights(const ArgandSpatialExact ab[3], const ArgandSpatialExact ac[3],
                             const ArgandSpatialExact displacement[3], const ArgandSpatialExact *area,
                             unsigned axis, ArgandSpatialExact out[3])
{
    const unsigned x = (axis+1)%3, y = (axis+2)%3;
    argand_exact_determinant(&displacement[x],&displacement[y],&ac[x],&ac[y],&out[1]);
    argand_exact_determinant(&ab[x],&ab[y],&displacement[x],&displacement[y],&out[2]);
    ArgandSpatialExact sum;
    argand_spatial_exact_add(&sum,&out[1],&out[2]);
    argand_spatial_exact_subtract(&out[0],area,&sum);
    if (area->negative)
        for (unsigned i = 0; i < 3; ++i) argand_spatial_exact_negate(&out[i]);
}

static bool contact_time(const ArgandSpatialExact *first_plane, const ArgandSpatialExact *last_plane,
                          const ArgandSpatialExact first[3], const ArgandSpatialExact last[3],
                          ArgandSpatialFraction *out)
{
    if (!first_plane->count && !last_plane->count) {
        ArgandSpatialFraction end;
        argand_spatial_fraction_set(out,0);
        argand_spatial_fraction_set(&end,1);
        for (unsigned i = 0; i < 3; ++i)
            if (!argand_spatial_clip_fraction(out,&end,&first[i],&last[i])) return false;
        return true;
    }
    if (argand_spatial_exact_sign(first_plane) == argand_spatial_exact_sign(last_plane)) return false;
    argand_spatial_exact_copy(&out->numerator,first_plane);
    out->numerator.negative = false;
    argand_spatial_exact_subtract(&out->divisor,first_plane,last_plane);
    out->divisor.negative = false;
    return true;
}

static void moving_endpoint(ArgandVec3 point, ArgandVec3 origin, ArgandVec3 movement, ArgandSpatialExact out[3])
{
    ArgandSpatialExact relative[3];
    argand_exact_displacement(point,origin,relative);
    const double values[] = {movement.x,movement.y,movement.z};
    for (unsigned i = 0; i < 3; ++i) {
        ArgandSpatialExact offset;
        argand_spatial_exact_number(&offset,values[i],0);
        argand_spatial_exact_subtract(&out[i],&relative[i],&offset);
    }
}

static bool triangle_contact(ArgandVec3 first, ArgandVec3 last, const ArgandSpatialSweepTriangle *triangle,
                              ContactGeometry *out)
{
    const ArgandVec3 a = triangle->initial[0];
    ArgandSpatialExact ab[3], ac[3];
    argand_exact_displacement(triangle->initial[1],a,ab);
    argand_exact_displacement(triangle->initial[2],a,ac);
    argand_exact_cross(ab,ac,out->normal);
    const unsigned axis = dominant_axis(out->normal,&out->scale);
    if (axis == 3) return false;

    ArgandSpatialExact start[3], end[3], first_plane, last_plane;
    argand_exact_displacement(first,a,start);
    moving_endpoint(last,a,triangle->displacement,end);
    argand_exact_dot(out->normal,start,&first_plane);
    argand_exact_dot(out->normal,end,&last_plane);
    const ArgandSpatialExact *area = &out->normal[axis];
    ArgandSpatialExact first_weights[3], last_weights[3];
    endpoint_weights(ab,ac,start,area,axis,first_weights);
    endpoint_weights(ab,ac,end,area,axis,last_weights);
    if (!contact_time(&first_plane,&last_plane,first_weights,last_weights,&out->time)) return false;

    argand_spatial_exact_multiply(&out->weights.divisor,&out->scale,&out->time.divisor);
    for (unsigned i = 0; i < 3; ++i) {
        argand_exact_mix(&first_weights[i],&last_weights[i],&out->time,&out->weights.value[i]);
        if (out->weights.value[i].negative) return false;
    }
    return true;
}

static double trajectory_coordinate(double first, double last, const ArgandSpatialFraction *time)
{
    ArgandSpatialExact a, b, blended;
    argand_spatial_exact_number(&a,first,0);
    argand_spatial_exact_number(&b,last,0);
    argand_exact_mix(&a,&b,time,&blended);
    return argand_spatial_exact_quotient(&blended,&time->divisor);
}

static ArgandSpatialContact contact_value(ArgandVec3 first, ArgandVec3 last, const ArgandSpatialSweepTriangle *triangle,
                                          size_t index, const ContactGeometry *geometry)
{
    const ArgandSpatialFraction *time = &geometry->time;
    double components[3];
    for (unsigned i = 0; i < 3; ++i)
        components[i] = argand_spatial_exact_quotient(&geometry->normal[i],&geometry->scale);
    const double length = argand_hypot(argand_hypot(components[0],components[1]),components[2]);
    return (ArgandSpatialContact){
        .object_id=triangle->object_id, .primitive_id=triangle->primitive_id, .triangle_index=index,
        .fraction=argand_spatial_exact_quotient(&time->numerator,&time->divisor),
        .position={trajectory_coordinate(first.x,last.x,time),trajectory_coordinate(first.y,last.y,time),
                   trajectory_coordinate(first.z,last.z,time)},
        .weights=argand_spatial_weights_value(&geometry->weights),
        .normal={components[0]/length,components[1]/length,components[2]/length}
    };
}

static bool valid_triangles(const ArgandSpatialSweepTriangle *triangles, size_t count)
{
    for (size_t i = 0; i < count; ++i) {
        if (!argand_spatial_finite_vec(triangles[i].displacement)) return false;
        for (unsigned j = 0; j < 3; ++j)
            if (!argand_spatial_finite_vec(triangles[i].initial[j])) return false;
    }
    return true;
}

ArgandResult argand_spatial_sweep_point(ArgandVec3 first, ArgandVec3 last, const ArgandSpatialSweepTriangle *triangles,
                                        size_t count, bool *found, ArgandSpatialContact *out)
{
    if ((count && !triangles) || !found || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (count > SIZE_MAX/sizeof(triangles[0])) return ARGAND_RESULT_OUT_OF_RANGE;
    fenv_t saved;
    if (!argand_begin_standard_fp(&saved)) return ARGAND_RESULT_OUT_OF_RANGE;
    if (!argand_spatial_finite_vec(first) || !argand_spatial_finite_vec(last) || !valid_triangles(triangles,count))
        return argand_spatial_end_projection(&saved,ARGAND_RESULT_INVALID_ARGUMENT);

    ArgandSpatialFraction best;
    ArgandSpatialContact result;
    bool hit = false;
    for (size_t i = 0; i < count; ++i) {
        ContactGeometry geometry;
        if (!triangle_contact(first,last,&triangles[i],&geometry)) continue;
        if (hit && argand_spatial_fraction_order(&geometry.time,&best) >= 0) continue;
        argand_spatial_fraction_copy(&best,&geometry.time);
        result = contact_value(first,last,&triangles[i],i,&geometry);
        hit = true;
    }
    if (!argand_finish_standard_fp(&saved)) return ARGAND_RESULT_OUT_OF_RANGE;
    *found = hit;
    if (hit) *out = result;
    return ARGAND_RESULT_OK;
}
