#include "spatial_internal.h"

/* An inverse translation numerator and determinant each have at most six
 * triple products. The quotient midpoint tests add two copies of the
 * determinant, so leave room for 3 * 6 * 8 expansion terms. */
#define ARGAND_SCALED_SUM_CAPACITY 144
#include "spatial_norm_internal.h"
#include "argand_math.h"

static ArgandScaledTerm term(double value)
{
    return argand_scaled_term(value, 0);
}

static double evaluate(const ArgandScaledSum *sum)
{
    static const ArgandScaledSum one = {{{.5, 1}}, 1};
    return argand_scaled_quotient(sum, &one, one.partials[0]);
}

static void product(ArgandScaledSum *sum, double a, double b)
{
    argand_scaled_add_product(sum, term(a), term(b));
}

/* A sum of products, correctly rounded, when ordinary arithmetic can prove
 * it. The products are split exactly (fma), added as a double-double, and
 * the result is kept only if the whole interval the true sum can lie in
 * rounds to the same double; a sum near a rounding boundary, or one with
 * very large or very small products, is left to the exact sum. So this
 * returns exactly what evaluate() would, or nothing. */
static bool quick_products(const double a[], const double b[], unsigned count, double *out)
{
    double high = 0, low = 0, magnitude = 0;
    for (unsigned i = 0; i < count; ++i) {
        const double p = a[i]*b[i];
        if (!(fabs(p) < 1e300) || (fabs(p) < 1e-250 && a[i] != 0 && b[i] != 0)) return false;
        const double exact = fma(a[i],b[i],-p);
        const double s = high+p, part = s-high, error = (high-(s-part))+(p-part);
        high = s;
        low += error+exact;
        magnitude += fabs(p);
    }
    const double sum = high+low, part = sum-high, rest = (high-(sum-part))+(low-part);
    /* Far above what the additions into low can have lost, and above the
     * rounding of the two test additions below. */
    const double doubt = 2*(0x1p-90*magnitude)+0x1p-49*fabs(rest);
    if (!(fabs(sum) > 1e-250) || !(doubt > 0)) return false;
    if (sum+(rest+doubt) != sum || sum+(rest-doubt) != sum) return false;
    *out = sum;
    return true;
}

static double dot(ArgandVec3 a, ArgandVec3 b, double bias)
{
    {
        const double first[] = {a.x,a.y,a.z,bias}, second[] = {b.x,b.y,b.z,1};
        double quick;
        if (quick_products(first,second,4,&quick)) return quick;
    }
    ArgandScaledSum sum = {0};
    product(&sum, a.x, b.x);
    product(&sum, a.y, b.y);
    product(&sum, a.z, b.z);
    argand_scaled_add(&sum, term(bias));
    return evaluate(&sum);
}

static ArgandScaledSum difference_of_products(double a, double b, double c, double d)
{
    ArgandScaledSum sum = {0};
    product(&sum, a, b);
    product(&sum, -c, d);
    return sum;
}

static void cross(ArgandVec3 a, ArgandVec3 b, ArgandScaledSum out[3])
{
    out[0] = difference_of_products(a.y, b.z, a.z, b.y);
    out[1] = difference_of_products(a.z, b.x, a.x, b.z);
    out[2] = difference_of_products(a.x, b.y, a.y, b.x);
}

static bool unit_vec(ArgandVec3 vector, ArgandVec3 *unit)
{
    const ArgandScaledTerm components[] = {term(vector.x), term(vector.y), term(vector.z)};
    return argand_spatial_unit_terms(components, unit);
}

static ArgandResult finish_vec(const fenv_t *saved, ArgandVec3 value, ArgandVec3 *out)
{
    const bool finite = argand_spatial_finite_vec(value);
    if (!argand_finish_standard_fp(saved) || !finite) return ARGAND_RESULT_OUT_OF_RANGE;
    *out = value;
    return ARGAND_RESULT_OK;
}

static ArgandResult finish_scalar(const fenv_t *saved, double value, double *out)
{
    const bool finite = isfinite(value);
    if (!argand_finish_standard_fp(saved) || !finite) return ARGAND_RESULT_OUT_OF_RANGE;
    *out = value;
    return ARGAND_RESULT_OK;
}

