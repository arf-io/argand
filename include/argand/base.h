#ifndef ARGAND_BASE_H
#define ARGAND_BASE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Common value types and result categories. Individual APIs define their errors. */
typedef enum ArgandResult {
    ARGAND_RESULT_OK = 0,
    ARGAND_RESULT_INVALID_ARGUMENT = 1,
    ARGAND_RESULT_OUT_OF_RANGE = 2,
    ARGAND_RESULT_ALLOCATION_FAILED = 3,
    ARGAND_RESULT_INSUFFICIENT_BUFFER = 4,
    ARGAND_RESULT_STALE_REFERENCE = 5,
    ARGAND_RESULT_WRONG_PHASE = 6,
    ARGAND_RESULT_UNSUPPORTED_CAPABILITY = 7,
    ARGAND_RESULT_TRANSPORT_FAILED = 8,
    ARGAND_RESULT_CALLBACK_FAILED = 9
} ArgandResult;

typedef uint64_t ArgandTimeUs;
/* Encoded sRGB channels and straight alpha, in byte order RGBA. */
typedef struct ArgandRgba { uint8_t red, green, blue, alpha; } ArgandRgba;

typedef struct ArgandByteView {
    const char *data;
    size_t count;
} ArgandByteView;

/* For APIs that accept an allocator, NULL selects the C allocator. A custom
 * allocator supplies both callbacks. The object copies this record and its
 * context must remain valid until destruction. Callbacks receive nonzero
 * sizes and the required alignment in bytes. Release receives the exact size
 * and alignment of the original successful allocation. Return NULL on
 * allocation failure. Callbacks must not reenter the object being mutated. */
typedef struct ArgandAllocator {
    void *context;
    void *(*allocate)(void *context, size_t bytes, size_t alignment);
    void (*release)(void *context, void *address, size_t bytes, size_t alignment);
} ArgandAllocator;

typedef struct ArgandCellPoint { int32_t x, y; } ArgandCellPoint;
typedef struct ArgandCellSize { uint32_t columns, rows; } ArgandCellSize;
typedef struct ArgandCellRect { ArgandCellPoint origin; ArgandCellSize size; } ArgandCellRect;
typedef struct ArgandExtentRange { uint32_t min, max; bool bounded; } ArgandExtentRange;
typedef struct ArgandConstraints { ArgandExtentRange columns, rows; } ArgandConstraints;

typedef enum ArgandWidthChoice { ARGAND_WIDTH_ONE = 1, ARGAND_WIDTH_TWO = 2 } ArgandWidthChoice;
typedef struct ArgandWidthPolicy { ArgandWidthChoice ambiguous, emoji; } ArgandWidthPolicy;
typedef enum ArgandMotionPolicy { ARGAND_MOTION_FULL, ARGAND_MOTION_REDUCED } ArgandMotionPolicy;
/* Which characters a picture is drawn with. One list for every part of the
 * SDK that turns pictures into characters: a whole tree
 * (argand_tree_set_glyph_style), a canvas, a shade, a window background, a
 * backdrop, a plot. A part that cannot draw a style refuses it.
 *   AS_DRAWN       zero: what the part does when nothing is said. For a tree,
 *                  every component keeps its own style.
 *   CELL           one colour a cell.
 *   HALF_BLOCK     an upper and a lower half.
 *   QUADRANT       parts of 2 x 2.
 *   SEXTANT        parts of 2 x 3.
 *   OCTANT         parts of 2 x 4, which many fonts lack yet.
 *   WEDGE          edges at an angle, and level ones at eight heights.
 *   BRAILLE        eight dots.
 *   FINEST         the closest of quadrants, eighths, sextants and wedges.
 *   SHAPES         octants, wedges, eighths, and braille for what barely
 *                  appears, chosen fast enough for moving pictures (cell_fit.h).
 *   GLOW           braille, each dot lit by ordered dithering, over a dim,
 *                  blurred copy of the picture.
 *   SHADES         SHAPES, with shade blocks where no shape fits.
 *   SHAPES_SEXTANTS SHAPES, with sextants in place of octants.
 *   HYBRID         braille where the picture has edges, else half blocks.
 *   HALF_COLUMNS   a left and a right half.
 *   SAMPLES        a backdrop's own grid of samples.
 *   DITHER         a backdrop's ordered dithering. */
