#ifndef ARGAND_SKY_H
#define ARGAND_SKY_H

#include <argand/backdrop.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- Skies (spatial library) ---------------------------------------------
 *
 * Seven environment fields to draw behind a scene, each optionally under one
 * of two starfields, as backdrop layers (<argand/backdrop.h>). Select a
 * field by name with an options record; argand_sky_layers fills the layers for
 * argand_backdrop_render, argand_backdrop_mount, a layer view's backdrop or any other
 * consumer of backdrop layers. Every formula is a public callback whose user
 * is the sky, so a caller may replace any one of them in the layers it is
 * given, or assemble its own layers from them.
 *
 * The fields, over the 2 x 4 sample grid of the screen (x, y in samples) at
 * t seconds, with table sines in degrees (argand_table_sin) and Newton roots:
 *   solid     the background everywhere
 *   linear    x * 0.004 + t * 0.055: a slow horizontal sweep
 *   plasma    a quarter of four sines across x, y, the diagonal and rings
 *             around sample (180, 80), each drifting at its own rate
 *   wave      sin(0.8 x + 19 t) + sin(1.5 y + 0.5 x - 11 t)
 *   caustic   sin(2 x + 12 t) sin(2.6 y - 14 t) + sin(1.7 (x + y))
 *   contours  rings around the top-left corner drifting outward,
 *             0.02 |(x, y)| + 0.06 t
 *   haze      clouds of deep colour with clear sky between them, turning
 *             slowly through the whole hue wheel (below); stars drawn over
 *             it are in clear space in front of it
 * A value p of the first five fields reads entry floor(p * 63 + 128) mod 256 of a palette rebuilt for
 * each time: OKLCH lightness 0.32 + 0.13 sin(entry * 360 / 256), chroma 0.05
 * and hue 220 + 1.1 per entry + 4 a second, mixed 0.42 over the background.
 * Cells reduce by `sampling`; with braille or hybrid sampling a cell's
 * samples are dots when their luminance (0.3 R + 0.59 G + 0.11 B) exceeds the
 * cell's mean by one, and a cell has dots only when the samples' absolute
 * deviations from that mean add up to more than 12.
 *
 * The starfields:
 *   STUDY   a lattice of 50-unit cells around the camera, 1 + star_count / 125
 *           stars a cell, within star_far, drawn as braille dot fragments
 *           (owner 0x10000000, detail, priority 2). A star's color is OKLCH
 *           lightness 0.73 to 0.89, chroma 0.02 and hue 40 to 310 by its
 *           hashed luminance and hue; its exposure is 1 / (0.65 + d^2 / 1800)
 *           within [0.12, 1] at distance d, eased out over the outer fifth of
 *           the radius and the nearest 1.5 units; it twinkles by 17% at 40
 *           degrees a second from its own phase, and a nearly fully exposed
 *           star lights the sample to its right at a fifth. Stars project as
 *           argand_weather_view_project does (table sine) over the viewport,
 *           truncated to whole samples.
 *   SOURCE  a lattice of 80-unit cells within `radius`, `density` stars a
 *           cell, mirrored into -Z, drawn as glyphs on cells: a star of
 *           luminance l at distance d has alpha (1 - e^(-l exposure / (16 +
 *           d^2))) under a smoothstep fade over the outer 28% of the radius,
 *           skipped below 0.008; it is U+22C6 nearer than 18 units, U+2219
 *           nearer than 55 and U+00B7 beyond, in the ink wheel of
 *           argand_text_transition_wheel at text_lightness and text_chroma by its
 *           hue. With trail_ms the star streaks at half its alpha toward
 *           where the view's previous camera saw it, at most 30 cells; the
 *           view needs a previous camera (has_previous, or a flight with
 *           exposure_us).
 * The haze, at u = x / columns and v = y / rows of the view (the sample's
 * centre, in cells), t seconds, scale s, heading h and energy e, with N the
 * value noise below:
 *   flow    N(1.6 s u + h / 100, 1.2 s v, 0.04 t)
 *   cloud   N(3.4 s u + 1.4 flow + 0.02 t, 2.6 s v - 0.015 t, 0.07 t)
 *   fine    N(7 s u - 0.03 t, 5 s v, 0.1 t)
 *   level   smoothstep((0.72 cloud + 0.28 fine - 0.3) / 0.42) (0.5 + 0.5 e)
 *   hue     flow 0.42 + 0.2 u + 0.1 v + t / turn, in turns
 * At each whole degree d of hue the tint is the OKLCH color at
 * haze_lightness, haze_chroma and the hue haze_hue + d where haze_range is
 * 360, and haze_hue + haze_range (1 - |1 - d / 180|) where it is less, which
 * goes to the far end of the range and back (chroma reduced into sRGB), and
 * its ramp is the tint mixed in OKLab over the background by haze_depth k /
 * 32, k = 0..32, clipped into sRGB. A sample's color interpolates the ramps
 * of its two whole degrees (the hue to a tenth of a degree) and the two
 * entries around 32 times its level linearly in sRGB, rounded half up. N(x, y, z) is value
 * noise: the lattice value at integer (i, j, k) is the low 16 bits of
 * argand_hash32(i 73856093 ^ j 19349663 ^ k 83492791) over 65535, mixed
 * between the eight corners around the point by smoothstep weights (x, y
 * bilinear, then z linear). The scalar is floor(hue 3600) + level 0.999.
 * The haze is drawn in upper half blocks (ARGAND_GLYPHS_HALF_BLOCK) unless
 * `sampling` is set, which draws it on the sample grid in that sampling;
 * with ARGAND_GLYPHS_SHAPES it stays on half cells and runs smoothly between them.
 * Braille dot stars (the study starfield) draw in the sample stage, which
 * argand_backdrop_render takes before any cell layer: under them, set
 * `sampling` so the haze is on the sample grid too.
 * The two looks are formulas of their own rather than ArgandStarStyle data: the
 * study star's color comes from its own luminance and hue in OKLCH and its
 * halo is a second mark at a threshold, and the source star's exposure law
 * and distance-chosen glyph are not a fade toward the radius. */