static double affine_component(double base, double coefficient, double value)
{
    ArgandScaledSum sum = {0};
    product(&sum, coefficient, value);
    argand_scaled_add(&sum, term(base));
    return evaluate(&sum);
}

static ArgandResult vector_mix(ArgandVec3 a, ArgandVec3 b, double scale, ArgandVec3 *out)
{
    if (!out || !argand_spatial_finite_vec(a) || !argand_spatial_finite_vec(b) || !isfinite(scale))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    fenv_t saved;
    if (!argand_begin_standard_fp(&saved)) return ARGAND_RESULT_OUT_OF_RANGE;
    const ArgandVec3 value = {affine_component(a.x, scale, b.x), affine_component(a.y, scale, b.y),
                              affine_component(a.z, scale, b.z)};
    return finish_vec(&saved, value, out);
}

ArgandResult argand_spatial_vec_add(ArgandVec3 a, ArgandVec3 b, ArgandVec3 *out)
{
    return vector_mix(a, b, 1, out);
}

ArgandResult argand_spatial_vec_subtract(ArgandVec3 a, ArgandVec3 b, ArgandVec3 *out)
{
    return vector_mix(a, b, -1, out);
}

ArgandResult argand_spatial_vec_scale(ArgandVec3 vector, double factor, ArgandVec3 *out)
{
    return vector_mix((ArgandVec3){0}, vector, factor, out);
}

ArgandResult argand_spatial_vec_dot(ArgandVec3 a, ArgandVec3 b, double *out)
{
    if (!out || !argand_spatial_finite_vec(a) || !argand_spatial_finite_vec(b)) return ARGAND_RESULT_INVALID_ARGUMENT;
    fenv_t saved;
    if (!argand_begin_standard_fp(&saved)) return ARGAND_RESULT_OUT_OF_RANGE;
    return finish_scalar(&saved, dot(a, b, 0), out);
}

ArgandResult argand_spatial_vec_cross(ArgandVec3 a, ArgandVec3 b, ArgandVec3 *out)
{
    if (!out || !argand_spatial_finite_vec(a) || !argand_spatial_finite_vec(b)) return ARGAND_RESULT_INVALID_ARGUMENT;
    fenv_t saved;
    if (!argand_begin_standard_fp(&saved)) return ARGAND_RESULT_OUT_OF_RANGE;
    ArgandScaledSum values[3];
    cross(a, b, values);
    return finish_vec(&saved, (ArgandVec3){evaluate(&values[0]), evaluate(&values[1]), evaluate(&values[2])}, out);
}

ArgandResult argand_spatial_vec_length(ArgandVec3 vector, double *out)
{
    if (!out || !argand_spatial_finite_vec(vector)) return ARGAND_RESULT_INVALID_ARGUMENT;
    fenv_t saved;
    if (!argand_begin_standard_fp(&saved)) return ARGAND_RESULT_OUT_OF_RANGE;
    const ArgandScaledSum components[] = {argand_spatial_difference(vector.x, 0),
                                          argand_spatial_difference(vector.y, 0),
                                          argand_spatial_difference(vector.z, 0)};
    const ArgandScaledSum squared = argand_spatial_norm_squared(components);
    return finish_scalar(&saved, argand_spatial_round_length(&squared, 0), out);
}

ArgandResult argand_spatial_vec_normalize(ArgandVec3 vector, ArgandVec3 *out)
{
    if (!out || !argand_spatial_finite_vec(vector)) return ARGAND_RESULT_INVALID_ARGUMENT;
    fenv_t saved;
    if (!argand_begin_standard_fp(&saved)) return ARGAND_RESULT_OUT_OF_RANGE;
    ArgandVec3 value;
    if (!unit_vec(vector, &value)) {
        return argand_finish_standard_fp(&saved) ? ARGAND_RESULT_INVALID_ARGUMENT : ARGAND_RESULT_OUT_OF_RANGE;
    }
    return finish_vec(&saved, value, out);
}

ArgandSpatialTransform argand_spatial_transform_identity(void)
{
    return (ArgandSpatialTransform){.linear = {{1,0,0}, {0,1,0}, {0,0,1}}};
}

ArgandSpatialTransformOptions argand_spatial_transform_options_default(void)
{
    return (ArgandSpatialTransformOptions){.scale = {1,1,1}, .rotation_axis = {0,1,0}};
}

