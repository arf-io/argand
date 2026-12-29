/* What a frame shows, as text: whole pictures in the cell format of --dump, and rows a person reads. */
#ifndef SCENE_SCREEN_H
#define SCENE_SCREEN_H

#include <argand/frame.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The scalar of a glyph that is one, else U+FFFD: a cell of that format has room for one. */
uint32_t screen_scalar(ArgandByteView glyph);

/* A line for every cell: column, row, scalar, foreground and background, all in decimal. A glyph of several scalars is
 * U+FFFD, for the format has one. A cell whose letters are bold, italic, underlined or struck has two more: 1 for the
 * column its glyph begins in and 0 for the second one, and the marks, as argand_kit_dump_frame writes them. raw writes each cell as it is stored; lead writes a cell without a glyph of its own
 * (empty, or the second column of a wide glyph) as a space in its background color, as some examples do. To be freed
 * with free; NULL without memory. */
char *screen_cells(const ArgandFrame *frame, bool lead, size_t *length);

/* One row of an area as a person reads it: every glyph once, a space for an empty cell. To be freed with free. */
char *screen_row(const ArgandFrame *frame, ArgandCellRect area, uint32_t row);

/* The first place in an area where a text stands within one row. False when it stands nowhere. */
bool screen_find(const ArgandFrame *frame, ArgandCellRect area, const char *text, ArgandCellPoint *at);

/* Line and column of a byte of a text, both from 1; the column counts characters. */
void screen_place(const char *text, size_t length, size_t offset, uint32_t *line, uint32_t *column);

#ifdef __cplusplus
}
#endif
#endif
