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
/* How pictures are turned into characters: a choice for a whole tree
 * (argand_tree_set_glyph_style), as the motion policy is. AS_DRAWN leaves every
 * component its own sampling. Any other style takes the place of all of
 * them; the names are those of the sampling modes (canvas.h). */
typedef enum ArgandGlyphStyle {
    ARGAND_GLYPHS_AS_DRAWN, ARGAND_GLYPHS_CELL, ARGAND_GLYPHS_HALF_BLOCK, ARGAND_GLYPHS_QUADRANT, ARGAND_GLYPHS_SEXTANT,
    ARGAND_GLYPHS_OCTANT, ARGAND_GLYPHS_WEDGE, ARGAND_GLYPHS_BRAILLE, ARGAND_GLYPHS_FINEST, ARGAND_GLYPHS_SHAPES,
    ARGAND_GLYPHS_GLOW, ARGAND_GLYPHS_SHADES, ARGAND_GLYPHS_SHAPES_SEXTANTS
} ArgandGlyphStyle;

#ifdef __cplusplus
}
#endif
#endif
