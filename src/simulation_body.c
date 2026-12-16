#include "simulation_internal.h"
#include "spatial_geometry_internal.h"
#include "simulation_wide_internal.h"
#include <float.h>
#include "argand_math.h"

#define BODY_LOAD_LIMIT 1e38
#define BODY_TURN_LIMIT .25
#define BODY_TINY_ROTATION (2*DBL_MIN)
#define BODY_TINY_COMPOSITION 0x1p-1000
#define BODY_PI 0x1.921fb54442d18p+1

/* Twice the quaternion vector permits a subnormal axis-angle magnitude. */
typedef struct BodyRotation { double scalar; ArgandSpatialExact twice_vector[3]; } BodyRotation;
typedef struct RotationVector { ArgandVec3 axis; double magnitude; } RotationVector;
typedef struct StartingRotation { ArgandVec3 axis; double angle; ArgandSpatialExact reduced_angle; } StartingRotation;

static bool valid_load(ArgandVec3 load)
{
    return fabs(load.x)<=BODY_LOAD_LIMIT && fabs(load.y)<=BODY_LOAD_LIMIT && fabs(load.z)<=BODY_LOAD_LIMIT;
}

static bool bounded_quotient(const ArgandSpatialExact *numerator, const ArgandSpatialExact *denominator, double *out)
{
    ArgandSpatialExact magnitude;
    argand_spatial_exact_copy(&magnitude,numerator);
    magnitude.negative = false;
    if (argand_spatial_exact_compare_scaled(&magnitude,denominator,ARGAND_SIMULATION_COORDINATE_LIMIT)>0)
        return false;
    *out = argand_spatial_exact_quotient(numerator,denominator);
    return true;
}

static bool move_body(const ArgandFloatingBody *body, ArgandVec3 force, double elapsed, ArgandFloatingBody *result)
{
    ArgandSpatialExact time, velocity_unit, twice_micros, position_unit, two;
    argand_spatial_exact_number(&time,elapsed,0);
    argand_spatial_exact_number(&two,2,0);
    argand_simulation_product(&velocity_unit,body->mass,1000000);
    argand_spatial_exact_number(&twice_micros,2000000,0);
    argand_spatial_exact_multiply(&position_unit,&velocity_unit,&twice_micros);
    const double p[3] = {body->position.x,body->position.y,body->position.z};
    const double v[3] = {body->linear_velocity.x,body->linear_velocity.y,body->linear_velocity.z};
    const double f[3] = {force.x,force.y,force.z};
    double position[3], velocity[3];
    for (unsigned i=0;i<3;++i) {
        ArgandSpatialExact value, old_velocity, impulse, new_velocity;
        argand_spatial_exact_number(&value,v[i],0);
        argand_spatial_exact_multiply(&old_velocity,&value,&velocity_unit);
        argand_simulation_product(&impulse,f[i],elapsed);
        argand_spatial_exact_add(&new_velocity,&old_velocity,&impulse);
        if (!bounded_quotient(&new_velocity,&velocity_unit,&velocity[i])) return false;

        ArgandSpatialExact displacement, average, travel, old_position, new_position;
        argand_spatial_exact_multiply(&displacement,&old_velocity,&two);
        argand_spatial_exact_add(&average,&displacement,&impulse);
        argand_spatial_exact_multiply(&travel,&average,&time);
        argand_spatial_exact_number(&value,p[i],0);
        argand_spatial_exact_multiply(&old_position,&value,&position_unit);
        argand_spatial_exact_add(&new_position,&old_position,&travel);
        if (!bounded_quotient(&new_position,&position_unit,&position[i])) return false;
    }
    result->position = (ArgandVec3){position[0],position[1],position[2]};
    result->linear_velocity = (ArgandVec3){velocity[0],velocity[1],velocity[2]};
    return true;
}

static void rotate_transposed(const ArgandSpatialTransform *pose, ArgandVec3 value, ArgandSpatialExact out[3])
{
    ArgandSpatialExact vector[3];
    argand_simulation_exact_vec(value,vector);
    for (unsigned i=0;i<3;++i) {
        ArgandSpatialExact column[3];
        argand_simulation_exact_vec((ArgandVec3){pose->linear[0][i],pose->linear[1][i],pose->linear[2][i]},column);
        argand_exact_dot(column,vector,&out[i]);
    }
}

