/* What the program's bytes do to a terminal. The reader goes by single bytes, so that it does not matter where they are
 * cut. A byte counts as read once everything it asks for is done: without memory for that the same byte comes again,
 * so what a byte does in several steps notes how far it came, in the parameters of its sequence. */
#include "terminal_internal.h"

#include "grapheme_internal.h"

#include <argand/json.h>
#include <argand/text.h>

#include <stdarg.h>
#include <stdio.h>

enum { BELL = 0x07, CANCEL = 0x18, SUBSTITUTE = 0x1a, ESCAPE = 0x1b, KEYBOARD_FLAGS = 11, PARAMETER_MOST = 65535 };

static TermLine *row_at(ArgandTerminal *t, uint32_t row) { return &t->screen->rows[row]; }

/* ---------------------------------------------------------------- cells */

/* No glyph crosses the left edge of a column from here on. */
static void cut(TermLine *line, uint32_t column)
{
    if (!column || column >= line->held || line->cells[column].glyph != TERM_TAIL) return;
    line->cells[column].glyph = line->cells[column - 1].glyph = TERM_EMPTY;
}

/* The number of the style the next glyph gets, and of the one that empty cells get: only the ground stays. */
static ArgandResult pen_number(ArgandTerminal *t, uint32_t *out)
{
    const TermStyle pen = t->screen->cursor.pen;
    if (memcmp(&pen, &t->pen_style, sizeof pen)) {
        const ArgandResult result = argand_term_style(t, &pen, &t->pen_number);
        if (result != ARGAND_RESULT_OK) return result;
        t->pen_style = pen;
    }
    *out = t->pen_number;
    return ARGAND_RESULT_OK;
}

static ArgandResult ground_number(ArgandTerminal *t, uint32_t *out)
{
    const TermStyle ground = {.background = t->screen->cursor.pen.background};
    if (memcmp(&ground, &t->ground_style, sizeof ground)) {
        const ArgandResult result = argand_term_style(t, &ground, &t->ground_number);
        if (result != ARGAND_RESULT_OK) return result;
        t->ground_style = ground;
    }
    *out = t->ground_number;
    return ARGAND_RESULT_OK;
}

static void fill(ArgandTerminal *t, TermLine *line, uint32_t first, uint32_t end, uint32_t ground)
{
    for (uint32_t i = first; i < end; ++i) line->cells[i] = (TermCell){TERM_EMPTY, ground};
    if (end == line->held) line->wraps = false;
    argand_term_touch(t, line);
}

static ArgandResult erase(ArgandTerminal *t, uint32_t row, uint32_t first, uint32_t end)
{
    uint32_t ground;
    const ArgandResult result = ground_number(t, &ground);
    if (result != ARGAND_RESULT_OK) return result;
    TermLine *line = row_at(t, row);
    if (end > t->size.columns) end = t->size.columns;
    cut(line, first);
    cut(line, end);
    fill(t, line, first, end, ground);
    return ARGAND_RESULT_OK;
}

static ArgandResult erase_rows(ArgandTerminal *t, uint32_t first, uint32_t end)
{
    ArgandResult result = ARGAND_RESULT_OK;
    for (uint32_t i = first; i < end && result == ARGAND_RESULT_OK; ++i) result = erase(t, i, 0, t->size.columns);
    return result;
}

/* The cells from the cursor to the end of its line move by a count, and empty ones come in. */
static ArgandResult shift(ArgandTerminal *t, uint32_t count, bool right)
{
    uint32_t ground;
    const ArgandResult result = ground_number(t, &ground);
    if (result != ARGAND_RESULT_OK) return result;
    TermCursor *cursor = &t->screen->cursor;
    TermLine *line = row_at(t, cursor->row);
    const uint32_t from = cursor->column, left = t->size.columns - from;
    if (count > left) count = left;
    TermCell *cells = line->cells + from;
    cut(line, from);
    cut(line, right ? t->size.columns - count : from + count);
    if (right) memmove(cells + count, cells, (left - count) * sizeof *cells);
    else memmove(cells, cells + count, (left - count) * sizeof *cells);
    line->wraps = false;
    fill(t, line, right ? from : t->size.columns - count, right ? from + count : t->size.columns, ground);
    return ARGAND_RESULT_OK;
}

/* ---------------------------------------------------------------- lines */

/* The lines between two rows move up by one. What leaves the top of the main screen is kept if it scrolled out. */
static ArgandResult lines_up(ArgandTerminal *t, uint32_t first, uint32_t last, bool keep)
{
    uint32_t ground;
    ArgandResult result = ground_number(t, &ground);
    TermLine *rows = t->screen->rows;
    keep = keep && !first && t->screen == &t->main;
    if (result == ARGAND_RESULT_OK && keep) result = argand_term_keep(t, &rows[0]);
    if (result != ARGAND_RESULT_OK) return result;
    TermLine gone = rows[first];
    memmove(&rows[first], &rows[first + 1], (last - first) * sizeof *rows);
    gone.wraps = false;
    rows[last] = gone;
    fill(t, &rows[last], 0, t->size.columns, ground);
    /* With a line kept above, the others have the numbers they had, and those below the region have not. */
    if (keep) argand_term_touch_rows(t, last, t->size.rows);
    else argand_term_touch_rows(t, first, last + 1);
    return ARGAND_RESULT_OK;
}

static ArgandResult lines_down(ArgandTerminal *t, uint32_t first, uint32_t last)
{
    uint32_t ground;
    const ArgandResult result = ground_number(t, &ground);
    if (result != ARGAND_RESULT_OK) return result;
    TermLine *rows = t->screen->rows;
    const TermLine gone = rows[last];
    memmove(&rows[first + 1], &rows[first], (last - first) * sizeof *rows);
    rows[first] = gone;
    fill(t, &rows[first], 0, t->size.columns, ground);
    argand_term_touch_rows(t, first, last + 1);
    return ARGAND_RESULT_OK;
}

