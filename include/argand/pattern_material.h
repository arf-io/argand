#ifndef ARGAND_PATTERN_MATERIAL_H
#define ARGAND_PATTERN_MATERIAL_H

#include <argand/material.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- Pattern materials --------------------------------------------------
 *
 * A pattern material is a moving field of color over cells, as an integer
 * formula: positions are in 256ths of a cell (Q8), shares in thousandths,
 * times in whole milliseconds, and a turn of every phase is 1024 steps of
 * the SDK's pinned sine table, so a record draws the same cells on every
 * platform. argand_pattern_material_paint and _point_paint are ArgandPaint
 * samplers over a record, so any paint user (a material hook, a plot's
 * sample paint, a prompt) draws it.
 *
 * The field at a point (x, y) at time t (ms; zero with motion off):
 *   distance  d, in whole cells from the focus (focus_x, focus_y): by rows
 *             (ROW), by columns (COLUMN), radially with rows counted as
 *             aspect / 1000 columns (RADIAL), or across the band falling
 *             one row a column (DIAGONAL, |dx - dy| / 362). NONE is 0.
 *   period    period_ms, divided d times (at most 64) by speed_falloff /
 *             1000, capped at 3600000000 ms, so rows away from the focus
 *             run slower.
 *   phase     p = (t mod period) * 1024 / period, negated with reverse.
 *   share     saturation and brightness, each multiplied d times (at most
 *             256) by its falloff / 1000.
 *   axes      X = (x + 256 origin_x) * 1024 / scale and Y the same in y
 *             times aspect / 1000; the rotation angle is angle (milli-
 *             degrees) plus, with SPIN, a turn every rotation_period_ms,
 *             or with SWING, sin(that) * swing millidegrees.
 *   kind      SOLID       base, whatever else is set.
 *             LINEAR      u = X.
 *             DIAGONAL    u = (X + Y) / 2.
 *             WAVE        u = X + sin(Y + p) * wave_amplitude / 1000.
 *             ROTATING_LINEAR  u = the offset from the pivot along the
 *                         rotated axis, in 1024ths of scale.
 *             PLASMA      u = the mean of sin(X + p), sin(Y - p),
 *                         sin((X + Y) / 2 + p) and sin(r - p), r the
 *                         pivot distance in 1024ths of scale.
 *             CONCENTRIC  u = the focus distance in 1024ths of scale.
 *             MOIRE       u = sin(X + p) + sin(1.03 X + Y / 2 - p).
 *             AURORA      u = Y / 2 + sin(X / 2 + p) * wave_amplitude /
 *                         1000 + sin(3 X - p) / 5.
 *             INTERFERENCE u = the mean of sin(X + p), sin(Y - p) and
 *                         sin(X - Y + p).
 *             CHEVRONS    u = |X mod 2048 - 1024| + Y.
 *             DIAMOND     u = (|dx| + |dy| aspect / 1000) * 1024 / scale
 *                         from the focus.
 *   color     u + p + phase selects a color (argand_pattern_material_palette),
 *             which keeps `saturation` of its distance from its luma, and
 *             is mixed over base by `brightness`.
 *
 * The palette at a phase q: PALETTE walks the palette_count colors, 1024
 * steps a turn (LOOP back to the first, MIRROR back and forth, STEPS
 * holding each color), mixing neighbours linearly or, with smooth, by a
 * smoothstep; HUE_WHEEL is the HSV hue q * 360 / 1024 + hue_offset at full
 * saturation and value; RGB_SINE is 255 (1 + sin(q + k)) / 2 for k = 0,
 * 341 and 683 steps. */

