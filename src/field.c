#include <argand/field.h>

#include "animation_internal.h"
#include "fp_environment_internal.h"
#include "paint_internal.h"
/* Four dyadic spatial products, bias, clock adjustment and radian
 * conversion fit here even before adjacent partials are merged. */
#define ARGAND_SCALED_SUM_CAPACITY 112
#include "scaled_ticks_internal.h"
#include "field_square_internal.h"

#include <float.h>
#include <math.h>
#include "argand_math.h"

#if defined(__clang__) && !defined(__wasm__)
#pragma STDC FENV_ACCESS ON
#elif defined(_MSC_VER)
#pragma fenv_access(on)
#endif

static const double turn_radians = 0x1.921fb54442d18p+2;

ArgandRippleField argand_ripple_field_default(void)
{
    return (ArgandRippleField){.aspect={1,1},.last_radius=12,.width=1,.peak=1,.lifetime_us=1000000,
                               .rings=1,.falloff=ARGAND_OPTICAL_GAUSSIAN,.fade=ARGAND_EASE_IN};
}

ArgandWaveField argand_wave_field_default(void)
{
    return (ArgandWaveField){.cycles_per_unit={.125,0},.period_us=1200000};
}

static bool optical_valid(ArgandOpticalFalloff falloff)
{
    return falloff >= ARGAND_OPTICAL_LINEAR && falloff <= ARGAND_OPTICAL_INVERSE_QUADRATIC;
}

static double inverse_quadratic(ArgandScaledTerm distance, double peak, double fade)
{
    const ArgandScaledTerm unit = {.5,1};
    ArgandScaledSum numerator = {0}, divisor = {.partials={unit},.count=1};
    argand_scaled_add_product(&divisor,distance,distance);
    argand_scaled_add_product(&numerator,argand_scaled_term(peak,0),argand_scaled_term(fade,0));
    return argand_scaled_quotient(&numerator,&divisor,argand_scaled_value(&divisor));
}

static double optical_weight(ArgandOpticalFalloff falloff, double distance)
{
    if (falloff == ARGAND_OPTICAL_LINEAR) return distance < 1 ? 1-distance : 0;
    if (falloff == ARGAND_OPTICAL_GAUSSIAN) return distance < 40 ? argand_exp(-.5*distance*distance) : 0;
    if (!isfinite(distance)) return 0;
    return inverse_quadratic(argand_scaled_term(distance,0),1,1);
}

