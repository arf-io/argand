#include "simulation_wide_internal.h"
#include "spatial_geometry_internal.h"

#define ArgandSpatialExact ArgandSimulationWide
#define ARGAND_SPATIAL_EXACT_LIMBS ARGAND_SIMULATION_WIDE_LIMBS
#define ARGAND_EXACT_ARITHMETIC_ONLY
#define argand_spatial_exact_number argand_simulation_wide_number
#define argand_spatial_exact_copy argand_simulation_wide_copy
#define argand_spatial_exact_add argand_simulation_wide_add
#define argand_spatial_exact_subtract argand_simulation_wide_subtract
#define argand_spatial_exact_multiply argand_simulation_wide_multiply
#define argand_spatial_exact_quotient argand_simulation_wide_quotient
#include "spatial_exact_impl.h"
#undef argand_spatial_exact_quotient
#undef argand_spatial_exact_multiply
#undef argand_spatial_exact_subtract
#undef argand_spatial_exact_add
#undef argand_spatial_exact_copy
#undef argand_spatial_exact_number
#undef ARGAND_EXACT_ARITHMETIC_ONLY
#undef ARGAND_EXACT_LINKAGE
#undef ARGAND_SPATIAL_EXACT_LIMBS
#undef ArgandSpatialExact

unsigned argand_simulation_multiply_limbs(uint32_t *out, const uint32_t *a, unsigned a_count,
                                          const uint32_t *b, unsigned b_count)
{
    return multiply_limbs(out,a,a_count,b,b_count);
}

int argand_simulation_compare_limbs(const uint32_t *a, unsigned a_count, int a_offset,
                                    const uint32_t *b, unsigned b_count, int b_offset)
{
    return magnitude_order(a,a_count,a_offset,b,b_count,b_offset);
}

static void norm_square(const ArgandSpatialExact n[3], ArgandSimulationWide *out)
{
    argand_simulation_wide_number(out,0,0);
    for (unsigned i=0;i<3;++i) {
        ArgandSimulationWide value, squared, sum;
        argand_simulation_widen(&value,&n[i]);
        argand_simulation_wide_multiply(&squared,&value,&value);
        argand_simulation_wide_add(&sum,out,&squared);
        argand_simulation_wide_copy(out,&sum);
    }
}

bool argand_simulation_norm_within(const ArgandSpatialExact n[3], const ArgandSpatialExact *limit)
{
    ArgandSimulationWide squared, radius, bound;
    norm_square(n,&squared);
    argand_simulation_widen(&radius,limit);
    argand_simulation_wide_multiply(&bound,&radius,&radius);
    return compare_magnitude(&squared,&bound)<=0;
}

static int compare_squared_midpoint(const ArgandSimulationWide *squared, const ArgandSimulationWide *divisor,
                                     const ArgandSimulationWide *shift, bool reversed,
                                     const ArgandSimulationWide *radical_squared, double lower, double upper)
{
    ArgandSimulationWide a, b, midpoint, square, scaled;
    argand_simulation_wide_number(&a,lower,-1);
    argand_simulation_wide_number(&b,upper,-1);
    if (shift) {
        argand_simulation_wide_add(&scaled,&a,&b);
        scaled.negative = reversed;
        argand_simulation_wide_add(&midpoint,&scaled,shift);
        if (midpoint.negative) return reversed ? -1 : 1;
    } else argand_simulation_wide_add(&midpoint,&a,&b);
    argand_simulation_wide_multiply(&square,&midpoint,&midpoint);
    argand_simulation_wide_multiply(&scaled,&square,divisor);
    if (radical_squared && radical_squared->count) {
        argand_simulation_wide_subtract(&midpoint,squared,&scaled);
        const int sign = midpoint.negative ? -1 : 1;
        if (!midpoint.count || midpoint.negative==radical_squared->negative)
            return radical_squared->negative ? -1 : 1;
        argand_simulation_wide_multiply(&square,&midpoint,&midpoint);
        return sign*compare_magnitude(&square,radical_squared);
    }
    const int order = compare_magnitude(squared,&scaled);
    return reversed ? -order : order;
}

static double round_squared_norm(const ArgandSimulationWide *squared, const ArgandSimulationWide *divisor,
                                 const ArgandSimulationWide *shift, bool reversed,
                                 const ArgandSimulationWide *radical_squared, double estimate)
{
    if (!squared->count && !shift) return 0;
    /* The input norm is bounded by the angular step or quaternion unit
     * range. Refine its finite estimate by exact squared midpoints. */
    double candidate = estimate;
    for (;;) {
        const bool odd = odd_significand(candidate);
        if (candidate>0) {
            const double lower = nextafter(candidate,0);
            const int order = compare_squared_midpoint(squared,divisor,shift,reversed,radical_squared,lower,candidate);
            if (order<0 || (order==0 && odd)) {
                candidate = lower;
                continue;
            }
        }
        const double upper = nextafter(candidate,INFINITY);
        const int order = compare_squared_midpoint(squared,divisor,shift,reversed,radical_squared,candidate,upper);
        if (order<0 || (order==0 && !odd)) return candidate;
        candidate = upper;
    }
}

