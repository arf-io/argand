#ifndef ARGAND_BACKDROP_H
#define ARGAND_BACKDROP_H

#include <argand/camera_rig.h>
#include <argand/canvas.h>
#include <argand/component.h>
#include <argand/cell_layer.h>
#include <argand/layer_raster.h>
#include <argand/twinkle.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- Backdrop ------------------------------------------------------------- */

/* What one backdrop render sees. fov is horizontal, in degrees; the stock
 * projection treats a cell as twice as tall as it is wide. previous is the
 * camera a trail's exposure earlier, used for star trails.
 *
 * With a `flight`, the camera moves by itself: every render samples the
 * plan at time - flight_start_us into camera, and exposure_us earlier into
 * previous (has_previous when exposure_us is nonzero), so a mounted backdrop
 * flies and leaves trails with no per-frame work by the application. The
 * plan and its steps are borrowed. Zero values are
 * stock: the frame's size, a 60 degree field of view and depths 0.1 to
 * 1000; callbacks receive the resolved view. Dot starfields draw into an
 * ArgandLayerRaster built from `raster` (its cells and sampling are the
 * backdrop's; zero fields are the raster's stock values).
 *
 * With a `target`, the sample stage draws into the caller's raster
 * instead: sample fields set each sample's background and dot starfields
 * add fragments, for the caller to layer other geometry over and resolve.
 * The target must have the view's cells. Cell-stage layers are refused,
 * nothing is encoded and the frame may be NULL. A starfield without a tag
 * of its own takes `star_tag`, or the stock tag when that has no owner.
 * The target's rules govern: fragments merge as duplicates only under a
 * nonzero owner, and its resolve replaces a field's sampling. */
typedef struct ArgandBackdropView {
    ArgandCellSize size;
    ArgandTimeUs time;
    ArgandRgba background;
    ArgandCameraPose camera, previous;
    bool has_previous;
    double fov_degrees, near_depth, far_depth;
    const ArgandMath *math;
    const ArgandAllocator *allocator;  /* Scratch samples; NULL is the C heap. */
    ArgandLayerRasterOptions raster;
    ArgandLayerRaster *target;
    ArgandLayerTag star_tag;
    const ArgandFlightPlan *flight;
    ArgandTimeUs flight_start_us, exposure_us;
} ArgandBackdropView;

/* A point of a field layer: the top-left corner and extent of the sample,
 * in cell units. */
typedef struct ArgandBackdropSample {
    double x, y, width, height;
} ArgandBackdropSample;

/* How a field reaches cells: its `grid`, a glyph style (base.h) of these, AS_DRAWN being SAMPLES.
 *   SAMPLES       2 x 4 samples per cell, reduced by `sampling` and `average`.
 *   HALF_BLOCK    top and bottom halves as U+2580.
 *   HALF_COLUMNS  left and right halves as U+258C.
 *   CELL          one sample per cell as the background.
 *   DITHER    a braille dot per sample where the fractional part of the
 *             scalar exceeds threshold(x, y, dot); the foreground is the
 *             cell-center color over field.background.
 * Where the view's glyph style is ARGAND_GLYPHS_SHAPES, or every layer asks for
 * ARGAND_GLYPHS_SHAPES (a field's `sampling`, a starfield's tag), HALF and CELL
 * fields with the starfields over them are one picture of 4 x 8 points a
 * cell: the field is evaluated for half cells and runs smoothly between
 * them, a star and its trail are points of light, whatever glyph their look
 * names, and each cell is drawn as ARGAND_GLYPH_SET_SHAPES says. */

/* A NULL scalar is zero everywhere; a NULL color is the view background. */
typedef struct ArgandBackdropField {
    ArgandResult (*scalar)(void *user, const ArgandBackdropView *view, ArgandBackdropSample sample, double *out);
    ArgandResult (*color)(void *user, const ArgandBackdropView *view, double scalar, ArgandRgba *out);
    /* DITHER only: the threshold in [0, 1) of dot (0..7, row-major) of a cell. */
    ArgandResult (*threshold)(void *user, int32_t x, int32_t y, unsigned dot, double *out);
    /* SAMPLES with braille or hybrid sampling: which samples of a cell no
     * star covers are foreground (bit k is sample k, row-major). Zero keeps
     * the sampler's fallback. NULL uses the sampler's own contrast rule. */
    ArgandResult (*contrast)(void *user, const ArgandRgba pixels[8], unsigned *dots);
    void *user;
    ArgandGlyphStyle grid;
    ArgandGlyphStyle sampling;
    ArgandSampleAverage average;
    ArgandRgba background;      /* DITHER cell background. */
} ArgandBackdropField;