typedef enum ArgandSkyStars { ARGAND_SKY_NO_STARS, ARGAND_SKY_STUDY_STARS, ARGAND_SKY_SOURCE_STARS } ArgandSkyStars;

/* The members of ArgandSkyOptions that replace the stock value when their bit
 * is in `set`; zero is a value like any other there. */
typedef enum ArgandSkySet {
    ARGAND_SKY_SET_BACKGROUND = 1u << 0, ARGAND_SKY_SET_SAMPLING = 1u << 1, ARGAND_SKY_SET_SEED = 1u << 2,
    ARGAND_SKY_SET_STAR_COUNT = 1u << 3, ARGAND_SKY_SET_STAR_FAR = 1u << 4, ARGAND_SKY_SET_DENSITY = 1u << 5,
    ARGAND_SKY_SET_RADIUS = 1u << 6, ARGAND_SKY_SET_EXPOSURE = 1u << 7, ARGAND_SKY_SET_TRAIL = 1u << 8,
    ARGAND_SKY_SET_TEXT_LIGHTNESS = 1u << 9, ARGAND_SKY_SET_TEXT_CHROMA = 1u << 10,
    ARGAND_SKY_SET_HAZE_DEPTH = 1u << 11, ARGAND_SKY_SET_HAZE_TURN = 1u << 12, ARGAND_SKY_SET_HAZE_SCALE = 1u << 13,
    ARGAND_SKY_SET_HAZE_LIGHTNESS = 1u << 14, ARGAND_SKY_SET_HAZE_CHROMA = 1u << 15, ARGAND_SKY_SET_HAZE_HEADING = 1u << 16,
    ARGAND_SKY_SET_HAZE_ENERGY = 1u << 17, ARGAND_SKY_SET_HAZE_HUE = 1u << 18, ARGAND_SKY_SET_HAZE_RANGE = 1u << 19
} ArgandSkySet;