static bool finite_transform(const ArgandSpatialTransform *transform)
{
    if (!transform || !argand_spatial_finite_vec(transform->translation)) return false;
    for (size_t i = 0; i < 3; ++i)
        for (size_t j = 0; j < 3; ++j)
            if (!isfinite(transform->linear[i][j])) return false;
    return true;
}

static ArgandVec3 row(const ArgandSpatialTransform *transform, size_t i)
{
    return (ArgandVec3){transform->linear[i][0], transform->linear[i][1], transform->linear[i][2]};
}

static ArgandVec3 column(const ArgandSpatialTransform *transform, size_t i)
{
    return (ArgandVec3){transform->linear[0][i], transform->linear[1][i], transform->linear[2][i]};
}

static ArgandVec3 apply(const ArgandSpatialTransform *transform, ArgandVec3 vector, ArgandVec3 bias)
{
    return (ArgandVec3){dot(row(transform, 0), vector, bias.x), dot(row(transform, 1), vector, bias.y),
                        dot(row(transform, 2), vector, bias.z)};
}

static ArgandResult finish_transform(const fenv_t *saved, const ArgandSpatialTransform *value, ArgandSpatialTransform *out)
{
    const bool valid = finite_transform(value);
    if (!argand_finish_standard_fp(saved) || !valid) return ARGAND_RESULT_OUT_OF_RANGE;
    *out = *value;
    return ARGAND_RESULT_OK;
}

static double anchored(ArgandVec3 linear, ArgandVec3 pivot, double component, double translation)
{
    ArgandScaledSum sum = {0};
    product(&sum, linear.x, -pivot.x);
    product(&sum, linear.y, -pivot.y);
    product(&sum, linear.z, -pivot.z);
    argand_scaled_add(&sum, term(component));
    argand_scaled_add(&sum, term(translation));
    return evaluate(&sum);
}

static double rotation_diagonal(double axis, double cosine, double complement)
{
    const double square = axis*axis;
    if (square > .5) return fma(-complement, fma(-axis, axis, 1), 1);
    return fma(square, complement, cosine);
}

ArgandResult argand_spatial_transform_create(const ArgandSpatialTransformOptions *options, ArgandSpatialTransform *out)
{
    if (!options || !out || !argand_spatial_finite_vec(options->translation) ||
        !argand_spatial_finite_vec(options->pivot) || !argand_spatial_finite_vec(options->scale) ||
        !argand_spatial_finite_vec(options->rotation_axis) || !isfinite(options->rotation_radians))
        return ARGAND_RESULT_INVALID_ARGUMENT;

    fenv_t saved;
    if (!argand_begin_standard_fp(&saved)) return ARGAND_RESULT_OUT_OF_RANGE;
    ArgandSpatialTransform value = argand_spatial_transform_identity();
    if (options->rotation_radians != 0) {
        ArgandVec3 axis;
        if (!unit_vec(options->rotation_axis, &axis))
            return argand_finish_standard_fp(&saved) ? ARGAND_RESULT_INVALID_ARGUMENT : ARGAND_RESULT_OUT_OF_RANGE;
        const double c = argand_cos(options->rotation_radians), s = argand_sin(options->rotation_radians);
        const double half_sine = argand_sin(.5 * options->rotation_radians);
        const double d = 2 * half_sine * half_sine;
        const double x = axis.x, y = axis.y, z = axis.z;
        value = (ArgandSpatialTransform){.linear = {
            {rotation_diagonal(x,c,d), fma(x*y,d,-z*s), fma(x*z,d,y*s)},
            {fma(y*x,d,z*s), rotation_diagonal(y,c,d), fma(y*z,d,-x*s)},
            {fma(z*x,d,-y*s), fma(z*y,d,x*s), rotation_diagonal(z,c,d)}
        }};
    }
    const double scale[] = {options->scale.x, options->scale.y, options->scale.z};
    for (size_t i = 0; i < 3; ++i)
        for (size_t j = 0; j < 3; ++j)
            value.linear[i][j] = fmax(-1, fmin(1, value.linear[i][j])) * scale[j];
    const ArgandVec3 pivot = options->pivot, move = options->translation;
    value.translation = (ArgandVec3){anchored(row(&value, 0), pivot, pivot.x, move.x),
                                     anchored(row(&value, 1), pivot, pivot.y, move.y),
                                     anchored(row(&value, 2), pivot, pivot.z, move.z)};
    return finish_transform(&saved, &value, out);
}