/* One star. Lattice layers ask for star `index` of a lattice cell; list
 * layers ask for star `index` of `count`. `previous`, when has_previous,
 * is where the star was trail_us earlier (a moving star); otherwise
 * trails use the view's previous camera. */
typedef struct ArgandStar {
    ArgandVec3 position, previous;
    bool has_previous;
    double luminance, hue, phase;
    uint32_t seed;
} ArgandStar;

/* When a mark of a glyph layer is drawn, relative to the star's trail. */
typedef enum ArgandStarMarkWhen { ARGAND_STAR_MARK_ALWAYS, ARGAND_STAR_MARK_WITHOUT_TRAIL, ARGAND_STAR_MARK_WITH_TRAIL } ArgandStarMarkWhen;

/* One mark of a star at its projected position. Glyph layers write scalar
 * into the cell at offset (dx, dy) cells, or with dot light the braille
 * dot nearest the projected point (offset in cells); dot layers add a
 * layer-raster fragment at offset (dx, dy) samples. Alpha is clamped to
 * [0, 1]. */
typedef struct ArgandStarMark {
    int32_t dx, dy;
    double alpha;
    uint32_t scalar;
    bool dot;
    ArgandStarMarkWhen when;
} ArgandStarMark;

/* A look writes its marks into the storage the draw hands it (at most
 * the starfield's mark_capacity) and says here how many. */
typedef struct ArgandStarLook {
    ArgandRgba color;
    size_t mark_count;          /* Zero: no marks; the star is skipped. More than the capacity fails the draw. */
    double trail_alpha;         /* Zero: no trail. */
} ArgandStarLook;

/* Where a world point lands: x and y in the layer's grid (cells for
 * glyph layers, samples for dot layers), depth along the view. Return
 * visible=false to cull. */
typedef ArgandResult (*ArgandStarProject)(void *user, const ArgandBackdropView *view, const ArgandCameraPose *camera,
                                          ArgandVec3 world, bool *visible, double *x, double *y, double *depth);

/* The stock look as data, used when a starfield has no look callback. A
 * star takes palette[floor(hue * palette_count)] when a palette is given,
 * else color; its alpha fades toward the layer's radius, scaled by its
 * luminance, by alpha and by the twinkle. As the twinkle rises the color
 * moves toward peak. A nonzero trail_alpha draws the star's trail when the
 * view or the star has a previous position. The twinkle also scales the
 * marks a custom look returns. Zero fields are stock: a pale white, the
 * glyph U+00B7, no trail, a steady light. The palette is borrowed.
 * A star's light is its alpha before the style's alpha and twinkle,
 * (1 - distance / radius) (0.35 + 0.65 luminance). On a glyph layer a star
 * whose light reaches 0.45, 0.62 or 0.8 draws glyphs[0], glyphs[1] or
 * glyphs[2] in place of glyph (a zero entry keeps the glyph below it), so
 * near bright stars read as larger ones. With trail_by_light the trail's
 * alpha is trail_alpha times the light, so near stars streak and far ones
 * barely do. */
typedef struct ArgandStarStyle {
    ArgandRgba color;
    const ArgandRgba *palette;
    size_t palette_count;
    ArgandRgba peak;            /* Zero alpha: the star keeps its color. */
    uint32_t glyph;             /* Glyph layers only. */
    double alpha;               /* Zero: 1. */
    double trail_alpha;
    ArgandTwinkle twinkle;
    uint32_t glyphs[3];         /* Glyph layers: the brighter stars' glyphs; zero: glyph. */
    bool trail_by_light;
} ArgandStarStyle;

