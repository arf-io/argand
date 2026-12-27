#ifndef ARGAND_FLOW_INTERNAL_H
#define ARGAND_FLOW_INTERNAL_H

#include <argand/code.h>
#include <argand/text_layout.h>

#include "allocator.h"
#include "reading_internal.h"

/* Lines of text one under another, as code (code.c) and Markdown (markdown.c) give them: each with what stands before
 * it, in colors, wrapped to the width there is. The rows are counted once for a width. Only the lines in view are laid
 * out when they are painted, and nothing of that is kept. Offsets are into the flow's own text. */

/* A color for a part of a piece: which of the look's tones, and where it leads. Spans are in order and do not overlap. */
typedef struct ArgandFlowSpan {
    uint32_t begin, end;        /* From the piece's beginning. */
    uint32_t link, link_count;  /* The address in the flow's text; no bytes, no link. */
    uint8_t tone;
    uint8_t letters;            /* ARGAND_LETTERS_ marks of its own, drawn where the look has letters. */
} ArgandFlowSpan;

typedef struct ArgandFlowPiece { uint32_t text, count, span, spans; } ArgandFlowPiece;

typedef enum ArgandFlowKind {
    ARGAND_FLOW_TEXT,           /* Wraps between words. */
    ARGAND_FLOW_CODE,           /* Wraps anywhere, or ends in an ellipsis; with the look's fill behind it. */
    ARGAND_FLOW_RULE,           /* The look's rule over the width that is left. */
    ARGAND_FLOW_ROW,            /* The cells of a table, side by side. */
    ARGAND_FLOW_ROW_RULE        /* The line under a table's heading. */
} ArgandFlowKind;

typedef struct ArgandFlowLine {
    ArgandFlowPiece piece;      /* For a row, span and spans are its first cell and how many it has. */
    uint32_t before, before_count;  /* Before its first row, and before the rows after it. */
    uint32_t after, after_count;
    uint32_t indent;            /* How many cells both of them take. Every character of theirs takes one. */
    uint32_t table;
    uint32_t rows;              /* At the width that was counted for. */
    uint8_t kind, tone, before_tone;
    bool heavy;                 /* A rule with the look's heavy glyph. */
} ArgandFlowLine;

typedef struct ArgandFlowColumn { uint32_t natural, width; ArgandAlign align; } ArgandFlowColumn;
typedef struct ArgandFlowTable { uint32_t column, columns; } ArgandFlowTable;

/* How all lines are drawn. */
typedef struct ArgandFlowLook {
    const ArgandCellStyle *tones;
    ArgandRgba fill;
    uint8_t mark_tone;          /* Of rules, and of what stands between a table's columns. */
    ArgandWidthPolicy width;
    uint32_t tab_stop;
    uint32_t code_margin;       /* Cells of the fill on both sides of code. */
    bool wrap_code, ascii;
    bool letters;               /* A span has the marks it names, and a heading is bold. Without it all is plain. */
} ArgandFlowLook;

enum { ARGAND_FLOW_WIDTHS = 4 };

typedef struct ArgandFlow {
    ArgandAllocator allocator;
    size_t source;              /* For its owner: where in the source it begins. */
    char *text;
    ArgandFlowSpan *spans;
    ArgandFlowLine *lines;
    ArgandFlowPiece *cells;
    ArgandFlowColumn *columns;
    ArgandFlowTable *tables;
    size_t text_count, span_count, line_count, cell_count, column_count, table_count;
    size_t text_room, span_room, line_room, cell_room, column_room, table_room;
    uint32_t counted_for;       /* The width that the lines' rows hold for, and zero for none. */
    uint32_t widest;            /* Without wrapping; UINT32_MAX while it is not known. */
    /* How many rows it had in the last widths that were asked for, the newest first: a text in a row box is asked for the
     * width of the row and for its own in every frame. A width of zero is none. */
    struct { uint32_t columns; uint64_t rows; } known[ARGAND_FLOW_WIDTHS];
} ArgandFlow;

#define ARGAND_FLOW_LONGEST 8192u   /* The bytes of a piece that is laid out at once. */

void argand_flow_init(ArgandFlow *flow, const ArgandAllocator *allocator);
void argand_flow_release(ArgandFlow *flow);