static ARGAND_SIMULATION_NOINLINE ArgandResult angular_acceleration(const ArgandFloatingBody *body, ArgandVec3 torque,
                                      ArgandSpatialExact out[3], ArgandSpatialExact *unit)
{
    const ArgandVec3 inertia = body->principal_inertia;
    if (inertia.x==inertia.y && inertia.x==inertia.z) {
        argand_simulation_exact_vec(torque,out);
        argand_spatial_exact_number(unit,inertia.x,0);
        return ARGAND_RESULT_OK;
    }
    ArgandSpatialTransform pose;
    const ArgandResult status = argand_floating_body_transform(body,&pose);
    if (status!=ARGAND_RESULT_OK) return status;
    ArgandSpatialExact moments[3], omega[3], applied[3], alpha[3];
    argand_simulation_exact_vec(inertia,moments);
    rotate_transposed(&pose,body->angular_velocity,omega);
    rotate_transposed(&pose,torque,applied);

    ArgandSpatialExact pair;
    argand_spatial_exact_multiply(&pair,&moments[0],&moments[1]);
    argand_spatial_exact_multiply(unit,&pair,&moments[2]);
    for (unsigned i=0;i<3;++i) {
        const unsigned j = (i+1)%3, k = (i+2)%3;
        ArgandSpatialExact difference, speed, gyro, net;
        argand_spatial_exact_subtract(&difference,&moments[k],&moments[j]);
        argand_spatial_exact_multiply(&speed,&omega[j],&omega[k]);
        argand_spatial_exact_multiply(&gyro,&difference,&speed);
        argand_spatial_exact_subtract(&net,&applied[i],&gyro);
        argand_spatial_exact_multiply(&pair,&moments[j],&moments[k]);
        argand_spatial_exact_multiply(&alpha[i],&net,&pair);
    }
    for (unsigned i=0;i<3;++i) {
        const double *r = pose.linear[i];
        ArgandSpatialExact row[3];
        argand_simulation_exact_vec((ArgandVec3){r[0],r[1],r[2]},row);
        argand_exact_dot(row,alpha,&out[i]);
    }
    return ARGAND_RESULT_OK;
}

static void body_quaternion(ArgandVec3 axis, double angle, BodyRotation *out)
{
    const bool tiny = fabs(angle)<BODY_TINY_ROTATION;
    const double sine = tiny ? angle : 2*argand_sin(.5*angle);
    out->scalar = tiny ? 1 : argand_cos(.5*angle);
    argand_simulation_product(&out->twice_vector[0],sine,axis.x);
    argand_simulation_product(&out->twice_vector[1],sine,axis.y);
    argand_simulation_product(&out->twice_vector[2],sine,axis.z);
}

static ARGAND_SIMULATION_NOINLINE void compose_rotation(const BodyRotation *outer, const ArgandSpatialExact *outer_unit,
                             const BodyRotation *inner, BodyRotation *out)
{
    /* The vector for the outer rotation has a common denominator.
     * Carry it through composition so cancellation can resolve a midpoint. */
    const ArgandSpatialExact *a = outer->twice_vector, *b = inner->twice_vector;
    ArgandSpatialExact cross[3], dot, half, quarter, scalar, wa, wb;
    argand_exact_cross(a,b,cross);
    argand_exact_dot(a,b,&dot);
    argand_spatial_exact_number(&half,.5,0);
    argand_spatial_exact_number(&quarter,.25,0);
    argand_spatial_exact_number(&scalar,outer->scalar,0);
    argand_spatial_exact_multiply(&wa,&scalar,outer_unit);
    argand_spatial_exact_number(&wb,inner->scalar,0);

    ArgandSpatialExact product, weighted;
    argand_spatial_exact_multiply(&product,&wa,&wb);
    argand_spatial_exact_multiply(&weighted,&dot,&quarter);
    argand_spatial_exact_subtract(&scalar,&product,&weighted);
    out->scalar = argand_spatial_exact_quotient(&scalar,outer_unit);
    for (unsigned i=0;i<3;++i) {
        ArgandSpatialExact first, second;
        argand_spatial_exact_multiply(&first,&wa,&b[i]);
        argand_spatial_exact_multiply(&second,&wb,&a[i]);
        argand_spatial_exact_add(&out->twice_vector[i],&first,&second);
        argand_spatial_exact_multiply(&weighted,&cross[i],&half);
        argand_simulation_accumulate(&out->twice_vector[i],&weighted);
    }
}

