#ifndef ARGAND_COLOR_MAP_H
#define ARGAND_COLOR_MAP_H

#include <argand/component.h>
#include <argand/page_palette.h>
#include <argand/shade.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- Color maps ----------------------------------------------------------
 *
 * A map from colors to colors, made of pairs: this color becomes that one.
 * A pair's own color goes exactly to its partner. Every other color follows
 * the pairs around it, the nearest the most, by OKLab lightness and hue: a gradient
 * between two of them stays a gradient, a shaded ball stays round, and dark
 * to light stays in order when the pairs turn it around. Alpha is kept.
 *
 * Pairs that change nothing make a map that changes nothing. Two pairs with
 * the same first color are INVALID_ARGUMENT, and so is a count outside 1 to
 * 256.
 *
 * A map works its colors out as they are asked for and keeps them, about
 * 280 KiB; after that a color costs a few lookups. So one map serves one
 * thread at a time, as a tree does. */

enum { ARGAND_COLOR_MAP_PAIRS = 256 };

typedef struct ArgandColorPair { ArgandRgba from, to; } ArgandColorPair;
typedef struct ArgandColorMap ArgandColorMap;

ArgandResult argand_color_map_create(const ArgandAllocator *allocator, const ArgandColorPair *pairs, size_t count, ArgandColorMap **out);
/* Every role of one page palette to the same role of another. A role of
 * `from` that has the color of an earlier one follows the earlier. */
ArgandResult argand_color_map_story(const ArgandAllocator *allocator, const ArgandPagePalette *from, const ArgandPagePalette *to, ArgandColorMap **out);
void argand_color_map_destroy(ArgandColorMap *map);
/* The color a color becomes; without a map, itself. */
ArgandRgba argand_color_map_apply(const ArgandColorMap *map, ArgandRgba color);

/* Show a whole tree through a map. The tree paints as it does without one,
 * and what is blended is blended in the colors it was made in; the map is
 * applied to what argand_tree_frame gives, to the cells that changed and no
 * others. The map is borrowed until another one, or NULL for none, is set;
 * the next publish shows it. */
ArgandResult argand_tree_set_color_map(ArgandTree *tree, const ArgandColorMap *map);
/* A node whose colors are what it is there to show, such as a swatch, keeps
 * them under a map, and so does all that is mounted in it. What it leaves
 * clear shows the cells beneath in the map's colors. The color picker's
 * component is such a node, and draws its own page in the map's colors. */
ArgandResult argand_tree_set_own_colors(ArgandTree *tree, ArgandNodeId node, bool own);

/* A part of a screen through a map: an ArgandCellShade whose context is the
 * ArgandColorMap. The cells below keep their characters. */
ArgandResult argand_color_map_shade(void *map, const ArgandShadeSample *sample, ArgandShadeCell *out, bool *keep);

#ifdef __cplusplus
}
#endif
#endif