/* Stars that move under a still camera. Every star, stock or from a
 * callback, is carried along velocity (world units a second) by the view's
 * time, and the field never runs out: a lattice moves as a whole, and the
 * cells around the camera are the ones it has reached by then; a list is
 * wrapped into the cube of half-size wrap around the camera (zero: the
 * layer's radius), which for a lattice only leaves out the stars beyond it
 * (zero: none). A velocity changed at some time changes where the field
 * has been carried by then: move the camera by the same amount to keep the
 * stars in their places. With trail_us the star
 * also reports where it was that much earlier, which a look's trail (or
 * the style's trail_alpha) draws as a streak. */
typedef struct ArgandStarDrift {
    ArgandVec3 velocity;
    double wrap;
    ArgandTimeUs trail_us;
} ArgandStarDrift;

typedef enum ArgandStarSource { ARGAND_STARS_LATTICE, ARGAND_STARS_LIST } ArgandStarSource;
typedef enum ArgandStarCull {
    ARGAND_STARS_SPHERE,       /* Lattice cells whose box meets the sphere of radius. */
    ARGAND_STARS_CUBE          /* The cube of floor(radius / cell)+1 cells (at most max_extent). */
} ArgandStarCull;
typedef enum ArgandStarOutput { ARGAND_STARS_GLYPHS, ARGAND_STARS_DOTS } ArgandStarOutput;

/* A starfield layer. A lattice fills space with per_cell stars (zero: one)
 * in each cell of size cell_size (zero: 10) within radius (zero: 100) of
 * the camera, visiting cells by z, then y, then x, ascending (z descending
 * into -Z when mirror_z). A list layer has count stars. Each star is
 * generated, projected, looked up, then drawn: glyph layers paint cells
 * (argand_cell_layer_glyph, _dot, _line under `paint`) after any trail; dot
 * layers add fragments tagged `tag` to the layer raster (a zero owner is
 * the stock tag: owner layer index + 1, detail, priority 2, braille), each
 * first passing `visible` when given, for example a depth test against a
 * scene drawn beneath (see argand_backdrop_render_over). */
typedef struct ArgandStarfield {
    ArgandStarSource source;
    double cell_size, radius;
    unsigned per_cell, max_extent;
    ArgandStarCull cull;
    bool mirror_z;
    size_t count;
    ArgandStarOutput output;
    double trail_limit;         /* Longest trail in cells (y counted twice); zero: no limit. */
    /* NULL: argand_star_hash placed in its lattice cell, or uniformly in the
     * cube of half-size radius around the camera for a list. */
    ArgandResult (*star)(void *user, const ArgandBackdropView *view, int32_t cell_x, int32_t cell_y, int32_t cell_z,
                         uint32_t index, ArgandStar *out);
    /* NULL: the stock look, one dot or glyph drawn as `style` says. A look
     * writes up to capacity marks into marks, which the draw owns and reads
     * when the look returns, and fills out. */
    ArgandResult (*look)(void *user, const ArgandBackdropView *view, const ArgandStar *star, double distance, double depth,
                         ArgandStarLook *out, ArgandStarMark *marks, size_t capacity);
    ArgandStarProject project;  /* NULL: argand_backdrop_project, scaled to samples for dots. */
    ArgandResult (*visible)(void *user, const ArgandBackdropView *view, ArgandCellPoint sample, double depth, bool *out);
    void *user;
    ArgandMixRules paint;
    ArgandLayerTag tag;
    ArgandStarStyle style;      /* The stock look as data; its twinkle also scales a custom look. */
    ArgandStarDrift drift;
    size_t mark_capacity;       /* Marks a look may write for one star; zero: 4. More than 4 are allocated per draw from the view's allocator. */
} ArgandStarfield;

/* A cell layer: one optional glyph per cell, stamped with
 * argand_cell_layer_glyph (a twinkling sky, a cell texture). The glyph comes
 * from the callback, or from `stars` when there is none. */
typedef struct ArgandBackdropCells {
    ArgandResult (*cell)(void *user, const ArgandBackdropView *view, int32_t x, int32_t y, bool *visible,
                         uint32_t *scalar, ArgandRgba *color, double *alpha);
    void *user;
    ArgandMixRules paint;
    ArgandCellStars stars;
} ArgandBackdropCells;

