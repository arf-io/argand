#include "flow_internal.h"

#include "controls_internal.h"
#include "text_paint_internal.h"
#include "reading_internal.h"

#include <string.h>

ARGAND_DECLARE_ALIGNMENT(ArgandFlowSpan);
ARGAND_DECLARE_ALIGNMENT(ArgandFlowLine);
ARGAND_DECLARE_ALIGNMENT(ArgandFlowPiece);
ARGAND_DECLARE_ALIGNMENT(ArgandFlowColumn);
ARGAND_DECLARE_ALIGNMENT(ArgandFlowTable);
ARGAND_DECLARE_ALIGNMENT(ArgandFlow);

/* Between two columns of a table: a space, a line, a space. */
enum { GAP = 3, NARROWEST = 3 };

void argand_flow_init(ArgandFlow *flow, const ArgandAllocator *allocator)
{
    *flow = (ArgandFlow){.allocator = *allocator, .widest = UINT32_MAX};
}

void argand_flow_release(ArgandFlow *flow)
{
    const ArgandAllocator *a = &flow->allocator;
    argand_release(a, flow->text, flow->text_room, 1);
    argand_release(a, flow->spans, flow->span_room * sizeof *flow->spans, ARGAND_ALIGNMENT(ArgandFlowSpan));
    argand_release(a, flow->lines, flow->line_room * sizeof *flow->lines, ARGAND_ALIGNMENT(ArgandFlowLine));
    argand_release(a, flow->cells, flow->cell_room * sizeof *flow->cells, ARGAND_ALIGNMENT(ArgandFlowPiece));
    argand_release(a, flow->columns, flow->column_room * sizeof *flow->columns, ARGAND_ALIGNMENT(ArgandFlowColumn));
    argand_release(a, flow->tables, flow->table_room * sizeof *flow->tables, ARGAND_ALIGNMENT(ArgandFlowTable));
    argand_flow_init(flow, &(ArgandAllocator){flow->allocator.context, flow->allocator.allocate, flow->allocator.release});
}

/* ---- building ---- */

ArgandResult argand_flow_room(const ArgandAllocator *allocator, void *items, size_t *room, size_t count, size_t more, size_t size, size_t alignment)
{
    /* items is the address of the array's pointer, whatever it points to. */
    void *old, *grown;
    if (more <= *room - count) return ARGAND_RESULT_OK;
    if (more > UINT32_MAX - count) return ARGAND_RESULT_OUT_OF_RANGE;
    size_t wanted = *room ? *room : 256 / size + 1;
    while (wanted < count + more) wanted += wanted / 2 + 1;
    if (wanted > SIZE_MAX / size) return ARGAND_RESULT_OUT_OF_RANGE;
    grown = argand_allocate(allocator, wanted * size, alignment);
    if (!grown) return ARGAND_RESULT_ALLOCATION_FAILED;
    memcpy(&old, items, sizeof old);
    if (count) memcpy(grown, old, count * size);
    argand_release(allocator, old, *room * size, alignment);
    memcpy(items, &grown, sizeof grown);
    *room = wanted;
    return ARGAND_RESULT_OK;
}

