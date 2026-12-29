/* SPDX-License-Identifier: GPL-2.0-only OR Apache-2.0 */
/* The integer Argand: haze, a drifting lattice starfield and the stock text
 * transitions, in cells and in pixels, without floating point, allocation or a
 * C library, for places where Argand itself cannot run (a kernel console, a
 * boot menu). Argand's floating-point renderer is the definition;
 * tests/consumer/integer_compare.c holds the two together.
 *
 * Colours are 0xRRGGBB. Times are microseconds. Fractions are whole numbers:
 * "millionths" or "thousandths" of the value Argand takes as a double. Every
 * function checks its arguments and returns ArgandIntResult; a refused call
 * writes nothing. Nothing here keeps state of its own: all of it is in memory
 * the caller owns, so different objects may be drawn from different threads,
 * and one initialised object may be read by several.
 *
 * Work and stack are bounded by the limits below. */
#ifndef ARGAND_INTEGER_H
#define ARGAND_INTEGER_H

#include "argand_integer_port.h"

#define ARGAND_INT_MAX_COLUMNS 1024u
#define ARGAND_INT_MAX_ROWS 512u
#define ARGAND_INT_MAX_WIDTH 8192u          /* pixels */
#define ARGAND_INT_MAX_HEIGHT 4320u
#define ARGAND_INT_MAX_CELL_WIDTH 64u       /* pixels a text cell */
#define ARGAND_INT_MAX_CELL_HEIGHT 128u
#define ARGAND_INT_MAX_GLYPHS 4096u
#define ARGAND_INT_MAX_ALPHABET 256u
#define ARGAND_INT_MAX_PALETTE 8u
#define ARGAND_INT_MAX_PER_CELL 4u
#define ARGAND_INT_MAX_REACH 6              /* radius over cell size: at most 14^3 lattice cells a frame */
#define ARGAND_INT_MAX_TIME_US INT64_C(3153600000000000)  /* 100 years; later times are refused */

typedef enum ArgandIntResult {
    ARGAND_INT_OK,
    ARGAND_INT_INVALID_ARGUMENT,     /* A null pointer, an unknown name, an object not initialised. */
    ARGAND_INT_OUT_OF_RANGE          /* A number outside its stated range. */
} ArgandIntResult;

/* One text cell. scalar is a Unicode code point; 0 is the second column of a
 * wide glyph to its left. */
typedef struct ArgandIntCell { uint32_t scalar, fg, bg; } ArgandIntCell;

/* A pixel surface of 0xRRGGBB words. stride counts pixels, not bytes. The
 * caller's memory must hold stride * height of them. cell_width and
 * cell_height are the console font's: stars and text are placed by them. */
typedef struct ArgandIntSurface {
    uint32_t *pixels;
    uint32_t width, height, stride;
    uint32_t cell_width, cell_height;
} ArgandIntSurface;

/* ---- the sky ---- */

typedef struct ArgandIntSkyOptions {
    uint32_t background;
    /* Haze: ArgandSkyOptions' members of the same names. */
    int32_t haze_depth, haze_lightness, haze_chroma;   /* millionths: 0..1, 0..1, 0..0.4 */
    int32_t haze_scale;                                /* millionths: 0.05..20 */
    int32_t haze_energy;                               /* millionths: 0..1 */
    int32_t haze_turn_ms;                              /* 1000..86400000 */
    int32_t haze_hue, haze_range, haze_heading;        /* thousandths of a degree: -360..360, 0..360, -3600..3600 */
    /* Stars: a lattice ArgandStarfield with glyph output and a drift, seen by
     * a camera at rest at the origin looking down -z. */
    uint32_t cell_size;                                /* world units, 1..256 */
    uint32_t radius;                                   /* world units, 1..cell_size * ARGAND_INT_MAX_REACH */
    uint32_t per_cell;                                 /* 0..ARGAND_INT_MAX_PER_CELL; 0 draws no stars */
    int32_t fov;                                       /* thousandths of a degree, 10..170 degrees */
    int32_t near_depth, far_depth;                     /* thousandths of a unit, 0.1..1024 */
    int32_t velocity[3];                               /* millionths of a unit a second, each within +-1000 units */
    uint32_t trail_us;                                 /* 0..10 s */
    int32_t alpha, trail_alpha;                        /* millionths, 0..1; alpha 0 is 1 */
    uint32_t trail_by_light;                           /* 0 or 1 */
    uint32_t trail_limit;                              /* cells, 1..256; 0 is 256 */
    uint32_t seed;
    uint32_t color;                                    /* without a palette */
    uint32_t palette[ARGAND_INT_MAX_PALETTE], palette_count;
    uint32_t glyph, glyphs[3];                         /* 0 is the middle dot / no tier */
} ArgandIntSkyOptions;