ArgandResult argand_spatial_transform_compose(const ArgandSpatialTransform *outer,
                                              const ArgandSpatialTransform *inner, ArgandSpatialTransform *out)
{
    if (!out || !finite_transform(outer) || !finite_transform(inner)) return ARGAND_RESULT_INVALID_ARGUMENT;
    fenv_t saved;
    if (!argand_begin_standard_fp(&saved)) return ARGAND_RESULT_OUT_OF_RANGE;
    ArgandSpatialTransform result;
    for (size_t i = 0; i < 3; ++i)
        for (size_t j = 0; j < 3; ++j)
            result.linear[i][j] = dot(row(outer, i), column(inner, j), 0);
    result.translation = apply(outer, inner->translation, outer->translation);
    return finish_transform(&saved, &result, out);
}

ArgandResult argand_spatial_transform_inverse(const ArgandSpatialTransform *transform, ArgandSpatialTransform *out)
{
    if (!out || !finite_transform(transform)) return ARGAND_RESULT_INVALID_ARGUMENT;
    fenv_t saved;
    if (!argand_begin_standard_fp(&saved)) return ARGAND_RESULT_OUT_OF_RANGE;
    ArgandScaledSum adjugate[3][3];
    for (size_t i = 0; i < 3; ++i) {
        const size_t column_a = (i+1)%3, column_b = (i+2)%3;
        for (size_t j = 0; j < 3; ++j) {
            const size_t row_a = (j+1)%3, row_b = (j+2)%3;
            adjugate[i][j] = difference_of_products(transform->linear[row_a][column_a],
                transform->linear[row_b][column_b], transform->linear[row_a][column_b],
                transform->linear[row_b][column_a]);
        }
    }
    ArgandScaledSum determinant = {0};
    for (size_t i = 0; i < 3; ++i)
        argand_scaled_add_sum(&determinant, &adjugate[0][i], term(transform->linear[i][0]));
    if (!determinant.count)
        return argand_finish_standard_fp(&saved) ? ARGAND_RESULT_INVALID_ARGUMENT : ARGAND_RESULT_OUT_OF_RANGE;
    const ArgandScaledTerm divisor = argand_scaled_value(&determinant);
    const double offset[] = {-transform->translation.x, -transform->translation.y, -transform->translation.z};
    double translation[3];
    ArgandSpatialTransform inverse;
    for (size_t i = 0; i < 3; ++i) {
        ArgandScaledSum moved = {0};
        for (size_t j = 0; j < 3; ++j) {
            inverse.linear[i][j] = argand_scaled_quotient(&adjugate[i][j], &determinant, divisor);
            argand_scaled_add_sum(&moved, &adjugate[i][j], term(offset[j]));
        }
        translation[i] = argand_scaled_quotient(&moved, &determinant, divisor);
    }
    inverse.translation = (ArgandVec3){translation[0], translation[1], translation[2]};
    return finish_transform(&saved, &inverse, out);
}

static ArgandResult transform_vector(const ArgandSpatialTransform *transform, ArgandVec3 vector, bool translate, ArgandVec3 *out)
{
    if (!out || !finite_transform(transform) || !argand_spatial_finite_vec(vector)) return ARGAND_RESULT_INVALID_ARGUMENT;
    fenv_t saved;
    if (!argand_begin_standard_fp(&saved)) return ARGAND_RESULT_OUT_OF_RANGE;
    return finish_vec(&saved, apply(transform, vector, translate ? transform->translation : (ArgandVec3){0}), out);
}

ArgandResult argand_spatial_transform_point(const ArgandSpatialTransform *transform, ArgandVec3 point, ArgandVec3 *out)
{
    return transform_vector(transform, point, true, out);
}

ArgandResult argand_spatial_transform_direction(const ArgandSpatialTransform *transform, ArgandVec3 direction, ArgandVec3 *out)
{
    return transform_vector(transform, direction, false, out);
}

static bool finite_camera(const ArgandSpatialCamera *camera)
{
    return camera && argand_spatial_finite_vec(camera->position) && argand_spatial_finite_vec(camera->right) &&
        argand_spatial_finite_vec(camera->up) && argand_spatial_finite_vec(camera->backward);
}