ArgandResult argand_optical_falloff(ArgandOpticalFalloff falloff, double distance, double *out)
{
    if (!out || !optical_valid(falloff)) return ARGAND_RESULT_INVALID_ARGUMENT;
    fenv_t saved;
    if (!argand_begin_standard_fp(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    const bool valid = distance >= 0 && isfinite(distance);
    const double weight = valid ? optical_weight(falloff,distance) : 0;
    if (!argand_finish_standard_fp(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    if (!valid) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = weight;
    return ARGAND_RESULT_OK;
}

static bool finite_point(ArgandPoint p)
{
    return isfinite(p.x) && isfinite(p.y);
}

static ArgandResult validate_field(const ArgandField *field, ArgandMotionPolicy motion)
{
    if (!field || (motion != ARGAND_MOTION_FULL && motion != ARGAND_MOTION_REDUCED)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (field->kind == ARGAND_FIELD_WAVE) {
        const ArgandWaveField *wave = &field->as.wave;
        return finite_point(wave->origin) && finite_point(wave->cycles_per_unit) && isfinite(wave->phase_turns) ?
            ARGAND_RESULT_OK : ARGAND_RESULT_INVALID_ARGUMENT;
    }
    if (field->kind != ARGAND_FIELD_RIPPLE) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandRippleField *r = &field->as.ripple;
    if (!r->rings || !r->lifetime_us || !optical_valid(r->falloff) || r->fade < ARGAND_LINEAR || r->fade > ARGAND_BOUNCE_OUT ||
        !finite_point(r->origin) || !finite_point(r->aspect) || r->aspect.x <= 0 || r->aspect.y <= 0 ||
        !(r->first_radius >= 0 && isfinite(r->first_radius) && r->last_radius >= 0 && isfinite(r->last_radius) &&
          r->width > 0 && isfinite(r->width) && r->peak >= 0 && r->peak <= 1)) return ARGAND_RESULT_INVALID_ARGUMENT;
    return r->rings <= (r->max_rings ? r->max_rings : ARGAND_FIELD_MAX_RINGS) ? ARGAND_RESULT_OK : ARGAND_RESULT_OUT_OF_RANGE;
}

static bool ring_birth(const ArgandRippleField *r, uint32_t index, ArgandTimeUs *birth)
{
    if (index && r->spacing_us > (UINT64_MAX-r->start_us)/index) return false;
    *birth = r->start_us + index*r->spacing_us;
    return true;
}

static void add_scaled_product(ArgandScaledSum *out, const ArgandScaledSum *a, const ArgandScaledSum *b, double sign)
{
    for (size_t i = 0; i < a->count; ++i) {
        ArgandScaledTerm coefficient = a->partials[i];
        coefficient.fraction *= sign;
        argand_scaled_add_sum(out,b,coefficient);
    }
}

static void scaled_axis(ArgandScaledSum *out, double point, double origin, double ratio)
{
    const ArgandScaledTerm scale = argand_scaled_term(ratio,0);
    argand_scaled_add_product(out,argand_scaled_term(point,0),scale);
    argand_scaled_add_product(out,argand_scaled_term(-origin,0),scale);
}

static ArgandScaledTerm scaled_sqrt(ArgandScaledTerm value)
{
    if (value.exponent%2) {
        value.fraction *= 2;
        --value.exponent;
    }
    return argand_scaled_term(sqrt(value.fraction),value.exponent/2);
}

static int sum_sign(const ArgandScaledSum *sum)
{
    if (!sum->count) return 0;
    return sum->partials[sum->count-1].fraction > 0 ? 1 : -1;
}

static void negate_sum(ArgandScaledSum *sum)
{
    for (size_t i = 0; i < sum->count; ++i) sum->partials[i].fraction = -sum->partials[i].fraction;
}

static ArgandScaledTerm normalized_term(ArgandScaledTerm numerator, ArgandScaledTerm a, ArgandScaledTerm b)
{
    return argand_scaled_term(numerator.fraction/(a.fraction*b.fraction),numerator.exponent-a.exponent-b.exponent);
}

static double normalized_ratio(ArgandScaledTerm numerator, ArgandScaledTerm a, ArgandScaledTerm b)
{
    const ArgandScaledTerm value = normalized_term(numerator,a,b);
    return scalbn(value.fraction,value.exponent);
}

static double linear_band(const ArgandScaledSum *radius, const ArgandFieldSquare *scaled_square,
                          const ArgandScaledSum *scaled_width, ArgandScaledTerm distance, int side)
{
    ArgandScaledSum edge = *radius;
    const ArgandScaledTerm width = argand_scaled_value(scaled_width);
    argand_scaled_add_sum(&edge,scaled_width,argand_scaled_term(side,0));
    if (sum_sign(&edge) < 0) {
        /* The inner edge is below radius zero. Here both terms increase
         * the distance inside the band, so they cannot cancel. */
        negate_sum(&edge);
        argand_scaled_add(&edge,distance);
        return fmin(1,normalized_ratio(argand_scaled_value(&edge),width,(ArgandScaledTerm){.5,1}));
    }
    ArgandFieldSquare remaining = *scaled_square;
    argand_field_square_add(&remaining,&edge,-1);
    ArgandScaledTerm difference = argand_field_square_value(&remaining);
    if (difference.fraction*side >= 0) return 0;
    difference.fraction = fabs(difference.fraction);
    argand_scaled_add(&edge,distance);
    return fmin(1,normalized_ratio(difference,argand_scaled_value(&edge),width));
}

static double inverse_band(const ArgandFieldSquare *squared_distance, const ArgandScaledSum *radius,
                           const ArgandScaledSum *width, double peak, double fade, double estimate)
{
    /* In common lifetime units, weight = peak * fade * w^2 / (w^2 + d^2).
     * Apply the weights to the numerator before rounding the optical tail. */
    const ArgandScaledTerm unit = {.5,1};
    ArgandFieldSquare divisor = *squared_distance;
    if (radius) argand_field_square_add(&divisor,radius,1);
    ArgandFieldSquare squared_width = {0};
    argand_field_square_add(&squared_width,width,1);
    argand_field_square_scale(&divisor,&squared_width,unit);
    if (peak == 1 && fade == 1)
        return argand_field_square_weight(&squared_width,&divisor,squared_distance,radius,estimate);
    ArgandFieldSquare weighted = {0}, numerator = {0};
    argand_field_square_scale(&weighted,&squared_width,argand_scaled_term(peak,0));
    argand_field_square_scale(&numerator,&weighted,argand_scaled_term(fade,0));
    return argand_field_square_weight(&numerator,&divisor,squared_distance,radius,estimate);
}

static double axial_band(ArgandOpticalFalloff falloff, const ArgandScaledSum *radius, const ArgandScaledSum *distance,
                         const ArgandScaledSum *width, double peak, double fade)
{
    ArgandScaledSum difference = *distance;
    argand_scaled_add_sum(&difference,radius,(ArgandScaledTerm){-.5,1});
    if (sum_sign(&difference) < 0) negate_sum(&difference);
    const ArgandScaledTerm scale = argand_scaled_value(width);
    if (falloff == ARGAND_OPTICAL_LINEAR) {
        ArgandScaledSum remaining = *width;
        argand_scaled_add_sum(&remaining,&difference,(ArgandScaledTerm){-.5,1});
        return sum_sign(&remaining) > 0 ? peak*fade*argand_scaled_quotient(&remaining,width,scale) : 0;
    }
    if (falloff == ARGAND_OPTICAL_INVERSE_QUADRATIC) {
        ArgandFieldSquare squared = {0};
        argand_field_square_add(&squared,&difference,1);
        return inverse_band(&squared,NULL,width,peak,fade,0);
    }
    return peak*fade*optical_weight(falloff,argand_scaled_quotient(&difference,width,scale));
}

static double band_weight(const ArgandRippleField *r, const ArgandFieldSquare *scaled_square, const ArgandScaledSum *axial,
                          const ArgandScaledSum *scaled_width, ArgandScaledTerm distance, ArgandTimeUs age, double fade)
{
    /* Compare squared radii over the common integer lifetime denominator.
     * This keeps a narrow residual when large distances nearly coincide. */
    ArgandScaledSum radius = {0};
    argand_scaled_add_tick_product(&radius,r->first_radius,r->lifetime_us-age,1);
    argand_scaled_add_tick_product(&radius,r->last_radius,age,1);
    if (axial) return axial_band(r->falloff,&radius,axial,scaled_width,r->peak,fade);
    if (r->falloff == ARGAND_OPTICAL_INVERSE_QUADRATIC && !radius.count)
        return inverse_band(scaled_square,NULL,scaled_width,r->peak,fade,0);
    ArgandFieldSquare residual = *scaled_square;
    argand_field_square_add(&residual,&radius,-1);
    ArgandScaledTerm difference = argand_field_square_value(&residual);
    if (!difference.fraction) return r->peak*fade;
    const int side = difference.fraction > 0 ? 1 : -1;
    if (r->falloff == ARGAND_OPTICAL_LINEAR)
        return r->peak*fade*linear_band(&radius,scaled_square,scaled_width,distance,side);
    difference.fraction = fabs(difference.fraction);

    /* |distance-radius| = |distance^2-radius^2|/(distance+radius).
     * Its sign and small numerator are independent of the rounded norm. */
    ArgandScaledSum combined_radius = radius;
    argand_scaled_add(&combined_radius,distance);
    const ArgandScaledTerm normalized = normalized_term(difference,argand_scaled_value(&combined_radius),
                                                        argand_scaled_value(scaled_width));
    if (r->falloff == ARGAND_OPTICAL_INVERSE_QUADRATIC) {
        const double estimate = inverse_quadratic(normalized,r->peak,fade);
        return inverse_band(scaled_square,&radius,scaled_width,r->peak,fade,estimate);
    }
    return r->peak*fade*optical_weight(r->falloff,scalbn(normalized.fraction,normalized.exponent));
}

static double ripple_fade(ArgandEasing easing, ArgandTimeUs remaining, ArgandTimeUs lifetime)
{
    const double progress = argand_animation_progress(remaining,lifetime);
    /* Equivalent formulas keep a positive tail at the final active tick. */
    if (easing == ARGAND_SINE) {
        const double sine = argand_sin((turn_radians*.25)*progress);
        return sine*sine;
    }
    if (easing == ARGAND_EASE_OUT) return progress*(2-progress);
    double fade;
    (void)argand_ease(easing,progress,&fade);
    return fade;
}

static ArgandFieldSample ripple_sample(const ArgandRippleField *r, ArgandFieldQuery query)
{
    ArgandTimeUs birth;
    if (query.now < r->start_us || r->peak == 0) return (ArgandFieldSample){0};
    double strongest = 0;
    ArgandScaledSum x = {0}, y = {0};
    scaled_axis(&x,query.position.x,r->origin.x,r->aspect.x);
    scaled_axis(&y,query.position.y,r->origin.y,r->aspect.y);
    ArgandScaledSum clock = {0}, weighted_x = {0}, weighted_y = {0}, scaled_width = {0};
    argand_scaled_add_tick_product(&clock,1,r->lifetime_us,1);
    add_scaled_product(&weighted_x,&x,&clock,1);
    add_scaled_product(&weighted_y,&y,&clock,1);
    ArgandFieldSquare scaled_square = {0};
    ArgandScaledSum *axial = NULL;
    ArgandScaledTerm distance = {0};
    if (weighted_x.count && weighted_y.count) {
        argand_field_square_add(&scaled_square,&weighted_x,1);
        argand_field_square_add(&scaled_square,&weighted_y,1);
        distance = scaled_sqrt(argand_field_square_value(&scaled_square));
    } else {
        axial = weighted_x.count ? &weighted_x : &weighted_y;
        if (sum_sign(axial) < 0) negate_sum(axial);
    }
    argand_scaled_add_sum(&scaled_width,&clock,argand_scaled_term(r->width,0));
    for (uint32_t i = 0; i < r->rings; ++i) {
        if (!ring_birth(r,i,&birth) || birth > query.now) break;
        ArgandTimeUs age = query.now-birth;
        if (age >= r->lifetime_us) continue;
        if (query.motion == ARGAND_MOTION_REDUCED) age = 0;
        const double fade = ripple_fade(r->fade,r->lifetime_us-age,r->lifetime_us);
        if (!fade) continue;
        const double weight = band_weight(r,&scaled_square,axial,&scaled_width,distance,age,fade);
        if (weight > strongest) strongest = weight;
    }
    return (ArgandFieldSample){.value=strongest,.coverage=strongest};
}

static void add_fraction(ArgandScaledSum *out, ArgandScaledTerm term)
{
    if (term.exponent >= DBL_MANT_DIG) return;
    if (term.exponent > 0) {
        double integer;
        term = argand_scaled_term(modf(scalbn(term.fraction,term.exponent),&integer),0);
    }
    argand_scaled_add(out,term);
}

static ArgandFieldSample wave_sample(const ArgandWaveField *wave, ArgandFieldQuery query)
{
    if (query.now < wave->start_us) return (ArgandFieldSample){0};
    const ArgandTimeUs period = wave->period_us ? wave->period_us : 1;
    const ArgandTimeUs ticks = query.motion == ARGAND_MOTION_FULL ? (query.now-wave->start_us)%period : 0;

    ArgandScaledSum cycles = {0}, fractions = {0};
    scaled_axis(&cycles,query.position.x,wave->origin.x,wave->cycles_per_unit.x);
    scaled_axis(&cycles,query.position.y,wave->origin.y,wave->cycles_per_unit.y);
    argand_scaled_add(&cycles,argand_scaled_term(wave->phase_turns,0));
    for (size_t i = 0; i < cycles.count; ++i) add_fraction(&fractions,cycles.partials[i]);
    const ArgandScaledTerm local = argand_scaled_value(&fractions);
    const double approximation = scalbn(local.fraction,local.exponent) - (double)ticks/(double)period;
    const int quadrant = (int)floor(4*approximation+.5);
    argand_scaled_add(&fractions,argand_scaled_term(-.25*quadrant,0));

    ArgandScaledSum clock = {0}, numerator = {0}, radians = {0};
    argand_scaled_add_tick_product(&clock,1,period,1);
    add_scaled_product(&numerator,&fractions,&clock,1);
    argand_scaled_add_tick_product(&numerator,-1,ticks,1);
    argand_scaled_add_sum(&radians,&numerator,argand_scaled_term(turn_radians,0));
    const double angle = argand_scaled_quotient(&radians,&clock,argand_scaled_value(&clock));
    switch ((unsigned)quadrant%4) {
    case 1: return (ArgandFieldSample){.value=argand_cos(angle),.coverage=1};
    case 2: return (ArgandFieldSample){.value=-argand_sin(angle),.coverage=1};
    case 3: return (ArgandFieldSample){.value=-argand_cos(angle),.coverage=1};
    default: return (ArgandFieldSample){.value=argand_sin(angle),.coverage=1};
    }
}

static ArgandResult sample_field(const ArgandField *field, ArgandFieldQuery query, ArgandFieldSample *out)
{
    const ArgandResult valid = validate_field(field,query.motion);
    if (valid != ARGAND_RESULT_OK) return valid;
    if (!finite_point(query.position)) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = field->kind == ARGAND_FIELD_RIPPLE ? ripple_sample(&field->as.ripple,query) : wave_sample(&field->as.wave,query);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_field_sample(const ArgandField *field, ArgandFieldQuery query, ArgandFieldSample *out)
{
    if (!out) return ARGAND_RESULT_INVALID_ARGUMENT;
    fenv_t saved;
    if (!argand_begin_standard_fp(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    ArgandFieldSample sample;
    const ArgandResult result = sample_field(field,query,&sample);
    if (!argand_finish_standard_fp(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    if (result == ARGAND_RESULT_OK) *out = sample;
    return result;
}

static ArgandResult field_ink(const ArgandFieldInk *ink, double coordinate, double coverage, ArgandRgba *out)
{
    if (!(ink->opacity >= 0 && ink->opacity <= 1)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!coverage || !ink->opacity) {
        const ArgandResult valid = ink->palette ? argand_palette_validate(ink->palette) : ARGAND_RESULT_OK;
        if (valid == ARGAND_RESULT_OK) *out = (ArgandRgba){0};
        return valid;
    }
    ArgandColor color = argand_color_from_rgba(ink->color);
    ArgandGamutPolicy gamut = ARGAND_GAMUT_CLIP;
    if (ink->palette) {
        const ArgandResult result = argand_palette_sample(ink->palette,coordinate,&color);
        if (result != ARGAND_RESULT_OK) return result;
        gamut = ink->palette->interpolation.gamut;
    }
    color.alpha *= ink->opacity*coverage;
    if (!color.alpha) { *out = (ArgandRgba){0}; return ARGAND_RESULT_OK; }
    return argand_color_to_rgba(color,gamut,out);
}

ArgandResult argand_field_color(const ArgandField *field, const ArgandFieldInk *ink, ArgandFieldQuery query, ArgandRgba *out)
{
    if (!ink || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    fenv_t saved;
    if (!argand_begin_standard_fp(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    ArgandFieldSample sample;
    ArgandRgba rgba;
    ArgandResult result = sample_field(field,query,&sample);
    if (result == ARGAND_RESULT_OK) {
        const double coordinate = field->kind == ARGAND_FIELD_WAVE ? .5+.5*sample.value : sample.value;
        result = field_ink(ink,coordinate,sample.coverage,&rgba);
    }
    if (!argand_finish_standard_fp(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    if (result == ARGAND_RESULT_OK) *out = rgba;
    return result;
}

static int64_t min_i64(int64_t a, int64_t b) { return a < b ? a : b; }
static int64_t max_i64(int64_t a, int64_t b) { return a > b ? a : b; }

ArgandResult argand_field_draw(const ArgandField *field, const ArgandFieldInk *ink, ArgandPaintContext *paint,
                               ArgandCellRect bounds, ArgandTimeUs now, ArgandMotionPolicy motion)
{
    if (!ink || !paint) return ARGAND_RESULT_INVALID_ARGUMENT;
    fenv_t saved;
    if (!argand_begin_standard_fp(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    ArgandResult result = validate_field(field,motion);
    if (result == ARGAND_RESULT_OK) {
        ArgandRgba validated;
        result = field_ink(ink,0,0,&validated);
    }
    if (!argand_finish_standard_fp(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    if (result != ARGAND_RESULT_OK) return result;
    const ArgandCellRect clip = argand_paint_clip(paint);
    const int64_t left = max_i64(bounds.origin.x,clip.origin.x);
    const int64_t top = max_i64(bounds.origin.y,clip.origin.y);
    const int64_t right = min_i64((int64_t)INT32_MAX+1,min_i64((int64_t)bounds.origin.x+bounds.size.columns,
                                                            (int64_t)clip.origin.x+clip.size.columns));
    const int64_t bottom = min_i64((int64_t)INT32_MAX+1,min_i64((int64_t)bounds.origin.y+bounds.size.rows,
                                                             (int64_t)clip.origin.y+clip.size.rows));
    for (int64_t y = top; y < bottom; ++y) {
        for (int64_t x = left; x < right; ++x) {
            ArgandRgba color;
            result = argand_field_color(field,ink,(ArgandFieldQuery){.position={(double)x+.5,(double)y+.5},.now=now,.motion=motion},&color);
            if (result != ARGAND_RESULT_OK) return result;
            if (!color.alpha) continue;
            result = argand_paint_fill(paint,(ArgandCellRect){{(int32_t)x,(int32_t)y},{1,1}},color);
            if (result != ARGAND_RESULT_OK) return result;
        }
    }
    return ARGAND_RESULT_OK;
}

static void earliest(ArgandDeadline *deadline, ArgandTimeUs time)
{
    if (!deadline->scheduled || time < deadline->at) *deadline = (ArgandDeadline){.scheduled=true,.at=time};
}

ArgandResult argand_field_deadline(const ArgandField *field, ArgandTimeUs now, ArgandMotionPolicy motion,
                                   ArgandTimeUs interval, ArgandDeadline *out)
{
    if (!out) return ARGAND_RESULT_INVALID_ARGUMENT;
    fenv_t saved;
    if (!argand_begin_standard_fp(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    const ArgandResult valid = validate_field(field,motion);
    if (!argand_finish_standard_fp(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    if (valid != ARGAND_RESULT_OK) return valid;
    ArgandDeadline next = {0};
    bool active = false;
    if (field->kind == ARGAND_FIELD_WAVE) {
        if (now < field->as.wave.start_us) earliest(&next,field->as.wave.start_us);
        else active = field->as.wave.period_us != 0;
    } else {
        const ArgandRippleField *r = &field->as.ripple;
        for (uint32_t i = 0; i < r->rings; ++i) {
            ArgandTimeUs birth;
            if (!ring_birth(r,i,&birth)) break;
            if (now < birth) {
                earliest(&next,birth);
                break;
            }
            if (now-birth >= r->lifetime_us) continue;
            active = true;
            if (r->lifetime_us <= UINT64_MAX-birth) earliest(&next,birth+r->lifetime_us);
        }
    }
    if (!interval) interval = 16000;
    if (active && motion == ARGAND_MOTION_FULL && interval <= UINT64_MAX-now) earliest(&next,now+interval);
    *out = next;
    return ARGAND_RESULT_OK;
}

ArgandFieldOffset argand_field_offset(const ArgandFieldCenter *center, ArgandCellPoint cell)
{
    if (!center) return (ArgandFieldOffset){0,0,0};
    const double ax = center->aspect_x ? center->aspect_x : 1, ay = center->aspect_y ? center->aspect_y : 1;
    ArgandFieldOffset out = {.dx=(cell.x+center->offset_x-center->x)*ax,.dy=(cell.y+center->offset_y-center->y)*ay,.distance=0};
    const double square = out.dx*out.dx+out.dy*out.dy;
    out.distance = center->root == ARGAND_FIELD_ROOT_NEWTON ? argand_newton_sqrt(square) : sqrt(square);
    return out;
}
