#ifndef ARGAND_GRADIENT_FILL_H
#define ARGAND_GRADIENT_FILL_H

#include <argand/blend.h>
#include <argand/paint_sample.h>
#include <argand/surface.h>
#include <argand/widgets.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Gradients in characters: a sweep of color over a rectangle of cells, on
 * the ground, on the letters, on both, or finer than a cell, where blocks
 * and wedges draw the edges that a cell has no room for. */

/* The most stops one gradient may have here. */
enum { ARGAND_GRADIENT_STOPS = 256 };

/* The coordinate u of a point q, with d = q - from and rows stretched by the
 * aspect of a cell, so that circles are round:
 *   LINEAR   how far q is along the line from `from` to `to`.
 *   RADIAL   |d| over the distance from `from` to `to`.
 *   CONIC    the angle of d around `from`, in turns; `to` lies at zero.
 *   DIAMOND  |dx| + |dy| over the distance from `from` to `to`. */
typedef enum ArgandGradientShape {
    ARGAND_GRADIENT_LINEAR, ARGAND_GRADIENT_RADIAL, ARGAND_GRADIENT_CONIC, ARGAND_GRADIENT_DIAMOND
} ArgandGradientShape;

/* What takes the color:
 *   BACKGROUND  the ground of each cell, at the cell's center. Characters
 *               stay as they are.
 *   FOREGROUND  the ink of each character that begins in the rectangle, at
 *               the center of its footprint. Cells without one stay.
 *   BOTH        the two above.
 *   CELL        4 x 8 points of each cell, laid over what the cell shows
 *               there, and the character and two colors that come closest
 *               (cell_fit.h). Letters, emoji, wide characters and pictures
 *               stay, with the gradient on their ground.
 * Only CELL mixes colors that a terminal lacks from those it has; the others
 * leave each color to the presenter, which takes the nearest. */
typedef enum ArgandGradientTarget {
    ARGAND_GRADIENT_BACKGROUND, ARGAND_GRADIENT_FOREGROUND, ARGAND_GRADIENT_BOTH, ARGAND_GRADIENT_CELL
} ArgandGradientTarget;

/* The zero of these two records is sRGB and clip. Without its bit a space of
 * zero is ARGAND_COLOR_DEFAULT and a gamut of zero is ARGAND_GAMUT_DEFAULT;
 * with it the record is taken as it stands. */
typedef enum ArgandGradientSet {
    ARGAND_GRADIENT_SET_INTERPOLATION = 1u << 0, ARGAND_GRADIENT_SET_COMPOSITE = 1u << 1
} ArgandGradientSet;

typedef struct ArgandGradientFill {
    ArgandGradient gradient;            /* The stops, borrowed through the call. Its interpolation counts where the fill has none. */
    ArgandGradientShape shape;
    ArgandPoint from, to;               /* In cells, from the upper left of the rectangle. Both zero: LINEAR runs from the left
                                         * edge to the right, the others from the center to the middle of the right edge. */
    ArgandColorInterpolation interpolation;
    ArgandGradientTarget target;
    uint32_t glyphs;                    /* CELL: ARGAND_GLYPH_SET_ bits as argand_cell_fit_for takes them; zero is the glyph style of
                                         * the tree that paints, and FINEST where there is none. */
    ArgandCompositeOptions composite;   /* How the gradient lies over what is there. CELL mixes at the points of a cell in
                                         * any case; the method SUBCELL says so by name, and its glyphs are those of the fill:
                                         * the same ones, or in one of the two places. The other targets refuse SUBCELL. */
    const ArgandGradient *background;   /* BOTH: another gradient for the ground; NULL is the same one. */
    double offset;                      /* BOTH: added to u for the ground. */
    double aspect;                      /* The height of a cell over its width; zero is what the host told, or 2. */
    uint32_t set;                       /* ArgandGradientSet bits. */
    ArgandOwnerToken owner;             /* Of what is written; zero leaves each cell the owner it has. */
    const ArgandTerminalColors *terminal;   /* CELL: what the terminal shows, borrowed through the call. NULL is what the tree was
                                             * told (argand_tree_set_terminal_colors). With a palette or without colors the
                                             * characters mix what the terminal has, and glyphs of zero without a style of the
                                             * tree are quadrants, shades and braille. */
} ArgandGradientFill;

/* Color a rectangle of a view. The part outside the view stays out, and the
 * line keeps its place. INVALID_ARGUMENT: an empty rectangle, stops that are
 * missing or out of order, an unknown name, a line without length, or a
 * member that the target does not read. OUT_OF_RANGE: a rectangle beyond the
 * view, more than ARGAND_GRADIENT_STOPS stops, a line or an aspect beyond
 * 1e30 or below 1e-30. A refused fill changes
 * nothing. Masks thin the gradient; a tap (surface.h) is offered what is
 * written. */
ArgandResult argand_surface_fill_gradient(const ArgandSurfaceView *view, ArgandCellRect rect, const ArgandGradientFill *fill);

/* The fill as a component: it colors all of its rectangle, over what lies
 * beneath, and takes the size it is given. The stops are copied. The owner of
 * the fill is not read: the cells are the component's. A refused set leaves
 * the picture that was there. */
ArgandResult argand_gradient_fill_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions options,
                                        const ArgandGradientFill *fill, ArgandNodeId *out);
ArgandResult argand_gradient_fill_set(ArgandTree *tree, ArgandNodeId node, const ArgandGradientFill *fill);

/* A label whose letters take a gradient. */
typedef struct ArgandGradientTextOptions {
    ArgandLabelOptions label;           /* Its foreground shows where the gradient is translucent; one without alpha is white. */
    ArgandGradientFill ink;             /* The letters. The target is FOREGROUND or zero. The rectangle is the one around the
                                         * text as it is laid out, so that a line of zero runs from its first column to its last. */
    const ArgandGradientFill *under;    /* The ground of the whole component, laid before the text; NULL is none. The target is
                                         * BACKGROUND or CELL. */
} ArgandGradientTextOptions;

/* Text, link and stops are copied. The text is ARGAND_PROPERTY_TEXT (property.h). */
ArgandResult argand_gradient_text_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions options,
                                        const ArgandGradientTextOptions *text, ArgandNodeId *out);
ArgandResult argand_gradient_text_set(ArgandTree *tree, ArgandNodeId node, const ArgandGradientTextOptions *text);

#ifdef __cplusplus
}
#endif
#endif
