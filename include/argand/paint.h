#ifndef ARGAND_PAINT_H
#define ARGAND_PAINT_H

#include <argand/present.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ArgandPaintContext ArgandPaintContext;
/* The returned clip is in component-local coordinates. */
ArgandCellRect argand_paint_clip(const ArgandPaintContext *paint);
ArgandResult argand_paint_glyph(ArgandPaintContext *paint, ArgandCellPoint lead, ArgandByteView glyph,
                       uint8_t columns, ArgandCellStyle style);
/* What the component writes from here on leads to an address, however it is written: argand_frame_link has the
 * rules. An empty address ends the link, and so does the end of the component's paint. */
ArgandResult argand_paint_link(ArgandPaintContext *paint, ArgandByteView address);
/* What the component writes from here on is bold, italic, underlined or struck, however it is written:
 * argand_frame_letters has the rules. Zero is plain again, and so is the end of the component's paint. */
ArgandResult argand_paint_letters(ArgandPaintContext *paint, uint32_t letters);
ArgandResult argand_paint_fill(ArgandPaintContext *paint, ArgandCellRect bounds, ArgandRgba color);
ArgandResult argand_paint_erase_glyph(ArgandPaintContext *paint, ArgandCellPoint lead);
/* The tree time and motion policy of the latest tick. A component that
 * derives its look from time reads them here instead of keeping a clock. */
ArgandTimeUs argand_paint_time(const ArgandPaintContext *paint);
ArgandMotionPolicy argand_paint_motion(const ArgandPaintContext *paint);
/* The tree's glyph style, for a component that samples a picture itself:
 * argand_glyph_style_or(style, its own) (base.h) gives the style to use.
 * Canvases, rasters and sub-cell shades that are painted through this context
 * follow it already. */
ArgandGlyphStyle argand_paint_glyph_style(const ArgandPaintContext *paint);

/* One glyph a component is about to write, by any route. */
typedef struct ArgandPaintCell {
    ArgandCellPoint lead;    /* Component-local. */
    ArgandByteView glyph;    /* May be replaced; the bytes must outlive the callback. */
    uint8_t columns;
    ArgandCellStyle style;
    ArgandCellSize assigned;  /* The component's assigned size. */
    ArgandTimeUs now;
    ArgandMotionPolicy motion;
    uint32_t sequence;       /* Glyphs the component offered before this one in this paint. */
} ArgandPaintCell;

/* One background fill a component is about to write. */
typedef struct ArgandPaintFill {
    ArgandCellRect bounds;   /* Component-local. */
    ArgandRgba color;
    ArgandCellSize assigned;
    ArgandTimeUs now;
    ArgandMotionPolicy motion;
} ArgandPaintFill;

/* One cell a glyph or fill is about to change, for a hook that composites
 * by its own rule. beneath is what the cell holds now: the covering glyph
 * (empty for none) with its foreground, and the cell's background. glyph
 * and style arrive as written, after the glyph and fill callbacks (a fill
 * brings the glyph beneath and its foreground, with the fill color as
 * background), and the cell stores them exactly as the callback leaves
 * them. An empty glyph clears the cell. Replacement bytes must outlive the
 * callback. Under a fill, a cell covered by a wide glyph keeps that glyph
 * and its foreground. */
typedef struct ArgandPaintBlend {
    ArgandCellPoint lead;    /* Component-local. */
    bool fill;
    ArgandByteView beneath_glyph;
    ArgandCellStyle beneath;
    ArgandByteView glyph;
    ArgandCellStyle style;
    ArgandCellSize assigned;
    ArgandTimeUs now;
    ArgandMotionPolicy motion;
} ArgandPaintBlend;

/* A paint hook restyles, augments or replaces what one mounted node draws,
 * for a stock component as much as a custom one. Every member is optional.
 *   glyph    runs for each glyph the component writes: single glyphs,
 *            label and editor text, text effects, sampled canvases and
 *            rasters alike. It can change the glyph, its columns, its
 *            colors and its position, or clear *keep to drop it.
 *   fill     runs for each background fill, with the same powers.
 *   before   paints beneath the component's own output.
 *   after    paints above it.
 *   replace  skips the component's own paint, leaving before and after.
 *   repaint_us  repaints the node on this cadence under full motion, so
 *            a hook can animate a component that is otherwise static.
 *   blend    replaces the stock compositing of every cell the component
 *            writes: it decides the glyph and colors the cell keeps.
 * Hook output is owned by the node, clipped to it and not passed back
 * through the glyph or fill callbacks. Cells composited from another frame
 * (projected panels) are not offered. A failing callback fails the frame. */
typedef struct ArgandPaintHook {
    ArgandResult (*glyph)(void *user, ArgandPaintCell *cell, bool *keep);
    ArgandResult (*before)(void *user, ArgandPaintContext *paint, ArgandCellSize assigned);
    ArgandResult (*after)(void *user, ArgandPaintContext *paint, ArgandCellSize assigned);
    bool replace;
    ArgandTimeUs repaint_us;
    void *user;
    ArgandResult (*fill)(void *user, ArgandPaintFill *fill, bool *keep);
    ArgandResult (*blend)(void *user, ArgandPaintBlend *cell);
} ArgandPaintHook;

#ifdef __cplusplus
}
#endif
#endif
