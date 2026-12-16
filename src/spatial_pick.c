#include "spatial_projection_internal.h"

#include <float.h>
#include <math.h>

static void ray_scores(const ArgandSpatialProjection *projection, const ArgandVec3 view[3],
                        double numerator, double denominator, bool horizontal, ArgandSpatialExact out[3])
{
    ArgandSpatialExact factor, product, slope, scale, position;
    argand_spatial_exact_number(&factor, numerator, 0);
    argand_spatial_exact_number(&product, horizontal ? projection->half_width : projection->half_height, 0);
    argand_spatial_exact_multiply(&slope, &factor, &product);
    argand_spatial_exact_number(&scale, denominator, 0);
    for (unsigned i = 0; i < 3; ++i) {
        argand_spatial_exact_number(&factor, projection->kind == ARGAND_SPATIAL_PERSPECTIVE ? -view[i].z : 1, 0);
        argand_spatial_exact_multiply(&product, &slope, &factor);
        argand_spatial_exact_number(&factor, horizontal ? view[i].x : view[i].y, 0);
        argand_spatial_exact_multiply(&position, &factor, &scale);
        argand_spatial_exact_subtract(&out[i], &position, &product);
    }
}

/* The exact test's own arithmetic in doubles, with a bound on its error. It
 * says only what the exact test is certain to say:
 *
 *   miss    one weight is certainly positive and another certainly
 *           negative, so whichever sign the divisor takes, one normalized
 *           weight is negative, which is the exact test's own reason
 *   hit     all three weights certainly have one sign
 *   range   [low, high] certainly contains the candidate's depth, so one
 *           whose low is beyond another's high is certainly behind it
 *
 * Anything uncertain is reported as neither, and goes to the exact
 * arithmetic, so no result depends on which of the two answered. */
ArgandSpatialEstimate argand_spatial_estimate(const ArgandSpatialProjection *projection, ArgandSpatialScreenRatio screen,
                                              const ArgandVec3 view[3])
{
    const double tiny = 4*DBL_EPSILON, least = 1e-290;
    ArgandSpatialEstimate out = {false,false,false,0,0};
    double h[3], v[3], eh[3], ev[3], w[3], ew[3];
    const double slope_x = screen.numerator.x*projection->half_width, slope_y = screen.numerator.y*projection->half_height;
    for (unsigned i = 0; i < 3; ++i) {
        const double scale = projection->kind == ARGAND_SPATIAL_PERSPECTIVE ? -view[i].z : 1;
        const double ax = view[i].x*screen.denominator.x, bx = slope_x*scale;
        const double ay = view[i].y*screen.denominator.y, by = slope_y*scale;
        h[i] = ax-bx; eh[i] = tiny*(fabs(ax)+fabs(bx));
        v[i] = ay-by; ev[i] = tiny*(fabs(ay)+fabs(by));
    }
    unsigned positive = 0, negative = 0;
    for (unsigned i = 0; i < 3; ++i) {
        const unsigned j = (i+1)%3, k = (i+2)%3;
        const double first = h[j]*v[k], second = h[k]*v[j];
        w[i] = first-second;
        ew[i] = tiny*(fabs(first)+fabs(second)) +
            2*(fabs(h[j])*ev[k]+fabs(v[k])*eh[j]+eh[j]*ev[k]+fabs(h[k])*ev[j]+fabs(v[j])*eh[k]+eh[k]*ev[j]);
        if (!isfinite(w[i]) || !isfinite(ew[i])) return out;
        /* The least keeps products that underflowed out of the decision. */
        positive += w[i] > ew[i]+least;
        negative += w[i] < -ew[i]-least;
    }
    if (positive && negative) { out.miss = true; return out; }
    out.hit = positive == 3 || negative == 3;
    double divisor = 0, e_divisor = 0, depth = 0, e_depth = 0;
    for (unsigned i = 0; i < 3; ++i) {
        const double term = w[i]*-view[i].z;
        divisor += w[i]; e_divisor += ew[i]+tiny*fabs(w[i]);
        depth += term; e_depth += ew[i]*fabs(view[i].z)+2*tiny*fabs(term);
    }
    if (!isfinite(depth) || !isfinite(e_depth) || !(fabs(divisor) > 2*e_divisor+least)) return out;
    double low = INFINITY, high = -INFINITY;
    for (unsigned corner = 0; corner < 4; ++corner) {
        const double q = (depth+(corner&1 ? e_depth : -e_depth))/(divisor+(corner&2 ? e_divisor : -e_divisor));
        low = fmin(low,q); high = fmax(high,q);
    }
    const double slack = tiny*fmax(fabs(low),fabs(high))+least;
    if (!isfinite(low) || !isfinite(high)) return out;
    out.ranged = true; out.low = low-slack; out.high = high+slack;
    return out;
}