double argand_simulation_round_norm(const ArgandSpatialExact n[3], const ArgandSpatialExact *unit, double estimate)
{
    ArgandSimulationWide squared, radius, divisor;
    norm_square(n,&squared);
    argand_simulation_widen(&radius,unit);
    argand_simulation_wide_multiply(&divisor,&radius,&radius);
    return round_squared_norm(&squared,&divisor,NULL,false,NULL,estimate);
}

static void subtract_squared_angle(const ArgandSimulationWide *squared, const ArgandSimulationWide *divisor,
                                   const ArgandSimulationWide *angle, ArgandSimulationWide *difference)
{
    ArgandSimulationWide power, scaled;
    argand_simulation_wide_multiply(&power,angle,angle);
    argand_simulation_wide_multiply(&scaled,&power,divisor);
    argand_simulation_wide_subtract(difference,squared,&scaled);
}

static void scaled_wide_ratio(ArgandSimulationWide *n, const ArgandSimulationWide *d, ArgandSpatialExact *out)
{
    const int shift = n->offset+(int)n->count-d->offset-(int)d->count;
    n->offset -= shift;
    argand_spatial_exact_number(out,argand_simulation_wide_quotient(n,d),32*shift);
}

double argand_simulation_round_parallel_angle(const ArgandSpatialExact n[3], const ArgandSpatialExact *unit,
                                              const ArgandSpatialExact *initial, double angle_sum,
                                              bool opposite, bool *reversed)
{
    ArgandSimulationWide squared, radius, divisor, shift;
    norm_square(n,&squared);
    argand_simulation_widen(&radius,unit);
    argand_simulation_wide_multiply(&divisor,&radius,&radius);
    argand_simulation_widen(&shift,initial);
    shift.negative = !opposite;
    *reversed = false;
    double estimate = angle_sum;
    if (opposite) {
        ArgandSimulationWide difference, sum, denominator;
        subtract_squared_angle(&squared,&divisor,&shift,&difference);
        if (!difference.count) return 0;
        *reversed = difference.negative;
        difference.negative = false;
        /* Rationalize |increment-initial| to seed the midpoint
         * search even when the rounded angles are equal. */
        argand_simulation_wide_number(&sum,estimate,0);
        argand_simulation_wide_multiply(&denominator,&sum,&divisor);
        estimate = argand_simulation_wide_quotient(&difference,&denominator);
    }
    return round_squared_norm(&squared,&divisor,&shift,*reversed,NULL,estimate);
}

void argand_simulation_angle_residual(const ArgandSpatialExact n[3], const ArgandSpatialExact *unit,
                                      const ArgandSpatialExact *initial, double angle_sum, ArgandSpatialExact *out)
{
    ArgandSimulationWide radius, divisor, starting, squared, difference, sum, denominator;
    argand_simulation_widen(&radius,unit);
    argand_simulation_wide_multiply(&divisor,&radius,&radius);
    argand_simulation_widen(&starting,initial);
    norm_square(n,&squared);
    subtract_squared_angle(&squared,&divisor,&starting,&difference);
    if (!difference.count) {
        argand_spatial_exact_number(out,0,0);
        return;
    }
    argand_simulation_wide_number(&sum,angle_sum,0);
    argand_simulation_wide_multiply(&denominator,&sum,&divisor);
    scaled_wide_ratio(&difference,&denominator,out);
}

static ARGAND_SIMULATION_NOINLINE void add_axis_component(const ArgandSpatialExact *term, const ArgandSpatialExact *axis_term,
                               const ArgandSimulationWide *q, const ArgandSimulationWide *root, ArgandSpatialExact *out)
{
    ArgandSimulationWide x, k, weighted, sum;
    argand_simulation_widen(&x,term);
    argand_simulation_widen(&k,axis_term);
    if (x.negative==k.negative || !x.count || !k.count) {
        argand_simulation_wide_multiply(&weighted,&x,root);
        argand_simulation_wide_add(&sum,&weighted,&k);
        scaled_wide_ratio(&sum,root,out);
        return;
    }

    /* For opposite signs, rationalize x+k/sqrt(q) with exact
     * squares. Rounding the positive denominator preserves the
     * significant bits of the residual, even at cancellation. */
    ArgandSimulationWide square, difference, denominator;
    argand_simulation_wide_multiply(&square,&x,&x);
    argand_simulation_wide_multiply(&weighted,&square,q);
    argand_simulation_wide_multiply(&square,&k,&k);
    argand_simulation_wide_subtract(&difference,&weighted,&square);
    difference.negative ^= x.negative;
    x.negative = k.negative = false;
    argand_simulation_wide_multiply(&weighted,&x,root);
    argand_simulation_wide_add(&sum,&weighted,&k);
    argand_simulation_wide_multiply(&denominator,&sum,root);
    scaled_wide_ratio(&difference,&denominator,out);
}

