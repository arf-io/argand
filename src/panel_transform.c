#include "panel_transform_internal.h"

#include "animation_internal.h"
#include "color_internal.h"
#include "fp_environment_internal.h"

#include <fenv.h>
#include <float.h>
#include <math.h>
#include "argand_math.h"

#if defined(__clang__) && !defined(__wasm__)
#pragma STDC FENV_ACCESS ON
#elif defined(_MSC_VER)
#pragma fenv_access(on)
#endif

bool argand_panel_begin_geometry(fenv_t *saved)
{
    return argand_begin_standard_fp(saved);
}

bool argand_panel_finish_geometry(const fenv_t *saved)
{
    return argand_finish_standard_fp(saved);
}

static bool point_finite(ArgandPoint point)
{
    return isfinite(point.x) && isfinite(point.y);
}

static bool pose_valid(const ArgandPanelPose *pose)
{
    return point_finite(pose->anchor) && point_finite(pose->offset) &&
        point_finite(pose->scale) && isfinite(pose->turns) && argand_unit_interval(pose->opacity);
}

static ArgandPoint rotation(double turns)
{
    turns = remainder(turns,1);
    const double absolute = fabs(turns);
    const bool behind = absolute > .25;
    const double quadrant = behind ? .5-absolute : absolute;
    const bool swap = quadrant > .125;
    const double octant = swap ? .25-quadrant : quadrant;
    const double angle = octant * 6.28318530717958647692;
    ArgandPoint unit = {1,0};
    if (octant == .125) {
        const double diagonal = sqrt(.5);
        unit = (ArgandPoint){diagonal,diagonal};
    } else if (octant) {
        unit = (ArgandPoint){argand_cos(angle),argand_sin(angle)};
    }
    const double cosine = swap ? unit.y : unit.x;
    const double sine = swap ? unit.x : unit.y;
    return (ArgandPoint){behind ? -cosine : cosine,copysign(sine,turns)};
}

static void add_product(ArgandScaledSum *sum, double a, double b)
{
    if (a && b) argand_scaled_add_product(sum,argand_scaled_term(a,0),argand_scaled_term(b,0));
}

static void add_triple(ArgandScaledSum *sum, double a, double b, double c)
{
    if (!a || !b || !c) return;
    const ArgandScaledTerm first = argand_scaled_term(a,0), second = argand_scaled_term(b,0), third = argand_scaled_term(c,0);
    const int exponent = first.exponent+second.exponent;
    const double high = first.fraction*second.fraction;
    argand_scaled_add_product(sum,argand_scaled_term(high,exponent),third);
    argand_scaled_add_product(sum,argand_scaled_term(fma(first.fraction,second.fraction,-high),exponent),third);
}

static double sum_double(const ArgandScaledSum *sum)
{
    static const ArgandScaledSum unit = {.partials={{.5,1}},.count=1};
    return argand_scaled_quotient(sum,&unit,unit.partials[0]);
}

static double divide_for_cell(const ArgandScaledSum *sum, const ArgandPanelAxis *axis)
{
    const double value = argand_scaled_quotient(sum,&axis->divisor,axis->approximate_divisor);
    /* Nearest rounding can cross a representable integer boundary
     * only by landing on that boundary. Preserve the source cell. */
    if (isfinite(value) && floor(value) == value &&
        argand_scaled_compare_boundary(sum,&axis->divisor,value) < 0) return nextafter(value,-INFINITY);
    return value;
}

static void prepare_axis(ArgandPanelAxis *axis, ArgandPoint rotation, double scale, double anchor)
{
    /* Invert the same binary rotation matrix used for forward projection.
     * Its determinant is cosine²+sine², which may differ from one. */
    add_triple(&axis->divisor,scale,rotation.x,rotation.x);
    add_triple(&axis->divisor,scale,rotation.y,rotation.y);
    axis->approximate_divisor = argand_scaled_value(&axis->divisor);
    argand_scaled_add_sum(&axis->origin,&axis->divisor,argand_scaled_term(anchor,0));
}

