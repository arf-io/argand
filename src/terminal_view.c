#include <argand/terminal_view.h>

#include "component_internal.h"
#include "controls_internal.h"
#include "terminal_internal.h"
#include "reading_internal.h"

#define DOUBLE_PRESS_US 400000u
#define BLINK_US 530000u
#define WAIT_US 150000u
enum { WHEEL_ROWS = 3 };

/* What a row showed when it was last looked at. */
typedef struct Seen { uint64_t line, revision; } Seen;

/* The picture as it was when the program began with the next one, shown until that is done. */
typedef struct Kept {
    bool on, fresh;                    /* Fresh: it was not looked at yet. */
    uint64_t first;
    uint32_t columns, rows;
    ArgandCellRect cursor;
    ArgandTerminalCursor shape;
    ArgandRgba ink;
    void *block;                       /* Cells, then lines, then the bytes of the cells. */
    size_t room;
    ArgandCellView *cells;
    Seen *lines;
} Kept;

typedef enum Hold { FREE, PROGRAM, SELECTING } Hold;

typedef struct View {
    ArgandAllocator allocator;
    ArgandNodeId node;
    ArgandTerminal *terminal;
    bool own, fixed, read_only, tab_leaves, steady;
    ArgandCellSize preferred, size;    /* Size: assigned by the last layout. */
    ArgandCellStyle marked;
    TermUser user;

    uint64_t line;                     /* The first one, unless it follows the screen. */
    bool follows;
    uint64_t back;                     /* How far above the screen that is, for when the lines get other numbers. */
    uint32_t columns;                  /* Of the terminal when its lines got the numbers they have. */

    bool changed, fitting;
    Kept kept;
    ArgandTimeUs wait_end, blink_at;
    bool dark;                         /* The cursor is in the dark half of its blinking. */
    Seen *seen;
    uint32_t seen_count, seen_room;
    ArgandCellRect cursor_seen;        /* The cells it was drawn on. */

    ArgandTerminalRange selection, anchor;   /* Anchor: what the press took, which stays in it. */
    bool selected;
    uint64_t looked, looked_top;       /* The terminal's revision and top when the selection was known to be whole. */

    Hold hold;
    ArgandPointerId pointer;
    uint32_t presses;
    ArgandCellPoint pressed;
    ArgandTimeUs pressed_at;
} View;

ARGAND_DECLARE_ALIGNMENT(View);

static const ArgandComponentOps view_ops;

static uint32_t least(uint32_t a, uint32_t b) { return a < b ? a : b; }

/* ---------------------------------------------------------------- which lines are shown */

/* The first line when it follows: the screen, or in fewer rows its end, or the cursor if that is above it. */
static uint64_t home(const View *view)
{
    const ArgandTerminal *t = view->terminal;
    if (view->size.rows >= t->size.rows) return t->top;
    const uint32_t cut = t->size.rows - view->size.rows;
    return t->top + least(cut, t->screen->cursor.row);
}

static uint64_t first_line(const View *view)
{
    if (view->follows) return home(view);
    const uint64_t oldest = view->terminal->top - view->terminal->history_count;
    return view->line < oldest ? oldest : view->line;
}

static bool full_screen(const View *view) { return view->terminal->screen == &view->terminal->other; }

static void go_to(View *view, uint64_t line)
{
    const uint64_t oldest = view->terminal->top - view->terminal->history_count;
    if (line < oldest) line = oldest;
    view->follows = full_screen(view) || line >= home(view);
    view->line = line;
    view->back = view->follows ? 0 : view->terminal->top - line;
}

static ArgandCellRect cursor_cells(const View *view)
{
    if (view->kept.on) return view->kept.cursor;
    const ArgandTerminal *t = view->terminal;
    const TermCursor *cursor = &t->screen->cursor;
    const uint64_t line = t->top + cursor->row, first = first_line(view);
    if (!t->modes.visible || line < first || line - first >= view->size.rows || cursor->column >= view->size.columns) return (ArgandCellRect){0};
    const TermCell *cells = t->screen->rows[cursor->row].cells;
    uint32_t from = cursor->column, count = 1;
    if (cells[from].glyph == TERM_TAIL) --from;
    if (from + 1 < t->size.columns && cells[from + 1].glyph == TERM_TAIL) count = 2;
    return (ArgandCellRect){{(int32_t)from, (int32_t)(line - first)}, {count, 1}};
}

static ArgandRgba cursor_ink(const ArgandTerminal *t) { return t->cursor_ink.alpha ? t->cursor_ink : t->foreground; }