/* An initialised sky: about 36 KB, mostly the haze's colour ramps. */
typedef struct ArgandIntSky {
    uint32_t ready;
    ArgandIntSkyOptions options;
    uint8_t ramp[360][33][3];
} ArgandIntSky;

/* The console look: haze and drifting stars over a near-black blue. */
void argand_int_sky_defaults(ArgandIntSkyOptions *out);
/* Checks every option and builds the colour ramps (about a millisecond). */
ArgandIntResult argand_int_sky_init(ArgandIntSky *sky, const ArgandIntSkyOptions *options);

/* Half-block haze into rows [first_row, first_row + row_count) of a grid of
 * columns * rows cells. The range is clipped to the grid. */
ArgandIntResult argand_int_haze_cells(const ArgandIntSky *sky, int64_t time_us, uint32_t columns, uint32_t rows,
                                      uint32_t first_row, uint32_t row_count, ArgandIntCell *cells);
/* Stars and braille trails over what the cells hold, clipped to the rows. */
ArgandIntResult argand_int_stars_cells(const ArgandIntSky *sky, int64_t time_us, uint32_t columns, uint32_t rows,
                                       uint32_t first_row, uint32_t row_count, ArgandIntCell *cells);
/* Haze into pixel rows. step 1 works every pixel; 2, 4, 8 or 16 works one
 * sample each step pixels each way and runs straight between them. */
ArgandIntResult argand_int_haze_pixels(const ArgandIntSky *sky, int64_t time_us, const ArgandIntSurface *surface,
                                       uint32_t first_row, uint32_t row_count, uint32_t step);
/* Stars and trails over the pixels, clipped to the rows. */
ArgandIntResult argand_int_stars_pixels(const ArgandIntSky *sky, int64_t time_us, const ArgandIntSurface *surface,
                                        uint32_t first_row, uint32_t row_count);

/* ---- text transitions ---- */

/* ArgandTextTransitionOptions' stock-replacing bits, the same values. */
enum {
    ARGAND_INT_TEXT_SET_DURATION = 1u << 0, ARGAND_INT_TEXT_SET_STAGGER = 1u << 1, ARGAND_INT_TEXT_SET_JITTER = 1u << 2,
    ARGAND_INT_TEXT_SET_DISTANCE = 1u << 3, ARGAND_INT_TEXT_SET_SCATTER = 1u << 4, ARGAND_INT_TEXT_SET_VARIATION = 1u << 5,
    ARGAND_INT_TEXT_SET_WIND = 1u << 6, ARGAND_INT_TEXT_SET_OVERSHOOT = 1u << 7, ARGAND_INT_TEXT_SET_CYCLES = 1u << 8,
    ARGAND_INT_TEXT_SET_SCRAMBLE = 1u << 9, ARGAND_INT_TEXT_SET_HUE_SPREAD = 1u << 10, ARGAND_INT_TEXT_SET_TRAILS = 1u << 11
};

/* A zero record is the transition's stock. The canonical model, and with
 * source set the SOURCE model. SOURCE_PAINT and ink_at are not here. */
