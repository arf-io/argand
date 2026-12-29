#ifndef ARGAND_CONTROLS_INTERNAL_H
#define ARGAND_CONTROLS_INTERNAL_H

#include <argand/controls.h>

#include "component_internal.h"
#include <string.h>

/* Fingers that are on it as well: it is one press, and the last one up ends it. */
enum { ARGAND_CONTROL_PRESS_MORE = 4 };
typedef struct ArgandControlPress {
    ArgandPointerId pointer;
    bool tracking, inside;
    uint32_t more_count;
    ArgandPointerId more[ARGAND_CONTROL_PRESS_MORE];
} ArgandControlPress;

ArgandResult argand_control_validate_mount(const ArgandTree *tree, ArgandNodeId parent, const ArgandNodeId *out);
ArgandResult argand_control_lookup(const ArgandTree *tree, ArgandNodeId node, const ArgandComponentOps *ops, void **out);
/* The cells of a table's row as it shows them, by its place on display; *count is zero for a row it does not have or that is
 * not loaded. The texts are the table's, or its row source's until that is asked again. (table.c) */
ArgandResult argand_table_row_(const ArgandTree *tree, ArgandNodeId node, uint32_t row, ArgandByteView **out, uint32_t *count);
void argand_table_row_free_(const ArgandTree *tree, ArgandByteView *cells, uint32_t count);
ArgandResult argand_control_leaf(const void *state, ArgandLayoutContext *context, ArgandCellSize assigned);
ArgandCellSize argand_control_fit(ArgandCellSize size, ArgandConstraints constraints);
ArgandCellStyle argand_control_colors(ArgandNodeId node, ArgandControlStyle style, bool engaged);
bool argand_control_style_valid(ArgandControlStyle style);
/* Whether two records draw alike. Bytes past a mark's length may differ, which only makes two marks count as two. */
/* How far value of total reaches along length, rounded down. total is not zero. */
static inline uint32_t argand_control_ratio(uint32_t length, uint32_t value, uint32_t total)
{
    return (uint32_t)(((uint64_t)length * value) / total);
}
bool argand_control_style_same(const ArgandControlStyle *a, const ArgandControlStyle *b);
static inline bool argand_cell_style_same(ArgandCellStyle a, ArgandCellStyle b)
{
    return !memcmp(&a,&b,sizeof(a));
}
static inline bool argand_bytes_same(ArgandByteView a, ArgandByteView b)
{
    return a.count == b.count && (!a.count || !memcmp(a.data,b.data,a.count));
}
/* The marks a style draws with: its own when custom, the stock set otherwise. */
const ArgandControlMarks *argand_control_marks(const ArgandControlStyle *style);
uint32_t argand_mark_columns(const ArgandMark *mark);
/* Draw at most limit columns of the mark from (x, y). */
ArgandResult argand_mark_paint(ArgandPaintContext *paint, const ArgandMark *mark, uint32_t x, uint32_t y,
                               uint32_t limit, ArgandCellStyle colors);
const ArgandAllocator *argand_control_allocator(const ArgandAllocator *allocator);
ArgandResult argand_control_text_layout(const ArgandAllocator *allocator, const ArgandText *text, ArgandWidthPolicy width,
                                        ArgandWrapMode wrap, ArgandConstraints bounds, bool owned, ArgandTextLayout **out);
ArgandResult argand_control_draw_label(const ArgandAllocator *allocator, const ArgandText *text, ArgandWidthPolicy width,
                                ArgandPaintContext *paint, uint32_t x, uint32_t y, uint32_t columns,
                                ArgandCellStyle colors);
/* As above, wrapping over rows when wrap is not ARGAND_WRAP_NONE. */
ArgandResult argand_control_draw_wrapped(const ArgandAllocator *allocator, const ArgandText *text, ArgandWidthPolicy width,
                                         ArgandWrapMode wrap, ArgandPaintContext *paint, uint32_t x, uint32_t y,
                                         ArgandCellSize box, ArgandCellStyle colors);
ArgandResult argand_control_emit(ArgandEventContext *context, ArgandControlEventKind kind, uint64_t value);
bool argand_control_pointer_inside(ArgandNodeId node, const ArgandPointerInput *pointer);
bool argand_control_pressed(ArgandNodeId node, ArgandControlPress press);
bool argand_control_press(ArgandNodeId node, ArgandControlPress *press, const ArgandEvent *event, ArgandEventReply *reply);
uint32_t argand_control_key(const ArgandEvent *event, bool repeat);

#endif