/* ---- the weights in pairs of doubles -----------------------------------
 *
 * A pair is an unevaluated sum of two doubles, the second at most half a
 * unit in the last place of the first: about 106 bits. With u = 2^-53, a sum
 * of two pairs below is off by at most 3u^2 times the sum of the magnitudes
 * and a product by at most 8u^2 times the product's magnitude; PAIR is
 * 16u^2. A quotient adds at most 38u^2 of itself; QUOTIENT is 64u^2. What a
 * value inherits from its operands is carried beside it. The bounds are
 * themselves computed in doubles, which SLACK covers.
 *
 * This is what makes a picture quick: nearly every depth, coordinate and
 * color has one possible rounding within its bound, which is then the one
 * the exact arithmetic finds, and the rest go to the exact arithmetic. */
#if defined(__FAST_MATH__) || (defined(FLT_EVAL_METHOD) && FLT_EVAL_METHOD != 0)
#define ARGAND_PLAIN_DOUBLES 0      /* Pairs need every operation rounded to a double, in the order written. */
#else
#define ARGAND_PLAIN_DOUBLES 1
#endif
#define PAIR (DBL_EPSILON*DBL_EPSILON*4)
#define QUOTIENT (DBL_EPSILON*DBL_EPSILON*16)
#define SLACK 1.001

static ArgandSpatialPair pair_sum(double a, double b)
{
    const double sum = a+b, part = sum-a;
    return (ArgandSpatialPair){sum,(a-(sum-part))+(b-part)};
}

static ArgandSpatialPair pair_product(double a, double b)
{
    const double split = 134217729, ca = split*a, cb = split*b;      /* 2^27+1 halves a significand. */
    const double ah = ca-(ca-a), al = a-ah, bh = cb-(cb-b), bl = b-bh, product = a*b;
    return (ArgandSpatialPair){product,((ah*bh-product)+ah*bl+al*bh)+al*bl};
}

static ArgandSpatialPair pair_add(ArgandSpatialPair a, ArgandSpatialPair b)
{
    const ArgandSpatialPair sum = pair_sum(a.high,b.high);
    return pair_sum(sum.high,sum.low+(a.low+b.low));
}

static ArgandSpatialPair pair_multiply(ArgandSpatialPair a, ArgandSpatialPair b)
{
    const ArgandSpatialPair product = pair_product(a.high,b.high);
    return pair_sum(product.high,product.low+(a.high*b.low+a.low*b.high));
}

static ArgandSpatialPair pair_negate(ArgandSpatialPair a) { return (ArgandSpatialPair){-a.high,-a.low}; }

/* Products of six of these neither overflow nor lose bits at the bottom. */
static bool mild(double value)
{
    const double size = fabs(value);
    return size == 0 || (size > 1e-50 && size < 1e50);
}

/* position*denominator - slope*scale, as ray_scores has it. */
static ArgandSpatialPair quick_score(double position, double denominator, ArgandSpatialPair slope, double scale, double *error)
{
    const ArgandSpatialPair first = pair_product(position,denominator), second = pair_multiply(slope,(ArgandSpatialPair){scale,0});
    *error = 2*PAIR*(fabs(first.high)+fabs(second.high));
    return pair_add(first,pair_negate(second));
}