static double simple_dot(ArgandVec3 a, ArgandVec3 b)
{
    return a.x*b.x + a.y*b.y + a.z*b.z;
}

static bool camera_basis_valid(const ArgandSpatialCamera *camera)
{
    const double tolerance = camera->tolerance > 0 ? camera->tolerance : 64 * DBL_EPSILON;
    if (!(camera->tolerance >= 0) || camera->tolerance > .5) return false;
    const ArgandVec3 r = camera->right, u = camera->up, b = camera->backward;
    const ArgandVec3 cross_r_u = {r.y*u.z-r.z*u.y, r.z*u.x-r.x*u.z, r.x*u.y-r.y*u.x};
    return fabs(simple_dot(r, r)-1) <= tolerance && fabs(simple_dot(u, u)-1) <= tolerance &&
        fabs(simple_dot(b, b)-1) <= tolerance && fabs(simple_dot(r, u)) <= tolerance &&
        fabs(simple_dot(r, b)) <= tolerance && fabs(simple_dot(u, b)) <= tolerance &&
        fabs(simple_dot(cross_r_u, b)-1) <= tolerance;
}

static ArgandResult finish_camera(const fenv_t *saved, const ArgandSpatialCamera *camera, ArgandSpatialCamera *out)
{
    const bool finite = finite_camera(camera);
    if (!argand_finish_standard_fp(saved) || !finite) return ARGAND_RESULT_OUT_OF_RANGE;
    *out = *camera;
    return ARGAND_RESULT_OK;
}

static void cross_difference(ArgandScaledSum *out, double a, const ArgandScaledSum *b,
                             double c, const ArgandScaledSum *d)
{
    argand_scaled_add_sum(out, b, term(a));
    argand_scaled_add_sum(out, d, term(-c));
}

ArgandResult argand_spatial_camera_look_at(ArgandVec3 position, ArgandVec3 target, ArgandVec3 up_hint, ArgandSpatialCamera *out)
{
    if (!out || !argand_spatial_finite_vec(position) || !argand_spatial_finite_vec(target) ||
        !argand_spatial_finite_vec(up_hint)) return ARGAND_RESULT_INVALID_ARGUMENT;
    fenv_t saved;
    if (!argand_begin_standard_fp(&saved)) return ARGAND_RESULT_OUT_OF_RANGE;
    const ArgandScaledSum ray[] = {argand_spatial_difference(position.x, target.x),
                                   argand_spatial_difference(position.y, target.y),
                                   argand_spatial_difference(position.z, target.z)};
    ArgandScaledSum right[3] = {0};
    cross_difference(&right[0], up_hint.y, &ray[2], up_hint.z, &ray[1]);
    cross_difference(&right[1], up_hint.z, &ray[0], up_hint.x, &ray[2]);
    cross_difference(&right[2], up_hint.x, &ray[1], up_hint.y, &ray[0]);

    ArgandSpatialCamera camera = {.position = position};
    if (!argand_spatial_unit_sums(ray, &camera.backward) || !argand_spatial_unit_sums(right, &camera.right))
        return argand_finish_standard_fp(&saved) ? ARGAND_RESULT_INVALID_ARGUMENT : ARGAND_RESULT_OUT_OF_RANGE;
    ArgandScaledSum up[3];
    cross(camera.backward, camera.right, up);
    (void)argand_spatial_unit_sums(up, &camera.up);
    return finish_camera(&saved, &camera, out);
}

ArgandResult argand_spatial_camera_orbit(ArgandVec3 target, double radius, double azimuth,
                                double elevation, ArgandSpatialCamera *out)
{
    const double pole = 0x1.921fb54442d18p+0;
    if (!out || !argand_spatial_finite_vec(target) || !isfinite(radius) || !isfinite(azimuth) ||
        !isfinite(elevation) || fabs(elevation) > pole || radius <= 0) return ARGAND_RESULT_INVALID_ARGUMENT;
    fenv_t saved;
    if (!argand_begin_standard_fp(&saved)) return ARGAND_RESULT_OUT_OF_RANGE;
    const double ca = argand_cos(azimuth), sa = argand_sin(azimuth);
    const double ce = fabs(elevation) == pole ? 0 : argand_cos(elevation), se = argand_sin(elevation);
    ArgandSpatialCamera camera = {.right = {ca, 0, -sa}, .up = {-sa*se, ce, -ca*se},
                                  .backward = {sa*ce, se, ca*ce}};
    camera.position = (ArgandVec3){affine_component(target.x, radius, camera.backward.x),
                                   affine_component(target.y, radius, camera.backward.y),
                                   affine_component(target.z, radius, camera.backward.z)};
    return finish_camera(&saved, &camera, out);
}