static ARGAND_SIMULATION_NOINLINE ArgandResult rotation_vector(const ArgandSpatialExact n[3], const ArgandSpatialExact *unit, RotationVector *out)
{
    bool nonzero = false;
    int highest = 0;
    for (unsigned i=0;i<3;++i) {
        if (!n[i].count) continue;
        const int end = n[i].offset+(int)n[i].count;
        if (!nonzero || end>highest) highest = end;
        nonzero = true;
    }
    *out = (RotationVector){0};
    if (!nonzero) return ARGAND_RESULT_OK;
    const int shift = highest-unit->offset-(int)unit->count;
    double component[3];
    for (unsigned i=0;i<3;++i) {
        ArgandSpatialExact scaled;
        argand_spatial_exact_copy(&scaled,&n[i]);
        scaled.offset -= shift;
        component[i] = argand_spatial_exact_quotient(&scaled,unit);
    }
    const ArgandVec3 scaled = {component[0],component[1],component[2]};
    const double length = argand_hypot(argand_hypot(component[0],component[1]),component[2]);
    out->magnitude = argand_simulation_round_norm(n,unit,scalbn(length,32*shift));
    return argand_spatial_vec_normalize(scaled,&out->axis);
}

static ARGAND_SIMULATION_NOINLINE void starting_rotation(const ArgandFloatingBody *body, StartingRotation *out)
{
    out->axis = body->rotation_axis;
    out->angle = body->rotation_radians;
    argand_spatial_exact_number(&out->reduced_angle,out->angle,0);
    const double turns = nearbyint(out->angle/(2*BODY_PI));
    if (!turns) return;

    /* The first 384 fractional bits of 2*pi, low word first. Subtract
     * whole turns before rounding the small remainder to binary64. */
    static const ArgandSpatialExact period = {
        .limbs = {0x69d218d9,0x7ca8cd9e,0x71a026ef,0x8a5043cc,0xd89cd912,0x105df531,
                  0x533e63a0,0x48127044,0x06e0e689,0x2633145c,0x0b4611a6,0x487ed511,6},
        .offset = -12, .count = 13
    };
    ArgandSpatialExact count, whole, angle, one;
    argand_spatial_exact_number(&count,turns,0);
    argand_spatial_exact_multiply(&whole,&period,&count);
    argand_spatial_exact_copy(&angle,&out->reduced_angle);
    argand_spatial_exact_subtract(&out->reduced_angle,&angle,&whole);
    argand_spatial_exact_number(&one,1,0);
    out->angle = argand_spatial_exact_quotient(&out->reduced_angle,&one);
}

static ARGAND_SIMULATION_NOINLINE ArgandResult compose_tiny_rotation(const ArgandSpatialExact turn[3], const ArgandSpatialExact *unit,
                                      const StartingRotation *initial, ArgandFloatingBody *result)
{
    ArgandSpatialExact vector[3];
    argand_simulation_tiny_vector(turn,initial->axis,initial->angle,unit,vector);
    RotationVector direction;
    const ArgandResult status = rotation_vector(vector,unit,&direction);
    if (status!=ARGAND_RESULT_OK) return status;
    result->rotation_radians = argand_simulation_round_tiny_angle(turn,initial->axis,initial->angle,
                                                             unit,direction.magnitude);
    result->rotation_axis = result->rotation_radians ? direction.axis : (ArgandVec3){0,1,0};
    return ARGAND_RESULT_OK;
}

static ARGAND_SIMULATION_NOINLINE bool compose_parallel_rotation(const StartingRotation *initial, const ArgandSpatialExact n[3],
                                      const ArgandSpatialExact *unit, RotationVector motion, ArgandFloatingBody *result)
{
    const double angle = fabs(initial->angle);
    if (angle>BODY_PI-BODY_TURN_LIMIT) return false;
    ArgandSpatialExact axis[3], cross[3], dot;
    argand_simulation_exact_vec(initial->axis,axis);
    argand_exact_cross(n,axis,cross);
    if (cross[0].count || cross[1].count || cross[2].count) return false;
    argand_exact_dot(n,axis,&dot);
    const bool opposite = initial->reduced_angle.negative!=dot.negative;
    bool reversed;
    const double magnitude = argand_simulation_round_parallel_angle(n,unit,&initial->reduced_angle,
                                                               angle+motion.magnitude,opposite,&reversed);
    result->rotation_radians = magnitude;
    const double sign = reversed ? -1 : 1;
    result->rotation_axis = magnitude ? (ArgandVec3){sign*motion.axis.x,sign*motion.axis.y,sign*motion.axis.z} :
                                        (ArgandVec3){0,1,0};
    return true;
}

