/* Pattern families adapted from native/src/source_material_sampler.c at
 * 53191655ec77. Copyright (c) 2026 Damien Heiser, and Augment Research Foundry (arf.io), with contributions by D.L.V. Apache-2.0, see LICENSE. */
#include <argand/paint_sample.h>

#include "animation_internal.h"
#include "paint_internal.h"
#include "paint_material_internal.h"
#include "argand_math.h"

static const double full_turn = 6.2831853071795864769;

static ArgandResult animation_result(ArgandStatus result)
{
    return result == ARGAND_OK ? ARGAND_RESULT_OK : result == ARGAND_OUT_OF_RANGE ?
           ARGAND_RESULT_OUT_OF_RANGE : ARGAND_RESULT_INVALID_ARGUMENT;
}

ArgandResult argand_gradient_sample(const ArgandGradient *gradient, double coordinate, ArgandColor *out)
{
    if (!gradient || !out || !isfinite(coordinate) || !gradient->stops || !gradient->count ||
        !argand_address_valid(gradient->address) || !argand_color_interpolation_valid(gradient->interpolation))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (gradient->count > SIZE_MAX / sizeof(*gradient->stops)) return ARGAND_RESULT_OUT_OF_RANGE;

    const ArgandGradientStop *stops = gradient->stops;
    const size_t count = gradient->count;
    for (size_t i = 0; i < count; ++i) {
        const ArgandGradientStop stop = stops[i];
        if (!argand_unit_interval(stop.position) || !argand_easing_valid(stop.from_here) ||
            (i && stop.position < stops[i - 1].position))
            return ARGAND_RESULT_INVALID_ARGUMENT;
        ArgandColor checked;
        const ArgandResult result = argand_color_convert(stop.color, stop.color.space,
                                                         gradient->interpolation.gamut, &checked);
        if (result != ARGAND_RESULT_OK) return result;
    }

    const double t = argand_address_coordinate(coordinate, gradient->address);
    size_t next = 0;
    while (next < count && stops[next].position <= t) ++next;
    ArgandColorInterpolation spec = gradient->interpolation;
    spec.space = argand_space_chosen(spec.space, spec.hue);
    if (!next || next == count || stops[next - 1].position == t)
        return argand_color_convert(stops[next ? next - 1 : 0].color, spec.space, spec.gamut, out);
    const ArgandGradientStop a = stops[next - 1], b = stops[next];
    const double fraction = (t - a.position) / (b.position - a.position);
    double eased;
    const ArgandStatus status = argand_ease_share(a.from_here, fraction, &eased);
    if (status != ARGAND_OK) return animation_result(status);
    return argand_color_mix(a.color, b.color, eased, spec, out);
}

ArgandResult argand_palette_validate(const ArgandPaletteRamp *ramp)
{
    if (!ramp || !ramp->palette.colors || !ramp->palette.count ||
        !argand_address_valid(ramp->address) || !argand_color_interpolation_valid(ramp->interpolation) ||
        !argand_easing_valid(ramp->easing) || (ramp->filter != ARGAND_PALETTE_STEP &&
                                        ramp->filter != ARGAND_PALETTE_LINEAR))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    const size_t count = ramp->palette.count;
    return count > UINT32_MAX || count > SIZE_MAX / sizeof(ArgandRgba) ? ARGAND_RESULT_OUT_OF_RANGE : ARGAND_RESULT_OK;
}

