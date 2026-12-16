/* The interface painter over a drawn frame. */
#ifndef WINDOW_CATALOG_UI_H
#define WINDOW_CATALOG_UI_H

#include <argand/frame.h>
#include <argand/panel_mesh.h>
#include <argand/shade.h>

typedef struct UiCell { uint32_t glyph, fg, bg; } UiCell;

uint32_t ui_flattened(uint32_t glyph, uint32_t fg, uint32_t bg);
/* Background fill at alpha; half blocks and braille tint their ink too. */
void ui_fill(UiCell *c, uint32_t color, double alpha);
/* A glyph over the color beneath, its ink mixed toward color by alpha. */
void ui_glyph(UiCell *c, uint32_t glyph, uint32_t color, double alpha);
uint32_t ui_decode(ArgandByteView glyph);
size_t ui_encode(uint32_t scalar, char out[4]);
/* The cells a text takes, its lines broken at width (0: not at all). */
ArgandCellSize ui_text_size(const char *text, int width);
int ui_text_lines(const char *text, int width);
int ui_longest_line(const char *text);
/* Glyphs a stock component drew into frame, laid over the screen at alpha. */
ArgandResult ui_glyphs(ArgandFrame *screen, ArgandCellPoint at, const ArgandFrame *frame, double alpha);
/* One dock tab per title, two rows above prompt_top. */
ArgandResult ui_dock(ArgandFrame *screen, const char *const *titles, size_t count, int prompt_top);

/* Where a drawing lands: a surface view of a frame, or a node's paint. */
typedef struct UiTarget { const ArgandSurfaceView *view; ArgandPaintContext *paint; ArgandTimeUs now; } UiTarget;
ArgandResult ui_shade(const UiTarget *target, ArgandCellRect rect, ArgandCellShade shade, void *context);
ArgandResult ui_meshes(const UiTarget *target, const ArgandPanelMesh *meshes, size_t count, ArgandMeshDepth *depth);
/* Lay a panel frame drawn by stock components over rect: its fill at
 * panel_opacity with a blank ink plane, then its glyphs at alpha; tools,
 * when given, on the top row with faces at .17 of alpha. */
ArgandResult ui_overlay(const UiTarget *target, ArgandCellRect rect, const ArgandFrame *panel, const ArgandFrame *tools, double panel_opacity,
                        double alpha);
ArgandResult ui_splats(const UiTarget *target, const ArgandPanelSplat *splats, size_t count);
/* The dock on a screen columns wide: tabs as wide as the longest title
 * (18 to 44), as many as fit in columns - 4, page selects which. */
ArgandResult ui_dock_on(const UiTarget *target, const char *const *titles, size_t count, int prompt_top, int columns, int page);

#endif