/* The escape hatch: paint the resolved cells directly with <argand/cell_layer.h>. */
typedef struct ArgandBackdropPaint {
    ArgandResult (*paint)(void *user, const ArgandBackdropView *view, ArgandCellLayer *cells);
    void *user;
} ArgandBackdropPaint;

typedef enum ArgandBackdropLayerKind {
    ARGAND_BACKDROP_LAYER_FIELD, ARGAND_BACKDROP_LAYER_STARS, ARGAND_BACKDROP_LAYER_CELLS, ARGAND_BACKDROP_LAYER_PAINT
} ArgandBackdropLayerKind;

typedef struct ArgandBackdropLayer {
    ArgandBackdropLayerKind kind;
    ArgandBackdropField field;
    ArgandStarfield stars;
    ArgandBackdropCells cells;
    ArgandBackdropPaint paint;
} ArgandBackdropLayer;

/* Render layers in order into a frame of view->size. Sample-stage layers
 * (SAMPLES fields and dot starfields) build samples that start at
 * view->background; they are encoded into cells before the first other
 * layer, so sample-stage layers come first. A cell a dot starfield owns
 * resolves through the layer raster; the rest use the field's sampling.
 * Every callback failure stops the render. */
ArgandResult argand_backdrop_render(const ArgandBackdropLayer *layers, size_t count, const ArgandBackdropView *view,
                                    ArgandFrame *frame);
/* The same over a scene already drawn into a canvas of view->size cells:
 * the scene's samples are the starting samples, a cell no star owns
 * encodes exactly as argand_canvas_cell(scene, cell, encode) would, and a
 * starfield's `visible` callback can test against the scene's depth plane. */
ArgandResult argand_backdrop_render_over(const ArgandBackdropLayer *layers, size_t count, const ArgandBackdropView *view,
                                         const ArgandCanvas *scene, ArgandCanvasRender encode, ArgandFrame *frame);

/* The stock projection: perspective along the camera's forward with a
 * horizontal field of view across view->size.columns, y halved for the
 * cell aspect, depth in [near_depth, far_depth]. Output is in cells. */
ArgandResult argand_backdrop_project(void *user, const ArgandBackdropView *view, const ArgandCameraPose *camera, ArgandVec3 world,
                                     bool *visible, double *x, double *y, double *depth);

/* ---- A backdrop as a component -------------------------------------- */

/* A leaf that renders the layers into its own cells at every paint, so a
 * sky or scene field sits in a tree beneath other components. The view is
 * copied; its size becomes the node's assigned size and its time the tree
 * time of the paint (under reduced motion, the time the motion stopped).
 * Every cell is written as rendered, glyph, foreground and background,
 * over whatever lies beneath. A nonzero repaint_us repaints on that
 * cadence under full motion; with a zero repaint_us a backdrop whose view
 * has a flight or whose layers twinkle repaints every frame at 60 a second
 * (ARGAND_FRAME_US), and
 * any other backdrop only when the tree repaints it. The layers, and
 * everything their callbacks and arrays reference, are borrowed for the
 * life of the mount. */
typedef struct ArgandBackdropOptions {
    const ArgandBackdropLayer *layers;
    size_t count;
    ArgandBackdropView view;
    ArgandTimeUs repaint_us;
} ArgandBackdropOptions;
ArgandResult argand_backdrop_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount, const ArgandBackdropOptions *options,
                                   ArgandNodeId *out);
ArgandResult argand_backdrop_set(ArgandTree *tree, ArgandNodeId node, const ArgandBackdropOptions *options);
/* Whether a render of these layers under this view changes with time by
 * itself: the view flies, a stock layer twinkles or a starfield drifts. */
bool argand_backdrop_animates(const ArgandBackdropLayer *layers, size_t count, const ArgandBackdropView *view);

/* A stock lattice star: uniform position in the cell, luminance, hue and
 * phase in [0, 1), all from an integer hash of seed and the cell. */
typedef struct ArgandStarHash { uint32_t seed; } ArgandStarHash;
ArgandResult argand_star_hash(void *user, const ArgandBackdropView *view, int32_t cell_x, int32_t cell_y, int32_t cell_z,
                              uint32_t index, ArgandStar *out);

#ifdef __cplusplus
}
#endif
#endif