/* Copy what is shown. Without memory for it, or before there is a size, the next picture is seen while it is made. */
static void keep(TermUser *user)
{
    View *view = (View *)((char *)user - offsetof(View, user));
    const ArgandTerminal *t = view->terminal;
    Kept *kept = &view->kept;
    kept->on = false;
    const uint64_t first = first_line(view);
    const uint32_t columns = least(view->size.columns, t->size.columns);
    uint32_t rows = 0;
    while (rows < view->size.rows && argand_term_line(t, first + rows)) ++rows;
    const size_t cells = (size_t)columns * rows;
    if (!cells) return;
    char *bytes = NULL;
    for (int pass = 0; pass < 2; ++pass) {
        size_t count = 0;
        ArgandByteView link = {0}, copied = {0};
        for (size_t i = 0; i < cells; ++i) {
            ArgandCellView cell;
            if (argand_terminal_cell(t, first + i / columns, (uint32_t)(i % columns), &cell) != ARGAND_RESULT_OK) return;
            if (pass && cell.glyph.count) memcpy(bytes + count, cell.glyph.data, cell.glyph.count);
            if (pass) cell.glyph.data = bytes + count;
            count += cell.glyph.count;
            if (link.data != cell.link.data || link.count != cell.link.count) {
                link = cell.link;
                if (pass && link.count) memcpy(bytes + count, link.data, link.count);
                if (pass) copied = (ArgandByteView){link.count ? bytes + count : NULL, link.count};
                count += link.count;
            }
            cell.link = copied;
            if (pass) kept->cells[i] = cell;
        }
        if (pass) break;
        const size_t need = cells * sizeof *kept->cells + rows * sizeof *kept->lines + count;
        if (need > kept->room) {
            void *block = argand_heap_alloc(&view->allocator, need);
            if (!block) return;
            argand_heap_free(&view->allocator, kept->block);
            kept->block = block;
            kept->room = need;
        }
        kept->cells = kept->block;
        kept->lines = (Seen *)(void *)(kept->cells + cells);
        bytes = (char *)(kept->lines + rows);
    }
    for (uint32_t y = 0; y < rows; ++y) kept->lines[y] = (Seen){first + y, argand_term_line(t, first + y)->revision};
    kept->cursor = cursor_cells(view);
    kept->shape = t->shape;
    kept->ink = cursor_ink(t);
    kept->first = first;
    kept->columns = columns;
    kept->rows = rows;
    kept->on = kept->fresh = true;
}

/* ---------------------------------------------------------------- the selection */

static bool chosen(const View *view, uint64_t line, uint32_t column)
{
    const ArgandTerminalRange *range = &view->selection;
    if (!view->selected || line < range->first_line || line > range->last_line) return false;
    return (column >= range->first_column || (!range->block && line > range->first_line)) &&
           (column < range->last_column || (!range->block && line < range->last_line));
}

static void remember(View *view)
{
    view->looked = view->terminal->revision;
    view->looked_top = view->terminal->top;
}

/* Whether what is selected is still what it was. A line above the screen does not change any more. */
static bool selection_holds(const View *view)
{
    const ArgandTerminal *t = view->terminal;
    const uint64_t end = t->top + t->size.rows;
    if (view->selection.last_line >= end || view->selection.last_line < t->top - t->history_count) return false;
    uint64_t line = view->selection.first_line > view->looked_top ? view->selection.first_line : view->looked_top;
    for (; line <= view->selection.last_line; ++line) {
        const TermLine *held = argand_term_line(t, line);
        if (held && held->revision > view->looked) return false;
    }
    return true;
}

static ArgandTerminalRange unit(const View *view, uint64_t line, uint32_t column, bool block)
{
    if (view->presses == 2) return argand_term_word(view->terminal, line, column);
    if (view->presses == 3) return argand_term_whole(view->terminal, line);
    return (ArgandTerminalRange){line, line, column, column, block};
}

static bool before(uint64_t line, uint32_t column, uint64_t other_line, uint32_t other_column)
{
    return line < other_line || (line == other_line && column < other_column);
}

/* From the anchor to another place, with all of both. */
static ArgandTerminalRange reaching(ArgandTerminalRange a, ArgandTerminalRange b)
{
    ArgandTerminalRange out = a;
    if (a.block) {
        if (b.first_line < a.first_line) out.first_line = b.first_line;
        if (b.last_line > a.last_line) out.last_line = b.last_line;
        if (b.first_column < a.first_column) out.first_column = b.first_column;
        if (b.last_column > a.last_column) out.last_column = b.last_column;
        return out;
    }
    if (before(b.first_line, b.first_column, a.first_line, a.first_column)) {
        out.first_line = b.first_line;
        out.first_column = b.first_column;
    }
    if (before(a.last_line, a.last_column, b.last_line, b.last_column)) {
        out.last_line = b.last_line;
        out.last_column = b.last_column;
    }
    return out;
}

static bool nothing(const ArgandTerminalRange *range)
{
    return range->first_column == range->last_column && (range->block || range->first_line == range->last_line);
}

/* ---------------------------------------------------------------- what the terminal does */

static void wake(View *view)
{
    ArgandTree *tree = (ArgandTree *)view->node.tree;
    tree->nodes[view->node.slot].updated = false;
}

static void terminal_changed(TermUser *user, bool gone)
{
    View *view = (View *)((char *)user - offsetof(View, user));
    if (gone) {
        view->terminal = NULL;
        view->selected = view->own = false;
        view->hold = FREE;
        view->seen_count = 0;
        view->kept.on = false;
        argand_tree_dirty_node((ArgandTree *)view->node.tree, view->node.slot, ARGAND_INVALIDATE_LAYOUT);
        return;
    }
    view->changed = true;
    wake(view);
    const ArgandCellSize size = view->terminal->size;
    if (size.columns != view->columns) {
        view->columns = size.columns;
        view->selected = view->kept.on = false;
        if (!view->follows) go_to(view, view->terminal->top > view->back ? view->terminal->top - view->back : 0);
    }
    const bool other = size.columns != view->size.columns || size.rows != view->size.rows;
    if (other && !view->fitting && (view->fixed || view->size.rows) && !view->node.tree->busy)
        argand_tree_dirty_node((ArgandTree *)view->node.tree, view->node.slot, ARGAND_INVALIDATE_LAYOUT);
}