ArgandResult argand_panel_basis(const ArgandPanelPose *pose, ArgandPanelBasis *out)
{
    fenv_t saved;
    if (!argand_panel_begin_geometry(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    if (!pose_valid(pose)) {
        (void)argand_panel_finish_geometry(&saved);
        return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    if (!pose->opacity || !pose->scale.x || !pose->scale.y) {
        if (!argand_panel_finish_geometry(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
        *out = (ArgandPanelBasis){0};
        return ARGAND_RESULT_OK;
    }
    const ArgandPoint rot = rotation(pose->turns);
    ArgandPanelBasis basis = {.cosine=rot.x,.sine=rot.y,.drawable=true};
    prepare_axis(&basis.x,rot,pose->scale.x,pose->anchor.x);
    prepare_axis(&basis.y,rot,pose->scale.y,pose->anchor.y);
    ArgandScaledSum *x = &basis.x.origin, *y = &basis.y.origin;
    /* Rotate destination minus the placed anchor before scaling. The
     * precomputed numerator also contains the source anchor term. */
    add_product(x,-rot.x,pose->anchor.x);
    add_product(x,-rot.x,pose->offset.x);
    add_product(x,-rot.y,pose->anchor.y);
    add_product(x,-rot.y,pose->offset.y);
    add_product(y,rot.y,pose->anchor.x);
    add_product(y,rot.y,pose->offset.x);
    add_product(y,-rot.x,pose->anchor.y);
    add_product(y,-rot.x,pose->offset.y);
    if (!argand_panel_finish_geometry(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    *out = basis;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_panel_inverse_point(const ArgandPanelBasis *basis, ArgandPoint destination, ArgandPoint *out)
{
    ArgandScaledSum x = basis->x.origin, y = basis->y.origin;
    add_product(&x,basis->cosine,destination.x);
    add_product(&x,basis->sine,destination.y);
    add_product(&y,basis->cosine,destination.y);
    add_product(&y,-basis->sine,destination.x);
    const ArgandPoint source = {divide_for_cell(&x,&basis->x),divide_for_cell(&y,&basis->y)};
    if (!point_finite(source)) return ARGAND_RESULT_OUT_OF_RANGE;
    *out = source;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_panel_source_cell(ArgandPanelPixel pixel, ArgandCellRect region, ArgandCellPoint *out, bool *inside)
{
    fenv_t saved;
    if (!argand_panel_begin_geometry(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    const bool valid = point_finite(pixel.source) && argand_unit_interval(pixel.opacity);
    const bool covered = valid && pixel.opacity > 0 &&
        pixel.source.x >= 0 && pixel.source.y >= 0 &&
        pixel.source.x < region.size.columns && pixel.source.y < region.size.rows;
    ArgandCellPoint source = {0};
    if (covered) {
        /* Force the conversions inside the geometry scope. AArch64 GCC
         * otherwise moves them past the restore, where they raise FE_INEXACT. */
        const volatile int32_t column = (int32_t)pixel.source.x;
        const volatile int32_t row = (int32_t)pixel.source.y;
        source = (ArgandCellPoint){region.origin.x + column, region.origin.y + row};
    }
    if (!argand_panel_finish_geometry(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    if (!valid) return ARGAND_RESULT_INVALID_ARGUMENT;
    *inside = covered;
    if (covered) *out = source;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_panel_project_point(const ArgandPanelPose *pose, ArgandPoint source, ArgandPoint *out)
{
    if (!pose || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    fenv_t saved;
    if (!argand_panel_begin_geometry(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    if (!pose_valid(pose) || !point_finite(source)) {
        (void)argand_panel_finish_geometry(&saved);
        return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    const ArgandPoint rot = rotation(pose->turns);
    ArgandScaledSum x = {0}, y = {0};
    add_triple(&x,rot.x,pose->scale.x,source.x);
    add_triple(&x,-rot.x,pose->scale.x,pose->anchor.x);
    add_triple(&x,-rot.y,pose->scale.y,source.y);
    add_triple(&x,rot.y,pose->scale.y,pose->anchor.y);
    argand_scaled_add(&x,argand_scaled_term(pose->anchor.x,0));
    argand_scaled_add(&x,argand_scaled_term(pose->offset.x,0));
    add_triple(&y,rot.y,pose->scale.x,source.x);
    add_triple(&y,-rot.y,pose->scale.x,pose->anchor.x);
    add_triple(&y,rot.x,pose->scale.y,source.y);
    add_triple(&y,-rot.x,pose->scale.y,pose->anchor.y);
    argand_scaled_add(&y,argand_scaled_term(pose->anchor.y,0));
    argand_scaled_add(&y,argand_scaled_term(pose->offset.y,0));
    const ArgandPoint point = {sum_double(&x),sum_double(&y)};
    const bool finite = point_finite(point);
    if (!argand_panel_finish_geometry(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    if (!finite) return ARGAND_RESULT_OUT_OF_RANGE;
    *out = point;
    return ARGAND_RESULT_OK;
}

static ArgandPoint mix_point(ArgandPoint a, ArgandPoint b, double weight)
{
    return (ArgandPoint){argand_animation_mix(a.x,b.x,weight),argand_animation_mix(a.y,b.y,weight)};
}

ArgandResult argand_panel_pose_at(const ArgandPanelTransition *transition, ArgandTimeUs elapsed_us,
                         ArgandMotionPolicy motion, ArgandPanelPose *out)
{
    if (!transition || !out ||
        transition->easing < ARGAND_LINEAR || transition->easing > ARGAND_BOUNCE_OUT ||
        (motion != ARGAND_MOTION_FULL && motion != ARGAND_MOTION_REDUCED))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (transition->duration_us > UINT64_MAX-transition->delay_us) return ARGAND_RESULT_OUT_OF_RANGE;
    fenv_t saved;
    if (!argand_panel_begin_geometry(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    if (!pose_valid(&transition->from) || !pose_valid(&transition->to)) {
        (void)argand_panel_finish_geometry(&saved);
        return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    ArgandAnimationSample sample;
    argand_animation_timing(elapsed_us,transition->delay_us,transition->duration_us,ARGAND_ONCE,&sample);
    double weight;
    const ArgandStatus result = argand_ease(transition->easing,
                                            motion == ARGAND_MOTION_REDUCED ? 1 : sample.progress, &weight);
    if (result != ARGAND_OK) {
        (void)argand_panel_finish_geometry(&saved);
        return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    const ArgandPanelPose a = transition->from, b = transition->to;
    const ArgandPanelPose pose = {
        .anchor=mix_point(a.anchor,b.anchor,weight),
        .offset=mix_point(a.offset,b.offset,weight),
        .scale=mix_point(a.scale,b.scale,weight),
        .turns=argand_animation_mix(a.turns,b.turns,weight),
        .opacity=argand_animation_mix(a.opacity,b.opacity,weight)
    };
    const bool valid = pose_valid(&pose);
    if (!argand_panel_finish_geometry(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    if (!valid) return ARGAND_RESULT_OUT_OF_RANGE;
    *out = pose;
    return ARGAND_RESULT_OK;
}