/* A count of lines, noted as it goes down, so that a second try goes on. */
static ArgandResult many_lines(ArgandTerminal *t, uint32_t *count, uint32_t first, uint32_t last, bool up, bool keep)
{
    if (*count > last - first + 1 && !keep) *count = last - first + 1;
    if (*count > t->size.rows) *count = t->size.rows;
    while (*count) {
        const ArgandResult result = up ? lines_up(t, first, last, keep) : lines_down(t, first, last);
        if (result != ARGAND_RESULT_OK) return result;
        --*count;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult down(ArgandTerminal *t)
{
    TermCursor *cursor = &t->screen->cursor;
    if (cursor->row == t->screen->bottom) {
        const ArgandResult result = lines_up(t, t->screen->top, t->screen->bottom, true);
        if (result != ARGAND_RESULT_OK) return result;
    } else if (cursor->row + 1 < t->size.rows) ++cursor->row;
    cursor->full = false;
    return ARGAND_RESULT_OK;
}

static ArgandResult up(ArgandTerminal *t)
{
    TermCursor *cursor = &t->screen->cursor;
    if (cursor->row == t->screen->top) {
        const ArgandResult result = lines_down(t, t->screen->top, t->screen->bottom);
        if (result != ARGAND_RESULT_OK) return result;
    } else if (cursor->row) --cursor->row;
    cursor->full = false;
    return ARGAND_RESULT_OK;
}

/* ---------------------------------------------------------------- glyphs */

/* DEC Special Graphics from 0x5f to 0x7e. */
static uint32_t drawing(uint32_t scalar)
{
    static const uint16_t set[32] = {
        0x00a0, 0x25c6, 0x2592, 0x2409, 0x240c, 0x240d, 0x240a, 0x00b0, 0x00b1, 0x2424, 0x240b, 0x2518, 0x2510, 0x250c, 0x2514, 0x253c,
        0x23ba, 0x23bb, 0x2500, 0x23bc, 0x23bd, 0x251c, 0x2524, 0x2534, 0x252c, 0x2502, 0x2264, 0x2265, 0x03c0, 0x2260, 0x00a3, 0x00b7
    };
    return scalar >= 0x5f && scalar <= 0x7e ? set[scalar - 0x5f] : scalar;
}

/* A vowel or a last consonant of a Korean syllable that is written in parts. */
static bool syllable_part(uint32_t scalar)
{
    return (scalar >= 0x1160 && scalar <= 0x11ff) || (scalar >= 0xd7b0 && scalar <= 0xd7fb);
}

/* A scalar that belongs to the glyph before the cursor goes there. */
static ArgandResult join(ArgandTerminal *t, ArgandByteView scalar, bool *joined)
{
    TermCursor *cursor = &t->screen->cursor;
    TermLine *line = row_at(t, cursor->row);
    *joined = false;
    if (!cursor->column && !cursor->full) return ARGAND_RESULT_OK;
    uint32_t column = cursor->full ? cursor->column : cursor->column - 1;
    const bool wide = line->cells[column].glyph == TERM_TAIL;
    column -= wide;
    const uint32_t before = line->cells[column].glyph;
    TermCluster cluster = {0};
    if (before & TERM_CLUSTER) cluster = *argand_term_cluster_at(t, before);
    else cluster.count = argand_term_encode(before && before != TERM_SPACER ? before : ' ', cluster.bytes);
    if (argand_grapheme_separates((ArgandByteView){cluster.bytes, cluster.count}, scalar)) return ARGAND_RESULT_OK;
    *joined = true;
    if (cluster.count + scalar.count > TERM_CLUSTER_BYTES) return ARGAND_RESULT_OK;
    memcpy(cluster.bytes + cluster.count, scalar.data, scalar.count);
    cluster.count += (uint32_t)scalar.count;
    uint32_t number;
    const ArgandResult result = argand_term_cluster(t, &cluster, &number);
    if (result != ARGAND_RESULT_OK) return result;
    line->cells[column].glyph = number;
    argand_term_touch(t, line);
    /* A sign that asks for the wide form of the one before it, where the program counts whole clusters. */
    ArgandGlyphMetrics metrics;
    if (!t->modes.clusters || wide || cursor->full || !t->joins || cursor->column >= t->size.columns ||
        argand_glyph_measure((ArgandByteView){cluster.bytes, cluster.count}, t->widths, &metrics) != ARGAND_RESULT_OK || metrics.columns != 2)
        return ARGAND_RESULT_OK;
    cut(line, cursor->column + 1);
    line->cells[cursor->column] = (TermCell){TERM_TAIL, line->cells[column].style};
    if (cursor->column + 1 == t->size.columns) {
        cursor->full = true;
        line->wraps = false;
    } else ++cursor->column;
    return ARGAND_RESULT_OK;
}

static ArgandResult put(ArgandTerminal *t, uint32_t scalar, uint32_t width)
{
    TermScreen *screen = t->screen;
    TermCursor *cursor = &screen->cursor;
    const uint32_t columns = t->size.columns;
    if (width > columns) {
        scalar = 0xfffd;
        width = 1;
    }
    uint32_t style;
    ArgandResult result = pen_number(t, &style);
    if (result != ARGAND_RESULT_OK) return result;
    if (t->modes.wrap && (cursor->full || cursor->column + width > columns)) {
        TermLine *line = &screen->rows[cursor->row];
        if (!cursor->full) {
            cut(line, cursor->column);
            line->cells[cursor->column] = (TermCell){.glyph = TERM_SPACER};
        }
        line->wraps = true;
        argand_term_touch(t, line);
        result = down(t);
        if (result != ARGAND_RESULT_OK) return result;
        cursor->column = 0;
    } else if (cursor->column + width > columns) cursor->column = columns - width;
    if (t->modes.insert) {
        result = shift(t, width, true);
        if (result != ARGAND_RESULT_OK) return result;
    }
    TermLine *line = &screen->rows[cursor->row];
    cut(line, cursor->column);
    cut(line, cursor->column + width);
    line->cells[cursor->column] = (TermCell){scalar, style};
    if (width == 2) line->cells[cursor->column + 1] = (TermCell){TERM_TAIL, style};
    argand_term_touch(t, line);
    cursor->full = cursor->column + width == columns;
    cursor->column = cursor->full ? columns - 1 : cursor->column + width;
    if (cursor->full) line->wraps = false;
    cursor->once = 0;
    t->joins = true;
    return ARGAND_RESULT_OK;
}

static ArgandResult print(ArgandTerminal *t, uint32_t scalar)
{
    const uint32_t given = scalar;
    uint32_t width = 1;
    if (scalar < 0x80) {
        const TermCursor *cursor = &t->screen->cursor;
        const uint8_t set = cursor->sets[cursor->once ? cursor->once - 1 : cursor->left];
        if (set == TERM_DRAWING) scalar = drawing(scalar);
        else if (set == TERM_POUNDS && scalar == '#') scalar = 0xa3;
    } else {
        char bytes[4];
        const ArgandByteView view = {bytes, argand_term_encode(scalar, bytes)};
        ArgandGlyphMetrics metrics;
        const ArgandResult result = argand_glyph_measure(view, t->widths, &metrics);
        if (result != ARGAND_RESULT_OK) return result;
        if (metrics.presentation == ARGAND_GLYPH_PRESENTATION_REPLACEMENT || metrics.presentation == ARGAND_GLYPH_LINE_BREAK) return ARGAND_RESULT_OK;
        const bool alone = metrics.columns && metrics.presentation != ARGAND_GLYPH_PRESENTATION_ISOLATED_MARK;
        if (!alone || syllable_part(scalar) || (t->modes.clusters && t->joins)) {
            bool joined;
            const ArgandResult joining = join(t, view, &joined);
            if (joining != ARGAND_RESULT_OK || joined || !alone) return joining;
        }
        width = metrics.columns;
    }
    const ArgandResult result = put(t, scalar, width);
    if (result == ARGAND_RESULT_OK) t->last = given;
    return result;
}

/* ---------------------------------------------------------------- the cursor */

static void place(ArgandTerminal *t, uint32_t row, uint32_t column)
{
    TermCursor *cursor = &t->screen->cursor;
    cursor->row = row < t->size.rows ? row : t->size.rows - 1;
    cursor->column = column < t->size.columns ? column : t->size.columns - 1;
    cursor->full = false;
}

/* To a row and a column as a program counts them, from one and, if it asked for that, from the region on. */
static void go(ArgandTerminal *t, uint32_t row, uint32_t column)
{
    const TermScreen *screen = t->screen;
    row = row ? row - 1 : 0;
    if (screen->cursor.origin) {
        row += screen->top;
        if (row > screen->bottom) row = screen->bottom;
    }
    place(t, row, column ? column - 1 : 0);
}

static void vertical(ArgandTerminal *t, uint32_t count, bool upward)
{
    const TermScreen *screen = t->screen;
    const uint32_t row = screen->cursor.row;
    if (upward) {
        const uint32_t end = row >= screen->top ? screen->top : 0;
        place(t, row - end > count ? row - count : end, screen->cursor.column);
    } else {
        const uint32_t end = row <= screen->bottom ? screen->bottom : t->size.rows - 1;
        place(t, end - row > count ? row + count : end, screen->cursor.column);
    }
}

static void tab(ArgandTerminal *t, uint32_t count, bool back)
{
    uint32_t column = t->screen->cursor.column;
    if (back)
        for (; count && column; --count) do --column; while (column && !t->tabs[column]);
    else
        for (; count && column + 1 < t->size.columns; --count) do ++column; while (column + 1 < t->size.columns && !t->tabs[column]);
    if (column != t->screen->cursor.column) place(t, t->screen->cursor.row, column);
}

static void restore(ArgandTerminal *t)
{
    t->screen->cursor = t->screen->saved;
}

/* ---------------------------------------------------------------- answers */

#if defined(__GNUC__) || defined(__clang__)
__attribute__((format(printf, 2, 3)))
#endif
static ArgandResult answer(ArgandTerminal *t, const char *format, ...)
{
    char text[256];
    va_list list;
    va_start(list, format);
    const int count = vsnprintf(text, sizeof text, format, list);
    va_end(list);
    return count > 0 && (size_t)count < sizeof text ? argand_term_send(t, (ArgandByteView){text, (size_t)count}, true) : ARGAND_RESULT_OK;
}

/* ---------------------------------------------------------------- modes */

static ArgandResult to_other(ArgandTerminal *t, bool clear)
{
    if (t->screen == &t->other) return ARGAND_RESULT_OK;
    t->other.cursor = t->main.cursor;
    t->screen = &t->other;
    const ArgandResult result = clear ? erase_rows(t, 0, t->size.rows) : ARGAND_RESULT_OK;
    if (result != ARGAND_RESULT_OK) t->screen = &t->main;
    else argand_term_touch_rows(t, 0, t->size.rows);
    return result;
}

static void to_main(ArgandTerminal *t, bool same_cursor)
{
    if (t->screen == &t->main) return;
    if (same_cursor) t->main.cursor = t->other.cursor;
    t->screen = &t->main;
    argand_term_touch_rows(t, 0, t->size.rows);
}

static bool *plain_mode(ArgandTerminal *t, bool own, uint32_t mode)
{
    if (!own) return mode == 4 ? &t->modes.insert : mode == 20 ? &t->modes.new_line : NULL;
    switch (mode) {
        case 1: return &t->modes.application_keys;
        case 5: return &t->modes.reverse;
        case 7: return &t->modes.wrap;
        case 12: return &t->modes.blinks;
        case 25: return &t->modes.visible;
        case 66: return &t->modes.application_pad;
        case 1004: return &t->modes.focus;
        case 1006: return &t->modes.sgr_mouse;
        case 1007: return &t->modes.wheel_keys;
        case 2004: return &t->modes.paste;
        case 2026: return &t->modes.updating;
        case 2027: return &t->modes.clusters;
        default: return NULL;
    }
}

static uint8_t mouse_mode(uint32_t mode)
{
    switch (mode) {
        case 9: return ARGAND_TERMINAL_MOUSE_PRESSES;
        case 1000: return ARGAND_TERMINAL_MOUSE_BUTTONS;
        case 1002: return ARGAND_TERMINAL_MOUSE_DRAGS;
        case 1003: return ARGAND_TERMINAL_MOUSE_MOVES;
        default: return 0;
    }
}

static ArgandResult set_mode(ArgandTerminal *t, bool own, uint32_t mode, bool on)
{
    bool *plain = plain_mode(t, own, mode);
    if (plain) {
        if (own && mode == 5 && *plain != on) t->recolored = true;
        for (TermUser *user = own && mode == 2026 && on && !*plain ? t->users : NULL; user; user = user->next) user->begin(user);
        *plain = on;
        return ARGAND_RESULT_OK;
    }
    if (!own) return ARGAND_RESULT_OK;
    if (mouse_mode(mode)) {
        if (on) t->modes.mouse = mouse_mode(mode);
        else if (t->modes.mouse == mouse_mode(mode)) t->modes.mouse = 0;
        t->reported_any = false;
        return ARGAND_RESULT_OK;
    }
    ArgandResult result = ARGAND_RESULT_OK;
    switch (mode) {
        case 6:
            t->screen->cursor.origin = on;
            go(t, 1, 1);
            break;
        case 47:
            if (on) return to_other(t, false);
            to_main(t, true);
            break;
        case 1047:
            if (on) return to_other(t, false);
            if (t->screen == &t->other) result = erase_rows(t, 0, t->size.rows);
            if (result == ARGAND_RESULT_OK) to_main(t, true);
            break;
        case 1048:
            if (on) t->screen->saved = t->screen->cursor;
            else restore(t);
            break;
        case 1049:
            if (on) {
                if (t->screen == &t->main) t->main.saved = t->main.cursor;
                return to_other(t, true);
            }
            if (t->screen == &t->other) {
                to_main(t, false);
                restore(t);
            }
            break;
        default: break;
    }
    return result;
}

static ArgandResult say_mode(ArgandTerminal *t, bool own, uint32_t mode)
{
    const bool *plain = plain_mode(t, own, mode);
    int state = plain ? 2 - *plain : 0;
    if (own && mouse_mode(mode)) state = 2 - (t->modes.mouse == mouse_mode(mode));
    if (own && mode == 6) state = 2 - t->screen->cursor.origin;
    if (own && (mode == 47 || mode == 1047 || mode == 1049)) state = 2 - (t->screen == &t->other);
    return answer(t, "\033[%s%u;%d$y", own ? "?" : "", mode, state);
}

static void soften(ArgandTerminal *t)
{
    TermScreen *screen = t->screen;
    t->modes.insert = t->modes.application_keys = t->modes.application_pad = false;
    t->modes.wrap = t->modes.visible = true;
    screen->top = 0;
    screen->bottom = t->size.rows - 1;
    screen->cursor.origin = false;
    screen->cursor.pen = (TermStyle){0};
    memset(screen->cursor.sets, 0, sizeof screen->cursor.sets);
    screen->cursor.left = screen->cursor.once = 0;
    screen->saved = (TermCursor){0};
    screen->keyboards = 0;
    screen->keyboard[0] = 0;
}

/* ---------------------------------------------------------------- sequences with parameters */

static uint32_t parameter(const TermReader *r, uint32_t index)
{
    return index < r->count && r->given[index] ? r->parameters[index] : 0;
}

/* A count, at least one. */
static uint32_t *amount(TermReader *r)
{
    if (!r->given[0] || !r->parameters[0]) {
        r->parameters[0] = 1;
        r->given[0] = true;
    }
    return &r->parameters[0];
}

/* The colour that 38, 48 or 58 introduce, and how many parameters it takes; none for one that is not understood. */
static uint32_t extended_color(const TermReader *r, uint32_t at, uint32_t end, uint32_t *taken)
{
    const uint32_t kind = parameter(r, at + 1);
    const bool joined = at + 1 < r->count && r->part[at + 1];
    const uint32_t last = joined ? end : r->count;
    if (kind == 5) {
        *taken = joined ? end - at : 3;
        const uint32_t index = parameter(r, at + 2);
        return at + 2 < last && index < 256 ? TERM_INDEXED | index : 0;
    }
    if (kind != 2) {
        *taken = joined ? end - at : 1;
        return 0;
    }
    /* Written with colons there may be a colour space in front. */
    const uint32_t first = at + 2 + (joined && end - at >= 6);
    *taken = joined ? end - at : 5;
    if (first + 2 >= last) return 0;
    const uint32_t red = parameter(r, first), green = parameter(r, first + 1), blue = parameter(r, first + 2);
    return red > 255 || green > 255 || blue > 255 ? 0 : TERM_DIRECT | red << 16 | green << 8 | blue;
}

static void paint_pen(ArgandTerminal *t, const TermReader *r)
{
    TermStyle *pen = &t->screen->cursor.pen;
    for (uint32_t i = 0; i < r->count;) {
        const uint32_t code = parameter(r, i);
        uint32_t end = i + 1, taken = 1;
        while (end < r->count && r->part[end]) ++end;
        if (code == 38 || code == 48 || code == 58) {
            const uint32_t color = extended_color(r, i, end, &taken);
            if (color && code != 58) *(code == 38 ? &pen->foreground : &pen->background) = color;
            i += taken;
            continue;
        }
        if (end > i + 1) {
            if (code == 4) pen->marks = parameter(r, i + 1) ? pen->marks | TERM_UNDERLINE : pen->marks & ~(uint32_t)TERM_UNDERLINE;
            i = end;
            continue;
        }
        ++i;
        switch (code) {
            case 0: *pen = (TermStyle){.link = pen->link}; break;
            case 1: pen->marks |= TERM_BOLD; break;
            case 2: pen->marks |= TERM_FAINT; break;
            case 3: pen->marks |= TERM_ITALIC; break;
            case 4: case 21: pen->marks |= TERM_UNDERLINE; break;
            case 5: case 6: pen->marks |= TERM_BLINK; break;
            case 7: pen->marks |= TERM_INVERSE; break;
            case 8: pen->marks |= TERM_HIDDEN; break;
            case 9: pen->marks |= TERM_STRIKE; break;
            case 22: pen->marks &= ~(uint32_t)(TERM_BOLD | TERM_FAINT); break;
            case 23: pen->marks &= ~(uint32_t)TERM_ITALIC; break;
            case 24: pen->marks &= ~(uint32_t)TERM_UNDERLINE; break;
            case 25: pen->marks &= ~(uint32_t)TERM_BLINK; break;
            case 27: pen->marks &= ~(uint32_t)TERM_INVERSE; break;
            case 28: pen->marks &= ~(uint32_t)TERM_HIDDEN; break;
            case 29: pen->marks &= ~(uint32_t)TERM_STRIKE; break;
            case 39: pen->foreground = 0; break;
            case 49: pen->background = 0; break;
            default:
                if (code >= 30 && code <= 37) pen->foreground = TERM_INDEXED | (code - 30);
                else if (code >= 40 && code <= 47) pen->background = TERM_INDEXED | (code - 40);
                else if (code >= 90 && code <= 97) pen->foreground = TERM_INDEXED | (code - 82);
                else if (code >= 100 && code <= 107) pen->background = TERM_INDEXED | (code - 92);
        }
    }
}

static ArgandResult keyboard(ArgandTerminal *t, const TermReader *r)
{
    TermScreen *screen = t->screen;
    uint8_t *flags = &screen->keyboard[screen->keyboards];
    const uint8_t given = (uint8_t)(parameter(r, 0) & KEYBOARD_FLAGS);
    switch (r->prefix) {
        case '?': return answer(t, "\033[?%uu", *flags);
        case '=': {
            const uint32_t way = parameter(r, 1);
            *flags = way == 2 ? *flags | given : way == 3 ? *flags & (uint8_t)~given : given;
            break;
        }
        case '>':
            if (screen->keyboards + 1 == TERM_KEYBOARDS) memmove(screen->keyboard, screen->keyboard + 1, TERM_KEYBOARDS - 1);
            else ++screen->keyboards;
            screen->keyboard[screen->keyboards] = given;
            break;
        default: {
            const uint32_t count = r->given[0] && r->parameters[0] ? r->parameters[0] : 1;
            if (count > screen->keyboards) screen->keyboard[0] = 0;
            screen->keyboards = count > screen->keyboards ? 0 : (uint8_t)(screen->keyboards - count);
        }
    }
    return ARGAND_RESULT_OK;
}

/* Sequences with one of < = > ? in front, or with a sign before the last letter. */
static ArgandResult rare_control(ArgandTerminal *t, TermReader *r, char final)
{
    const bool own = r->prefix == '?';
    if (r->many) return ARGAND_RESULT_OK;
    if (r->more == '$' && final == 'p' && (own || !r->prefix)) return say_mode(t, own, parameter(r, 0));
    if (r->more == '!' && final == 'p' && !r->prefix) soften(t);
    if (r->more == ' ' && final == 'q' && !r->prefix) {
        const uint32_t shape = parameter(r, 0);
        if (shape > 6) return ARGAND_RESULT_OK;
        t->shape = shape < 3 ? ARGAND_TERMINAL_CURSOR_BLOCK : shape < 5 ? ARGAND_TERMINAL_CURSOR_UNDERLINE : ARGAND_TERMINAL_CURSOR_BAR;
        t->modes.blinks = !shape || shape & 1;
    }
    if (r->more || !r->prefix) return ARGAND_RESULT_OK;
    if (final == 'u') return keyboard(t, r);
    if (own && (final == 'h' || final == 'l')) {
        /* A mode that was set is not set twice: a second try begins behind it. */
        for (uint32_t i = 0; i < r->count; ++i) {
            const ArgandResult result = r->given[i] ? set_mode(t, true, r->parameters[i], final == 'h') : ARGAND_RESULT_OK;
            if (result != ARGAND_RESULT_OK) return result;
            r->given[i] = false;
        }
        return ARGAND_RESULT_OK;
    }
    if (own && (final == 'J' || final == 'K')) return ARGAND_RESULT_OK;
    if (own && final == 'n' && parameter(r, 0) == 6) return answer(t, "\033[?%u;%u;1R", t->screen->cursor.row + 1, t->screen->cursor.column + 1);
    /* An xterm that is new enough for mouse reports of any column is what programs look for in the second number. */
    if (r->prefix == '>' && final == 'c' && !parameter(r, 0)) return answer(t, "\033[>1;400;0c");
    if (r->prefix == '=' && final == 'c' && !parameter(r, 0)) return answer(t, "\033P!|41524744\033\\");
    if (r->prefix == '>' && final == 'q' && !parameter(r, 0)) return answer(t, "\033P>|argand\033\\");
    if (r->prefix == '>' && final == 'm' && (!r->given[0] || r->parameters[0] == 4)) t->modes.other_keys = (uint8_t)(parameter(r, 1) <= 2 ? parameter(r, 1) : 0);
    if (r->prefix == '>' && final == 'n' && parameter(r, 0) == 4) t->modes.other_keys = 0;
    if (own && final == 'm' && parameter(r, 0) == 4) return answer(t, "\033[>4;%um", t->modes.other_keys);
    return ARGAND_RESULT_OK;
}

static ArgandResult erase_screen(ArgandTerminal *t, uint32_t which)
{
    const TermCursor *cursor = &t->screen->cursor;
    ArgandResult result = ARGAND_RESULT_OK;
    switch (which) {
        case 0:
            result = erase(t, cursor->row, cursor->column, t->size.columns);
            return result == ARGAND_RESULT_OK ? erase_rows(t, cursor->row + 1, t->size.rows) : result;
        case 1:
            result = erase(t, cursor->row, 0, cursor->column + 1);
            return result == ARGAND_RESULT_OK ? erase_rows(t, 0, cursor->row) : result;
        case 2: return erase_rows(t, 0, t->size.rows);
        case 3: argand_term_forget(t); return ARGAND_RESULT_OK;
        default: return ARGAND_RESULT_OK;
    }
}

static ArgandResult control(ArgandTerminal *t, char final)
{
    TermReader *r = &t->reader;
    if (r->prefix || r->more) return rare_control(t, r, final);
    TermScreen *screen = t->screen;
    TermCursor *cursor = &screen->cursor;
    const uint32_t row = cursor->row, column = cursor->column;
    const bool inside = row >= screen->top && row <= screen->bottom;
    switch (final) {
        case 'A': vertical(t, *amount(r), true); break;
        case 'B': case 'e': vertical(t, *amount(r), false); break;
        case 'C': case 'a': place(t, row, column + *amount(r)); break;
        case 'D': place(t, row, column > *amount(r) ? column - *amount(r) : 0); break;
        case 'E': vertical(t, *amount(r), false); cursor->column = 0; break;
        case 'F': vertical(t, *amount(r), true); cursor->column = 0; break;
        case 'G': case '`': place(t, row, *amount(r) - 1); break;
        case 'H': case 'f': go(t, parameter(r, 0), parameter(r, 1)); break;
        case 'd': go(t, parameter(r, 0), column + 1); break;
        case 'I': tab(t, *amount(r), false); break;
        case 'Z': tab(t, *amount(r), true); break;
        case 'J': return erase_screen(t, parameter(r, 0));
        case 'K':
            if (parameter(r, 0) == 0) return erase(t, row, column, t->size.columns);
            if (parameter(r, 0) == 1) return erase(t, row, 0, column + 1);
            return parameter(r, 0) == 2 ? erase(t, row, 0, t->size.columns) : ARGAND_RESULT_OK;
        case 'X': return erase(t, row, column, column + *amount(r));
        case '@': cursor->full = false; return shift(t, *amount(r), true);
        case 'P': cursor->full = false; return shift(t, *amount(r), false);
        case 'L': case 'M':
            if (!inside) break;
            place(t, row, 0);
            return many_lines(t, amount(r), row, screen->bottom, final == 'M', false);
        case 'S': case 'T':
            if (final == 'T' && r->count > 1) break;
            return *amount(r) ? many_lines(t, &r->parameters[0], screen->top, screen->bottom, final == 'S', final == 'S') : ARGAND_RESULT_OK;
        case 'b':
            if (*amount(r) > t->size.columns * t->size.rows) r->parameters[0] = t->size.columns * t->size.rows;
            for (; t->last && r->parameters[0]; --r->parameters[0]) {
                const ArgandResult result = print(t, t->last);
                if (result != ARGAND_RESULT_OK) return result;
            }
            r->parameters[0] = 1;
            break;
        case 'c': return parameter(r, 0) ? ARGAND_RESULT_OK : answer(t, "\033[?62;22;52c");
        case 'g':
            if (!parameter(r, 0)) t->tabs[column] = 0;
            else if (parameter(r, 0) == 3) memset(t->tabs, 0, t->size.columns);
            break;
        case 'h': case 'l':
            for (uint32_t i = 0; i < r->count; ++i) (void)set_mode(t, false, parameter(r, i), final == 'h');
            break;
        case 'm': paint_pen(t, r); break;
        case 'n':
            if (parameter(r, 0) == 5) return answer(t, "\033[0n");
            if (parameter(r, 0) == 6) return answer(t, "\033[%u;%uR", row + 1 - (cursor->origin ? screen->top : 0), column + 1);
            break;
        case 'r': {
            const uint32_t first = parameter(r, 0) ? parameter(r, 0) - 1 : 0;
            const uint32_t last = parameter(r, 1) && parameter(r, 1) <= t->size.rows ? parameter(r, 1) - 1 : t->size.rows - 1;
            if (first >= last) break;
            screen->top = first;
            screen->bottom = last;
            go(t, 1, 1);
            break;
        }
        case 's': if (!r->given[0]) screen->saved = *cursor; break;
        case 'u': if (!r->given[0]) restore(t); break;
        case 't':
            if (parameter(r, 0) == 18) return answer(t, "\033[8;%u;%ut", t->size.rows, t->size.columns);
            break;
        default: break;
    }
    return ARGAND_RESULT_OK;
}

/* ---------------------------------------------------------------- strings */

static bool starts(ArgandByteView text, const char *with)
{
    return text.count >= strlen(with) && !memcmp(text.data, with, strlen(with));
}

static ArgandByteView field(ArgandByteView *rest)
{
    size_t end = 0;
    while (end < rest->count && rest->data[end] != ';') ++end;
    const ArgandByteView out = {rest->data, end};
    const size_t taken = end < rest->count ? end + 1 : end;
    *rest = (ArgandByteView){rest->data + taken, rest->count - taken};
    return out;
}

static bool number_in(ArgandByteView text, uint32_t *out)
{
    uint32_t value = 0;
    if (!text.count || text.count > 6) return false;
    for (size_t i = 0; i < text.count; ++i) {
        if (text.data[i] < '0' || text.data[i] > '9') return false;
        value = value * 10 + (uint32_t)(text.data[i] - '0');
    }
    *out = value;
    return true;
}

static bool hex_in(const char *text, size_t count, uint32_t *out)
{
    uint32_t value = 0;
    if (!count || count > 4) return false;
    for (size_t i = 0; i < count; ++i) {
        const char c = text[i], low = (char)(c | 32);
        if ((c < '0' || c > '9') && (low < 'a' || low > 'f')) return false;
        value = value * 16 + (uint32_t)(c <= '9' ? c - '0' : low - 'a' + 10);
    }
    *out = value;
    return true;
}

/* rgb:h/h/h with one to four digits each, or #rgb with as many. */
static bool color_in(ArgandByteView text, ArgandRgba *out)
{
    uint8_t channel[3];
    const bool sharp = text.count && text.data[0] == '#';
    if (!sharp && !starts(text, "rgb:")) return false;
    size_t at = sharp ? 1 : 4;
    const size_t each = sharp ? (text.count - 1) / 3 : 0;
    if (sharp && (!each || (text.count - 1) % 3)) return false;
    for (int i = 0; i < 3; ++i) {
        size_t end = at + each;
        if (!sharp) for (end = at; end < text.count && text.data[end] != '/';) ++end;
        uint32_t value;
        if (!hex_in(text.data + at, end - at, &value) || (!sharp && (i < 2) != (end < text.count))) return false;
        const uint32_t digits = (uint32_t)(end - at), most = (UINT32_C(1) << 4 * digits) - 1;
        channel[i] = (uint8_t)(sharp && digits > 1 ? value >> (4 * digits - 8) : (value * 255 + most / 2) / most);
        at = end + !sharp;
    }
    *out = (ArgandRgba){channel[0], channel[1], channel[2], 255};
    return true;
}

static ArgandResult keep_text(ArgandTerminal *t, char **held, size_t *count, ArgandByteView text)
{
    if (argand_utf8_validate(text, NULL) != ARGAND_RESULT_OK) return ARGAND_RESULT_OK;
    char *copy = argand_heap_strndup(&t->allocator, text.data, text.count);
    if (!copy) return ARGAND_RESULT_ALLOCATION_FAILED;
    argand_heap_free(&t->allocator, *held);
    *held = copy;
    *count = text.count;
    return ARGAND_RESULT_OK;
}

/* A colour that is asked for or given: `name` is what an answer begins with. */
static ArgandResult color_string(ArgandTerminal *t, ArgandByteView text, ArgandRgba *color, ArgandRgba now, const char *name, const char *end)
{
    if (text.count == 1 && text.data[0] == '?')
        return now.alpha ? answer(t, "\033]%s;rgb:%02x%02x/%02x%02x/%02x%02x%s", name, now.red, now.red, now.green, now.green, now.blue, now.blue, end)
                         : ARGAND_RESULT_OK;
    if (color_in(text, color)) t->recolored = true;
    return ARGAND_RESULT_OK;
}

static ArgandResult palette_string(ArgandTerminal *t, ArgandByteView rest, const char *end)
{
    while (rest.count) {
        uint32_t index;
        const bool known = number_in(field(&rest), &index) && index < 256;
        const ArgandByteView color = field(&rest);
        if (!known) continue;
        char name[16];
        (void)snprintf(name, sizeof name, "4;%u", index);
        const ArgandResult result = color_string(t, color, &t->palette[index], t->palette[index], name, end);
        if (result != ARGAND_RESULT_OK) return result;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult own_colors(ArgandTerminal *t, uint32_t which, ArgandByteView rest, const char *end)
{
    for (; which <= 12 && rest.count; ++which) {
        ArgandRgba *color = which == 10 ? &t->foreground : which == 11 ? &t->background : &t->cursor_ink;
        const ArgandRgba now = which == 12 && !color->alpha ? t->foreground : *color;
        char name[16];
        (void)snprintf(name, sizeof name, "%u", which);
        const ArgandResult result = color_string(t, field(&rest), color, now, name, end);
        if (result != ARGAND_RESULT_OK) return result;
    }
    return ARGAND_RESULT_OK;
}

static void colors_back(ArgandTerminal *t, ArgandByteView rest)
{
    if (!rest.count) memcpy(t->palette, t->given_palette, sizeof t->palette);
    while (rest.count) {
        uint32_t index;
        if (number_in(field(&rest), &index) && index < 256) t->palette[index] = t->given_palette[index];
    }
    t->recolored = true;
}

static ArgandResult link_string(ArgandTerminal *t, ArgandByteView rest)
{
    (void)field(&rest);
    uint32_t number = 0;
    if (rest.count && argand_link_valid(rest)) {
        const ArgandResult result = argand_links_number(&t->links, rest, &number);
        if (result != ARGAND_RESULT_OK) return result;
    }
    t->screen->cursor.pen.link = number;
    return ARGAND_RESULT_OK;
}

static ArgandResult copy_string(ArgandTerminal *t, ArgandByteView rest)
{
    (void)field(&rest);
    size_t count;
    if (t->ignore_copies || !rest.count || argand_base64_decode(rest, NULL, 0, &count) != ARGAND_RESULT_OK || !count) return ARGAND_RESULT_OK;
    char *text = argand_heap_alloc(&t->allocator, count);
    if (!text) return ARGAND_RESULT_ALLOCATION_FAILED;
    if (argand_base64_decode(rest, text, count, &count) != ARGAND_RESULT_OK ||
        argand_utf8_validate((ArgandByteView){text, count}, NULL) != ARGAND_RESULT_OK) {
        argand_heap_free(&t->allocator, text);
        return ARGAND_RESULT_OK;
    }
    argand_heap_free(&t->allocator, t->copied);
    t->copied = text;
    t->copied_count = count;
    ++t->copies;
    return ARGAND_RESULT_OK;
}

static ArgandResult command_string(ArgandTerminal *t, ArgandByteView text, const char *end)
{
    uint32_t number;
    if (!number_in(field(&text), &number)) return ARGAND_RESULT_OK;
    switch (number) {
        case 0: case 2: return keep_text(t, &t->title, &t->title_count, text);
        case 4: return palette_string(t, text, end);
        case 7: return keep_text(t, &t->directory, &t->directory_count, text);
        case 8: return link_string(t, text);
        case 10: case 11: case 12: return own_colors(t, number, text, end);
        case 52: return copy_string(t, text);
        case 104: colors_back(t, text); break;
        case 110: t->foreground = t->given_foreground; t->recolored = true; break;
        case 111: t->background = t->given_background; t->recolored = true; break;
        case 112: t->cursor_ink = t->given_cursor; t->recolored = true; break;
        default: break;
    }
    return ARGAND_RESULT_OK;
}

static size_t put_color(char *out, size_t room, uint32_t color, uint32_t base)
{
    int count = 0;
    if (color >= TERM_DIRECT) count = snprintf(out, room, ";%u:2::%u:%u:%u", base + 8, color >> 16 & 255, color >> 8 & 255, color & 255);
    else if (color) count = snprintf(out, room, ";%u:5:%u", base + 8, color & 255);
    return count > 0 ? (size_t)count : 0;
}

/* The settings a program can ask for by name: the pen, the region and the cursor's shape. */
static ArgandResult device_string(ArgandTerminal *t, ArgandByteView text)
{
    if (starts(text, "+q")) return answer(t, "\033P0+r\033\\");
    if (!starts(text, "$q")) return ARGAND_RESULT_OK;
    const ArgandByteView name = {text.data + 2, text.count - 2};
    if (name.count == 1 && name.data[0] == 'r') return answer(t, "\033P1$r%u;%ur\033\\", t->screen->top + 1, t->screen->bottom + 1);
    if (name.count == 2 && !memcmp(name.data, " q", 2)) return answer(t, "\033P1$r%u q\033\\", (unsigned)t->shape * 2 + 2 - t->modes.blinks);
    if (name.count != 1 || name.data[0] != 'm') return answer(t, "\033P0$r\033\\");
    static const struct { uint32_t mark; const char *code; } marks[] = {
        {TERM_BOLD, ";1"}, {TERM_FAINT, ";2"}, {TERM_ITALIC, ";3"}, {TERM_UNDERLINE, ";4"}, {TERM_BLINK, ";5"}, {TERM_INVERSE, ";7"},
        {TERM_HIDDEN, ";8"}, {TERM_STRIKE, ";9"}
    };
    const TermStyle pen = t->screen->cursor.pen;
    char codes[128] = "0";
    size_t count = 1;
    for (size_t i = 0; i < sizeof marks / sizeof marks[0]; ++i)
        if (pen.marks & marks[i].mark) {
            memcpy(codes + count, marks[i].code, 2);
            count += 2;
        }
    count += put_color(codes + count, sizeof codes - count, pen.foreground, 30);
    count += put_color(codes + count, sizeof codes - count, pen.background, 40);
    return answer(t, "\033P1$r%.*sm\033\\", (int)count, codes);
}

static ArgandResult finish_string(ArgandTerminal *t, bool bell)
{
    TermReader *r = &t->reader;
    const ArgandByteView text = {r->string, r->string_count};
    if (r->lost || !r->string_count) return ARGAND_RESULT_OK;
    if (r->kind == ']') return command_string(t, text, bell ? "\a" : "\033\\");
    return r->kind == 'P' ? device_string(t, text) : ARGAND_RESULT_OK;
}

static ArgandResult add_to_string(ArgandTerminal *t, char byte)
{
    TermReader *r = &t->reader;
    if (!r->kind || r->lost) return ARGAND_RESULT_OK;
    const bool copies = r->kind == ']' && starts((ArgandByteView){r->string, r->string_count}, "52;");
    if (r->string_count == (copies ? (size_t)TERM_STRING_LONG : (size_t)TERM_STRING_SHORT)) {
        r->lost = true;
        return ARGAND_RESULT_OK;
    }
    const size_t room = r->string ? argand_heap_size(r->string) : 0;
    if (r->string_count == room) {
        char *string = argand_heap_resize(&t->allocator, r->string, room ? room * 2 : 128);
        if (!string) return ARGAND_RESULT_ALLOCATION_FAILED;
        r->string = string;
    }
    r->string[r->string_count++] = byte;
    return ARGAND_RESULT_OK;
}

/* ---------------------------------------------------------------- single signs */

static ArgandResult single(ArgandTerminal *t, unsigned char byte)
{
    TermCursor *cursor = &t->screen->cursor;
    switch (byte) {
        case BELL: ++t->bells; return ARGAND_RESULT_OK;
        case '\b': if (cursor->column) place(t, cursor->row, cursor->column - 1); break;
        case '\t': tab(t, 1, false); break;
        case '\n': case '\v': case '\f': {
            const ArgandResult result = down(t);
            if (result != ARGAND_RESULT_OK) return result;
            if (t->modes.new_line) cursor->column = 0;
            break;
        }
        case '\r': place(t, cursor->row, 0); break;
        case 0x0e: cursor->left = 1; break;
        case 0x0f: cursor->left = 0; break;
        default: return ARGAND_RESULT_OK;
    }
    t->joins = false;
    return ARGAND_RESULT_OK;
}

static ArgandResult escape(ArgandTerminal *t, char final)
{
    TermCursor *cursor = &t->screen->cursor;
    const TermReader *r = &t->reader;
    if (r->more) {
        if (r->many) return ARGAND_RESULT_OK;
        if (r->more >= '(' && r->more <= '+') cursor->sets[r->more - '('] = final == '0' ? TERM_DRAWING : final == 'A' ? TERM_POUNDS : TERM_ASCII;
        if (r->more != '#' || final != '8') return ARGAND_RESULT_OK;
        t->screen->top = 0;
        t->screen->bottom = t->size.rows - 1;
        place(t, 0, 0);
        for (uint32_t row = 0; row < t->size.rows; ++row) {
            TermLine *line = row_at(t, row);
            for (uint32_t i = 0; i < line->held; ++i) line->cells[i] = (TermCell){'E', 0};
            line->wraps = false;
            argand_term_touch(t, line);
        }
        return ARGAND_RESULT_OK;
    }
    switch (final) {
        case '7': t->screen->saved = *cursor; break;
        case '8': restore(t); break;
        case 'D': return down(t);
        case 'E': {
            const ArgandResult result = down(t);
            if (result == ARGAND_RESULT_OK) cursor->column = 0;
            return result;
        }
        case 'H': t->tabs[cursor->column] = 1; break;
        case 'M': return up(t);
        case 'N': cursor->once = 3; break;
        case 'O': cursor->once = 4; break;
        case 'Z': return answer(t, "\033[?62;22;52c");
        case 'c': argand_term_begin(t); break;
        case 'n': cursor->left = 2; break;
        case 'o': cursor->left = 3; break;
        case '=': t->modes.application_pad = true; break;
        case '>': t->modes.application_pad = false; break;
        default: break;
    }
    return ARGAND_RESULT_OK;
}

/* ---------------------------------------------------------------- the reader */

static void begin(TermReader *r, TermReading state)
{
    r->state = state;
    r->prefix = r->more = 0;
    r->many = false;
    r->count = 1;
    r->parameters[0] = 0;
    r->given[0] = r->part[0] = false;
}

static void begin_string(TermReader *r, char kind)
{
    r->state = TERM_STRING;
    r->kind = kind;
    r->lost = false;
    r->string_count = 0;
}

void argand_term_reader_reset(ArgandTerminal *t)
{
    TermReader *r = &t->reader;
    r->state = TERM_TEXT;
    r->missing = 0;
    r->string_count = 0;
}

/* A byte of a sequence with parameters that is not its last one. */
static void collect(TermReader *r, unsigned char byte)
{
    if (r->state == TERM_CONTROL_LOST) return;
    if (byte >= '0' && byte <= '9' && !r->more) {
        uint32_t *value = &r->parameters[r->count - 1];
        *value = *value * 10 + (uint32_t)(byte - '0');
        if (*value > PARAMETER_MOST) *value = PARAMETER_MOST;
        r->given[r->count - 1] = true;
    } else if ((byte == ';' || byte == ':') && !r->more && r->count < TERM_PARAMETERS) {
        r->parameters[r->count] = 0;
        r->given[r->count] = false;
        r->part[r->count++] = byte == ':';
    } else if (byte >= '<' && byte <= '?' && r->count == 1 && !r->given[0] && !r->prefix && !r->more) r->prefix = (char)byte;
    else if (byte <= '/') {
        r->many = r->more != 0;
        r->more = (char)byte;
    } else r->state = TERM_CONTROL_LOST;
}

static ArgandResult in_text(ArgandTerminal *t, unsigned char byte)
{
    TermReader *r = &t->reader;
    if (r->missing) {
        const bool more = (byte & 0xc0) == 0x80;
        const uint32_t next = r->scalar << 6 | (byte & 63);
        /* The second byte tells already whether the whole can be a character. */
        const uint32_t lowest = r->least >> 6 * (r->missing - 1), highest = UINT32_C(0x10ffff) >> 6 * (r->missing - 1);
        const bool half = r->missing == 1 ? next >= 0xd800 && next <= 0xdfff : r->missing == 2 && r->least == 0x800 ? next >= 0x360 && next <= 0x37f : false;
        if (more && next >= lowest && next <= highest && !half) {
            if (r->missing > 1) {
                r->scalar = next;
                --r->missing;
                return ARGAND_RESULT_OK;
            }
            const ArgandResult result = print(t, next);
            if (result == ARGAND_RESULT_OK) r->missing = 0;
            return result;
        }
        const ArgandResult result = print(t, 0xfffd);
        if (result != ARGAND_RESULT_OK) return result;
        r->missing = 0;
    }
    if (byte < 0x7f) return print(t, byte);
    if (byte == 0x7f) return ARGAND_RESULT_OK;
    if (byte < 0xc2 || byte > 0xf4) return print(t, 0xfffd);
    r->missing = byte < 0xe0 ? 1 : byte < 0xf0 ? 2 : 3;
    r->least = r->missing == 1 ? 0x80 : r->missing == 2 ? 0x800 : 0x10000;
    r->scalar = byte & (0x3f >> r->missing);
    return ARGAND_RESULT_OK;
}

static ArgandResult step(ArgandTerminal *t, unsigned char byte)
{
    TermReader *r = &t->reader;
    ArgandResult result = ARGAND_RESULT_OK;
    argand_term_tidy(t);
    if (r->state == TERM_STRING_ESCAPE) {
        if (byte == '\\') {
            result = finish_string(t, false);
            if (result == ARGAND_RESULT_OK) r->state = TERM_TEXT;
            return result;
        }
        begin(r, TERM_ESCAPE);           /* The string was not ended, and is left out. */
    }
    if (r->state == TERM_STRING) {
        if (byte == ESCAPE) r->state = TERM_STRING_ESCAPE;
        else if (byte == CANCEL || byte == SUBSTITUTE) r->state = TERM_TEXT;
        else if (byte == BELL && r->kind == ']') {
            result = finish_string(t, true);
            if (result == ARGAND_RESULT_OK) r->state = TERM_TEXT;
        } else if (byte >= 0x20) result = add_to_string(t, (char)byte);
        return result;
    }
    if (byte < 0x20 || (byte >= 0x80 && r->state != TERM_TEXT)) {
        if (r->missing) {
            result = print(t, 0xfffd);
            if (result != ARGAND_RESULT_OK) return result;
            r->missing = 0;
        }
        if (byte == ESCAPE) {
            begin(r, TERM_ESCAPE);
            t->joins = false;
            return ARGAND_RESULT_OK;
        }
        if (byte == CANCEL || byte == SUBSTITUTE || byte >= 0x80) r->state = TERM_TEXT;
        if (byte < 0x20) return single(t, byte);
    }
    if (r->state == TERM_TEXT) return in_text(t, byte);
    if (byte == 0x7f) return ARGAND_RESULT_OK;
    if (r->state == TERM_CONTROL || r->state == TERM_CONTROL_LOST) {
        if (byte < 0x40) {
            collect(r, byte);
            return ARGAND_RESULT_OK;
        }
        if (r->state == TERM_CONTROL) result = control(t, (char)byte);
    } else if (byte < 0x30) {
        r->many = r->more != 0;
        r->more = (char)byte;
        r->state = TERM_ESCAPE_MORE;
        return ARGAND_RESULT_OK;
    } else if (r->state == TERM_ESCAPE && strchr("[]PX^_", byte)) {
        if (byte == '[') begin(r, TERM_CONTROL);
        else begin_string(r, byte == ']' || byte == 'P' ? (char)byte : 0);
        return ARGAND_RESULT_OK;
    } else result = escape(t, (char)byte);
    if (result == ARGAND_RESULT_OK) r->state = TERM_TEXT;
    return result;
}

ArgandResult argand_term_read(ArgandTerminal *t, ArgandByteView bytes, size_t *consumed)
{
    ArgandResult result = ARGAND_RESULT_OK;
    size_t at = 0;
    for (; at < bytes.count && result == ARGAND_RESULT_OK; at += result == ARGAND_RESULT_OK) {
        const unsigned char byte = (unsigned char)bytes.data[at];
        result = t->reader.state == TERM_TEXT && !t->reader.missing && byte >= 0x20 && byte < 0x7f ? print(t, byte) : step(t, byte);
    }
    *consumed = at;
    return result;
}
