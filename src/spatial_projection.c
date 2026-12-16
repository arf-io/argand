#include "spatial_projection_internal.h"

ArgandResult argand_spatial_begin_projection(const ArgandSpatialProjection *p, fenv_t *saved)
{
    if (!p) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!argand_begin_standard_fp(saved)) return ARGAND_RESULT_OUT_OF_RANGE;
    const bool valid = (p->kind == ARGAND_SPATIAL_PERSPECTIVE || p->kind == ARGAND_SPATIAL_ORTHOGRAPHIC) &&
        isfinite(p->half_width) && isfinite(p->half_height) && p->half_width > 0 && p->half_height > 0 &&
        isfinite(p->near_depth) && isfinite(p->far_depth) && p->near_depth > 0 && p->far_depth > p->near_depth;
    if (valid) return ARGAND_RESULT_OK;
    return argand_spatial_end_projection(saved, ARGAND_RESULT_INVALID_ARGUMENT);
}

bool argand_spatial_screen_finite(ArgandSpatialScreen screen)
{
    return isfinite(screen.x) && isfinite(screen.y);
}

bool argand_spatial_screen_inside(ArgandSpatialScreen screen)
{
    return fabs(screen.x) <= 1 && fabs(screen.y) <= 1;
}

static void extent(double half, const ArgandSpatialExact *scale, ArgandSpatialExact *out)
{
    ArgandSpatialExact factor;
    argand_spatial_exact_number(&factor, half, 0);
    argand_spatial_exact_multiply(out, &factor, scale);
}

void argand_spatial_plane_score(const ArgandSpatialProjection *p, ArgandSpatialPlane plane, ArgandVec3 view,
                             ArgandSpatialExact *out)
{
    ArgandSpatialExact a, b;
    if (plane == ARGAND_SPATIAL_NEAR || plane == ARGAND_SPATIAL_FAR) {
        const bool near = plane == ARGAND_SPATIAL_NEAR;
        argand_spatial_exact_number(&a, near ? -view.z : p->far_depth, 0);
        argand_spatial_exact_number(&b, near ? p->near_depth : -view.z, 0);
        argand_spatial_exact_subtract(out, &a, &b);
        return;
    }
    const bool horizontal = plane == ARGAND_SPATIAL_LEFT || plane == ARGAND_SPATIAL_RIGHT;
    const double component = horizontal ? view.x : view.y;
    const double half = horizontal ? p->half_width : p->half_height;
    argand_spatial_exact_number(&a, p->kind == ARGAND_SPATIAL_PERSPECTIVE ? -view.z : 1, 0);
    extent(half, &a, &b);
    const bool positive = plane == ARGAND_SPATIAL_LEFT || plane == ARGAND_SPATIAL_BOTTOM;
    argand_spatial_exact_number(&a, positive ? component : -component, 0);
    argand_spatial_exact_add(out, &b, &a);
}

bool argand_spatial_intersect_weights(const ArgandSpatialExact first[3], const ArgandSpatialExact second[3],
                                      ArgandSpatialWeights *out)
{
    ArgandSpatialExact a, b;
    for (unsigned i = 0; i < 3; ++i) {
        const unsigned j = (i+1)%3, k = (i+2)%3;
        argand_spatial_exact_multiply(&a, &first[j], &second[k]);
        argand_spatial_exact_multiply(&b, &first[k], &second[j]);
        argand_spatial_exact_subtract(&out->value[i], &a, &b);
    }
    argand_spatial_exact_add(&a, &out->value[0], &out->value[1]);
    argand_spatial_exact_add(&out->divisor, &a, &out->value[2]);
    if (out->divisor.negative) {
        argand_spatial_exact_negate(&out->divisor);
        for (unsigned i = 0; i < 3; ++i) argand_spatial_exact_negate(&out->value[i]);
    }
    return out->divisor.count != 0;
}

void argand_spatial_weighted(const ArgandSpatialWeights *weights, double a, double b, double c,
                             ArgandSpatialExact *out)
{
    const double coordinates[] = {a,b,c};
    argand_spatial_exact_number(out, 0, 0);
    for (unsigned i = 0; i < 3; ++i) {
        ArgandSpatialExact factor, product, sum;
        argand_spatial_exact_number(&factor, coordinates[i], 0);
        argand_spatial_exact_multiply(&product, &weights->value[i], &factor);
        argand_spatial_exact_add(&sum, out, &product);
        argand_spatial_exact_copy(out, &sum);
    }
}

ArgandVec3 argand_spatial_weights_value(const ArgandSpatialWeights *weights)
{
    const ArgandSpatialExact *d = &weights->divisor;
    return (ArgandVec3){argand_spatial_exact_quotient(&weights->value[0], d),
                        argand_spatial_exact_quotient(&weights->value[1], d),
                        argand_spatial_exact_quotient(&weights->value[2], d)};
}