ArgandResult argand_spatial_camera_fly(const ArgandSpatialCamera *camera, ArgandVec3 local_translation,
                              double yaw, double pitch, double roll, ArgandSpatialCamera *out)
{
    if (!out || !finite_camera(camera) || !argand_spatial_finite_vec(local_translation) ||
        !isfinite(yaw) || !isfinite(pitch) || !isfinite(roll)) return ARGAND_RESULT_INVALID_ARGUMENT;
    fenv_t saved;
    if (!argand_begin_standard_fp(&saved)) return ARGAND_RESULT_OUT_OF_RANGE;
    if (!camera_basis_valid(camera))
        return argand_finish_standard_fp(&saved) ? ARGAND_RESULT_INVALID_ARGUMENT : ARGAND_RESULT_OUT_OF_RANGE;

    const ArgandVec3 r = camera->right, u = camera->up, b = camera->backward;
    const ArgandSpatialTransform world = {.linear = {{r.x,u.x,b.x}, {r.y,u.y,b.y}, {r.z,u.z,b.z}}};
    ArgandSpatialCamera value = *camera;
    value.position = apply(&world, local_translation, camera->position);
    if (yaw != 0 || pitch != 0 || roll != 0) {
        const double cy = argand_cos(yaw), sy = argand_sin(yaw), cp = argand_cos(pitch), sp = argand_sin(pitch);
        const double cr = argand_cos(roll), sr = argand_sin(roll);
        const ArgandVec3 up = {-cy*sr+sy*sp*cr, cp*cr, sy*sr+cy*sp*cr};
        const ArgandVec3 backward = {sy*cp, -sp, cy*cp};
        (void)unit_vec(apply(&world, backward, (ArgandVec3){0}), &value.backward);
        ArgandScaledSum axes[3];
        cross(apply(&world, up, (ArgandVec3){0}), value.backward, axes);
        (void)argand_spatial_unit_sums(axes, &value.right);
        cross(value.backward, value.right, axes);
        (void)argand_spatial_unit_sums(axes, &value.up);
    }
    return finish_camera(&saved, &value, out);
}

static double view_coordinate(ArgandVec3 axis, ArgandVec3 point, ArgandVec3 position)
{
    {
        const double first[] = {axis.x,axis.y,axis.z,axis.x,axis.y,axis.z};
        const double second[] = {point.x,point.y,point.z,-position.x,-position.y,-position.z};
        double quick;
        if (quick_products(first,second,6,&quick)) return quick;
    }
    ArgandScaledSum sum = {0};
    product(&sum, axis.x, point.x);
    product(&sum, axis.y, point.y);
    product(&sum, axis.z, point.z);
    product(&sum, axis.x, -position.x);
    product(&sum, axis.y, -position.y);
    product(&sum, axis.z, -position.z);
    return evaluate(&sum);
}

ArgandResult argand_spatial_camera_to_view(const ArgandSpatialCamera *camera, ArgandVec3 world_point, ArgandVec3 *out)
{
    if (!out || !finite_camera(camera) || !argand_spatial_finite_vec(world_point)) return ARGAND_RESULT_INVALID_ARGUMENT;
    fenv_t saved;
    if (!argand_begin_standard_fp(&saved)) return ARGAND_RESULT_OUT_OF_RANGE;
    if (!camera_basis_valid(camera))
        return argand_finish_standard_fp(&saved) ? ARGAND_RESULT_INVALID_ARGUMENT : ARGAND_RESULT_OUT_OF_RANGE;
    const ArgandVec3 position = camera->position;
    const ArgandVec3 value = {view_coordinate(camera->right, world_point, position),
                              view_coordinate(camera->up, world_point, position),
                              view_coordinate(camera->backward, world_point, position)};
    return finish_vec(&saved, value, out);
}