static void scaled_quotient(ArgandSpatialExact *out, const ArgandSpatialExact *n, const ArgandSpatialExact *d)
{
    ArgandSpatialExact scaled;
    argand_spatial_exact_copy(&scaled,n);
    const int shift = n->offset+(int)n->count-d->offset-(int)d->count;
    scaled.offset -= shift;
    argand_spatial_exact_number(out,argand_spatial_exact_quotient(&scaled,d),32*shift);
}

static ARGAND_SIMULATION_NOINLINE void compose_near_opposite(const StartingRotation *start, const ArgandSpatialExact n[3],
                                  const ArgandSpatialExact *unit, RotationVector motion,
                                  double alignment, ArgandSpatialExact *residual, BodyRotation *out)
{
    const ArgandVec3 raw_axis = start->axis;
    const double scale = fmax(fabs(raw_axis.x),fmax(fabs(raw_axis.y),fabs(raw_axis.z)));
    const double length = argand_hypot(argand_hypot(raw_axis.x/scale,raw_axis.y/scale),raw_axis.z/scale);
    const double initial = fabs(start->angle);
    const double sine = argand_sin(.5*motion.magnitude), cosine = argand_cos(.5*motion.magnitude);
    const double old_sine = argand_sin(.5*initial), old_cosine = argand_cos(.5*initial);
    ArgandSpatialExact axis[3], direction[3], cross[3], sine_axis[3], tangent[3];
    argand_simulation_exact_vec(raw_axis,axis);
    argand_simulation_exact_vec(motion.axis,direction);
    argand_exact_cross(n,axis,cross);
    ArgandSpatialExact axis_scale, angle_unit, cross_unit, one;
    argand_simulation_product(&axis_scale,scale,length);
    argand_spatial_exact_number(&one,motion.magnitude,0);
    argand_spatial_exact_multiply(&angle_unit,unit,&one);
    argand_spatial_exact_multiply(&cross_unit,&angle_unit,&axis_scale);
    argand_spatial_exact_number(&one,1,0);
    double components[3];
    for (unsigned i=0;i<3;++i) {
        if (!cross[i].count) {
            argand_spatial_exact_number(&sine_axis[i],0,0);
        } else {
            cross[i].negative ^= !start->reduced_angle.negative;
            scaled_quotient(&sine_axis[i],&cross[i],&cross_unit);
        }
        components[i] = argand_spatial_exact_quotient(&sine_axis[i],&one);
    }
    argand_exact_cross(direction,sine_axis,tangent);
    const double arc = (components[0]*components[0]+components[1]*components[1]+components[2]*components[2])/(1+alignment);
    ArgandSpatialExact along, across, offset, twist;
    const double difference = argand_spatial_exact_quotient(residual,&one);
    if (fabs(difference)>=BODY_TINY_ROTATION)
        argand_spatial_exact_number(residual,2*argand_sin(.5*difference),0);
    /* If u and b are the nearly parallel motion and reversed body axes,
     * u-b = u×(u×b) + (|u×b|^2/(1+u·b))*u. This keeps the small change
     * from subtracting large quaternion components. */
    argand_spatial_exact_number(&across,2*cosine*old_sine,0);
    argand_spatial_exact_number(&twist,-2*sine*old_sine,0);
    argand_spatial_exact_number(&offset,arc,0);
    argand_spatial_exact_multiply(&along,&across,&offset);
    argand_simulation_accumulate(&along,residual);
    for (unsigned i=0;i<3;++i) {
        ArgandSpatialExact component;
        argand_spatial_exact_multiply(&out->twice_vector[i],&along,&direction[i]);
        argand_spatial_exact_multiply(&component,&across,&tangent[i]);
        argand_simulation_accumulate(&out->twice_vector[i],&component);
        argand_spatial_exact_multiply(&component,&twist,&sine_axis[i]);
        argand_simulation_accumulate(&out->twice_vector[i],&component);
    }
    out->scalar = cosine*old_cosine+sine*old_sine*alignment;
}