bool argand_spatial_quick_weights(const ArgandSpatialProjection *projection, ArgandSpatialScreenRatio screen,
                                  const ArgandVec3 view[3], ArgandSpatialQuick *out)
{
    if (!ARGAND_PLAIN_DOUBLES || !mild(projection->half_width) || !mild(projection->half_height)) return false;
    const ArgandSpatialPair slope_x = pair_product(screen.numerator.x,projection->half_width);
    const ArgandSpatialPair slope_y = pair_product(screen.numerator.y,projection->half_height);
    ArgandSpatialPair h[3], v[3];
    double eh[3], ev[3];
    for (unsigned i = 0; i < 3; ++i) {
        if (!mild(view[i].x) || !mild(view[i].y) || !mild(view[i].z)) return false;
        const double scale = projection->kind == ARGAND_SPATIAL_PERSPECTIVE ? -view[i].z : 1;
        h[i] = quick_score(view[i].x,screen.denominator.x,slope_x,scale,&eh[i]);
        v[i] = quick_score(view[i].y,screen.denominator.y,slope_y,scale,&ev[i]);
    }
    out->divisor = (ArgandSpatialPair){0,0};
    out->divisor_error = 0;
    for (unsigned i = 0; i < 3; ++i) {
        const unsigned j = (i+1)%3, k = (i+2)%3;
        const ArgandSpatialPair first = pair_multiply(h[j],v[k]), second = pair_multiply(h[k],v[j]);
        out->weight[i] = pair_add(first,pair_negate(second));
        out->error[i] = 2*PAIR*(fabs(first.high)+fabs(second.high)) +
            2*(fabs(h[j].high)*ev[k]+fabs(v[k].high)*eh[j]+eh[j]*ev[k]+
               fabs(h[k].high)*ev[j]+fabs(v[j].high)*eh[k]+eh[k]*ev[j]);
        out->divisor_error += out->error[i]+PAIR*(fabs(out->divisor.high)+fabs(out->weight[i].high));
        out->divisor = pair_add(out->divisor,out->weight[i]);
    }
    return fabs(out->divisor.high) > 4*out->divisor_error;
}

bool argand_spatial_quick_mean(const ArgandSpatialQuick *quick, double a, double b, double c, double *out)
{
    const double values[3] = {a,b,c};
    ArgandSpatialPair sum = {0,0};
    double error = 0;
    for (unsigned i = 0; i < 3; ++i) {
        if (!mild(values[i])) return false;
        const ArgandSpatialPair term = pair_multiply(quick->weight[i],(ArgandSpatialPair){values[i],0});
        error += quick->error[i]*fabs(values[i])+PAIR*(fabs(sum.high)+2*fabs(term.high));
        sum = pair_add(sum,term);
    }
    const double first = sum.high/quick->divisor.high;
    const ArgandSpatialPair left = pair_add(sum,pair_negate(pair_multiply(quick->divisor,(ArgandSpatialPair){first,0})));
    const ArgandSpatialPair mean = pair_sum(first,left.high/quick->divisor.high);
    const double size = fabs(mean.high);
    if (!(size > 1e-200) || !(size < 1e200)) return false;
    const double bound = SLACK*(QUOTIENT*size+2*(error+size*quick->divisor_error)/fabs(quick->divisor.high));
    if (mean.high+(mean.low+bound) != mean.high || mean.high+(mean.low-bound) != mean.high) return false;
    *out = mean.high;
    return true;
}

bool argand_spatial_ray_weights(const ArgandSpatialProjection *projection, ArgandSpatialScreenRatio screen,
                                const ArgandVec3 view[3], ArgandSpatialWeights *weights)
{
    ArgandSpatialExact horizontal[3], vertical[3];
    ray_scores(projection, view, screen.numerator.x, screen.denominator.x, true, horizontal);
    ray_scores(projection, view, screen.numerator.y, screen.denominator.y, false, vertical);
    return argand_spatial_intersect_weights(horizontal, vertical, weights) &&
        !weights->value[0].negative && !weights->value[1].negative && !weights->value[2].negative;
}