/* Make room for more items of an array, which may move. */
ArgandResult argand_flow_room(const ArgandAllocator *allocator, void *items, size_t *room, size_t count, size_t more, size_t size, size_t alignment);

/* Add to the end. Text goes in first; its place comes back. After a failure the flow is only good to be released. */
ArgandResult argand_flow_text(ArgandFlow *flow, const char *bytes, size_t count, uint32_t *at);
ArgandResult argand_flow_span(ArgandFlow *flow, ArgandFlowSpan span);
/* A piece that is too long for one becomes several lines, broken after a space where there is one. */
ArgandResult argand_flow_line(ArgandFlow *flow, ArgandFlowLine line);
ArgandResult argand_flow_cell(ArgandFlow *flow, ArgandFlowPiece cell);
ArgandResult argand_flow_column(ArgandFlow *flow, ArgandAlign align);
ArgandResult argand_flow_table(ArgandFlow *flow, ArgandFlowTable table, uint32_t *at);

/* How wide it is without wrapping, and how many rows it has in so many columns. */
ArgandResult argand_flow_widest(ArgandFlow *flow, const ArgandFlowLook *look, uint32_t *out);
ArgandResult argand_flow_rows(ArgandFlow *flow, const ArgandFlowLook *look, uint32_t columns, uint64_t *out);
/* Paint it in so many columns, its first row at y of the component. It may begin above what is visible. */
ArgandResult argand_flow_paint(ArgandFlow *flow, const ArgandFlowLook *look, ArgandPaintContext *paint, int64_t y, uint32_t columns);

/* The tones of a page: the kinds of code first, and then what Markdown has besides. */
enum {
    ARGAND_TONE_NUMBERS = ARGAND_CODE_KINDS, ARGAND_TONE_TEXT, ARGAND_TONE_MARK, ARGAND_TONE_HEADING, ARGAND_TONE_STRONG = ARGAND_TONE_HEADING + 6,
    ARGAND_TONE_EMPHASIS, ARGAND_TONE_STRIKE, ARGAND_TONE_LINK, ARGAND_TONE_CODE, ARGAND_TONES
};

/* What a component of this kind holds, as the first member of its state: blocks one under another. A block is on its own
 * so that a new one replaces it whole, and the others keep their rows. */
typedef struct ArgandFlowPage {
    ArgandAllocator allocator;
    ArgandFlow **blocks;
    size_t count, room;
    uint32_t gap;               /* Empty rows between two blocks. */
    ArgandRgba background;      /* Behind everything. */
    ArgandFlowLook look;        /* Its tones are these. */
    ArgandCellStyle tones[ARGAND_TONES];
} ArgandFlowPage;

ArgandResult argand_flow_block(const ArgandAllocator *allocator, ArgandFlow **out);
void argand_flow_block_release(ArgandFlow *block);
ArgandResult argand_flow_page_room(ArgandFlowPage *page, size_t more);
/* Whether two blocks show the same, so that one can stay for the other. */
bool argand_flow_same(const ArgandFlow *a, const ArgandFlow *b);
/* The blocks and their list. */
void argand_flow_page_release(ArgandFlowPage *page);
/* The component's callbacks. */
ArgandResult argand_flow_page_measure(const void *state, ArgandMeasureContext *context, ArgandConstraints bounds, ArgandCellSize *out);
ArgandResult argand_flow_page_paint(const void *state, ArgandPaintContext *paint, ArgandCellSize assigned);
ArgandResult argand_flow_page_describe(const void *state, ReadingContext *context, ArgandCellSize assigned);

/* The colors of code, stock where the style has zeroes. False for a width that is none. */
bool argand_code_tones(const ArgandCodeStyle *style, ArgandCellStyle *tones, ArgandRgba *background);
bool argand_flow_width(ArgandWidthPolicy given, ArgandWidthPolicy *out);
ArgandRgba argand_flow_color(ArgandRgba given, ArgandRgba stock);
/* Add one line of code in its colors. The rest of what the line is comes from like. */
ArgandResult argand_flow_code(ArgandFlow *flow, const ArgandCodeLanguage *language, ArgandByteView text, ArgandCodeState *state, ArgandFlowLine like);
/* The next line of a text, without its end; false after the last. */
bool argand_flow_next_line(ArgandByteView text, size_t *at, ArgandByteView *line);

#endif