ArgandResult argand_palette_sample(const ArgandPaletteRamp *ramp, double coordinate, ArgandColor *out)
{
    if (!out || !isfinite(coordinate)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandResult valid = argand_palette_validate(ramp);
    if (valid != ARGAND_RESULT_OK) return valid;
    const size_t count = ramp->palette.count;
    const ArgandRgba *colors = ramp->palette.colors;
    ArgandColorInterpolation spec = ramp->interpolation;
    spec.space = argand_space_chosen(spec.space, spec.hue);
    if (count == 1) return argand_color_convert(argand_color_from_rgba(colors[0]), spec.space, spec.gamut, out);

    const double t = argand_address_coordinate(coordinate, ramp->address);
    const bool cyclic = ramp->address == ARGAND_PAINT_REPEAT;
    const size_t segments = ramp->filter == ARGAND_PALETTE_STEP || cyclic ? count : count - 1;
    const double intervals = (double)segments;
    size_t index = argand_sample_interval(t, segments);
    if (index == count) index = count - 1;
    const ArgandColor a = argand_color_from_rgba(colors[index]);
    if (ramp->filter == ARGAND_PALETTE_STEP || (!cyclic && index == count - 1))
        return argand_color_convert(a, spec.space, spec.gamut, out);
    const ArgandColor b = argand_color_from_rgba(colors[(index + 1) % count]);
    const double left = (double)index / intervals, right = (double)(index + 1) / intervals;
    double eased;
    const ArgandStatus status = argand_ease_share(ramp->easing, (t - left) / (right - left), &eased);
    if (status != ARGAND_OK) return animation_result(status);
    return argand_color_mix(a, b, eased, spec, out);
}

static bool valid_sample(ArgandPaintSample sample)
{
    return isfinite(sample.x) && isfinite(sample.y) &&
           (sample.motion == ARGAND_MOTION_FULL || sample.motion == ARGAND_MOTION_REDUCED);
}

static double sine(double cycles)
{
    const double phase = fmod(cycles, 1.0);
    const double magnitude = fabs(phase);
    if (magnitude == 0.0 || magnitude == 0.5) return 0.0;
    if (magnitude == 0.25) return copysign(1.0, phase);
    if (magnitude == 0.75) return -copysign(1.0, phase);
    return argand_sin(phase * full_turn);
}

typedef struct RotationPhase {
    int quadrant, direction;
    ArgandTimeUs ticks;
} RotationPhase;

static RotationPhase rotation_phase(ArgandTimeUs elapsed, ArgandTimeUs period, bool reverse)
{
    ArgandTimeUs remainder = elapsed % period;
    int quadrant = 0;
    /* Divide four times the remainder by the period without overflowing. */
    for (unsigned bit = 0; bit < 2; ++bit) {
        const bool carry = remainder >= period - remainder;
        remainder = carry ? remainder - (period - remainder) : remainder + remainder;
        quadrant = 2 * quadrant + carry;
    }
    const int direction = reverse ? -1 : 1;
    if (remainder > period - remainder)
        return (RotationPhase){(quadrant + 1) * direction, -direction, period - remainder};
    return (RotationPhase){quadrant * direction, direction, remainder};
}

static void quadrant_axes(int quadrant, double radians, double *cs, double *sn)
{
    const double cosine = argand_cos(radians), sine_value = argand_sin(radians);
    switch ((quadrant % 4 + 4) % 4) {
    case 0: *cs = cosine; *sn = sine_value; break;
    case 1: *cs = -sine_value; *sn = cosine; break;
    case 2: *cs = -cosine; *sn = -sine_value; break;
    default: *cs = sine_value; *sn = -cosine; break;
    }
}

static double swing_sine(RotationPhase phase, ArgandTimeUs period)
{
    const int quadrant = (phase.quadrant % 4 + 4) % 4;
    if (quadrant % 2 == 0 && period % 3 == 0 && phase.ticks == period / 3)
        return quadrant == 0 ? phase.direction * 0.5 : phase.direction * -0.5;
    const double radians = (full_turn / 4.0) * ((double)phase.ticks / (double)period);
    double cosine, sine_value;
    quadrant_axes(quadrant, phase.direction * radians, &cosine, &sine_value);
    return sine_value;
}

static double fused_sum_tail(double a, double b, double c, double fused)
{
    const double product = fma(a, b, 0.0);
    const double sum = product + c;
    const double added = sum - product;
    const double addition_tail = (product - (sum - added)) + (c - added);
    return ((sum - fused) + fma(a, b, -product)) + addition_tail;
}

static double spin_residual(double base, RotationPhase phase, ArgandTimeUs period)
{
    if (!phase.ticks) return base;
    if (phase.ticks == period - phase.ticks) return base + 45.0 * phase.direction;

    /* Cancel authored and clock offsets in the numerator before dividing.
     * Both 32-bit halves and their integer products by 90 are exact. */
    const double scale = 90.0 * phase.direction;
    const double period_high = (double)(period >> 32) * 0x1p32;
    const double period_low = (double)(uint32_t)period;
    const double offset_high = scale * (double)(phase.ticks >> 32) * 0x1p32;
    const double offset_low = scale * (double)(uint32_t)phase.ticks;
    const double high = fma(base, period_high, offset_high);
    const double low = fma(base, period_low, offset_low);
    const double sum = high + low;
    /* A rounded zero can hide a small residual at a grid boundary. */
    const double numerator = sum != 0.0 ? sum :
        fused_sum_tail(base, period_high, offset_high, high) +
        fused_sum_tail(base, period_low, offset_low, low);
    return numerator / (double)period;
}

static void rotation_axes(const ArgandPaintField *field, ArgandTimeUs elapsed, double *cs, double *sn)
{
    int base_quadrant;
    const double base = remquo(field->angle_degrees, 90.0, &base_quadrant);
    int quadrant = base_quadrant % 4;
    double residual = base;
    if (field->rotation != ARGAND_PATTERN_TURN_FIXED) {
        const ArgandTimeUs period = field->rotation_period_us;
        RotationPhase phase = rotation_phase(elapsed, period, field->reverse_rotation);
        if (field->rotation == ARGAND_PATTERN_TURN_SPIN) {
            quadrant += phase.quadrant;
            residual = spin_residual(base, phase, period);
            if (fabs(residual) > 45.0) {
                /* Recenter the integer phase at the adjacent quadrant
                 * before the next cancellation near 90 degrees. */
                quadrant += phase.direction;
                phase.ticks = period - phase.ticks;
                phase.direction = -phase.direction;
                residual = spin_residual(base, phase, period);
            }
        } else {
            const double offset = swing_sine(phase, period) * field->swing_degrees;
            int offset_quadrant, sum_quadrant;
            const double offset_residual = remquo(offset, 90.0, &offset_quadrant);
            const double sum = base + offset_residual;
            const double added = sum - base;
            const double tail = (base - (sum - added)) + (offset_residual - added);
            residual = remquo(sum, 90.0, &sum_quadrant) + tail;
            quadrant += offset_quadrant % 4 + sum_quadrant % 4;
        }
    }
    quadrant_axes(quadrant, residual * (full_turn / 360.0), cs, sn);
}

static double pattern_value(ArgandPaintPattern pattern, double x, double y, double phase, double amplitude)
{
    /* Reduce sinusoidal bases before combining them with phase, so
     * large finite coordinates do not erase a small time offset. */
    const double px = fmod(x, 1.0), py = fmod(y, 1.0), p = fmod(phase, 1.0);
    switch (pattern) {
    case ARGAND_PAINT_LINEAR: return x;
    case ARGAND_PAINT_RADIAL: return argand_hypot(x, y);
    case ARGAND_PAINT_CONIC: return x == 0.0 && y == 0.0 ? 0.0 :
        argand_wrap_positive(argand_atan2(y, x) / full_turn, 1.0);
    case ARGAND_PAINT_WAVE: return x + amplitude * sine(py + p);
    case ARGAND_PAINT_PLASMA:
        return (sine(px + p) + sine(py - p) +
                sine(fmod(x * 0.5, 1.0) + fmod(y * 0.5, 1.0) + p) +
                sine(fmod(argand_hypot(x, y), 1.0) - p)) / 4.0;
    case ARGAND_PAINT_MOIRE:
        return sine(px + p) + sine(px + fmod(x * 0.03, 1.0) + fmod(y * 0.5, 1.0) - p);
    case ARGAND_PAINT_AURORA:
        return y * 0.5 + amplitude * sine(fmod(x * 0.5, 1.0) + p) + sine(px * 3.0 - p) / 5.0;
    case ARGAND_PAINT_INTERFERENCE:
        return (sine(px + p) + sine(py - p) + sine(px - py + p)) / 3.0;
    case ARGAND_PAINT_CHEVRONS: return fabs(argand_wrap_positive(x, 2.0) - 1.0) + y;
    case ARGAND_PAINT_DIAMOND: return fabs(x) + fabs(y);
    case ARGAND_PAINT_CHECKER:
        return ((argand_wrap_positive(x, 2.0) >= 1.0) != (argand_wrap_positive(y, 2.0) >= 1.0)) ? 1.0 : 0.0;
    case ARGAND_PAINT_UNIFORM: return 0.0;
    }
    return NAN;
}

ArgandResult argand_paint_coordinate(const ArgandPaintField *field, ArgandPaintSample sample, double *out)
{
    if (!field || !out || !valid_sample(sample) ||
        field->pattern < ARGAND_PAINT_LINEAR || field->pattern > ARGAND_PAINT_UNIFORM ||
        field->rotation < ARGAND_PATTERN_TURN_FIXED || field->rotation > ARGAND_PATTERN_TURN_SWING ||
        (field->rotation != ARGAND_PATTERN_TURN_FIXED && !field->rotation_period_us) ||
        !isfinite(field->origin_x) || !isfinite(field->origin_y) ||
        !isfinite(field->scale_x) || field->scale_x <= 0.0 ||
        !isfinite(field->scale_y) || field->scale_y <= 0.0 ||
        !isfinite(field->angle_degrees) || !isfinite(field->swing_degrees) ||
        !isfinite(field->phase) || !isfinite(field->wave_amplitude))
        return ARGAND_RESULT_INVALID_ARGUMENT;

    const ArgandTimeUs elapsed = sample.motion == ARGAND_MOTION_REDUCED ? 0 : sample.elapsed_us;
    double phase = field->phase;
    if (field->phase_track) {
        ArgandAnimationSample timing;
        const ArgandStatus status = argand_tween_sample(field->phase_track, elapsed, &timing);
        if (status != ARGAND_OK) return animation_result(status);
        phase += timing.value;
        if (!isfinite(phase)) return ARGAND_RESULT_OUT_OF_RANGE;
    }
    if (field->pattern == ARGAND_PAINT_UNIFORM) {
        *out = phase;
        return ARGAND_RESULT_OK;
    }

    const double dx = sample.x - field->origin_x, dy = sample.y - field->origin_y;
    if (!isfinite(dx) || !isfinite(dy)) return ARGAND_RESULT_OUT_OF_RANGE;
    double cs, sn;
    rotation_axes(field, elapsed, &cs, &sn);
    const double x = (dx * cs + dy * sn) / field->scale_x;
    const double y = (dy * cs - dx * sn) / field->scale_y;
    if (!isfinite(x) || !isfinite(y)) return ARGAND_RESULT_OUT_OF_RANGE;
    const double position = pattern_value(field->pattern, x, y, phase, field->wave_amplitude) + phase;
    if (!isfinite(position)) return ARGAND_RESULT_OUT_OF_RANGE;
    *out = position;
    return ARGAND_RESULT_OK;
}

static ArgandResult sample_opacity(const ArgandPaint *paint, ArgandPaintSample sample, double *out)
{
    const ArgandKeyframeTrack *track = paint->opacity_track;
    double opacity = paint->opacity;
    if (track) {
        const ArgandTimeUs elapsed = sample.motion == ARGAND_MOTION_REDUCED ? 0 : sample.elapsed_us;
        if (!track->keys || !track->count || track->count > SIZE_MAX / sizeof(*track->keys))
            return ARGAND_RESULT_INVALID_ARGUMENT;
        for (size_t i = 0; i < track->count; ++i)
            if (!argand_unit_interval(track->keys[i].value)) return ARGAND_RESULT_INVALID_ARGUMENT;
        ArgandAnimationSample factor;
        const ArgandStatus status = argand_keyframes_sample(track, elapsed, &factor);
        if (status != ARGAND_OK) return animation_result(status);
        opacity *= factor.value;
    }
    *out = opacity;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_paint_sample(const ArgandPaint *paint, ArgandPaintSample sample, ArgandColor *out)
{
    return argand_paint_sample_index(paint, sample, 0, out);
}

static bool focus_valid(const ArgandPaintFocus *f)
{
    return f->mode >= ARGAND_PATTERN_FOCUS_NONE && f->mode <= ARGAND_PATTERN_FOCUS_DIAGONAL && isfinite(f->center_x) && isfinite(f->center_y) &&
           argand_unit_interval(f->speed_falloff) && argand_unit_interval(f->saturation_falloff) &&
           argand_unit_interval(f->brightness_falloff) && isfinite(f->reach) && f->reach >= 0;
}

/* A sample's distance from the focus, in cells. */
static double focus_distance(const ArgandPaintFocus *f, ArgandPaintSample sample)
{
    const double dx = sample.x - f->center_x, dy = sample.y - f->center_y;
    double d = 0;
    switch (f->mode) {
    case ARGAND_PATTERN_FOCUS_ROW: d = fabs(dy); break;
    case ARGAND_PATTERN_FOCUS_COLUMN: d = fabs(dx); break;
    case ARGAND_PATTERN_FOCUS_RADIAL: d = sqrt(dx * dx + 4 * dy * dy); break;
    case ARGAND_PATTERN_FOCUS_DIAGONAL: d = fabs(dx + 2 * dy) / sqrt(2.0); break;
    case ARGAND_PATTERN_FOCUS_NONE: break;
    }
    if (!isfinite(d)) return 0;
    return f->reach > 0 && d > f->reach ? f->reach : d;
}

ArgandResult argand_paint_sample_index(const ArgandPaint *paint, ArgandPaintSample sample, double index, ArgandColor *out)
{
    if (!paint || !out || !valid_sample(sample) || !argand_unit_interval(paint->opacity) ||
        paint->kind < ARGAND_PAINT_SOLID || paint->kind > ARGAND_PAINT_SAMPLER || !focus_valid(&paint->focus))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandPaintFocus *focus = &paint->focus;
    const bool focused = focus->mode != ARGAND_PATTERN_FOCUS_NONE &&
                         (focus->speed_falloff > 0 || focus->saturation_falloff > 0 || focus->brightness_falloff > 0);
    const double distance = focused ? focus_distance(focus, sample) : 0;
    if (focused && focus->speed_falloff > 0)
        sample.elapsed_us = (ArgandTimeUs)((double)sample.elapsed_us * argand_pow(1 - focus->speed_falloff, distance));
    double opacity;
    ArgandResult result = sample_opacity(paint, sample, &opacity);
    if (result != ARGAND_RESULT_OK) return result;

    ArgandColor color;
    if (paint->kind == ARGAND_PAINT_SOLID) {
        result = argand_color_convert(paint->content.solid, paint->content.solid.space, ARGAND_GAMUT_CLIP, &color);
    } else if (paint->kind == ARGAND_PAINT_CHANNELS) {
        result = argand_paint_channels_sample(&paint->content.channels, sample, index, &color);
    } else if (paint->kind == ARGAND_PAINT_SAMPLER) {
        result = argand_paint_sampler_sample(&paint->content.sampler, sample, index, &color);
    } else {
        double coordinate;
        result = argand_paint_coordinate(&paint->field, sample, &coordinate);
        if (result != ARGAND_RESULT_OK) return result;
        result = paint->kind == ARGAND_PAINT_GRADIENT ?
            argand_gradient_sample(&paint->content.gradient, coordinate, &color) :
            argand_palette_sample(&paint->content.palette, coordinate, &color);
    }
    if (result != ARGAND_RESULT_OK) return result;
    if (focused && distance > 0 && (focus->saturation_falloff > 0 || focus->brightness_falloff > 0)) {
        ArgandColor lch;
        result = argand_color_convert(color, ARGAND_COLOR_OKLCH, ARGAND_GAMUT_CLIP, &lch);
        if (result != ARGAND_RESULT_OK) return result;
        lch.channel[0] *= argand_pow(1 - focus->brightness_falloff, distance);
        lch.channel[1] *= argand_pow(1 - focus->saturation_falloff, distance);
        color = lch;
    }
    color.alpha *= opacity;
    *out = color;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_paint_sample_rgba(const ArgandPaint *paint, ArgandPaintSample sample,
                                      ArgandGamutPolicy gamut, ArgandRgba *out)
{
    if (!out || !argand_gamut_valid(gamut)) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandColor color;
    const ArgandResult result = argand_paint_sample_index(paint, sample, 0, &color);
    return result == ARGAND_RESULT_OK ? argand_color_to_rgba(color, gamut, out) : result;
}

ArgandResult argand_paint_sample_index_rgba(const ArgandPaint *paint, ArgandPaintSample sample, double index,
                                            ArgandRgbaConversion conversion, ArgandRgba *out)
{
    if (!out || !argand_gamut_valid(conversion.gamut)) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandColor color;
    const ArgandResult result = argand_paint_sample_index(paint, sample, index, &color);
    return result == ARGAND_RESULT_OK ? argand_color_to_rgba_with(color, conversion, out) : result;
}