static ArgandSpatialHit hit_value(const ArgandSpatialPickTriangle *triangle, size_t index,
                               const ArgandSpatialWeights *weights, const ArgandSpatialExact *depth)
{
    ArgandSpatialExact x, y;
    const ArgandVec3 *view = triangle->view;
    const ArgandSpatialExact *divisor = &weights->divisor;
    argand_spatial_weighted(weights, view[0].x, view[1].x, view[2].x, &x);
    argand_spatial_weighted(weights, view[0].y, view[1].y, view[2].y, &y);
    const double at = argand_spatial_exact_quotient(depth, divisor);
    return (ArgandSpatialHit){
        .object_id = triangle->object_id, .primitive_id = triangle->primitive_id,
        .triangle_index = index,
        .view = {argand_spatial_exact_quotient(&x, divisor), argand_spatial_exact_quotient(&y, divisor), -at},
        .weights = argand_spatial_weights_value(weights),
        .depth = at
    };
}

bool argand_spatial_nearest_weights(const ArgandSpatialProjection *projection, ArgandSpatialScreenRatio screen,
                               const ArgandSpatialPickTriangle *triangles, const ArgandSpatialScreenBounds *bounds,
                               size_t count, size_t *index, ArgandSpatialWeights *selected,
                               ArgandSpatialExact *best_depth)
{
    return argand_spatial_nearest_weights_after(projection, screen, triangles, bounds, count, NULL, NULL, 0,
                                                index, selected, best_depth);
}

bool argand_spatial_nearest_weights_after(const ArgandSpatialProjection *projection, ArgandSpatialScreenRatio screen,
                               const ArgandSpatialPickTriangle *triangles, const ArgandSpatialScreenBounds *bounds,
                               size_t count, const ArgandSpatialExact *floor_depth,
                               const ArgandSpatialExact *floor_divisor, size_t floor_index, size_t *index,
                               ArgandSpatialWeights *selected, ArgandSpatialExact *best_depth)
{
    return argand_spatial_nearest_candidate(projection, screen, triangles, bounds, NULL, count, floor_depth,
                                            floor_divisor, floor_index, index, selected, best_depth);
}

/* One candidate through the exact test. The nearest wins; of equals, the
 * lowest index, whatever order candidates are considered in. */
static bool consider(const ArgandSpatialProjection *projection, ArgandSpatialScreenRatio screen,
                     const ArgandSpatialPickTriangle *triangles, size_t i, const ArgandSpatialExact *floor_depth,
                     const ArgandSpatialExact *floor_divisor, size_t floor_index, bool found, size_t *index,
                     ArgandSpatialWeights *selected, ArgandSpatialExact *best_depth)
{
    const ArgandVec3 *view = triangles[i].view;
    ArgandSpatialWeights weights;
    if (!argand_spatial_ray_weights(projection, screen, view, &weights)) return false;
    ArgandSpatialExact depth;
    argand_spatial_weighted(&weights, -view[0].z, -view[1].z, -view[2].z, &depth);
    if (argand_spatial_exact_compare_scaled(&depth, &weights.divisor, projection->near_depth) < 0 ||
        argand_spatial_exact_compare_scaled(&depth, &weights.divisor, projection->far_depth) > 0) return false;
    if (floor_depth) {
        const int order = argand_spatial_compare_ratios(&depth, &weights.divisor, floor_depth, floor_divisor);
        if (order < 0 || (!order && i <= floor_index)) return false;
    }
    if (found) {
        const int order = argand_spatial_compare_ratios(&depth, &weights.divisor, best_depth, &selected->divisor);
        if (order > 0 || (!order && i > *index)) return false;
    }
    argand_spatial_exact_copy(best_depth, &depth);
    argand_spatial_exact_copy(&selected->divisor, &weights.divisor);
    for (unsigned j = 0; j < 3; ++j) argand_spatial_exact_copy(&selected->value[j], &weights.value[j]);
    *index = i;
    return true;
}

