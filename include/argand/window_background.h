#ifndef ARGAND_WINDOW_BACKGROUND_H
#define ARGAND_WINDOW_BACKGROUND_H

#include <argand/shade.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- The window palette -------------------------------------------------
 *
 * A ramp of 2048 colors spread over up to 32 stops in OKLCH, at a locked
 * lightness and capped chroma, dimmed toward the background, plus a 360-step
 * ink wheel of text colors. Backgrounds, glass and window contents read it;
 * it is a plain record, so a caller may index the ramp itself.
 *
 * Each stop's hue blends toward the next over its share of the ramp (its
 * weight over the total), feathered by a smoothstep; a stop with chroma
 * below 0.005 takes its neighbour's hue. A ramp entry is OKLCH lightness
 * background + (lightness - background) * brightness (lightness the locked
 * value, or the stops' own blended), chroma min(blended + 0.025, chroma) *
 * brightness and the blended hue plus hue_offset, converted in fixed point
 * (thousandths of lightness, ten-thousandths of chroma, thousandths of a
 * degree) with chroma reduced into sRGB. The wheel holds the text lightness
 * and chroma at every whole degree. */
enum { ARGAND_WINDOW_PALETTE_STOPS = 32, ARGAND_WINDOW_PALETTE_RAMP = 2048, ARGAND_WINDOW_PALETTE_WHEEL = 360 };

/* The members of ArgandWindowPaletteOptions that replace the stock value when
 * their bit is in `set`; zero is a value like any other there. */
typedef enum ArgandWindowPaletteSet {
    ARGAND_WINDOW_PALETTE_SET_BACKGROUND = 1u << 0, ARGAND_WINDOW_PALETTE_SET_INK = 1u << 1,
    ARGAND_WINDOW_PALETTE_SET_LOCK_LIGHTNESS = 1u << 2, ARGAND_WINDOW_PALETTE_SET_LIGHTNESS = 1u << 3,
    ARGAND_WINDOW_PALETTE_SET_CHROMA = 1u << 4, ARGAND_WINDOW_PALETTE_SET_BRIGHTNESS = 1u << 5,
    ARGAND_WINDOW_PALETTE_SET_FEATHER = 1u << 6, ARGAND_WINDOW_PALETTE_SET_TEXT_LIGHTNESS = 1u << 7,
    ARGAND_WINDOW_PALETTE_SET_TEXT_CHROMA = 1u << 8
} ArgandWindowPaletteSet;

/* A zero record is the stock palette. Stock values and ranges (out of range
 * or not finite is refused):
 *   colors          0 to 32 stops (none: #647795 #af88bb #69a9a5 #b89477 #73709f)
 *   weights         one a stop, each above 0 and up to 1000 (fewer: 1 each)
 *   background      #101319; the paper backgrounds draw on
 *   ink             #dfd8cc
 *   lock_lightness  true          lightness       0.62, 0..1
 *   chroma          0.14, 0..0.4  brightness      0.28, 0..1
 *   hue_offset      0, -3600..3600 degrees        feather    1, 0..1
 *   text_lightness  0.83, 0..1    text_chroma     0.1, 0..0.4
 * Colors are read without their alpha. */
typedef struct ArgandWindowPaletteOptions {
    uint32_t set;                   /* ArgandWindowPaletteSet bits. */
    const ArgandRgba *colors;
    size_t color_count;
    const double *weights;
    size_t weight_count;
    ArgandRgba background, ink;
    bool lock_lightness;
    double lightness, chroma, brightness, hue_offset, feather, text_lightness, text_chroma;
} ArgandWindowPaletteOptions;

typedef struct ArgandWindowPalette {
    ArgandRgba ramp[ARGAND_WINDOW_PALETTE_RAMP];
    ArgandRgba wheel[ARGAND_WINDOW_PALETTE_WHEEL];
    double stop_total;              /* The weights' sum: one turn of the ramp. */
    ArgandRgba background, ink;
} ArgandWindowPalette;

/* Build a palette; NULL options are stock. */
ArgandResult argand_window_palette_prepare(const ArgandWindowPaletteOptions *options, ArgandWindowPalette *out);
/* The ramp at a phase: phase / stop_total turns, wrapping, as 2048 steps.
 * The phase is finite and phase / stop_total below 2^53 in magnitude. */
ArgandResult argand_window_palette_color_at(const ArgandWindowPalette *palette, double phase, ArgandRgba *out);
/* The wheel at a hue in degrees, rounded half up to a whole degree. */
ArgandResult argand_window_palette_ink(const ArgandWindowPalette *palette, double hue_degrees, ArgandRgba *out);

/* ---- Window backgrounds -------------------------------------------------
 *
 * 15 animated fields for a window workspace, each a scalar over the screen
 * turned by two axes and drifting with time, looked up in a palette's ramp
 * and drawn at cell, half-block or braille resolution, with a hashed few
 * cells twinkling as stars in the palette's inks. Select one by name with
 * an options record; draw it with argand_window_background_shade as any cell
 * shade (a panel's background, argand_surface_shade, argand_paint_shade or a shade
 * view), on the clock the shade is given. `warp` draws the field without
 * stars; <argand/window_background_warp.h> (spatial library) flies a
 * starfield over it.
 *
 * The field at a cell's subcell (nx, ny in [0,1] of the area) and time t in
 * seconds (whole milliseconds of the clock): pivot by (pivot_x, pivot_y),
 * rotate by gradient_angle + t * rotation_speed degrees, tilt the second
 * axis by axis_pitch + t * second_axis_speed, take the style's scalar p, and
 * look up (p + t * gradient_speed + gradient_phase) / gradient_screens in
 * the ramp. Sines are argand_series_sin, or argand_sin in the observatory variant. */
typedef enum ArgandWindowBackgroundSampling {
    ARGAND_WINDOW_BACKGROUND_HALF, ARGAND_WINDOW_BACKGROUND_VERTICAL, ARGAND_WINDOW_BACKGROUND_BRAILLE, ARGAND_WINDOW_BACKGROUND_CELL,
    /* The sub-cell layouts of shade.h with these names. */
    ARGAND_WINDOW_BACKGROUND_QUADRANTS, ARGAND_WINDOW_BACKGROUND_SEXTANTS, ARGAND_WINDOW_BACKGROUND_OCTANTS, ARGAND_WINDOW_BACKGROUND_WEDGES,
    ARGAND_WINDOW_BACKGROUND_FINEST
} ArgandWindowBackgroundSampling;

typedef enum ArgandWindowBackgroundStars { ARGAND_WINDOW_BACKGROUND_TWINKLE, ARGAND_WINDOW_BACKGROUND_NO_STARS } ArgandWindowBackgroundStars;

typedef enum ArgandWindowBackgroundSet {
    ARGAND_WINDOW_BACKGROUND_SET_SCREENS = 1u << 0, ARGAND_WINDOW_BACKGROUND_SET_ANGLE = 1u << 1,
    ARGAND_WINDOW_BACKGROUND_SET_SPEED = 1u << 2, ARGAND_WINDOW_BACKGROUND_SET_PIVOT_X = 1u << 3,
    ARGAND_WINDOW_BACKGROUND_SET_PIVOT_Y = 1u << 4, ARGAND_WINDOW_BACKGROUND_SET_AXIS_PITCH = 1u << 5,
    ARGAND_WINDOW_BACKGROUND_SET_ROTATION = 1u << 6, ARGAND_WINDOW_BACKGROUND_SET_SECOND_AXIS = 1u << 7,
    ARGAND_WINDOW_BACKGROUND_SET_STAR_DENSITY = 1u << 8
} ArgandWindowBackgroundSet;

/* Which sine the field and the twinkle use, how bright a star peaks and which
 * starfield the warp flies (<argand/window_background_warp.h>):
 *   WORKSPACE    argand_series_sin and argand_series_cos; stars peak at 0.7; the
 *                workspace flight.
 *   OBSERVATORY  argand_sin and argand_cos; stars peak at 0.65; the observatory
 *                flight. */
typedef enum ArgandWindowBackgroundVariant { ARGAND_WINDOW_BACKGROUND_WORKSPACE, ARGAND_WINDOW_BACKGROUND_OBSERVATORY } ArgandWindowBackgroundVariant;

/* The foreground of a blank cell under CELL sampling: the palette's ink, or
 * the cell's own background. */
typedef enum ArgandWindowBackgroundCellInk { ARGAND_WINDOW_BACKGROUND_CELL_INK, ARGAND_WINDOW_BACKGROUND_CELL_MATCH } ArgandWindowBackgroundCellInk;

/* A zero record is the stock: half-block sampling of the stock palette with
 * twinkling stars, the workspace variant. Stock values and ranges (out of
 * range or not finite is refused):
 *   gradient_screens   0.75, 0.01..100  screens one turn of the ramp spans
 *   gradient_angle     -18, degrees     gradient_speed  0.06, -100..100
 *   gradient_phase     0                pivot_x, pivot_y  0.5, -10..10
 *   axis_pitch         20, degrees      rotation_speed  4 degrees a second
 *   second_axis_speed  2 degrees a second
 *   star_density       0.035, 0..1      the share of cells that twinkle
 * Angles and speeds are finite within +-1e6. palette, when set, is copied
 * (NULL is the stock palette); its background is the paper and its ink the
 * ink of braille dots. A star cell takes a glyph of twelve (dots, middle
 * dots, braille), its own period of 2.6 to 8.4 s, and the palette ink at
 * its hashed hue at most 0.7 over the color the cell reads as. */
typedef struct ArgandWindowBackgroundOptions {
    uint32_t set;                   /* ArgandWindowBackgroundSet bits. */
    ArgandWindowBackgroundSampling sampling;
    ArgandWindowBackgroundStars stars;
    double gradient_screens, gradient_angle, gradient_speed, gradient_phase, pivot_x, pivot_y, axis_pitch;
    double rotation_speed, second_axis_speed, star_density;
    const ArgandWindowPalette *palette;
    ArgandWindowBackgroundVariant variant;
    ArgandWindowBackgroundCellInk cell_ink;
} ArgandWindowBackgroundOptions;

typedef struct ArgandWindowBackgroundInfo { const char *name, *description; } ArgandWindowBackgroundInfo;

size_t argand_window_background_count(void);
ArgandResult argand_window_background_info(size_t index, ArgandWindowBackgroundInfo *out);
ArgandResult argand_window_background_find(const char *name, size_t *index);

typedef struct ArgandWindowBackground ArgandWindowBackground;
ArgandResult argand_window_background_create(const ArgandAllocator *allocator, const char *name, const ArgandWindowBackgroundOptions *options,
                                             ArgandWindowBackground **out);
void argand_window_background_destroy(ArgandWindowBackground *background);
/* The palette the background draws with. */
const ArgandWindowPalette *argand_window_background_palette(const ArgandWindowBackground *background);
/* The ramp phase of the field at (nx, ny) at a time. */
ArgandResult argand_window_background_field(const ArgandWindowBackground *background, double nx, double ny, ArgandTimeUs time, double *out);
/* The ArgandCellShade drawing the background: context is the background, the
 * clock the sample's. It writes the background's scratch, so one background
 * is drawn by one thread at a time. */
ArgandResult argand_window_background_shade(void *context, const ArgandShadeSample *sample, ArgandShadeCell *out, bool *keep);

/* ---- Glass ----------------------------------------------------------------
 *
 * A translucent pane over what lies beneath, with a line of text on each of
 * its first four rows: the background mixes toward color by alpha (half
 * blocks and braille tint their ink as well), the cell is flattened to the
 * color it reads as, and the text, indented by indent columns on each side,
 * is drawn in its row's ink. Mixes are a + (b - a) * t, rounded to nearest.
 * Lines are ASCII; the record and its lines are borrowed while drawn. */
typedef struct ArgandWindowGlass {
    ArgandRgba color;
    double alpha;                   /* 0..1 */
    ArgandByteView lines[4];
    ArgandRgba ink[4];
    int32_t indent;
} ArgandWindowGlass;
/* The ArgandCellShade drawing glass: context is a const ArgandWindowGlass. */
ArgandResult argand_window_glass_shade(void *context, const ArgandShadeSample *sample, ArgandShadeCell *out, bool *keep);

#ifdef __cplusplus
}
#endif
#endif