#define ROOM(flow, what, more, type) \
    argand_flow_room(&(flow)->allocator, &(flow)->what##s, &(flow)->what##_room, (flow)->what##_count, more, sizeof(type), ARGAND_ALIGNMENT(type))

/* The text from here on. A flow of empty lines has none to point at. */
static const char *text_at(const ArgandFlow *flow, uint32_t at) { return flow->text ? flow->text + at : ""; }

ArgandResult argand_flow_text(ArgandFlow *flow, const char *bytes, size_t count, uint32_t *at)
{
    if (at) *at = (uint32_t)flow->text_count;
    if (!count) return ARGAND_RESULT_OK;
    const ArgandResult result = argand_flow_room(&flow->allocator, &flow->text, &flow->text_room, flow->text_count, count, 1, 1);
    if (result != ARGAND_RESULT_OK) return result;
    memcpy(flow->text + flow->text_count, bytes, count);
    flow->text_count += count;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_flow_span(ArgandFlow *flow, ArgandFlowSpan span)
{
    const ArgandResult result = ROOM(flow, span, 1, ArgandFlowSpan);
    if (result == ARGAND_RESULT_OK) flow->spans[flow->span_count++] = span;
    return result;
}

ArgandResult argand_flow_cell(ArgandFlow *flow, ArgandFlowPiece cell)
{
    const ArgandResult result = ROOM(flow, cell, 1, ArgandFlowPiece);
    if (result == ARGAND_RESULT_OK) flow->cells[flow->cell_count++] = cell;
    return result;
}

ArgandResult argand_flow_column(ArgandFlow *flow, ArgandAlign align)
{
    const ArgandResult result = ROOM(flow, column, 1, ArgandFlowColumn);
    if (result == ARGAND_RESULT_OK) flow->columns[flow->column_count++] = (ArgandFlowColumn){.align = align};
    return result;
}

ArgandResult argand_flow_table(ArgandFlow *flow, ArgandFlowTable table, uint32_t *at)
{
    const ArgandResult result = ROOM(flow, table, 1, ArgandFlowTable);
    if (result != ARGAND_RESULT_OK) return result;
    *at = (uint32_t)flow->table_count;
    flow->tables[flow->table_count++] = table;
    return ARGAND_RESULT_OK;
}

static ArgandResult add_line(ArgandFlow *flow, ArgandFlowLine line)
{
    const ArgandResult result = ROOM(flow, line, 1, ArgandFlowLine);
    if (result != ARGAND_RESULT_OK) return result;
    flow->lines[flow->line_count++] = line;
    flow->counted_for = 0;
    flow->known[0].columns = 0;
    flow->widest = UINT32_MAX;
    return ARGAND_RESULT_OK;
}

/* Where a piece that is too long ends: after its last space, or between two characters. */
static uint32_t cut(const char *text, uint32_t count)
{
    uint32_t at = ARGAND_FLOW_LONGEST;
    if (count <= at) return count;
    for (uint32_t space = at; space > at / 2; --space)
        if (text[space - 1] == ' ') return space;
    while (((unsigned char)text[at] & 0xc0) == 0x80) --at;
    return at;
}

ArgandResult argand_flow_line(ArgandFlow *flow, ArgandFlowLine line)
{
    if (line.kind > ARGAND_FLOW_CODE) return add_line(flow, line);
    ArgandFlowPiece rest = line.piece;
    for (;;) {
        const uint32_t count = cut(text_at(flow, rest.text), rest.count);
        if (count == rest.count) {
            line.piece = rest;
            return add_line(flow, line);
        }
        line.piece = (ArgandFlowPiece){rest.text, count, rest.span, 0};
        /* A span over the cut goes on in the next piece. The spans that are left move there by where they begin. */
        while (line.piece.spans < rest.spans && flow->spans[rest.span + line.piece.spans].begin < count) ++line.piece.spans;
        ArgandResult result = add_line(flow, line);
        const uint32_t next = (uint32_t)flow->span_count;
        for (uint32_t i = 0; result == ARGAND_RESULT_OK && i < rest.spans; ++i) {
            ArgandFlowSpan span = flow->spans[rest.span + i];
            if (span.end <= count) continue;
            span.begin = span.begin > count ? span.begin - count : 0;
            span.end -= count;
            result = argand_flow_span(flow, span);
        }
        if (result != ARGAND_RESULT_OK) return result;
        rest = (ArgandFlowPiece){rest.text + count, rest.count - count, next, (uint32_t)flow->span_count - next};
        line.before = line.after;
        line.before_count = line.after_count;
    }
}

/* ---- laying out ---- */

/* Characters of one cell each, so that nothing has to be laid out to know the width. */
static bool simple(const char *text, uint32_t count)
{
    for (uint32_t i = 0; i < count; ++i)
        if (text[i] < ' ' || text[i] > '~') return false;
    return true;
}

static ArgandResult lay(const ArgandFlow *flow, const ArgandFlowLook *look, ArgandFlowPiece piece, ArgandWrapMode wrap, ArgandAlign align,
                        uint32_t columns, ArgandTextLayout **out)
{
    const uint32_t most = columns > INT32_MAX ? INT32_MAX : columns;
    const ArgandTextLayoutOptions options = {
        .width = look->width, .wrap = wrap, .align = align, .tab_stop = look->tab_stop, .ellipsis = wrap == ARGAND_WRAP_NONE,
        /* A line that does not wrap has its ellipsis at the end; one that is not at the start needs a width to stand in. */
        .bounds = {.columns = {.min = align == ARGAND_ALIGN_START ? 0 : most, .max = most, .bounded = true},
                   .rows = {.max = 1, .bounded = wrap == ARGAND_WRAP_NONE}}};
    return argand_text_layout_create_borrowed(flow->allocator.allocate ? &flow->allocator : NULL,
                                              (ArgandByteView){text_at(flow, piece.text), piece.count}, &options, out);
}

static ArgandResult natural(const ArgandFlow *flow, const ArgandFlowLook *look, ArgandFlowPiece piece, uint32_t *out)
{
    *out = piece.count;
    if (simple(text_at(flow, piece.text), piece.count)) return ARGAND_RESULT_OK;
    ArgandTextLayout *layout;
    /* It may have breaks of its own. */
    const ArgandResult result = lay(flow, look, piece, ARGAND_WRAP_WORD, ARGAND_ALIGN_START, INT32_MAX, &layout);
    if (result != ARGAND_RESULT_OK) return result;
    *out = argand_text_layout_size(layout).columns;
    argand_text_layout_destroy(layout);
    return ARGAND_RESULT_OK;
}

static ArgandResult rows_of(const ArgandFlow *flow, const ArgandFlowLook *look, ArgandFlowPiece piece, ArgandWrapMode wrap, uint32_t columns, uint32_t *out)
{
    *out = 1;
    if (!columns || wrap == ARGAND_WRAP_NONE || (piece.count <= columns && simple(text_at(flow, piece.text), piece.count))) return ARGAND_RESULT_OK;
    ArgandTextLayout *layout;
    const ArgandResult result = lay(flow, look, piece, wrap, ARGAND_ALIGN_START, columns, &layout);
    if (result != ARGAND_RESULT_OK) return result;
    const uint32_t rows = argand_text_layout_size(layout).rows;
    argand_text_layout_destroy(layout);
    *out = rows ? rows : 1;
    return ARGAND_RESULT_OK;
}

/* The cells for a line's text, after what stands before it. */
static uint32_t room_of(const ArgandFlowLook *look, const ArgandFlowLine *line, uint32_t columns)
{
    const uint64_t taken = (uint64_t)line->indent + (line->kind == ARGAND_FLOW_CODE ? 2u * look->code_margin : 0u);
    return columns > taken ? (uint32_t)(columns - taken) : 1;
}

static ArgandWrapMode wrap_of(const ArgandFlowLook *look, const ArgandFlowLine *line)
{
    return line->kind != ARGAND_FLOW_CODE ? ARGAND_WRAP_WORD : look->wrap_code ? ARGAND_WRAP_CLUSTER : ARGAND_WRAP_NONE;
}

static ArgandResult natural_columns(ArgandFlow *flow, const ArgandFlowLook *look)
{
    ArgandResult result = ARGAND_RESULT_OK;
    for (size_t c = 0; c < flow->column_count; ++c) flow->columns[c].natural = 0;
    for (size_t i = 0; i < flow->line_count && result == ARGAND_RESULT_OK; ++i) {
        const ArgandFlowLine *line = &flow->lines[i];
        if (line->kind != ARGAND_FLOW_ROW) continue;
        for (uint32_t c = 0; c < line->piece.spans && result == ARGAND_RESULT_OK; ++c) {
            uint32_t width;
            result = natural(flow, look, flow->cells[line->piece.span + c], &width);
            uint32_t *most = &flow->columns[flow->tables[line->table].column + c].natural;
            if (result == ARGAND_RESULT_OK && width > *most) *most = width;
        }
    }
    return result;
}

ArgandResult argand_flow_widest(ArgandFlow *flow, const ArgandFlowLook *look, uint32_t *out)
{
    if (flow->widest == UINT32_MAX) {
        ArgandResult result = natural_columns(flow, look);
        uint64_t most = 0;
        for (size_t i = 0; i < flow->line_count && result == ARGAND_RESULT_OK; ++i) {
            const ArgandFlowLine *line = &flow->lines[i];
            uint32_t width = 0;
            uint64_t across = (uint64_t)line->indent + (line->kind == ARGAND_FLOW_CODE ? 2u * look->code_margin : 0u);
            if (line->kind <= ARGAND_FLOW_CODE) result = natural(flow, look, line->piece, &width);
            else if (line->kind == ARGAND_FLOW_ROW)
                for (uint32_t c = 0; c < line->piece.spans; ++c)
                    across += flow->columns[flow->tables[line->table].column + c].natural + (c ? (uint32_t)GAP : 0u);
            across += width;
            if (across > most) most = across;
        }
        if (result != ARGAND_RESULT_OK) return result;
        flow->widest = most < INT32_MAX ? (uint32_t)most : INT32_MAX;
    }
    *out = flow->widest;
    return ARGAND_RESULT_OK;
}

/* A column that needs no more than its share keeps what it needs, and the others share what that leaves. */
static void share_out(ArgandFlowColumn *columns, uint32_t count, uint32_t width)
{
    const uint64_t gaps = (uint64_t)GAP * (count - 1);
    uint32_t left = width > gaps ? (uint32_t)(width - gaps) : 0, open = count;
    for (uint32_t c = 0; c < count; ++c) columns[c].width = UINT32_MAX;
    for (bool settled = false; !settled && open;) {
        const uint32_t share = left / open;
        settled = true;
        for (uint32_t c = 0; c < count; ++c)
            if (columns[c].width == UINT32_MAX && columns[c].natural <= share) {
                columns[c].width = columns[c].natural ? columns[c].natural : 1;
                left -= columns[c].width < left ? columns[c].width : left;
                --open;
                settled = false;
            }
    }
    uint32_t extra = open ? left % open : 0;
    const uint32_t share = open ? left / open : 0;
    for (uint32_t c = 0; c < count; ++c) {
        if (columns[c].width != UINT32_MAX) continue;
        columns[c].width = share + (extra ? 1u : 0u);
        if (extra) --extra;
        /* What does not fit any more is cut off at the edge. */
        if (columns[c].width < NARROWEST) columns[c].width = NARROWEST;
    }
}

/* Give every line its rows, and every column of a table its width, for this width. */
static ArgandResult count_rows(ArgandFlow *flow, const ArgandFlowLook *look, uint32_t columns)
{
    if (flow->counted_for == columns) return ARGAND_RESULT_OK;
    uint32_t widest;
    ArgandResult result = flow->table_count ? argand_flow_widest(flow, look, &widest) : ARGAND_RESULT_OK;
    uint64_t total = 0;
    uint32_t table = UINT32_MAX;
    flow->counted_for = 0;
    for (size_t i = 0; i < flow->line_count && result == ARGAND_RESULT_OK; ++i) {
        ArgandFlowLine *line = &flow->lines[i];
        const uint32_t room = room_of(look, line, columns);
        line->rows = 1;
        if (line->kind <= ARGAND_FLOW_CODE) result = rows_of(flow, look, line->piece, wrap_of(look, line), room, &line->rows);
        else if (line->kind == ARGAND_FLOW_ROW) {
            const ArgandFlowTable t = flow->tables[line->table];
            if (line->table != table) share_out(flow->columns + t.column, t.columns, room);
            table = line->table;
            for (uint32_t c = 0; c < line->piece.spans && result == ARGAND_RESULT_OK; ++c) {
                uint32_t rows;
                result = rows_of(flow, look, flow->cells[line->piece.span + c], ARGAND_WRAP_WORD, flow->columns[t.column + c].width, &rows);
                if (result == ARGAND_RESULT_OK && rows > line->rows) line->rows = rows;
            }
        }
        total += line->rows;
    }
    if (result != ARGAND_RESULT_OK) return result;
    memmove(flow->known + 1, flow->known, sizeof flow->known - sizeof *flow->known);
    flow->known[0].columns = flow->counted_for = columns;
    flow->known[0].rows = total;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_flow_rows(ArgandFlow *flow, const ArgandFlowLook *look, uint32_t columns, uint64_t *out)
{
    if (!columns) columns = 1;
    for (int i = 0; i < ARGAND_FLOW_WIDTHS && flow->known[i].columns; ++i)
        if (flow->known[i].columns == columns) return *out = flow->known[i].rows, ARGAND_RESULT_OK;
    const ArgandResult result = count_rows(flow, look, columns);
    if (result == ARGAND_RESULT_OK) *out = flow->known[0].rows;
    return result;
}

bool argand_flow_same(const ArgandFlow *a, const ArgandFlow *b)
{
    /* The lines have what was counted in them, and the columns of a table too. */
    if (a->text_count != b->text_count || a->span_count != b->span_count || a->line_count != b->line_count || a->cell_count != b->cell_count ||
        a->column_count != b->column_count || a->table_count != b->table_count || (a->text_count && memcmp(a->text, b->text, a->text_count))) return false;
    for (size_t i = 0; i < a->span_count; ++i) {
        const ArgandFlowSpan *x = &a->spans[i], *y = &b->spans[i];
        if (x->begin != y->begin || x->end != y->end || x->link != y->link || x->link_count != y->link_count || x->tone != y->tone ||
            x->letters != y->letters) return false;
    }
    for (size_t i = 0; i < a->line_count; ++i) {
        const ArgandFlowLine *x = &a->lines[i], *y = &b->lines[i];
        if (memcmp(&x->piece, &y->piece, sizeof x->piece) || x->before != y->before || x->before_count != y->before_count || x->after != y->after ||
            x->after_count != y->after_count || x->indent != y->indent || x->table != y->table || x->kind != y->kind || x->tone != y->tone ||
            x->before_tone != y->before_tone || x->heavy != y->heavy) return false;
    }
    for (size_t i = 0; i < a->column_count; ++i)
        if (a->columns[i].align != b->columns[i].align) return false;
    return (!a->cell_count || !memcmp(a->cells, b->cells, a->cell_count * sizeof *a->cells)) &&
           (!a->table_count || !memcmp(a->tables, b->tables, a->table_count * sizeof *a->tables));
}

/* ---- painting ---- */

typedef struct Inks { const ArgandFlow *flow; const ArgandFlowLook *look; ArgandFlowPiece piece; uint8_t tone; } Inks;

/* The marks of a line by its tone alone: a heading is bold. */
static uint32_t line_letters(const ArgandFlowLook *look, uint8_t tone)
{
    return look->letters && tone >= ARGAND_TONE_HEADING && tone < ARGAND_TONE_STRONG ? ARGAND_LETTERS_BOLD : 0u;
}

/* The span that a character's first byte is in. */
static ArgandResult ink(void *context, ArgandClusterView cluster, ArgandTextPaintStyle *style)
{
    const Inks *inks = context;
    if (!inks->piece.spans) return ARGAND_RESULT_OK;      /* and there may be none to point at */
    const ArgandFlowSpan *spans = inks->flow->spans + inks->piece.span;
    uint32_t low = 0, high = inks->piece.spans;
    while (low < high) {
        const uint32_t middle = low + (high - low) / 2;
        if (spans[middle].end <= cluster.source.begin) low = middle + 1;
        else high = middle;
    }
    if (!cluster.id || low == inks->piece.spans || spans[low].begin > cluster.source.begin) return ARGAND_RESULT_OK;
    style->color = inks->look->tones[spans[low].tone];
    style->link = (ArgandByteView){inks->flow->text + spans[low].link, spans[low].link_count};
    if (inks->look->letters) style->letters = line_letters(inks->look, inks->tone) | spans[low].letters;
    return ARGAND_RESULT_OK;
}

static ArgandResult paint_piece(const ArgandFlow *flow, const ArgandFlowLook *look, ArgandPaintContext *paint, ArgandFlowPiece piece, uint8_t tone,
                                ArgandWrapMode wrap, ArgandAlign align, int64_t x, int64_t y, uint32_t columns)
{
    if (!piece.count || !columns) return ARGAND_RESULT_OK;
    ArgandTextLayout *layout;
    ArgandResult result = lay(flow, look, piece, wrap, align, columns, &layout);
    if (result != ARGAND_RESULT_OK) return result;
    Inks inks = {flow, look, piece, tone};
    const ArgandTextPaintOptions options = {.base = {.color = look->tones[tone], .letters = line_letters(look, tone)}};
    result = argand_text_paint_resolved(paint->surface, (ArgandCellPoint){(int32_t)x, (int32_t)y}, layout, &options, ink, &inks, true, paint->owner);
    argand_text_layout_destroy(layout);
    return result;
}

/* Marks of one cell each. */
static ArgandResult paint_marks(const ArgandFlow *flow, const ArgandFlowLook *look, ArgandPaintContext *paint, uint32_t from, uint32_t count,
                                uint8_t tone, int64_t y, uint32_t columns)
{
    const ArgandByteView marks = {text_at(flow, from), count};
    ArgandResult result = ARGAND_RESULT_OK;
    int32_t x = 0;
    for (size_t at = 0; at < count && (uint32_t)x < columns && result == ARGAND_RESULT_OK; ++x) {
        const size_t begin = at;
        uint32_t scalar;
        if (argand_utf8_decode(marks, &at, &scalar) != ARGAND_RESULT_OK) return ARGAND_RESULT_INVALID_ARGUMENT;
        if (scalar != ' ')
            result = argand_paint_glyph(paint, (ArgandCellPoint){x, (int32_t)y}, (ArgandByteView){marks.data + begin, at - begin}, 1, look->tones[tone]);
    }
    return result;
}

static ArgandResult across(ArgandPaintContext *paint, const char *glyph, int64_t from, int64_t to, int64_t y, ArgandCellStyle style, ArgandCellRect clip)
{
    ArgandResult result = ARGAND_RESULT_OK;
    const int64_t right = (int64_t)clip.origin.x + clip.size.columns;
    if (from < clip.origin.x) from = clip.origin.x;
    if (to > right) to = right;
    for (; from < to && result == ARGAND_RESULT_OK; ++from)
        result = argand_paint_glyph(paint, (ArgandCellPoint){(int32_t)from, (int32_t)y}, (ArgandByteView){glyph, strlen(glyph)}, 1, style);
    return result;
}

static ArgandResult paint_row(const ArgandFlow *flow, const ArgandFlowLook *look, ArgandPaintContext *paint, const ArgandFlowLine *line, int64_t y,
                              uint32_t columns, ArgandCellRect clip)
{
    const ArgandFlowTable table = flow->tables[line->table];
    const ArgandCellStyle marks = look->tones[look->mark_tone];
    const bool rule = line->kind == ARGAND_FLOW_ROW_RULE;
    const char *const bar = look->ascii ? "|" : "\xe2\x94\x82", *const dash = look->ascii ? "-" : "\xe2\x94\x80", *const cross = look->ascii ? "+" : "\xe2\x94\xbc";
    ArgandResult result = ARGAND_RESULT_OK;
    int64_t x = line->indent;
    for (uint32_t c = 0; c < table.columns && x < columns && result == ARGAND_RESULT_OK; ++c) {
        const ArgandFlowColumn column = flow->columns[table.column + c];
        const uint32_t room = columns - (uint32_t)x < column.width ? columns - (uint32_t)x : column.width;
        if (rule) result = across(paint, dash, x, x + room, y, marks, clip);
        else if (c < line->piece.spans)
            result = paint_piece(flow, look, paint, flow->cells[line->piece.span + c], line->tone, ARGAND_WRAP_WORD, column.align, x, y, room);
        x += room;
        if (c + 1 == table.columns) break;
        for (uint32_t row = 0; row < line->rows && x + 1 < columns && result == ARGAND_RESULT_OK; ++row)
            result = across(paint, rule ? cross : bar, x + 1, x + 2, y + row, marks, clip);
        if (rule && result == ARGAND_RESULT_OK) result = across(paint, dash, x, x + 1, y, marks, clip);
        if (rule && result == ARGAND_RESULT_OK && x + 2 < columns) result = across(paint, dash, x + 2, x + 3, y, marks, clip);
        x += GAP;
    }
    return result;
}

ArgandResult argand_flow_paint(ArgandFlow *flow, const ArgandFlowLook *look, ArgandPaintContext *paint, int64_t y, uint32_t columns)
{
    const ArgandCellRect clip = argand_paint_clip(paint);
    const int64_t top = clip.origin.y, bottom = top + clip.size.rows;
    ArgandResult result = count_rows(flow, look, columns ? columns : 1);
    for (size_t i = 0; i < flow->line_count && y < bottom && result == ARGAND_RESULT_OK; y += flow->lines[i++].rows) {
        const ArgandFlowLine *line = &flow->lines[i];
        if (y + line->rows <= top || line->indent >= columns) continue;
        const uint32_t room = room_of(look, line, columns), margin = line->kind == ARGAND_FLOW_CODE ? look->code_margin : 0;
        for (uint32_t row = 0; row < line->rows && result == ARGAND_RESULT_OK; ++row)
            if (y + row >= top && y + row < bottom)
                result = paint_marks(flow, look, paint, row ? line->after : line->before, row ? line->after_count : line->before_count, line->before_tone, y + row, columns);
        if (result != ARGAND_RESULT_OK) break;
        if (line->kind == ARGAND_FLOW_CODE)
            result = argand_paint_fill(paint, (ArgandCellRect){{(int32_t)line->indent, (int32_t)y}, {columns - line->indent, line->rows}}, look->fill);
        if (result != ARGAND_RESULT_OK) break;
        if (line->kind <= ARGAND_FLOW_CODE)
            result = paint_piece(flow, look, paint, line->piece, line->tone, wrap_of(look, line), ARGAND_ALIGN_START, (int64_t)line->indent + margin, y, room);
        else if (line->kind == ARGAND_FLOW_RULE)
            result = across(paint, look->ascii ? (line->heavy ? "=" : "-") : line->heavy ? "\xe2\x94\x81" : "\xe2\x94\x80", line->indent, columns, y,
                            look->tones[look->mark_tone], clip);
        else result = paint_row(flow, look, paint, line, y, columns, clip);
    }
    return result;
}

/* ---- the page ---- */

typedef ArgandFlow *Block;
ARGAND_DECLARE_ALIGNMENT(Block);

ArgandResult argand_flow_block(const ArgandAllocator *allocator, ArgandFlow **out)
{
    ArgandFlow *flow = argand_allocate(allocator, sizeof *flow, ARGAND_ALIGNMENT(ArgandFlow));
    if (!flow) return ARGAND_RESULT_ALLOCATION_FAILED;
    argand_flow_init(flow, allocator);
    *out = flow;
    return ARGAND_RESULT_OK;
}

void argand_flow_block_release(ArgandFlow *block)
{
    if (!block) return;
    const ArgandAllocator allocator = block->allocator;
    argand_flow_release(block);
    argand_release(&allocator, block, sizeof *block, ARGAND_ALIGNMENT(ArgandFlow));
}

void argand_flow_page_release(ArgandFlowPage *page)
{
    for (size_t i = 0; i < page->count; ++i) argand_flow_block_release(page->blocks[i]);
    argand_release(&page->allocator, page->blocks, page->room * sizeof *page->blocks, ARGAND_ALIGNMENT(Block));
    page->blocks = NULL;
    page->count = page->room = 0;
}

ArgandResult argand_flow_page_room(ArgandFlowPage *page, size_t more)
{
    return argand_flow_room(&page->allocator, &page->blocks, &page->room, page->count, more, sizeof *page->blocks, ARGAND_ALIGNMENT(Block));
}

/* The tones are the page's own, wherever the page is. */
static ArgandFlowLook look_of(const ArgandFlowPage *page)
{
    ArgandFlowLook look = page->look;
    look.tones = page->tones;
    return look;
}

ArgandResult argand_flow_page_measure(const void *state, ArgandMeasureContext *context, ArgandConstraints bounds, ArgandCellSize *out)
{
    const ArgandFlowPage *page = state;
    const ArgandFlowLook look = look_of(page);
    if (argand_measure_child_count(context)) return ARGAND_RESULT_INVALID_ARGUMENT;
    uint32_t columns = 0;
    for (size_t i = 0; i < page->count; ++i) {
        uint32_t widest;
        const ArgandResult result = argand_flow_widest(page->blocks[i], &look, &widest);
        if (result != ARGAND_RESULT_OK) return result;
        if (widest > columns) columns = widest;
    }
    if (bounds.columns.bounded && columns > bounds.columns.max) columns = bounds.columns.max;
    if (columns < bounds.columns.min) columns = bounds.columns.min;
    uint64_t rows = page->count ? (uint64_t)(page->count - 1) * page->gap : 0;
    for (size_t i = 0; i < page->count; ++i) {
        uint64_t own;
        const ArgandResult result = argand_flow_rows(page->blocks[i], &look, columns, &own);
        if (result != ARGAND_RESULT_OK) return result;
        rows += own;
    }
    *out = argand_control_fit((ArgandCellSize){columns, rows > INT32_MAX ? INT32_MAX : (uint32_t)rows}, bounds);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_flow_page_paint(const void *state, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    const ArgandFlowPage *page = state;
    const ArgandFlowLook look = look_of(page);
    const ArgandCellRect clip = argand_paint_clip(paint);
    const int64_t bottom = (int64_t)clip.origin.y + clip.size.rows;
    ArgandResult result = page->background.alpha ? argand_paint_fill(paint, (ArgandCellRect){{0, 0}, assigned}, page->background) : ARGAND_RESULT_OK;
    int64_t y = 0;
    for (size_t i = 0; i < page->count && y < bottom && result == ARGAND_RESULT_OK; ++i) {
        uint64_t rows;
        result = argand_flow_rows(page->blocks[i], &look, assigned.columns, &rows);
        if (result == ARGAND_RESULT_OK && y + (int64_t)rows > clip.origin.y) result = argand_flow_paint(page->blocks[i], &look, paint, y, assigned.columns);
        y += (int64_t)rows + page->gap;
    }
    return result;
}

static ArgandByteView words_of(const ArgandFlow *flow, ArgandFlowPiece piece) { return (ArgandByteView){text_at(flow, piece.text), piece.count}; }

/* The links of a piece, each with the words that lead there. */
static ArgandResult tell_links(ReadingContext *context, const ArgandFlow *flow, ArgandFlowPiece piece, ArgandCellRect bounds)
{
    ArgandResult result = ARGAND_RESULT_OK;
    for (uint32_t i = 0; i < piece.spans && result == ARGAND_RESULT_OK; ++i) {
        ArgandFlowSpan span = flow->spans[piece.span + i];
        if (!span.link_count) continue;
        while (i + 1 < piece.spans && flow->spans[piece.span + i + 1].link == span.link && flow->spans[piece.span + i + 1].begin == span.end)
            span.end = flow->spans[piece.span + ++i].end;
        result = argand_reading_say(context, &(ReadingPart){.role = ARGAND_ROLE_LINK, .bounds = bounds,
            .name = {text_at(flow, piece.text) + span.begin, span.end - span.begin}, .value = {text_at(flow, span.link), span.link_count}});
    }
    return result;
}

static ArgandResult tell_line(ReadingContext *context, const ArgandFlow *flow, const ArgandFlowLine *line, ArgandCellRect bounds)
{
    ReadingPart part = {.role = ARGAND_ROLE_TEXT, .bounds = bounds};
    if (line->kind == ARGAND_FLOW_ROW) {
        part.role = ARGAND_ROLE_ROW;
        ArgandResult result = argand_reading_say(context, &part);
        argand_reading_in(context);
        for (uint32_t i = 0; i < line->piece.spans && result == ARGAND_RESULT_OK; ++i) {
            const ArgandFlowPiece cell = flow->cells[line->piece.span + i];
            result = argand_reading_say(context, &(ReadingPart){.role = ARGAND_ROLE_CELL, .name = words_of(flow, cell), .bounds = bounds,
                                                                .place = (size_t)i + 1, .places = line->piece.spans});
            argand_reading_in(context);
            if (result == ARGAND_RESULT_OK) result = tell_links(context, flow, cell, bounds);
            argand_reading_out(context);
        }
        argand_reading_out(context);
        return result;
    }
    if (line->kind > ARGAND_FLOW_CODE || !line->piece.count) return ARGAND_RESULT_OK;
    part.name = words_of(flow, line->piece);
    char rank;
    if (line->kind == ARGAND_FLOW_TEXT && line->tone >= ARGAND_TONE_HEADING && line->tone < ARGAND_TONE_STRONG) {
        part.role = ARGAND_ROLE_HEADING;
        rank = (char)('1' + line->tone - ARGAND_TONE_HEADING);
        part.value = (ArgandByteView){&rank, 1};
    } else if (line->kind == ARGAND_FLOW_TEXT && line->before_count &&
               (line->before_count != line->after_count || memcmp(text_at(flow, line->before), text_at(flow, line->after), line->before_count))) {
        /* What stands only before the first row is the mark or the number of an item. */
        part.role = ARGAND_ROLE_LIST_ITEM;
        ArgandByteView mark = {text_at(flow, line->before), line->before_count};
        while (mark.count && *mark.data == ' ') ++mark.data, --mark.count;
        while (mark.count && mark.data[mark.count - 1] == ' ') --mark.count;
        part.value = mark;
    }
    ArgandResult result = argand_reading_say(context, &part);
    argand_reading_in(context);
    if (result == ARGAND_RESULT_OK) result = tell_links(context, flow, line->piece, bounds);
    argand_reading_out(context);
    return result;
}

ArgandResult argand_flow_page_describe(const void *state, ReadingContext *context, ArgandCellSize assigned)
{
    const ArgandFlowPage *page = state;
    const ArgandFlowLook look = look_of(page);
    ArgandResult result = argand_reading_say(context, &(ReadingPart){.role = ARGAND_ROLE_GROUP});
    argand_reading_in(context);
    int64_t y = 0;
    for (size_t i = 0; i < page->count && y < assigned.rows && result == ARGAND_RESULT_OK; ++i, y += page->gap) {
        ArgandFlow *flow = page->blocks[i];
        result = count_rows(flow, &look, assigned.columns ? assigned.columns : 1);
        for (size_t j = 0; j < flow->line_count && y < assigned.rows && result == ARGAND_RESULT_OK; y += flow->lines[j++].rows)
            if (flow->lines[j].rows && assigned.columns)
                result = tell_line(context, flow, &flow->lines[j], (ArgandCellRect){{0, (int32_t)y}, {assigned.columns, flow->lines[j].rows}});
    }
    argand_reading_out(context);
    return result;
}

bool argand_flow_width(ArgandWidthPolicy given, ArgandWidthPolicy *out)
{
    *out = (ArgandWidthPolicy){given.ambiguous ? given.ambiguous : ARGAND_WIDTH_ONE, given.emoji ? given.emoji : ARGAND_WIDTH_TWO};
    return (unsigned)out->ambiguous <= ARGAND_WIDTH_TWO && (unsigned)out->emoji <= ARGAND_WIDTH_TWO;
}

ArgandRgba argand_flow_color(ArgandRgba given, ArgandRgba stock)
{
    return given.red | given.green | given.blue | given.alpha ? given : stock;
}

bool argand_flow_next_line(ArgandByteView text, size_t *at, ArgandByteView *line)
{
    if (*at >= text.count) return false;
    const char *begin = text.data + *at, *end = memchr(begin, '\n', text.count - *at);
    size_t count = end ? (size_t)(end - begin) : text.count - *at;
    *at += count + 1;
    if (end && count && begin[count - 1] == '\r') --count;
    *line = (ArgandByteView){begin, count};
    return true;
}