/* The rows that differ from what was seen, and the cursor. */
static void look(View *view)
{
    ArgandTree *tree = (ArgandTree *)view->node.tree;
    const uint32_t slot = view->node.slot, rows = view->size.rows;
    if (view->selected && !selection_holds(view)) {
        view->selected = false;
        argand_tree_dirty_node(tree, slot, ARGAND_INVALIDATE_PAINT);
    }
    remember(view);
    if (!view->follows) go_to(view, view->line);
    if (rows > view->seen_room) {
        Seen *seen = argand_heap_alloc(&view->allocator, rows * sizeof *seen);
        if (seen) {
            argand_heap_free(&view->allocator, view->seen);
            view->seen = seen;
            view->seen_room = rows;
        }
        view->seen_count = 0;
    }
    if (rows > view->seen_room || rows != view->seen_count) argand_tree_dirty_node(tree, slot, ARGAND_INVALIDATE_PAINT);
    const uint64_t first = first_line(view);
    for (uint32_t y = 0; y < rows && rows <= view->seen_room; ++y) {
        const TermLine *line = argand_term_line(view->terminal, first + y);
        Seen now = {line ? first + y : UINT64_MAX, line ? line->revision : 0};
        if (view->kept.on) now = y < view->kept.rows ? view->kept.lines[y] : (Seen){UINT64_MAX, 0};
        if (rows == view->seen_count && now.line == view->seen[y].line && now.revision == view->seen[y].revision) continue;
        view->seen[y] = now;
        argand_tree_dirty_part(tree, slot, (ArgandCellRect){{0, (int32_t)y}, {view->size.columns, 1}});
    }
    if (rows <= view->seen_room) view->seen_count = rows;
    argand_tree_dirty_part(tree, slot, view->cursor_seen);
    view->cursor_seen = cursor_cells(view);
    argand_tree_dirty_part(tree, slot, view->cursor_seen);
}

static ArgandResult update_view(void *value, ArgandUpdateInfo info, ArgandUpdateReply *reply)
{
    View *view = value;
    if (!view->terminal) return ARGAND_RESULT_OK;
    Kept *kept = &view->kept;
    if (kept->on && kept->fresh) {
        kept->fresh = false;
        view->changed = true;
        view->wait_end = info.now + WAIT_US;
    }
    if (kept->on && (!view->terminal->modes.updating || info.now >= view->wait_end)) {
        kept->on = false;
        view->changed = true;
    }
    if (view->changed) {
        view->changed = view->dark = false;
        view->blink_at = info.now + BLINK_US;
        look(view);
    }
    if (kept->on) reply->next = (ArgandDeadline){.scheduled = true, .at = view->wait_end};
    const bool blinks = !view->steady && view->terminal->modes.blinks && view->terminal->modes.visible && info.motion == ARGAND_MOTION_FULL &&
                        argand_node_same(argand_tree_focus(view->node.tree), view->node);
    if (!blinks && !view->dark) return ARGAND_RESULT_OK;
    if (!blinks || info.now >= view->blink_at) {
        view->dark = blinks && !view->dark;
        view->blink_at = info.now + BLINK_US;
        argand_tree_dirty_part((ArgandTree *)view->node.tree, view->node.slot, cursor_cells(view));
    }
    if (blinks && (!reply->next.scheduled || view->blink_at < reply->next.at)) reply->next = (ArgandDeadline){.scheduled = true, .at = view->blink_at};
    return ARGAND_RESULT_OK;
}

/* ---------------------------------------------------------------- showing it */