void argand_spatial_project_vertex(const ArgandSpatialProjection *p, const ArgandSpatialExact *x,
                                const ArgandSpatialExact *y, const ArgandSpatialExact *depth,
                                const ArgandSpatialExact *divisor, ArgandSpatialProjected *out)
{
    const ArgandSpatialExact *scale = p->kind == ARGAND_SPATIAL_PERSPECTIVE ? depth : divisor;
    ArgandSpatialExact boundary;
    extent(p->half_width, scale, &boundary);
    out->screen.x = argand_spatial_exact_quotient(x, &boundary);
    extent(p->half_height, scale, &boundary);
    out->screen.y = argand_spatial_exact_quotient(y, &boundary);
    out->depth = argand_spatial_exact_quotient(depth, divisor);
}

void argand_spatial_clipped_vertex(const ArgandSpatialProjection *p, const ArgandVec3 view[3],
                                const ArgandSpatialWeights *weights, ArgandSpatialClipVertex *out)
{
    ArgandSpatialExact x, y, depth;
    argand_spatial_weighted(weights, view[0].x, view[1].x, view[2].x, &x);
    argand_spatial_weighted(weights, view[0].y, view[1].y, view[2].y, &y);
    argand_spatial_weighted(weights, -view[0].z, -view[1].z, -view[2].z, &depth);
    argand_spatial_project_vertex(p, &x, &y, &depth, &weights->divisor, &out->projected);
    out->view = (ArgandVec3){argand_spatial_exact_quotient(&x, &weights->divisor),
                             argand_spatial_exact_quotient(&y, &weights->divisor), -out->projected.depth};
    out->weights = argand_spatial_weights_value(weights);
}

ArgandResult argand_spatial_project(const ArgandSpatialProjection *p, ArgandVec3 view,
                                    bool *visible, ArgandSpatialProjected *out)
{
    if (!visible || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    fenv_t saved;
    const ArgandResult status = argand_spatial_begin_projection(p, &saved);
    if (status != ARGAND_RESULT_OK) return status;
    if (!argand_spatial_finite_vec(view)) return argand_spatial_end_projection(&saved, ARGAND_RESULT_INVALID_ARGUMENT);
    ArgandSpatialProjected value;
    bool inside = true;
    for (ArgandSpatialPlane plane = ARGAND_SPATIAL_NEAR; plane <= ARGAND_SPATIAL_TOP; ++plane) {
        ArgandSpatialExact score;
        argand_spatial_plane_score(p, plane, view, &score);
        if (score.negative) { inside = false; break; }
    }
    if (inside) {
        ArgandSpatialExact x, y, depth, one;
        argand_spatial_exact_number(&x, view.x, 0);
        argand_spatial_exact_number(&y, view.y, 0);
        argand_spatial_exact_number(&depth, -view.z, 0);
        argand_spatial_exact_number(&one, 1, 0);
        argand_spatial_project_vertex(p, &x, &y, &depth, &one, &value);
    }
    if (!argand_finish_standard_fp(&saved)) return ARGAND_RESULT_OUT_OF_RANGE;
    *visible = inside;
    if (inside) *out = value;
    return ARGAND_RESULT_OK;
}

static double unproject_axis(double coordinate, double half, const ArgandSpatialExact *scale,
                              const ArgandSpatialExact *one)
{
    ArgandSpatialExact a, b, product;
    argand_spatial_exact_number(&a, coordinate, 0);
    extent(half, scale, &b);
    argand_spatial_exact_multiply(&product, &a, &b);
    return argand_spatial_exact_quotient(&product, one);
}

ArgandResult argand_spatial_unproject(const ArgandSpatialProjection *p, ArgandSpatialScreen screen,
                                      double depth, ArgandVec3 *out)
{
    if (!out) return ARGAND_RESULT_INVALID_ARGUMENT;
    fenv_t saved;
    const ArgandResult status = argand_spatial_begin_projection(p, &saved);
    if (status != ARGAND_RESULT_OK) return status;
    if (!argand_spatial_screen_finite(screen) || !isfinite(depth) ||
        !argand_spatial_screen_inside(screen) || depth < p->near_depth || depth > p->far_depth)
        return argand_spatial_end_projection(&saved, ARGAND_RESULT_INVALID_ARGUMENT);
    ArgandSpatialExact scale, one;
    argand_spatial_exact_number(&scale, p->kind == ARGAND_SPATIAL_PERSPECTIVE ? depth : 1, 0);
    argand_spatial_exact_number(&one, 1, 0);
    const ArgandVec3 value = {unproject_axis(screen.x, p->half_width, &scale, &one),
                              unproject_axis(screen.y, p->half_height, &scale, &one), -depth};
    const bool finite = argand_spatial_finite_vec(value);
    if (!argand_finish_standard_fp(&saved) || !finite) return ARGAND_RESULT_OUT_OF_RANGE;
    *out = value;
    return ARGAND_RESULT_OK;
}
