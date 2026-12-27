#ifndef ARGAND_GLASS_H
#define ARGAND_GLASS_H

#include <argand/cell_blend.h>
#include <argand/widgets.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The most a frost reaches, in columns. */
#define ARGAND_GLASS_FROST_MAX 64

/* A pane of glass over what is already drawn. Everything zero is clear glass, which changes nothing.
 *
 * What lies beneath is looked at finer than a cell, at its 4 x 8 points: it is displaced by `refraction`, blurred by
 * `frost`, and then `tint` lies over it as `composite` says. The characters of the glyph set in use draw the result. So dots
 * and block characters are blurred as the pictures they are. A letter is no picture of points: where the glass is frosted, or
 * displaces by less than a cell, its color is left and not its shape; through glass that only tints, or displaces by whole
 * cells, it is to be read.
 *
 * What lies beneath beside the glass is seen through it as well: a frost takes color from there, and so does a refraction.
 * Beyond the edge of the screen the last cells go on. A picture made of pixels is seen as the characters that stand for it. */
typedef struct ArgandGlass {
    ArgandRgba tint;            /* Its alpha is how strong it is. */
    double frost;               /* How far the light of a point is spread, in columns: 0 to ARGAND_GLASS_FROST_MAX. */
    ArgandPoint refraction;     /* Where the glass shows what lies beneath, as columns and rows from there: (1, 0) shows each
                                 * thing one column to the right. To a quarter of a column and an eighth of a row. */
    ArgandCompositeOptions composite;   /* How the tint lies over. Its glyphs draw the frost and the refraction too. */
    bool as_given;              /* `composite` is taken as it stands. Without this it is ARGAND_COMPOSITE_METHOD_SUBCELL, and a
                                 * space or a gamut of zero is the default for new work: ARGAND_COLOR_DEFAULT, ARGAND_GAMUT_DEFAULT. */
} ArgandGlass;

/* The glass over the cells of `local`. They are published at once, and stay on an error. As for argand_surface_shade, what is
 * drawn belongs to `owner`, a tap is not asked, and a character that only changes its colors keeps its link and its letters. */
ArgandResult argand_surface_glass(const ArgandSurfaceView *view, ArgandCellRect local, const ArgandGlass *glass, ArgandOwnerToken owner);
ArgandResult argand_paint_glass(ArgandPaintContext *paint, ArgandCellRect local, const ArgandGlass *glass);

/* A panel of glass: the glass first, then what argand_panel_mount draws: `panel.fill` over it, which is seldom needed beside a
 * tint, the background's shade, the frame and the title, around at most one child. */
typedef struct ArgandGlassPanelOptions {
    ArgandPanelOptions panel;
    ArgandGlass glass;
} ArgandGlassPanelOptions;

ArgandResult argand_glass_panel_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions options,
                                      const ArgandGlassPanelOptions *panel, ArgandNodeId *out);
ArgandResult argand_glass_panel_set(ArgandTree *tree, ArgandNodeId node, const ArgandGlassPanelOptions *panel);

#ifdef __cplusplus
}
#endif
#endif