typedef enum ArgandGlyphStyle {
    ARGAND_GLYPHS_AS_DRAWN, ARGAND_GLYPHS_CELL, ARGAND_GLYPHS_HALF_BLOCK, ARGAND_GLYPHS_QUADRANT, ARGAND_GLYPHS_SEXTANT,
    ARGAND_GLYPHS_OCTANT, ARGAND_GLYPHS_WEDGE, ARGAND_GLYPHS_BRAILLE, ARGAND_GLYPHS_FINEST, ARGAND_GLYPHS_SHAPES,
    ARGAND_GLYPHS_GLOW, ARGAND_GLYPHS_SHADES, ARGAND_GLYPHS_SHAPES_SEXTANTS, ARGAND_GLYPHS_HYBRID, ARGAND_GLYPHS_HALF_COLUMNS,
    ARGAND_GLYPHS_SAMPLES, ARGAND_GLYPHS_DITHER
} ArgandGlyphStyle;
/* A tree (argand_tree_set_glyph_style) takes AS_DRAWN to SHAPES_SEXTANTS, which every part draws. */
/* style, or stock where style is AS_DRAWN. */
ArgandGlyphStyle argand_glyph_style_or(ArgandGlyphStyle style, ArgandGlyphStyle stock);

/* A point in a plane: cells and fractions of cells, or, where a header says
 * so, other units (spatial.h: normalized screen coordinates). */
typedef struct ArgandPoint { double x, y; } ArgandPoint;

/* Sets of characters. A cell fit (cell_fit.h, where each set is described)
 * chooses among QUADRANTS to GLOW; a terminal's capabilities (present.h) say
 * which it shows, and a presenter replaces HALF_BLOCKS (U+2580 and U+2584)
 * and BRAILLE (U+2800 to U+28FF) where they are not set. */
typedef enum ArgandGlyphSet {
    ARGAND_GLYPH_SET_QUADRANTS = 1,
    ARGAND_GLYPH_SET_SEXTANTS = 2,
    ARGAND_GLYPH_SET_OCTANTS = 4,
    ARGAND_GLYPH_SET_EIGHTHS = 8,
    ARGAND_GLYPH_SET_WEDGES = 16,
    ARGAND_GLYPH_SET_FINEST = 27,
    ARGAND_GLYPH_SET_SHAPES = 32,
    ARGAND_GLYPH_SET_SHADES = 64,
    ARGAND_GLYPH_SET_SHAPES_SEXTANTS = 128,
    ARGAND_GLYPH_SET_GLOW = 256,
    ARGAND_GLYPH_SET_HALF_BLOCKS = 512,
    ARGAND_GLYPH_SET_BRAILLE = 1024
} ArgandGlyphSet;

/* A frame at 60 frames a second, in microseconds: the cadence of everything
 * that moves, unless it is told otherwise. Nothing Argand draws by itself
 * moves at fewer frames a second than this gives. */
enum { ARGAND_FRAME_US = 16666 };

/* What a list of named things says of each: argand_*_info for skies,
 * stage backgrounds and inks, window backgrounds, widget looks, prompt
 * materials and surface fields. Both strings are static. */
typedef struct ArgandNameInfo { const char *name, *description; } ArgandNameInfo;

/* Where a thing sits in the room it is given, along one axis: a box in a
 * layout (layout.h), a line of text (text_layout.h). */
typedef enum ArgandAlign { ARGAND_ALIGN_START, ARGAND_ALIGN_CENTER, ARGAND_ALIGN_END } ArgandAlign;

/* What a point is over in a graph: a graph view (graph.h) gives NONE, NODE or
 * EDGE, a graph scene (graph_spatial.h) OVERLAY too. Here because the two are
 * in different components. */
typedef enum ArgandGraphHitKind { ARGAND_GRAPH_HIT_NONE, ARGAND_GRAPH_HIT_NODE, ARGAND_GRAPH_HIT_EDGE, ARGAND_GRAPH_HIT_OVERLAY } ArgandGraphHitKind;

/* An outline: a window's shape (window_transition.h) takes RECTANGLE to
 * POLYGON; a surface's mask (surface.h) takes RECTANGLE, ROUNDED, ELLIPSE,
 * DIAMOND and ALPHA, a mask of its own. */
typedef enum ArgandShape {
    ARGAND_SHAPE_RECTANGLE, ARGAND_SHAPE_ROUNDED, ARGAND_SHAPE_ELLIPSE, ARGAND_SHAPE_HEXAGON, ARGAND_SHAPE_DIAMOND,
    ARGAND_SHAPE_CAPSULE, ARGAND_SHAPE_TICKET, ARGAND_SHAPE_SQUIRCLE, ARGAND_SHAPE_PETAL, ARGAND_SHAPE_WAVE, ARGAND_SHAPE_CLOUD,
    ARGAND_SHAPE_POLYGON, ARGAND_SHAPE_ALPHA
} ArgandShape;

/* What a window or page host does with the tree (gtk_host.h, web_host.h):
 * DRIVE (zero) steps it and sends it input; MIRROR shows what another host
 * drives. */
typedef enum ArgandHostMode { ARGAND_HOST_MODE_DRIVE, ARGAND_HOST_MODE_MIRROR } ArgandHostMode;

/* A descriptor a host waits on, for the application's own wait (the GTK and
 * web hosts' poll_fds). */
typedef struct ArgandPollFd { int fd; bool want_read, want_write; } ArgandPollFd;

#ifdef __cplusplus
}
#endif
#endif