static ARGAND_SIMULATION_NOINLINE void compose_ordinary_rotation(
    const ArgandSpatialExact n[3], const ArgandSpatialExact *unit, RotationVector motion,
    ArgandVec3 axis, double angle, BodyRotation *combined)
{
    BodyRotation delta, initial;
    if (motion.magnitude<BODY_TINY_ROTATION) {
        /* At this scale halving the angle can already round. Use the
         * linear sine and unit cosine with the full increment. */
        delta.scalar = 1;
        for (unsigned i=0;i<3;++i) argand_spatial_exact_copy(&delta.twice_vector[i],&n[i]);
    } else body_quaternion(motion.axis,motion.magnitude,&delta);
    body_quaternion(axis,angle,&initial);
    compose_rotation(&delta,unit,&initial,combined);
}

static ARGAND_SIMULATION_NOINLINE ArgandResult compose_body_rotation(
    const StartingRotation *start_rotation, const ArgandSpatialExact n[3], const ArgandSpatialExact *unit,
    RotationVector motion, ArgandFloatingBody *result)
{
    ArgandVec3 axis;
    ArgandResult status = argand_spatial_vec_normalize(start_rotation->axis,&axis);
    if (status!=ARGAND_RESULT_OK) return status;
    const double start = fabs(start_rotation->angle);

    BodyRotation combined;
    ArgandSpatialExact one;
    argand_spatial_exact_number(&one,1,0);
    const ArgandSpatialExact *delta_unit = &one;
    const double sign = start_rotation->reduced_angle.negative ? 1 : -1;
    const double alignment = sign*(axis.x*motion.axis.x+axis.y*motion.axis.y+axis.z*motion.axis.z);
    if (motion.magnitude>=BODY_TINY_ROTATION && start>=BODY_TINY_ROTATION &&
        alignment>.5 && start>=.5*motion.magnitude && start<=2*motion.magnitude) {
        ArgandSpatialExact residual;
        argand_simulation_angle_residual(n,unit,&start_rotation->reduced_angle,start+motion.magnitude,&residual);
        compose_near_opposite(start_rotation,n,unit,motion,alignment,&residual,&combined);
    } else {
        if (motion.magnitude<BODY_TINY_ROTATION) delta_unit = unit;
        compose_ordinary_rotation(n,delta_unit,motion,axis,start_rotation->angle,&combined);
    }

    RotationVector rotation;
    status = rotation_vector(combined.twice_vector,delta_unit,&rotation);
    if (status!=ARGAND_RESULT_OK) return status;
    const double magnitude = rotation.magnitude;
    if (!magnitude) {
        result->rotation_axis = (ArgandVec3){0,1,0};
        result->rotation_radians = 0;
    } else {
        const double orientation = combined.scalar<0 ? -1 : 1;
        result->rotation_axis = (ArgandVec3){orientation*rotation.axis.x,orientation*rotation.axis.y,orientation*rotation.axis.z};
        result->rotation_radians = magnitude<BODY_TINY_ROTATION ? magnitude : 2*argand_atan2(.5*magnitude,fabs(combined.scalar));
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult rotate_body(const ArgandFloatingBody *body, const ArgandSpatialExact n[3], const ArgandSpatialExact *unit,
                             ArgandFloatingBody *result)
{
    if (!n[0].count && !n[1].count && !n[2].count) return ARGAND_RESULT_OK;
    RotationVector motion;
    const ArgandResult status = rotation_vector(n,unit,&motion);
    if (status!=ARGAND_RESULT_OK) return status;
    if (!body->rotation_radians) {
        if (motion.magnitude) {
            result->rotation_axis = motion.axis;
            result->rotation_radians = motion.magnitude;
        }
        return ARGAND_RESULT_OK;
    }
    StartingRotation initial;
    starting_rotation(body,&initial);
    if (compose_parallel_rotation(&initial,n,unit,motion,result)) return ARGAND_RESULT_OK;
    if (fabs(initial.angle)<BODY_TINY_COMPOSITION && motion.magnitude<BODY_TINY_COMPOSITION)
        return compose_tiny_rotation(n,unit,&initial,result);
    return compose_body_rotation(&initial,n,unit,motion,result);
}

static ARGAND_SIMULATION_NOINLINE ArgandResult integrate_angular(
    const ArgandFloatingBody *body, ArgandVec3 torque, double elapsed,
    ArgandSpatialExact delta[3], ArgandSpatialExact *delta_unit, ArgandVec3 *velocity)
{
    const double start[3] = {body->angular_velocity.x,body->angular_velocity.y,body->angular_velocity.z};
    ArgandSpatialExact initial_turn[3], limit;
    for (unsigned i=0;i<3;++i) argand_simulation_product(&initial_turn[i],start[i],elapsed);
    argand_spatial_exact_number(&limit,BODY_TURN_LIMIT*1000000,0);
    if (!argand_simulation_norm_within(initial_turn,&limit)) return ARGAND_RESULT_OUT_OF_RANGE;
    ArgandSpatialExact acceleration[3], unit;
    const ArgandResult status = angular_acceleration(body,torque,acceleration,&unit);
    if (status!=ARGAND_RESULT_OK) return status;

    ArgandSpatialExact micros, twice_micros, time, velocity_unit;
    argand_spatial_exact_number(&micros,1000000,0);
    argand_spatial_exact_number(&twice_micros,2000000,0);
    argand_spatial_exact_number(&time,elapsed,0);
    argand_spatial_exact_multiply(&velocity_unit,&unit,&micros);
    argand_spatial_exact_multiply(delta_unit,&velocity_unit,&twice_micros);
    ArgandSpatialExact final_turn[3], scaled_limit;
    double end[3];
    for (unsigned i=0;i<3;++i) {
        ArgandSpatialExact speed, before, impulse, after, sum;
        argand_spatial_exact_number(&speed,start[i],0);
        argand_spatial_exact_multiply(&before,&speed,&velocity_unit);
        argand_spatial_exact_multiply(&impulse,&acceleration[i],&time);
        argand_spatial_exact_add(&after,&before,&impulse);
        if (!bounded_quotient(&after,&velocity_unit,&end[i])) return ARGAND_RESULT_OUT_OF_RANGE;
        argand_spatial_exact_multiply(&final_turn[i],&after,&time);
        argand_spatial_exact_add(&sum,&before,&after);
        argand_spatial_exact_multiply(&delta[i],&sum,&time);
    }
    argand_spatial_exact_multiply(&scaled_limit,&limit,&velocity_unit);
    if (!argand_simulation_norm_within(final_turn,&scaled_limit)) return ARGAND_RESULT_OUT_OF_RANGE;
    *velocity = (ArgandVec3){end[0],end[1],end[2]};
    return ARGAND_RESULT_OK;
}

static ArgandResult step_angular(const ArgandFloatingBody *body, ArgandVec3 torque, double elapsed, ArgandFloatingBody *result)
{
    ArgandSpatialExact delta[3], delta_unit;
    const ArgandResult status = integrate_angular(body,torque,elapsed,delta,&delta_unit,&result->angular_velocity);
    if (status!=ARGAND_RESULT_OK) return status;
    return rotate_body(body,delta,&delta_unit,result);
}

ArgandResult argand_floating_body_step(const ArgandFloatingBody *body, const ArgandBodyLoad *load,
                                ArgandTimeUs elapsed, ArgandFloatingBody *out)
{
    if (!body || !load || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (elapsed>ARGAND_SIMULATION_STEP_LIMIT) return ARGAND_RESULT_OUT_OF_RANGE;
    fenv_t saved;
    if (!argand_begin_standard_fp(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    if (!argand_simulation_valid_body(body) || !valid_load(load->force) || !valid_load(load->torque))
        return argand_simulation_finish(&saved,ARGAND_RESULT_INVALID_ARGUMENT);

    ArgandFloatingBody result = *body;
    ArgandResult status = ARGAND_RESULT_OK;
    if (elapsed) {
        const double time = (double)elapsed;
        if (!move_body(body,load->force,time,&result)) status = ARGAND_RESULT_OUT_OF_RANGE;
        else status = step_angular(body,load->torque,time,&result);
    }
    status = argand_simulation_finish(&saved,status);
    if (status==ARGAND_RESULT_OK) *out = result;
    return status;
}