static ARGAND_SIMULATION_NOINLINE void tiny_axis_weights(const ArgandSpatialExact turn[3], ArgandVec3 initial_axis,
                                                         double angle, const ArgandSpatialExact *unit,
                                                         ArgandSimulationWide *q, ArgandSimulationWide *root,
                                                         ArgandSpatialExact weights[3])
{
    ArgandSpatialExact axis[3], cross[3], angle_value, half;
    argand_simulation_exact_vec(initial_axis,axis);
    argand_exact_cross(turn,axis,cross);
    argand_spatial_exact_number(&angle_value,angle,0);
    argand_spatial_exact_number(&half,.5,0);
    ArgandSimulationWide scaled, one;
    norm_square(axis,q);
    const int shift = (q->offset+(int)q->count)/2;
    argand_simulation_wide_copy(&scaled,q);
    scaled.offset -= 2*shift;
    argand_simulation_wide_number(&one,1,0);
    const double length = sqrt(argand_simulation_wide_quotient(&scaled,&one));
    argand_simulation_wide_number(root,length,32*shift);

    for (unsigned i=0;i<3;++i) {
        ArgandSpatialExact before, twist, sum;
        argand_spatial_exact_multiply(&before,&axis[i],unit);
        argand_spatial_exact_multiply(&twist,&cross[i],&half);
        argand_spatial_exact_add(&sum,&before,&twist);
        argand_spatial_exact_multiply(&weights[i],&sum,&angle_value);
    }
}

void argand_simulation_tiny_vector(const ArgandSpatialExact turn[3], ArgandVec3 initial_axis, double angle,
                                   const ArgandSpatialExact *unit, ArgandSpatialExact out[3])
{
    ArgandSimulationWide q, root;
    ArgandSpatialExact weights[3];
    tiny_axis_weights(turn,initial_axis,angle,unit,&q,&root,weights);
    for (unsigned i=0;i<3;++i) add_axis_component(&turn[i],&weights[i],&q,&root,&out[i]);
}

typedef struct TinyAngleTerms {
    ArgandSimulationWide squared, divisor, radical_squared;
} TinyAngleTerms;

static ARGAND_SIMULATION_NOINLINE void tiny_angle_terms(const ArgandSpatialExact turn[3], ArgandVec3 initial_axis,
                                                        double angle, const ArgandSpatialExact *unit, TinyAngleTerms *out)
{
    /* For a=turn/unit and b=angle*axis/|axis|, the squared angle through
     * fourth order is |a+b|^2-|a×b|^2/12. Keep the initial axis norm as
     * a square root, so a rounded unit vector cannot move a midpoint. */
    ArgandSpatialExact axis[3], cross[3], dot;
    argand_simulation_exact_vec(initial_axis,axis);
    argand_exact_cross(turn,axis,cross);
    argand_exact_dot(turn,axis,&dot);
    ArgandSimulationWide twelve, coefficient, start, start_squared, q, radius, base;
    ArgandSimulationWide term, scaled, sum;
    argand_simulation_wide_number(&twelve,12,0);
    argand_simulation_wide_number(&start,angle,0);
    argand_simulation_wide_multiply(&start_squared,&start,&start);
    norm_square(axis,&q);
    argand_simulation_widen(&radius,unit);
    argand_simulation_wide_multiply(&scaled,&radius,&radius);
    argand_simulation_wide_multiply(&base,&scaled,&q);
    argand_simulation_wide_multiply(&out->divisor,&base,&twelve);

    norm_square(turn,&scaled);
    argand_simulation_wide_multiply(&term,&scaled,&q);
    argand_simulation_wide_multiply(&scaled,&start_squared,&base);
    argand_simulation_wide_add(&sum,&term,&scaled);
    argand_simulation_wide_multiply(&scaled,&sum,&twelve);
    norm_square(cross,&term);
    argand_simulation_wide_multiply(&sum,&term,&start_squared);
    argand_simulation_wide_subtract(&out->squared,&scaled,&sum);

    argand_simulation_wide_number(&coefficient,24,0);
    argand_simulation_widen(&scaled,&dot);
    argand_simulation_wide_multiply(&sum,&start,&scaled);
    argand_simulation_wide_multiply(&scaled,&sum,&radius);
    argand_simulation_wide_multiply(&sum,&scaled,&coefficient);
    argand_simulation_wide_multiply(&scaled,&sum,&sum);
    argand_simulation_wide_multiply(&out->radical_squared,&scaled,&q);
    out->radical_squared.negative = sum.negative;
}

double argand_simulation_round_tiny_angle(const ArgandSpatialExact turn[3], ArgandVec3 initial_axis, double angle,
                                          const ArgandSpatialExact *unit, double estimate)
{
    TinyAngleTerms terms;
    tiny_angle_terms(turn,initial_axis,angle,unit,&terms);
    return round_squared_norm(&terms.squared,&terms.divisor,NULL,false,&terms.radical_squared,estimate);
}
