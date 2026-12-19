#ifndef ARGAND_FIELD_H
#define ARGAND_FIELD_H

#include <argand/motion.h>
#include <argand/paint_sample.h>
#include <argand/component.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum ArgandOpticalFalloff {
    ARGAND_OPTICAL_LINEAR,
    ARGAND_OPTICAL_GAUSSIAN,
    ARGAND_OPTICAL_INVERSE_QUADRATIC
} ArgandOpticalFalloff;

/* Evaluate the response to a nonnegative normalized distance. */
ArgandResult argand_optical_falloff(ArgandOpticalFalloff falloff, double distance, double *out);

/* The stock limit of a ripple's rings, which a zero max_rings selects. */
enum { ARGAND_FIELD_MAX_RINGS = 32 };

typedef struct ArgandRippleField {
    ArgandPoint origin, aspect;
    double first_radius, last_radius, width, peak;
    ArgandTimeUs start_us, lifetime_us, spacing_us;
    uint32_t rings;
    ArgandOpticalFalloff falloff;
    ArgandEasing fade;              /* Applied to the remaining lifetime fraction. */
    uint32_t max_rings;             /* The most rings; zero: ARGAND_FIELD_MAX_RINGS. Each costs every sample. */
} ArgandRippleField;

typedef struct ArgandWaveField {
    ArgandPoint origin, cycles_per_unit;
    double phase_turns;
    ArgandTimeUs start_us, period_us;  /* Period zero holds the authored phase. */
} ArgandWaveField;

typedef enum ArgandFieldKind { ARGAND_FIELD_RIPPLE, ARGAND_FIELD_WAVE } ArgandFieldKind;

typedef struct ArgandField {
    ArgandFieldKind kind;
    union {
        ArgandRippleField ripple;
        ArgandWaveField wave;
    } as;
} ArgandField;

typedef struct ArgandFieldQuery {
    ArgandPoint position;
    ArgandTimeUs now;
    ArgandMotionPolicy motion;
} ArgandFieldQuery;

typedef struct ArgandFieldSample {
    double value;        /* Ripple strength in [0,1] or wave displacement in [-1,1]. */
    double coverage;     /* Ripple strength, or 1 while a wave is active. */
} ArgandFieldSample;

typedef struct ArgandFieldInk {
    ArgandRgba color;
    const ArgandPaletteRamp *palette;  /* Optional ramp in place of color. */
    double opacity;
} ArgandFieldInk;

ArgandRippleField argand_ripple_field_default(void);
ArgandWaveField argand_wave_field_default(void);
/* Descriptors and palette storage are borrowed for the call. */
ArgandResult argand_field_sample(const ArgandField *field, ArgandFieldQuery query, ArgandFieldSample *out);
ArgandResult argand_field_color(const ArgandField *field, const ArgandFieldInk *ink, ArgandFieldQuery query, ArgandRgba *out);
/* Fill local cell backgrounds, sampling each visible cell at its center. */
ArgandResult argand_field_draw(const ArgandField *field, const ArgandFieldInk *ink, ArgandPaintContext *paint,
                               ArgandCellRect bounds, ArgandTimeUs now, ArgandMotionPolicy motion);
ArgandResult argand_field_deadline(const ArgandField *field, ArgandTimeUs now, ArgandMotionPolicy motion,
                                   ArgandTimeUs frame_interval_us, ArgandDeadline *out);

/* Where a cell lies around a field centre, for a formula that shades cells
 * by their distance (argand_cell_layer_shade, argand_surface_shade): the offset
 * (cell + offset - centre) * aspect per axis, and the distance by the
 * selected root. A zero aspect is one. */
typedef enum ArgandFieldRoot { ARGAND_FIELD_ROOT_LIBM, ARGAND_FIELD_ROOT_NEWTON } ArgandFieldRoot;
typedef struct ArgandFieldCenter {
    double x, y, offset_x, offset_y;
    double aspect_x, aspect_y;
    ArgandFieldRoot root;
} ArgandFieldCenter;
typedef struct ArgandFieldOffset { double dx, dy, distance; } ArgandFieldOffset;
ArgandFieldOffset argand_field_offset(const ArgandFieldCenter *center, ArgandCellPoint cell);

#ifdef __cplusplus
}
#endif
#endif
