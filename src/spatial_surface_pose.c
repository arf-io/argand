#include "spatial_projection_internal.h"
#include "spatial_geometry_internal.h"
#include "spatial_norm_internal.h"
#include <argand/spatial_surface.h>

static bool motion_finite(const ArgandSpatialSurfaceMotion *motion, double seconds)
{
    return argand_spatial_finite_vec(motion->pivot) && argand_spatial_finite_vec(motion->linear_velocity) &&
        argand_spatial_finite_vec(motion->angular_velocity) && isfinite(seconds);
}

static ArgandResult motion_rotation(const ArgandSpatialSurfaceMotion *motion, double seconds, ArgandSpatialTransform *out)
{
    const ArgandVec3 omega = motion->angular_velocity;
    const double rates[3] = {omega.x,omega.y,omega.z};
    ArgandScaledSum swept[3] = {0};
    const ArgandScaledTerm time = argand_scaled_term(seconds,0);
    for (unsigned i = 0; i < 3; ++i)
        argand_scaled_add_product(&swept[i],argand_scaled_term(rates[i],0),time);
    const ArgandScaledSum squared = argand_spatial_norm_squared(swept);
    const double angle = argand_spatial_round_length(&squared,0);
    if (!isfinite(angle)) return ARGAND_RESULT_OUT_OF_RANGE;
    ArgandSpatialTransformOptions options = argand_spatial_transform_options_default();
    options.rotation_axis = omega;
    options.rotation_radians = copysign(angle,seconds);
    return argand_spatial_transform_create(&options,out);
}

static void exact_vec(ArgandVec3 point, ArgandSpatialExact out[3])
{
    argand_spatial_exact_number(&out[0],point.x,0);
    argand_spatial_exact_number(&out[1],point.y,0);
    argand_spatial_exact_number(&out[2],point.z,0);
}

static ArgandVec3 position_at(const ArgandSpatialSurfaceMotion *motion, const ArgandSpatialTransform *rotation,
                              double seconds, ArgandVec3 initial, ArgandSpatialExact rotated[3])
{
    const ArgandVec3 pivot = motion->pivot, linear = motion->linear_velocity;
    const double origins[] = {pivot.x,pivot.y,pivot.z}, rates[] = {linear.x,linear.y,linear.z};
    ArgandSpatialExact relative[3], time, one;
    argand_exact_displacement(initial,pivot,relative);
    argand_spatial_exact_number(&time,seconds,0);
    argand_spatial_exact_number(&one,1,0);
    double position[3];
    for (unsigned i = 0; i < 3; ++i) {
        const double *row = rotation->linear[i];
        ArgandSpatialExact coefficients[3], rate, offset, origin, moved, result;
        exact_vec((ArgandVec3){row[0],row[1],row[2]},coefficients);
        argand_exact_dot(coefficients,relative,&rotated[i]);
        argand_spatial_exact_number(&rate,rates[i],0);
        argand_spatial_exact_multiply(&offset,&rate,&time);
        argand_spatial_exact_number(&origin,origins[i],0);
        argand_spatial_exact_add(&moved,&origin,&offset);
        argand_spatial_exact_add(&result,&moved,&rotated[i]);
        position[i] = argand_spatial_exact_quotient(&result,&one);
    }
    return (ArgandVec3){position[0],position[1],position[2]};
}

static ArgandVec3 velocity_at(const ArgandSpatialSurfaceMotion *motion, const ArgandSpatialExact rotated[3])
{
    ArgandSpatialExact omega[3], linear[3], tangent[3], one;
    exact_vec(motion->angular_velocity,omega);
    exact_vec(motion->linear_velocity,linear);
    argand_exact_cross(omega,rotated,tangent);
    argand_spatial_exact_number(&one,1,0);
    double velocity[3];
    for (unsigned i = 0; i < 3; ++i) {
        ArgandSpatialExact sum;
        argand_spatial_exact_add(&sum,&linear[i],&tangent[i]);
        velocity[i] = argand_spatial_exact_quotient(&sum,&one);
    }
    return (ArgandVec3){velocity[0],velocity[1],velocity[2]};
}

ArgandResult argand_spatial_surface_pose(const ArgandSpatialSurfaceMotion *motion, double seconds,
                                         ArgandSpatialTransform *out)
{
    if (!motion || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    fenv_t saved;
    if (!argand_begin_standard_fp(&saved)) return ARGAND_RESULT_OUT_OF_RANGE;
    if (!motion_finite(motion,seconds)) return argand_spatial_end_projection(&saved,ARGAND_RESULT_INVALID_ARGUMENT);
    ArgandSpatialTransform value;
    ArgandResult status = motion_rotation(motion,seconds,&value);
    if (status == ARGAND_RESULT_OK) {
        ArgandSpatialExact rotated[3];
        value.translation = position_at(motion,&value,seconds,(ArgandVec3){0},rotated);
        if (!argand_spatial_finite_vec(value.translation)) status = ARGAND_RESULT_OUT_OF_RANGE;
    }
    status = argand_spatial_end_projection(&saved,status);
    if (status == ARGAND_RESULT_OK) *out = value;
    return status;
}

ArgandResult argand_spatial_surface_sample(const ArgandSpatialSurfaceMotion *motion, double seconds,
                                           ArgandVec3 initial_point, ArgandSpatialSurfaceSample *out)
{
    if (!motion || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    fenv_t saved;
    if (!argand_begin_standard_fp(&saved)) return ARGAND_RESULT_OUT_OF_RANGE;
    if (!motion_finite(motion,seconds) || !argand_spatial_finite_vec(initial_point))
        return argand_spatial_end_projection(&saved,ARGAND_RESULT_INVALID_ARGUMENT);
    ArgandSpatialTransform rotation;
    ArgandSpatialSurfaceSample value;
    ArgandResult status = motion_rotation(motion,seconds,&rotation);
    if (status == ARGAND_RESULT_OK) {
        ArgandSpatialExact rotated[3];
        value.position = position_at(motion,&rotation,seconds,initial_point,rotated);
        value.velocity = velocity_at(motion,rotated);
        if (!argand_spatial_finite_vec(value.position) || !argand_spatial_finite_vec(value.velocity))
            status = ARGAND_RESULT_OUT_OF_RANGE;
    }
    status = argand_spatial_end_projection(&saved,status);
    if (status == ARGAND_RESULT_OK) *out = value;
    return status;
}