typedef struct ArgandIntTextOptions {
    uint32_t set;
    uint32_t duration_us, stagger_us, jitter_us, delay_us;   /* 0..60 s, 0..10 s, 0..10 s, 0..60 s */
    int32_t distance, scatter;                               /* thousandths of a cell: 0..100, 0..120 */
    int32_t variation;                                       /* millionths: 0..2 */
    int32_t wind, overshoot, cycles, scramble_hz;            /* thousandths: -100..100, 0..3, 0..50, 0..120 */
    int32_t hue_spread;                                      /* thousandths of a degree: -360..360 */
    uint32_t trail_length, batch;                            /* 0..8, 0..128 (0 is 1) */
    uint32_t easing;                                         /* ArgandTextTransitionEasing's values; 0 is smooth */
    uint32_t hide, reverse_order, random_order, local, source;  /* 0 or 1 */
    uint32_t width;                                          /* the layout's column bound, 0..1024; 0 is 100 */
    uint32_t ink;                                            /* 0 is #71c2bc */
    const uint32_t *alphabet;                                /* one-column scalars; null is space, A-Z, 0-9 */
    uint32_t alphabet_count;                                 /* 1..256 when alphabet is set */
} ArgandIntTextOptions;

/* One code point of the text, where its console has already put it: columns
 * and rows from the layout's origin, in reading order. A newline ('\n') has an
 * entry too (it takes an index), as in Argand. */
typedef struct ArgandIntGlyph {
    uint32_t scalar;
    int16_t column, row;            /* 0..4096 */
    uint8_t columns;                /* 1 or 2 */
} ArgandIntGlyph;

typedef struct ArgandIntText {
    uint32_t ready, seed, count, span, algorithm, profile;
    ArgandIntTextOptions o;          /* Stock values resolved. */
    const ArgandIntGlyph *glyphs;
    const uint32_t *rank;
    int64_t ink_lab[3];
} ArgandIntText;

/* Where one glyph is at a moment. x and y are its offset from its cell in
 * 1/65536 of a cell; alpha is 0..1 as 0..16777216. */
typedef struct ArgandIntPose {
    int64_t x, y;
    uint32_t scalar, color, alpha;
} ArgandIntPose;

/* The 36 transitions, in Argand's order and by its names. */
uint32_t argand_int_text_count(void);
const char *argand_int_text_name(uint32_t index);                 /* null outside the count */
ArgandIntResult argand_int_text_find(const char *name, uint32_t *index);
/* glyphs (count of them) and rank (room for count) must outlive text. */
ArgandIntResult argand_int_text_init(ArgandIntText *text, uint32_t transition, uint32_t seed, const ArgandIntGlyph *glyphs,
                                     uint32_t count, uint32_t *rank, const ArgandIntTextOptions *options);
/* Glyph index at elapsed_us; trail 0 is the glyph, 1..8 its echoes. */
ArgandIntResult argand_int_text_pose(const ArgandIntText *text, uint32_t index, int64_t elapsed_us, uint32_t trail,
                                     ArgandIntPose *out);
/* When the last glyph has settled. */
ArgandIntResult argand_int_text_end(const ArgandIntText *text, int64_t *out_us);
/* Paint over the cells, the layout's origin at (column, row), as
 * argand_text_effect_paint does with the transition's effect. */
ArgandIntResult argand_int_text_cells(const ArgandIntText *text, int64_t elapsed_us, int32_t column, int32_t row,
                                      uint32_t columns, uint32_t rows, ArgandIntCell *cells);
/* The bitmap of a scalar in the console's font: cell_height rows of
 * (cell_width + 7) / 8 bytes, leftmost pixel in the high bit; null draws
 * nothing. A wide glyph has twice the width. */
typedef const uint8_t *(*ArgandIntFont)(void *user, uint32_t scalar, uint32_t columns);
/* The same in pixels, placed to the pixel between cells. */
ArgandIntResult argand_int_text_pixels(const ArgandIntText *text, int64_t elapsed_us, int32_t column, int32_t row,
                                       const ArgandIntSurface *surface, ArgandIntFont font, void *user);

#endif