typedef enum ArgandPatternKind {
    ARGAND_PATTERN_SOLID, ARGAND_PATTERN_LINEAR, ARGAND_PATTERN_DIAGONAL, ARGAND_PATTERN_WAVE, ARGAND_PATTERN_ROTATING_LINEAR,
    ARGAND_PATTERN_PLASMA, ARGAND_PATTERN_CONCENTRIC, ARGAND_PATTERN_MOIRE, ARGAND_PATTERN_AURORA, ARGAND_PATTERN_INTERFERENCE,
    ARGAND_PATTERN_CHEVRONS, ARGAND_PATTERN_DIAMOND
} ArgandPatternKind;
typedef enum ArgandPatternFocus {
    ARGAND_PATTERN_FOCUS_NONE, ARGAND_PATTERN_FOCUS_ROW, ARGAND_PATTERN_FOCUS_COLUMN, ARGAND_PATTERN_FOCUS_RADIAL,
    ARGAND_PATTERN_FOCUS_DIAGONAL
} ArgandPatternFocus;
typedef enum ArgandPatternRotation { ARGAND_PATTERN_FIXED, ARGAND_PATTERN_SPIN, ARGAND_PATTERN_SWING } ArgandPatternRotation;
typedef enum ArgandPatternWrap { ARGAND_PATTERN_WRAP_LOOP, ARGAND_PATTERN_WRAP_MIRROR, ARGAND_PATTERN_WRAP_STEPS } ArgandPatternWrap;
typedef enum ArgandPatternColor { ARGAND_PATTERN_PALETTE, ARGAND_PATTERN_HUE_WHEEL, ARGAND_PATTERN_RGB_SINE } ArgandPatternColor;

enum { ARGAND_PATTERN_COLORS = 32 };

typedef struct ArgandPatternMaterial ArgandPatternMaterial;

/* Formula hooks: each replaces the stock formula of the same name, which
 * it may call. `field` is the color at a point (time in microseconds, the
 * point in 256ths of a cell); `palette` the color at a phase, used by the
 * field and by argand_pattern_material_palette_paint. A failure fails the
 * sample. */
typedef struct ArgandPatternFieldHook {
    ArgandResult (*color)(void *user, const ArgandPatternMaterial *material, uint64_t time_us, int32_t x, int32_t y,
                          ArgandRgba *out);
    void *user;
} ArgandPatternFieldHook;
typedef struct ArgandPatternPaletteHook {
    ArgandResult (*color)(void *user, const ArgandPatternMaterial *material, int64_t phase, ArgandRgba *out);
    void *user;
} ArgandPatternPaletteHook;

/* The record. Ranges (argand_pattern_material_valid refuses others):
 *   kind, focus, rotation, wrap, color  their enumerations
 *   focus_x, focus_y, pivot_x, pivot_y  +-2^30 (256ths of a cell)
 *   period_ms, rotation_period_ms       1..86400000
 *   saturation, brightness              0..1000
 *   speed_falloff                       1..1000
 *   saturation_falloff, brightness_falloff  0..1000
 *   aspect                              0..100000 (thousandths of a column a row counts)
 *   scale                               1..16777216 (256ths of a cell one turn spans)
 *   angle, swing                        +-360000000 millidegrees
 *   phase                               +-2^30 (1024ths of a turn)
 *   hue_offset                          +-360000 degrees
 *   origin_x, origin_y                  +-2^22 cells
 *   wave_amplitude                      0..1000000 (thousandths of a turn)
 *   palette_count                       1..32
 * Colors are read without their alpha. */
struct ArgandPatternMaterial {
    ArgandPatternKind kind;
    ArgandPatternFocus focus;
    int32_t focus_x, focus_y;
    uint32_t period_ms;
    int32_t saturation, brightness;
    int32_t speed_falloff, saturation_falloff, brightness_falloff;
    int32_t aspect, scale;
    int32_t angle, pivot_x, pivot_y;
    uint32_t rotation_period_ms;
    ArgandPatternRotation rotation;
    int32_t swing, phase;
    ArgandRgba base;
    ArgandRgba palette[ARGAND_PATTERN_COLORS];
    uint32_t palette_count;
    ArgandPatternWrap wrap;
    bool smooth;                /* smoothstep between neighbouring colors */
    ArgandPatternColor color;
    int32_t hue_offset;
    bool motion;                /* false holds every clock at zero */
    int32_t origin_x, origin_y;
    int32_t wave_amplitude;
    bool reverse;               /* run the phase and the spin backward */
    ArgandPatternFieldHook field;
    ArgandPatternPaletteHook palette_hook;
};

/* The stock record: a plasma over five dusk colors on #11100e, focus at
 * (50, 16) cells, a 5 s period, saturation 700, brightness 260, falloffs
 * 500, 760 and 940, aspect 2000, scale 24 cells, pivot (50, 16), a spin
 * every 18 s (swing 65 degrees), smooth, moving, wave amplitude 640. */
ArgandPatternMaterial argand_pattern_material_defaults(void);
bool argand_pattern_material_valid(const ArgandPatternMaterial *material);

/* The stock formulas, whatever the record's hooks; the field takes its
 * colors through the palette hook when one is set. */