bool argand_spatial_nearest_candidate(const ArgandSpatialProjection *projection, ArgandSpatialScreenRatio screen,
                               const ArgandSpatialPickTriangle *triangles, const ArgandSpatialScreenBounds *bounds,
                               const uint32_t *candidates, size_t count, const ArgandSpatialExact *floor_depth,
                               const ArgandSpatialExact *floor_divisor, size_t floor_index, size_t *index,
                               ArgandSpatialWeights *selected, ArgandSpatialExact *best_depth)
{
    /* The screen bounds and this grid center use the same monotone rounding.
     * The exact ratio is still needed for triangle and depth predicates. */
    const ArgandSpatialScreen rounded = {.x=screen.numerator.x/screen.denominator.x,
                                      .y=screen.numerator.y/screen.denominator.y};
    bool found = false;
    /* Whatever is nearest by the estimate goes first, so the rest can be
     * left out as certainly behind it without their exact arithmetic. */
    size_t first = count;
    double best_high = INFINITY, first_high = INFINITY;
    if (count > 1 && !floor_depth)
        for (size_t at = 0; at < count; ++at) {
            const size_t i = candidates ? candidates[at] : at;
            if (bounds && argand_spatial_outside(&bounds[i],rounded)) continue;
            const ArgandSpatialEstimate estimate = argand_spatial_estimate(projection, screen, triangles[i].view);
            if (!estimate.miss && estimate.ranged && estimate.low >= projection->near_depth && estimate.high < first_high) {
                first_high = estimate.high;
                first = at;
            }
        }
    if (first < count) {
        const size_t i = candidates ? candidates[first] : first;
        found = consider(projection, screen, triangles, i, floor_depth, floor_divisor, floor_index, false,
                         index, selected, best_depth);
        if (found) best_high = first_high;
    }
    for (size_t at = 0; at < count; ++at) {
        const size_t i = candidates ? candidates[at] : at;
        if (at == first || (bounds && argand_spatial_outside(&bounds[i],rounded))) continue;
        const ArgandSpatialEstimate estimate = argand_spatial_estimate(projection, screen, triangles[i].view);
        if (estimate.miss || (found && estimate.ranged && estimate.low > best_high)) continue;
        if (consider(projection, screen, triangles, i, floor_depth, floor_divisor, floor_index, found,
                     index, selected, best_depth)) {
            found = true;
            best_high = estimate.ranged ? estimate.high : INFINITY;
        }
    }
    return found;
}

ArgandResult argand_spatial_pick(const ArgandSpatialProjection *projection, ArgandSpatialScreen screen,
                                 const ArgandSpatialPickTriangle *triangles, size_t count,
                                 bool *hit, ArgandSpatialHit *out)
{
    if (!projection || (count && !triangles) || !hit || !out)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (count > SIZE_MAX/sizeof(triangles[0])) return ARGAND_RESULT_OUT_OF_RANGE;
    fenv_t saved;
    const ArgandResult status = argand_spatial_begin_projection(projection, &saved);
    if (status != ARGAND_RESULT_OK) return status;
    if (!argand_spatial_screen_finite(screen)) return argand_spatial_end_projection(&saved, ARGAND_RESULT_INVALID_ARGUMENT);
    for (size_t i = 0; i < count; ++i)
        for (unsigned j = 0; j < 3; ++j)
            if (!argand_spatial_finite_vec(triangles[i].view[j]))
                return argand_spatial_end_projection(&saved, ARGAND_RESULT_INVALID_ARGUMENT);
    ArgandSpatialWeights selected;
    ArgandSpatialExact depth;
    size_t index;
    const ArgandSpatialScreenRatio ray = {screen,{.x=1,.y=1}};
    const bool found = argand_spatial_screen_inside(screen) &&
        argand_spatial_nearest_weights(projection, ray, triangles, NULL, count, &index, &selected, &depth);
    ArgandSpatialHit value;
    if (found) value = hit_value(&triangles[index], index, &selected, &depth);
    if (!argand_finish_standard_fp(&saved)) return ARGAND_RESULT_OUT_OF_RANGE;
    *hit = found;
    if (found) *out = value;
    return ARGAND_RESULT_OK;
}
