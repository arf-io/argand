#ifndef ARGAND_COLOR_REDUCTION_H
#define ARGAND_COLOR_REDUCTION_H

#include <argand/color.h>
#include <argand/component.h>
#include <argand/frame.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- Colour reductions --------------------------------------------------
 *
 * A colour reduction rewrites every colour of a finished frame (each
 * glyph's foreground and each cell's background, argand_frame_map_colors) to
 * the nearest colour of a palette by squared distance between the encoded
 * sRGB bytes, the earliest on a tie (argand_palette_nearest_encoded), as a
 * terminal of 16 or 256 colours would show it. Use it as a frame
 * post-process (argand_tree_set_post_process with argand_color_reduction_frame), or
 * mount a reduction node: while it is mounted, its tree's frames are
 * reduced.
 *
 * Stock reductions, from argand_palette_xterm:
 *   ansi16    the 16 VGA colours, xterm entries 0..15.
 *   xterm256  the 216 cube colours, the 24 greys, then the 16 VGA colours
 *             (entries 16..231, 232..255, 0..15), so a colour equally near
 *             a cube colour and a VGA colour takes the cube's. */

enum { ARGAND_COLOR_REDUCTION_COLORS = 256 };

typedef struct ArgandColorReductionInfo {
    const char *name, *description;
    size_t colors;
} ArgandColorReductionInfo;

/* The palette, in search order (count 1..256; alpha is not compared and
 * the colour written keeps the palette entry's alpha). map, when set,
 * replaces the nearest-colour formula for every colour, with map_user as
 * its user; argand_color_reduction_color is the stock formula. */
typedef struct ArgandColorReduction {
    ArgandRgba colors[ARGAND_COLOR_REDUCTION_COLORS];
    size_t count;
    ArgandFrameColorMap map;
    void *map_user;
} ArgandColorReduction;

size_t argand_color_reduction_count(void);
ArgandResult argand_color_reduction_info(size_t index, ArgandColorReductionInfo *out);
/* The index of a reduction by name; unknown names are INVALID_ARGUMENT. */
ArgandResult argand_color_reduction_find(const char *name, size_t *index);
/* The named stock reduction. *out is unchanged on failure. */
ArgandResult argand_color_reduction(const char *name, ArgandColorReduction *out);
/* A reduction to any palette of 1..256 colours, searched in its order;
 * colours are taken opaque. Others are INVALID_ARGUMENT. */
ArgandResult argand_color_reduction_palette(ArgandPaletteView palette, ArgandColorReduction *out);

/* The stock formula, an ArgandFrameColorMap over a const ArgandColorReduction
 * (user): the nearest palette colour. */
ArgandResult argand_color_reduction_color(void *user, const ArgandFrameColor *color, ArgandRgba *out);
/* An ArgandFramePostProcess over a const ArgandColorReduction (user): every colour
 * of the frame through its map, or the stock formula. */
ArgandResult argand_color_reduction_frame(void *user, ArgandFrame *frame, ArgandTimeUs now, ArgandMotionPolicy motion);

/* A reduction node takes no cells and paints nothing; the record is
 * copied. While mounted it is its tree's post-process: the most recently
 * mounted or set reduction node reduces the frame, and removing that node
 * clears the post-process (removing another leaves it). Installing another
 * post-process with argand_tree_set_post_process replaces it until a reduction
 * node is mounted or set again. A record whose count is outside 1..256 is
 * INVALID_ARGUMENT. */
ArgandResult argand_color_reduction_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions options,
                                          const ArgandColorReduction *reduction, ArgandNodeId *out);
ArgandResult argand_color_reduction_set(ArgandTree *tree, ArgandNodeId node, const ArgandColorReduction *reduction);

#ifdef __cplusplus
}
#endif
#endif