static ArgandResult measure(const void *value, ArgandMeasureContext *context, ArgandConstraints bounds, ArgandCellSize *out)
{
    if (argand_measure_child_count(context)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const View *view = value;
    ArgandCellSize size = view->fixed && view->terminal ? view->terminal->size : (ArgandCellSize){80, 24};
    if (view->preferred.columns) size = view->preferred;
    *out = argand_control_fit(size, bounds);
    return ARGAND_RESULT_OK;
}

static ArgandResult layout(const void *value, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    if (argand_layout_child_count(context)) return ARGAND_RESULT_INVALID_ARGUMENT;
    View *view = (View *)(uintptr_t)value;
    if (assigned.columns != view->size.columns || assigned.rows != view->size.rows) view->kept.on = false;
    view->size = assigned;
    ArgandTerminal *t = view->terminal;
    if (!t || view->fixed || !assigned.columns || !assigned.rows) return ARGAND_RESULT_OK;
    view->fitting = true;
    const ArgandResult result = argand_term_fit(t, (ArgandCellSize){least(assigned.columns, 4096), least(assigned.rows, 4096)});
    view->fitting = false;
    return result;
}

static uint8_t between(uint8_t a, uint8_t b) { return (uint8_t)((a + b) / 2); }

static void draw_cursor(const View *view, ArgandCellView *cell, bool focused)
{
    const ArgandRgba ink = view->kept.on ? view->kept.ink : cursor_ink(view->terminal);
    const ArgandTerminalCursor shape = view->kept.on ? view->kept.shape : view->terminal->shape;
    if (shape != ARGAND_TERMINAL_CURSOR_BLOCK && focused) {
        const bool blank = !cell->glyph.count || (cell->glyph.count == 1 && cell->glyph.data[0] == ' ');
        cell->style.foreground = ink;
        if (!blank) {
            cell->letters |= ARGAND_LETTERS_UNDERLINE;
            return;
        }
        cell->glyph = shape == ARGAND_TERMINAL_CURSOR_BAR ? (ArgandByteView){"\xe2\x96\x8f", 3} : (ArgandByteView){"\xe2\x96\x81", 3};
        cell->glyph_columns = 1;
        return;
    }
    const ArgandRgba ground = cell->style.background;
    if (focused) {
        cell->style.background = ink;
        cell->style.foreground = ground.alpha ? ground : (ArgandRgba){(uint8_t)(255 - ink.red), (uint8_t)(255 - ink.green), (uint8_t)(255 - ink.blue), 255};
    } else if (ground.alpha) {
        cell->style.background = (ArgandRgba){between(ink.red, ground.red), between(ink.green, ground.green), between(ink.blue, ground.blue), 255};
    } else {
        cell->style.background = (ArgandRgba){ink.red, ink.green, ink.blue, 128};
    }
}

static bool same(ArgandRgba a, ArgandRgba b) { return a.red == b.red && a.green == b.green && a.blue == b.blue && a.alpha == b.alpha; }

/* Grounds first, joined as far as they are the same, and then the glyphs on them. */
static ArgandResult paint_line(const View *view, ArgandPaintContext *paint, uint64_t line, int32_t y, uint32_t from, uint32_t end, ArgandCellRect cursor)
{
    const Kept *kept = &view->kept;
    const bool focused = argand_node_same(argand_tree_focus(view->node.tree), view->node), here = cursor.size.columns && cursor.origin.y == y;
    ArgandRgba ground = {0};
    ArgandByteView link = {0};
    uint32_t letters = 0;
    ArgandResult result = ARGAND_RESULT_OK;
    for (int pass = 0; pass < 2; ++pass) {
        uint32_t begun = from;
        for (uint32_t x = from; result == ARGAND_RESULT_OK && x <= end; ++x) {
            ArgandCellView cell = {0};
            if (x < end) {
                if (kept->on) cell = kept->cells[(size_t)y * kept->columns + x];
                else result = argand_terminal_cell(view->terminal, line, x, &cell);
                if (result != ARGAND_RESULT_OK) break;
                if (chosen(view, line, (uint32_t)cell.lead.x)) {
                    cell.style.background = view->marked.background;
                    if (view->marked.foreground.alpha) cell.style.foreground = view->marked.foreground;
                }
                if (here && (int32_t)x >= cursor.origin.x && (int32_t)x < cursor.origin.x + (int32_t)cursor.size.columns) draw_cursor(view, &cell, focused);
            }
            if (!pass) {
                if (x < end && same(cell.style.background, ground)) continue;
                if (ground.alpha && begun < x) result = argand_paint_fill(paint, (ArgandCellRect){{(int32_t)begun, y}, {x - begun, 1}}, ground);
                ground = cell.style.background;
                begun = x;
                continue;
            }
            if (x == end || !cell.glyph.count || (uint32_t)cell.lead.x != x) continue;
            if (letters != cell.letters) result = argand_paint_letters(paint, letters = cell.letters);
            if (result == ARGAND_RESULT_OK && (link.data != cell.link.data || link.count != cell.link.count)) result = argand_paint_link(paint, link = cell.link);
            const bool blank = cell.glyph.count == 1 && cell.glyph.data[0] == ' ' && !letters && !link.count;
            cell.style.background.alpha = 0;
            if (result == ARGAND_RESULT_OK && !blank) result = argand_paint_glyph(paint, (ArgandCellPoint){(int32_t)x, y}, cell.glyph, cell.glyph_columns, cell.style);
        }
    }
    if (letters && result == ARGAND_RESULT_OK) result = argand_paint_letters(paint, 0);
    if (link.count && result == ARGAND_RESULT_OK) result = argand_paint_link(paint, (ArgandByteView){0});
    return result;
}

static ArgandResult paint_view(const void *value, ArgandPaintContext *paint, ArgandCellSize size)
{
    const View *view = value;
    const ArgandTerminal *t = view->terminal;
    if (!t || !size.columns || !size.rows) return ARGAND_RESULT_OK;
    const ArgandCellRect clip = argand_paint_clip(paint);
    const Kept *kept = &view->kept;
    const uint32_t columns = kept->on ? kept->columns : least(size.columns, t->size.columns);
    uint32_t from = clip.origin.x > 0 ? (uint32_t)clip.origin.x : 0, end = least(columns, (uint32_t)(clip.origin.x + (int32_t)clip.size.columns));
    const uint32_t top = clip.origin.y > 0 ? (uint32_t)clip.origin.y : 0, bottom = least(size.rows, (uint32_t)(clip.origin.y + (int32_t)clip.size.rows));
    if (from) --from;              /* A wide glyph may begin there. */
    if (end < columns) ++end;
    const uint64_t first = kept->on ? kept->first : first_line(view);
    const ArgandCellRect cursor = view->dark ? (ArgandCellRect){0} : cursor_cells(view);
    ArgandResult result = ARGAND_RESULT_OK;
    for (uint32_t y = top; result == ARGAND_RESULT_OK && y < bottom; ++y) {
        if (kept->on ? y >= kept->rows : !argand_term_line(t, first + y)) break;
        result = paint_line(view, paint, first + y, (int32_t)y, from, end, cursor);
    }
    return result;
}

/* ---------------------------------------------------------------- what a person does */

static ArgandResult emit(ArgandEventContext *context, ArgandTerminalViewEventKind kind, uint64_t line, uint64_t count)
{
    const ArgandIntentField fields[] = {{1, {.kind = ARGAND_VALUE_U64, .as.u64 = kind}}, {2, {.kind = ARGAND_VALUE_U64, .as.u64 = line}},
                                        {3, {.kind = ARGAND_VALUE_U64, .as.u64 = count}}};
    return argand_event_emit_fields(context, ARGAND_INTENT_TERMINAL, fields, 3);
}

static ArgandResult scroll_to(View *view, ArgandEventContext *context, ArgandEventReply *reply, uint64_t line)
{
    const uint64_t now = first_line(view);
    const View old = *view;
    go_to(view, line);
    if (view->follows == old.follows && first_line(view) == now) return ARGAND_RESULT_OK;
    const ArgandResult result = emit(context, ARGAND_TERMINAL_VIEW_SCROLLED, view->follows ? ARGAND_TERMINAL_END : view->line, 0);
    if (result != ARGAND_RESULT_OK) {
        view->follows = old.follows;
        view->line = old.line;
        view->back = old.back;
        return result;
    }
    view->kept.on = false;
    view->seen_count = 0;
    view->changed = true;
    wake(view);
    reply->consume = true;
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    return ARGAND_RESULT_OK;
}

static ArgandResult scroll_by(View *view, ArgandEventContext *context, ArgandEventReply *reply, int64_t rows)
{
    const uint64_t now = first_line(view);
    return scroll_to(view, context, reply, rows < 0 && (uint64_t)-rows > now ? 0 : now + (uint64_t)rows);
}

/* To the program, and to its screen if that says or types something. */
static ArgandResult pass_on(View *view, ArgandEventContext *context, ArgandEventReply *reply, const ArgandEvent *event, bool typed)
{
    bool used = false;
    const size_t waited = view->terminal->output_count;
    ArgandResult result = argand_terminal_event(view->terminal, event, (ArgandByteView){0}, &used);
    if (result != ARGAND_RESULT_OK || !used) return result;
    const size_t waits = view->terminal->output_count;
    if (waits != waited) {
        if (typed && !view->follows) result = scroll_to(view, context, reply, ARGAND_TERMINAL_END);
        if (result == ARGAND_RESULT_OK) result = emit(context, ARGAND_TERMINAL_VIEW_OUTPUT, 0, waits);
        if (result != ARGAND_RESULT_OK) {
            view->terminal->output_count = waited;     /* It was not typed then. */
            return result;
        }
    }
    reply->consume = true;
    return ARGAND_RESULT_OK;
}

static ArgandResult select_range(View *view, ArgandEventContext *context, ArgandEventReply *reply, const ArgandTerminalRange *range)
{
    size_t count = 0;
    const bool any = range && !nothing(range);
    if (!any && !view->selected) return ARGAND_RESULT_OK;
    ArgandResult result = any ? argand_terminal_text(view->terminal, range, NULL, 0, &count) : ARGAND_RESULT_OK;
    if (result == ARGAND_RESULT_OK) result = emit(context, ARGAND_TERMINAL_VIEW_SELECTED, 0, count);
    if (result != ARGAND_RESULT_OK) return result;
    view->selected = any;
    if (any) view->selection = *range;
    remember(view);
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    return ARGAND_RESULT_OK;
}

static ArgandResult copy(View *view, ArgandEventContext *context, ArgandEventReply *reply)
{
    size_t count = 0;
    if (!view->selected) return ARGAND_RESULT_OK;
    ArgandResult result = argand_terminal_text(view->terminal, &view->selection, NULL, 0, &count);
    if (result != ARGAND_RESULT_OK || !count) return result;
    char *text = argand_heap_alloc(&view->allocator, count);
    if (!text) return ARGAND_RESULT_ALLOCATION_FAILED;
    result = argand_terminal_text(view->terminal, &view->selection, text, count, &count);
    if (result == ARGAND_RESULT_OK) result = argand_event_copy(context, (ArgandByteView){text, count});
    argand_heap_free(&view->allocator, text);
    reply->consume = result == ARGAND_RESULT_OK;
    return result;
}

static ArgandResult select_all(View *view, ArgandEventContext *context, ArgandEventReply *reply)
{
    const ArgandTerminal *t = view->terminal;
    const uint64_t first = full_screen(view) ? t->top : t->top - t->history_count;
    const ArgandTerminalRange range = {first, t->top + t->size.rows - 1, 0, t->size.columns, false};
    reply->consume = true;
    return select_range(view, context, reply, &range);
}

/* Keys the clipboard policy or the host may have use for, which no program expects. */
static bool for_the_clipboard(const ArgandKeyInput *key)
{
    const uint32_t held = key->modifiers & (uint32_t)(ARGAND_MOD_SHIFT | ARGAND_MOD_ALT | ARGAND_MOD_CONTROL | ARGAND_MOD_SUPER | ARGAND_MOD_META);
    if (key->key == ARGAND_KEY_INSERT) return held == ARGAND_MOD_SHIFT || held == ARGAND_MOD_CONTROL;
    const uint32_t letter = key->key | 32;
    if (letter != 'c' && letter != 'v' && letter != 'x' && letter != 'a') return false;
    return held == (uint32_t)(ARGAND_MOD_CONTROL | ARGAND_MOD_SHIFT) || held == ARGAND_MOD_SUPER;
}

static ArgandResult key_view(View *view, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    const ArgandKeyInput *key = &event->data.key;
    const uint32_t held = key->modifiers & ~(uint32_t)(ARGAND_MOD_CAPS_LOCK | ARGAND_MOD_NUM_LOCK);
    if (for_the_clipboard(key)) return ARGAND_RESULT_OK;
    if (!full_screen(view) && key->state != ARGAND_KEY_RELEASE && (held == ARGAND_MOD_SHIFT || (view->read_only && !held))) {
        const int64_t page = view->size.rows > 1 ? view->size.rows - 1 : 1;
        switch (key->key) {
        case ARGAND_KEY_PAGE_UP: reply->consume = true; return scroll_by(view, context, reply, -page);
        case ARGAND_KEY_PAGE_DOWN: reply->consume = true; return scroll_by(view, context, reply, page);
        case ARGAND_KEY_HOME: reply->consume = true; return scroll_to(view, context, reply, 0);
        case ARGAND_KEY_END: reply->consume = true; return scroll_to(view, context, reply, ARGAND_TERMINAL_END);
        case ARGAND_KEY_UP: if (!view->read_only) break; return scroll_by(view, context, reply, -1);
        case ARGAND_KEY_DOWN: if (!view->read_only) break; return scroll_by(view, context, reply, 1);
        default: break;
        }
    }
    if (view->read_only || (view->tab_leaves && key->key == ARGAND_KEY_TAB && !(held & ~(uint32_t)ARGAND_MOD_SHIFT))) return ARGAND_RESULT_OK;
    return pass_on(view, context, reply, event, key->state != ARGAND_KEY_RELEASE);
}

/* The line and the column a place in the view is over, the nearest ones there are; the boundary next to it when text is
 * selected cell by cell. */
static void under(const View *view, ArgandCellPoint at, uint64_t *line, uint32_t *column)
{
    const ArgandTerminal *t = view->terminal;
    const uint64_t last = t->top + t->size.rows - 1;
    const int32_t rows = (int32_t)view->size.rows;
    *line = first_line(view) + (at.y < 0 ? 0 : (uint32_t)(at.y < rows ? at.y : rows - 1));
    if (*line > last) *line = last;
    *column = at.x < 0 ? 0 : least((uint32_t)at.x, t->size.columns - 1);
}

static ArgandResult drag(View *view, ArgandEventContext *context, ArgandEventReply *reply, ArgandCellPoint at)
{
    ArgandResult result = ARGAND_RESULT_OK;
    if (!full_screen(view) && (at.y < 0 || at.y >= (int32_t)view->size.rows)) result = scroll_by(view, context, reply, at.y < 0 ? -1 : 1);
    if (result != ARGAND_RESULT_OK) return result;
    uint64_t line;
    uint32_t column;
    under(view, at, &line, &column);
    ArgandTerminalRange to = unit(view, line, column, view->anchor.block);
    if (view->presses == 1) {
        /* The cell under the pointer belongs to it, and that of the press. */
        const bool back = view->anchor.block ? column < view->anchor.first_column : before(line, column, view->anchor.first_line, view->anchor.first_column);
        if (!back && (line != view->anchor.first_line || column != view->anchor.first_column || view->selected)) to.first_column = to.last_column = column + 1;
        if (back) {
            ArgandTerminalRange from = view->anchor;
            ++from.last_column;
            const ArgandTerminalRange range = reaching(from, to);
            return select_range(view, context, reply, &range);
        }
    }
    const ArgandTerminalRange range = reaching(view->anchor, to);
    return select_range(view, context, reply, &range);
}

static ArgandResult press(View *view, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply, ArgandCellPoint at)
{
    const ArgandPointerInput *pointer = &event->data.pointer;
    const bool again = view->presses && at.x == view->pressed.x && at.y == view->pressed.y && event->at >= view->pressed_at &&
                       event->at - view->pressed_at <= DOUBLE_PRESS_US;
    uint64_t line;
    uint32_t column;
    under(view, at, &line, &column);
    view->hold = SELECTING;
    view->pointer = pointer->id;
    view->pressed = at;
    view->pressed_at = event->at;
    if (pointer->modifiers & ARGAND_MOD_SHIFT && view->selected) return drag(view, context, reply, at);
    view->presses = again && view->presses < 3 ? view->presses + 1 : 1;
    view->anchor = unit(view, line, column, (pointer->modifiers & ARGAND_MOD_ALT) != 0);
    return select_range(view, context, reply, &view->anchor);
}

static ArgandResult point_view(View *view, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    const ArgandPointerInput *pointer = &event->data.pointer;
    ArgandCellPoint at;
    if (!pointer->has_position || !argand_event_local_position(context, &at)) return ARGAND_RESULT_OK;
    const bool shift = (pointer->modifiers & ARGAND_MOD_SHIFT) != 0, down = event->kind == ARGAND_EVENT_POINTER_DOWN;
    if (view->hold != FREE && view->pointer != pointer->id) return ARGAND_RESULT_OK;
    const bool asks = view->terminal->modes.mouse && !view->read_only && view->follows;
    if (down) reply->focus = view->node.tree->nodes[view->node.slot].options.focusable;
    if (view->hold == PROGRAM || (view->hold == FREE && asks && !shift)) {
        ArgandEvent local = *event;
        const uint64_t line = first_line(view) + (uint32_t)(at.y < 0 ? 0 : at.y);
        local.data.pointer.position = (ArgandCellPoint){at.x, at.y < 0 ? at.y : (int32_t)(line - view->terminal->top)};
        const ArgandResult result = pass_on(view, context, reply, &local, false);
        if (result != ARGAND_RESULT_OK) return result;
        if (down) {
            view->hold = PROGRAM;
            view->pointer = pointer->id;
            reply->capture = ARGAND_CAPTURE_TAKE;
            reply->yield = ARGAND_PRESS_YIELDS_TWO;
            reply->consume = true;
        } else if (event->kind == ARGAND_EVENT_POINTER_UP && !pointer->pressed) {
            view->hold = FREE;
            reply->capture = ARGAND_CAPTURE_RELEASE;
        }
        return ARGAND_RESULT_OK;
    }
    if (down) {
        if (view->hold != FREE || pointer->button != ARGAND_BUTTON_PRIMARY) return ARGAND_RESULT_OK;
        reply->capture = ARGAND_CAPTURE_TAKE;
        reply->yield = ARGAND_PRESS_YIELDS_TWO;
        reply->consume = true;
        return press(view, context, event, reply, at);
    }
    if (view->hold != SELECTING) return ARGAND_RESULT_OK;
    reply->consume = true;
    if (event->kind == ARGAND_EVENT_POINTER_MOVE) return drag(view, context, reply, at);
    if (pointer->button == ARGAND_BUTTON_PRIMARY) {
        view->hold = FREE;
        reply->capture = ARGAND_CAPTURE_RELEASE;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult wheel_view(View *view, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    ArgandCellPoint at;
    if (!argand_event_local_position(context, &at)) return ARGAND_RESULT_OK;
    if (!view->read_only && view->follows && !(event->data.wheel.modifiers & ARGAND_MOD_SHIFT)) {
        ArgandEvent local = *event;
        local.data.wheel.position = (ArgandCellPoint){at.x, at.y + (int32_t)(first_line(view) - view->terminal->top)};
        const ArgandResult result = pass_on(view, context, reply, &local, false);
        if (result != ARGAND_RESULT_OK || reply->consume) return result;
    }
    const int64_t by = event->data.wheel.dy;
    return by && !full_screen(view) ? scroll_by(view, context, reply, event->data.wheel.cells ? by : by * WHEEL_ROWS) : ARGAND_RESULT_OK;
}

static ArgandResult event_view(void *value, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    View *view = value;
    if (!view->terminal || argand_event_phase(context) != ARGAND_EVENT_TARGET) return ARGAND_RESULT_OK;
    switch (event->kind) {
    case ARGAND_EVENT_KEY: return key_view(view, context, event, reply);
    case ARGAND_EVENT_TEXT: case ARGAND_EVENT_PASTE:
        if (view->read_only) return ARGAND_RESULT_OK;
        if (event->data.text.count) return pass_on(view, context, reply, event, true);
        reply->consume = true;             /* argand_tree_takes_text asks. */
        return ARGAND_RESULT_OK;
    case ARGAND_EVENT_POINTER_DOWN: case ARGAND_EVENT_POINTER_MOVE: case ARGAND_EVENT_POINTER_UP: return point_view(view, context, event, reply);
    case ARGAND_EVENT_POINTER_CANCEL:
        if (view->hold != FREE && view->pointer == event->data.pointer_cancel.id) view->hold = FREE;
        return ARGAND_RESULT_OK;
    case ARGAND_EVENT_WHEEL: return wheel_view(view, context, event, reply);
    case ARGAND_EVENT_COPY: return copy(view, context, reply);
    case ARGAND_EVENT_SELECT_ALL: return select_all(view, context, reply);
    case ARGAND_EVENT_FOCUS_GAIN: case ARGAND_EVENT_FOCUS_LOSS:
        view->hold = FREE;
        view->changed = true;              /* The cursor looks different. */
        wake(view);
        reply->invalidate = ARGAND_INVALIDATE_PAINT;
        return view->read_only ? ARGAND_RESULT_OK : pass_on(view, context, reply, event, false);
    default: return ARGAND_RESULT_OK;
    }
}

static void let_go(View *view)
{
    argand_term_detach(&view->user);
    if (view->own) argand_terminal_destroy(view->terminal);
    view->terminal = NULL;
    view->own = false;
}

static void dispose(void *value)
{
    View *view = value;
    const ArgandAllocator allocator = view->allocator;
    let_go(view);
    argand_heap_free(&allocator, view->seen);
    argand_heap_free(&allocator, view->kept.block);
    argand_release(&allocator, view, sizeof *view, ARGAND_ALIGNMENT(View));
}

static const ArgandComponentOps view_ops = {
    .measure = measure, .layout = layout, .update = update_view, .paint = paint_view, .event = event_view, .dispose = dispose,
};

/* ---------------------------------------------------------------- the calls */

static ArgandResult check(const ArgandTerminalViewOptions *options)
{
    const ArgandCellSize size = options->preferred;
    if (options->terminal && options->own) return ARGAND_RESULT_INVALID_ARGUMENT;
    return !size.columns != !size.rows || size.columns > INT32_MAX || size.rows > INT32_MAX ? ARGAND_RESULT_INVALID_ARGUMENT : ARGAND_RESULT_OK;
}

static void take(View *view, const ArgandTerminalViewOptions *options)
{
    view->preferred = options->preferred;
    view->fixed = options->fixed;
    view->read_only = options->read_only;
    view->tab_leaves = options->tab_leaves;
    view->steady = options->steady;
    view->marked = options->selected;
    if (!view->marked.background.alpha) view->marked.background = (ArgandRgba){55, 70, 102, 255};
}

static void show(View *view, ArgandTerminal *terminal, bool own)
{
    view->terminal = terminal;
    view->own = own;
    view->follows = view->changed = true;
    view->selected = view->kept.on = false;
    view->presses = 0;
    view->hold = FREE;
    view->columns = terminal->size.columns;
    view->seen_count = 0;
    view->user = (TermUser){.tree = view->node.tree, .change = terminal_changed, .begin = keep};
    argand_term_attach(terminal, &view->user);
}

/* What the program calls itself, and what of its screen shows. */
static ArgandResult describe_view(const void *value, ReadingContext *context, ArgandCellSize assigned)
{
    (void)assigned;
    const View *view = value;
    ReadingPart part = {.role = ARGAND_ROLE_TERMINAL};
    ArgandTerminalInfo info;
    if (view->terminal && argand_terminal_info(view->terminal, &info) == ARGAND_RESULT_OK) part.name = info.title;
    const ArgandResult result = argand_reading_shown(context, (ArgandCellRect){0}, &part.value);
    return result == ARGAND_RESULT_OK ? argand_reading_say(context, &part) : result;
}

ArgandResult argand_terminal_view_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount, const ArgandTerminalViewOptions *options,
                                        ArgandNodeId *out)
{
    ArgandResult result = argand_control_validate_mount(tree, parent, out);
    const ArgandTerminalViewOptions stock = {0};
    if (!options) options = &stock;
    if (result == ARGAND_RESULT_OK) result = check(options);
    if (result != ARGAND_RESULT_OK) return result;
    tree->busy = true;
    ArgandTerminal *terminal = options->terminal;
    View *view = argand_allocate(&tree->allocator, sizeof *view, ARGAND_ALIGNMENT(View));
    result = !view ? ARGAND_RESULT_ALLOCATION_FAILED : terminal ? ARGAND_RESULT_OK : argand_terminal_create(argand_allocator_arg(&tree->allocator), options->own, &terminal);
    if (view) *view = (View){.allocator = tree->allocator};
    tree->busy = false;
    if (result == ARGAND_RESULT_OK) result = argand_tree_mount(tree, parent, &view_ops, view, mount, &view->node);
    if (result != ARGAND_RESULT_OK) {
        tree->busy = true;
        if (terminal != options->terminal) argand_terminal_destroy(terminal);
        if (view) dispose(view);
        tree->busy = false;
        return result;
    }
    tree->nodes[view->node.slot].closed = true;
    argand_tree_describes(tree, view->node, describe_view);
    take(view, options);
    show(view, terminal, !options->terminal);
    *out = view->node;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_terminal_view_configure(ArgandTree *tree, ArgandNodeId node, const ArgandTerminalViewOptions *options)
{
    if (!tree || !options) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    void *value;
    ArgandResult result = argand_control_lookup(tree, node, &view_ops, &value);
    if (result == ARGAND_RESULT_OK) result = check(options);
    if (result != ARGAND_RESULT_OK) return result;
    View *view = value;
    const bool stays = options->terminal ? options->terminal == view->terminal : view->own && !options->own;
    if (!stays) {
        ArgandTerminal *terminal = options->terminal;
        tree->busy = true;
        if (!terminal) result = argand_terminal_create(argand_allocator_arg(&view->allocator), options->own, &terminal);
        if (result == ARGAND_RESULT_OK) let_go(view);
        tree->busy = false;
        if (result != ARGAND_RESULT_OK) return result;
        show(view, terminal, !options->terminal);
    }
    take(view, options);
    view->changed = true;
    wake(view);
    argand_tree_dirty_stock(tree, node.slot, ARGAND_INVALIDATE_LAYOUT);
    return ARGAND_RESULT_OK;
}

static ArgandResult found(const ArgandTree *tree, ArgandNodeId node, bool change, View **out)
{
    void *value;
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (change && tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    const ArgandResult result = argand_control_lookup(tree, node, &view_ops, &value);
    if (result != ARGAND_RESULT_OK) return result;
    *out = value;
    return change && !(*out)->terminal ? ARGAND_RESULT_STALE_REFERENCE : ARGAND_RESULT_OK;
}

ArgandResult argand_terminal_view_terminal(const ArgandTree *tree, ArgandNodeId node, ArgandTerminal **out)
{
    View *view;
    if (!out) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandResult result = found(tree, node, false, &view);
    if (result == ARGAND_RESULT_OK) *out = view->terminal;
    return result;
}

ArgandResult argand_terminal_view_shown(const ArgandTree *tree, ArgandNodeId node, ArgandTerminalShown *out)
{
    View *view;
    if (!out) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandResult result = found(tree, node, false, &view);
    if (result != ARGAND_RESULT_OK) return result;
    *out = (ArgandTerminalShown){.size = view->size};
    if (!view->terminal) return ARGAND_RESULT_OK;
    out->line = first_line(view);
    out->follows = view->follows;
    out->selected = view->selected && selection_holds(view);
    if (out->selected) out->selection = view->selection;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_terminal_view_scroll(ArgandTree *tree, ArgandNodeId node, uint64_t line)
{
    View *view;
    const ArgandResult result = found(tree, node, true, &view);
    if (result != ARGAND_RESULT_OK) return result;
    go_to(view, line);
    view->kept.on = false;
    view->seen_count = 0;
    view->changed = true;
    wake(view);
    argand_tree_dirty_stock(tree, node.slot, ARGAND_INVALIDATE_PAINT);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_terminal_view_select(ArgandTree *tree, ArgandNodeId node, const ArgandTerminalRange *range)
{
    View *view;
    size_t count;
    ArgandResult result = found(tree, node, true, &view);
    if (result == ARGAND_RESULT_OK && range) {
        result = argand_terminal_text(view->terminal, range, NULL, 0, &count);
        if (result == ARGAND_RESULT_OK && range->last_line >= view->terminal->top + view->terminal->size.rows) result = ARGAND_RESULT_OUT_OF_RANGE;
    }
    if (result != ARGAND_RESULT_OK) return result;
    view->selected = range && !nothing(range);
    if (view->selected) {
        view->selection = view->anchor = *range;
        view->presses = 1;
        remember(view);
    }
    argand_tree_dirty_stock(tree, node.slot, ARGAND_INVALIDATE_PAINT);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_terminal_view_event_decode(ArgandEventIntentView intent, ArgandTerminalViewEvent *out)
{
    if (!out || intent.intent.kind != ARGAND_INTENT_TERMINAL || intent.payload_kind != ARGAND_INTENT_FIELDS || !intent.fields || intent.field_count != 3)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    for (unsigned i = 0; i < 3; ++i)
        if (intent.fields[i].id != i + 1 || intent.fields[i].value.kind != ARGAND_VALUE_U64) return ARGAND_RESULT_INVALID_ARGUMENT;
    const uint64_t kind = intent.fields[0].value.as.u64;
    if (kind > ARGAND_TERMINAL_VIEW_SELECTED) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = (ArgandTerminalViewEvent){(ArgandTerminalViewEventKind)kind, intent.fields[1].value.as.u64, intent.fields[2].value.as.u64};
    return ARGAND_RESULT_OK;
}