ArgandResult argand_pattern_material_field(const ArgandPatternMaterial *material, uint64_t time_us, int32_t x, int32_t y,
                                           ArgandRgba *out);
ArgandResult argand_pattern_material_palette(const ArgandPatternMaterial *material, int64_t phase, ArgandRgba *out);
/* The color at a point through the hooks: the field hook, or the field. */
ArgandResult argand_pattern_material_color(const ArgandPatternMaterial *material, uint64_t time_us, int32_t x, int32_t y,
                                           ArgandRgba *out);

/* ArgandPaintSampler formulas over a const ArgandPatternMaterial (user):
 *   paint          one sample per cell, at the cell's upper left corner
 *                  (floor of the sample point, in whole cells);
 *   point_paint    at the sample point itself, floored to 256ths;
 *   palette_paint  the palette at the sample index, rounded to a phase.
 * The clock is the sample's elapsed time, zero under reduced motion. */
ArgandResult argand_pattern_material_paint(void *user, ArgandPaintSample sample, double index, ArgandColor *out);
ArgandResult argand_pattern_material_point_paint(void *user, ArgandPaintSample sample, double index, ArgandColor *out);
ArgandResult argand_pattern_material_palette_paint(void *user, ArgandPaintSample sample, double index, ArgandColor *out);

/* ---- Stock materials ----------------------------------------------------
 *
 * 24 named materials, ready to install on any node: 12 channel materials
 * (colors authored as moving channels in one space: oklch-hue,
 * oklch-breathe, oklab, hsl, hsv, rgb, linear-rgb, cmyk, indexed,
 * gradient, random, smooth-random) and 12 pattern materials, one per
 * pattern kind, each over a palette of its own (pattern-solid ...
 * pattern-diamond). A stock material is a record: the ink paint, the
 * material hook that installs it (argand_material_hook), the pattern record
 * the pattern materials sample, and the arrays the channel paints read.
 * Change any member, or replace any formula (the paint, the hook's
 * conversion and mixing, the pattern's hooks), then install it with
 * argand_material_stock_hook.
 *
 * The record points into itself: hook.ink at ink, ink at pattern, stops
 * or colors. argand_material_stock fills and binds it; after copying a record,
 * or replacing one of those members, call argand_material_stock_bind on the
 * copy before drawing. */
typedef struct ArgandStockMaterialInfo {
    const char *name, *description;
    bool pattern;                   /* a pattern material (its ink samples `pattern`) */
} ArgandStockMaterialInfo;

typedef struct ArgandStockMaterial {
    ArgandPaint ink;
    ArgandMaterialHook hook;
    ArgandPatternMaterial pattern;
    ArgandColor stops[4];
    ArgandRgba colors[8];
} ArgandStockMaterial;

/* Parameters, zero is stock:
 *   seed        nonzero replaces the seed of every random channel track.
 *   period_ms   nonzero replaces a pattern material's period.
 *   palette     colors replacing a pattern material's palette (at most 32)
 *               or the indexed material's (at most 8).
 *   base        with nonzero alpha, a pattern material's base color. */
typedef struct ArgandMaterialStockOptions {
    uint32_t seed;
    uint32_t period_ms;
    ArgandPaletteView palette;
    ArgandRgba base;
} ArgandMaterialStockOptions;

size_t argand_material_stock_count(void);
ArgandResult argand_material_stock_info(size_t index, ArgandStockMaterialInfo *out);
/* The index of a material by name; unknown names are INVALID_ARGUMENT. */
ArgandResult argand_material_stock_find(const char *name, size_t *index);
/* The named material, complete and bound (options may be NULL). An unknown
 * name, a palette too long for the material or an invalid result is
 * INVALID_ARGUMENT; *out is unchanged on failure. */
ArgandResult argand_material_stock(const char *name, const ArgandMaterialStockOptions *options, ArgandStockMaterial *out);
/* Point hook.ink at ink and, while ink is the stock kind, ink's sampler at
 * pattern (a pattern material) or its stops and palette at stops and
 * colors (a channel material). */
void argand_material_stock_bind(ArgandStockMaterial *material);
/* Bind, then the paint hook of hook (argand_material_hook). The record is
 * borrowed while the hook is installed. */
ArgandPaintHook argand_material_stock_hook(ArgandStockMaterial *material);

#ifdef __cplusplus
}
#endif
#endif