/* A zero record is the field alone, stock. Stock values and ranges (out of
 * range or not finite is refused):
 *   background      #111018 (read without its alpha)
 *   sampling        hybrid; any ArgandGlyphStyle
 *   stars           none, study or source
 *   seed            2030; any
 * The study starfield:
 *   star_count      150, 0..1000000: stars a lattice cell is 1 + star_count / 125
 *   star_far        150, 1..100000 world units
 *   viewport        the cells the stars project over; zero is the view's
 *                   columns and its rows less four (at least one)
 * The source starfield:
 *   density         9, 1..1024 stars a lattice cell
 *   radius          280, 1..100000 world units
 *   exposure        6500, 0..1e9
 *   trail_ms        100, 0..10000; zero draws no trails
 *   text_lightness  0.83, 0..1     text_chroma  0.1, 0..0.4
 * The haze:
 *   haze_depth      0.6, 0..1: how much of the background the thickest
 *                   haze covers
 *   haze_turn_s     90, 1..86400 seconds a turn of the hue wheel
 *   haze_scale      1, 0.05..20: the clouds' frequency (2 is clouds half
 *                   the size)
 *   haze_lightness  0.47, 0..1     haze_chroma  0.19, 0..0.4
 *   haze_heading    0, -3600..3600 degrees: the flow's offset, so a
 *                   turning camera can carry the haze with it
 *   haze_energy     1, 0..1: 0 is the haze at half its level (quiet
 *                   behind dense content)
 *   haze_hue        0, -360..360 degrees: the OKLCH hue the colours begin at
 *   haze_range      360, 0..360 degrees of hue they run through from there;
 *                   less than the whole wheel goes there and back: 300 and
 *                   115 are violet, pink, red and orange, and 0 is one hue */
typedef struct ArgandSkyOptions {
    uint32_t set;                   /* ArgandSkySet bits. */
    ArgandRgba background;
    ArgandGlyphStyle sampling;
    ArgandSkyStars stars;
    uint32_t seed;
    uint32_t star_count;
    double star_far;
    ArgandCellSize viewport;
    uint32_t density;
    double radius, exposure, trail_ms, text_lightness, text_chroma;
    double haze_depth, haze_turn_s, haze_scale, haze_lightness, haze_chroma, haze_heading, haze_energy;
    double haze_hue, haze_range;
} ArgandSkyOptions;


size_t argand_sky_count(void);
ArgandResult argand_sky_info(size_t index, ArgandNameInfo *out);
/* The index of a field by name; unknown names are INVALID_ARGUMENT. */
ArgandResult argand_sky_find(const char *name, size_t *index);

typedef struct ArgandSky ArgandSky;
/* NULL options are stock. */
ArgandResult argand_sky_create(const ArgandAllocator *allocator, const char *name, const ArgandSkyOptions *options, ArgandSky **out);
void argand_sky_destroy(ArgandSky *sky);
/* Replace a sky's options in place, validated as argand_sky_create validates
 * them; a refusal changes nothing. The field keeps its name, and layers
 * taken before keep drawing the field with the new options; take them
 * again after changing the stars, the sampling or a starfield option. For
 * a haze that follows a camera or quiets behind content each frame. */
ArgandResult argand_sky_update(ArgandSky *sky, const ArgandSkyOptions *options);

/* The sky's layers: its field (SAMPLES grid, sRGB average), then its
 * starfield when it has one; count receives how many. The layers borrow
 * the sky, which must outlive them. The field keeps a palette for the last
 * time drawn, so one sky is drawn by one thread at a time. */
enum { ARGAND_SKY_LAYERS = 2 };
ArgandResult argand_sky_layers(ArgandSky *sky, ArgandBackdropLayer layers[ARGAND_SKY_LAYERS], size_t *count);

/* The formulas. user is the ArgandSky. */
ArgandResult argand_sky_field_scalar(void *user, const ArgandBackdropView *view, ArgandBackdropSample sample, double *out);
ArgandResult argand_sky_field_color(void *user, const ArgandBackdropView *view, double scalar, ArgandRgba *out);
ArgandResult argand_sky_field_contrast(void *user, const ArgandRgba pixels[8], unsigned *dots);
ArgandResult argand_sky_study_star(void *user, const ArgandBackdropView *view, int32_t cell_x, int32_t cell_y, int32_t cell_z,
                                   uint32_t index, ArgandStar *out);
ArgandResult argand_sky_study_look(void *user, const ArgandBackdropView *view, const ArgandStar *star, double distance, double depth,
                                   ArgandStarLook *out, ArgandStarMark *marks, size_t capacity);
ArgandResult argand_sky_study_project(void *user, const ArgandBackdropView *view, const ArgandCameraPose *camera, ArgandVec3 world,
                                      bool *visible, double *x, double *y, double *depth);
ArgandResult argand_sky_source_star(void *user, const ArgandBackdropView *view, int32_t cell_x, int32_t cell_y, int32_t cell_z,
                                    uint32_t index, ArgandStar *out);
ArgandResult argand_sky_source_look(void *user, const ArgandBackdropView *view, const ArgandStar *star, double distance, double depth,
                                    ArgandStarLook *out, ArgandStarMark *marks, size_t capacity);

#ifdef __cplusplus
}
#endif
#endif
