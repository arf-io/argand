/* What differs between this source and the latest release: the files on the left, and the lines of one of them on the
 * right, above one another or side by side. */
#include "show.h"
#include "source.h"

#include <argand/posix_host.h>
#include <argand/text.h>
#include <argand/window.h>

#include <errno.h>
#include <poll.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum { TAB = 4, NUMBER = 6, SIDE_FROM = 110, AROUND_A_CHANGE = 3 };      /* a pane this wide shows both sides, unless told otherwise */

static const ArgandRgba ground = {18, 10, 19, 255}, panel = {27, 15, 28, 255}, line = {69, 39, 66, 255}, quiet = {157, 109, 144, 255}, plain = {226, 193, 209, 255},
                        bright = {255, 241, 234, 255}, orange = {255, 139, 61, 255}, yellow = {247, 198, 95, 255}, green = {143, 216, 164, 255}, red = {255, 116, 104, 255},
                        came = {24, 46, 36, 255}, came_here = {38, 84, 58, 255}, went = {62, 22, 32, 255}, went_here = {112, 36, 46, 255}, chosen = {69, 39, 66, 255}, none = {22, 13, 23, 255};

typedef struct Review {
    const char *root;
    const Source *source;
    Change *change;
    int (*lines)[2];                    /* added and removed of each file; -1 while it is not known */
    int count, counted;
    int at, top;                        /* the file that is shown, and the first one in the list */
    Diff diff;
    char *theirs, *yours;
    int shown;                          /* the file that diff is of, or -1 */
    bool unread;
    int down, across;                   /* how far the lines are scrolled */
    bool beside, told;                  /* told: the person chose */
    bool leave;
    Run fetch;                          /* of the release, the first time */
    ArgandTree *tree;
    ArgandNodeId node;
    ArgandCellSize size;
} Review;

/* ---- painting -------------------------------------------------------- */

typedef struct Ink { ArgandPaintContext *paint; ArgandResult result; } Ink;

static void fill(Ink *ink, int x, int y, int w, int h, ArgandRgba color)
{
    if (w > 0 && h > 0 && ink->result == ARGAND_RESULT_OK) ink->result = argand_paint_fill(ink->paint, (ArgandCellRect){{x, y}, {(uint32_t)w, (uint32_t)h}}, color);
}

static void glyph(Ink *ink, int x, int y, const char *bytes, size_t count, uint8_t columns, ArgandRgba color)
{
    if (ink->result == ARGAND_RESULT_OK) ink->result = argand_paint_glyph(ink->paint, (ArgandCellPoint){x, y}, (ArgandByteView){bytes, count}, columns, (ArgandCellStyle){.foreground = color});
}

typedef struct Part { size_t from, to; ArgandRgba color; } Part;        /* of a line, on another ground */

/* A line of any text in so many columns, the first few left out. Returns the columns it took. */
static int put(Ink *ink, int x, int y, int room, int left_out, Piece text, ArgandRgba color, Part part)
{
    const ArgandWidthPolicy width = {.emoji = ARGAND_WIDTH_TWO, .ambiguous = ARGAND_WIDTH_ONE};
    const size_t most = (size_t)(room + left_out) * 24 + 64;
    size_t count = text.count < most ? text.count : most;
    while (count && count < text.count && ((unsigned char)text.bytes[count] & 0xc0) == 0x80) --count;
    ArgandGraphemeIterator each;
    const bool good = argand_grapheme_iterator_init(&each, (ArgandByteView){text.bytes, count}) == ARGAND_RESULT_OK;
    int column = 0;
    for (size_t at = 0; at < count && column < room + left_out;) {
        ArgandByteSpan span = {at, at + 1};
        ArgandGlyphMetrics is = {.columns = 1};
        bool more = true;
        const char *shown = text.bytes + at;
        size_t bytes = 1;
        if (good) {
            if (argand_grapheme_iterator_next(&each, &span, &more) != ARGAND_RESULT_OK || !more) break;
            shown = text.bytes + span.begin;
            bytes = span.end - span.begin;
        }
        const unsigned char first = (unsigned char)*shown;
        int columns = 1;
        if (first == '\t') { columns = TAB - column % TAB; shown = " "; bytes = 1; }
        else if (first < 32 || first == 127 || (!good && first > 127)) { shown = "·"; bytes = strlen("·"); }
        else if (first > 127) {
            if (argand_glyph_measure((ArgandByteView){shown, bytes}, width, &is) != ARGAND_RESULT_OK || is.presentation > ARGAND_GLYPH_PRESENTATION_EMOJI) { shown = "·"; bytes = strlen("·"); is.columns = 1; }
            columns = is.columns;
        }
        const int to = x + column - left_out;
        if (column >= left_out && column + columns <= room + left_out) {
            if (span.begin >= part.from && span.begin < part.to) fill(ink, to, y, columns, 1, part.color);
            if (*shown != ' ') glyph(ink, to, y, shown, bytes, (uint8_t)columns, color);
        }
        column += columns;
        at = span.end;
    }
    return column > left_out ? (column < room + left_out ? column : room + left_out) - left_out : 0;
}

static int say(Ink *ink, int x, int y, int room, const char *text, ArgandRgba color) { return room > 0 ? put(ink, x, y, room, 0, (Piece){text, strlen(text)}, color, (Part){0}) : 0; }

static ArgandRgba between(ArgandRgba a, ArgandRgba b, double t)
{
    return (ArgandRgba){(uint8_t)(a.red + (b.red - a.red) * t), (uint8_t)(a.green + (b.green - a.green) * t), (uint8_t)(a.blue + (b.blue - a.blue) * t), 255};
}

static void frame(Ink *ink, int x, int y, int w, int h, const char *title, ArgandRgba title_color)
{
    if (w < 4 || h < 2) return;
    fill(ink, x, y, w, h, panel);
    const int wide = say(ink, x + 3, y, w - 7, title, title_color);
    for (int i = 1; i < w - 1; ++i) {
        if (!wide || i < 2 || i > wide + 3) glyph(ink, x + i, y, "─", 3, 1, line);
        glyph(ink, x + i, y + h - 1, "─", 3, 1, line);
    }
    for (int i = 1; i < h - 1; ++i) { glyph(ink, x, y + i, "│", 3, 1, line); glyph(ink, x + w - 1, y + i, "│", 3, 1, line); }
    glyph(ink, x, y, "╭", 3, 1, line);
    glyph(ink, x + w - 1, y, "╮", 3, 1, line);
    glyph(ink, x, y + h - 1, "╰", 3, 1, line);
    glyph(ink, x + w - 1, y + h - 1, "╯", 3, 1, line);
}

/* ---- the files ------------------------------------------------------- */

static void forget(Review *r)
{
    diff_free(&r->diff);
    free(r->theirs);
    free(r->yours);
    r->theirs = r->yours = NULL;
    r->shown = -1;
}

static bool compare(Review *r, int at, Diff *diff, char **theirs, char **yours)
{
    size_t a = 0, b = 0;
    *theirs = *yours = NULL;
    *diff = (Diff){0};
    if (!source_files(r->root, r->source, &r->change[at], theirs, &a, yours, &b) || !diff_make(diff, *theirs, a, *yours, b)) return false;
    r->lines[at][0] = diff->added;
    r->lines[at][1] = diff->removed;
    return true;
}

static void show_file(Review *r, int at)
{
    if (at < 0) at = 0;
    if (at >= r->count) at = r->count - 1;
    if (at < 0 || at == r->shown) return;
    forget(r);
    r->at = r->shown = at;
    r->down = r->across = 0;
    r->unread = !compare(r, at, &r->diff, &r->theirs, &r->yours);
}

/* Counts the lines of the files that were not looked at yet, for so many seconds. True when there are some left. */
static bool count_more(Review *r, double seconds)
{
    const double until = run_clock() + seconds;
    while (r->counted < r->count && run_clock() < until) {
        const int at = r->counted++;
        if (r->lines[at][0] >= 0) continue;
        Diff diff;
        char *theirs, *yours;
        if (!compare(r, at, &diff, &theirs, &yours)) r->lines[at][0] = r->lines[at][1] = 0;
        diff_free(&diff);
        free(theirs);
        free(yours);
    }
    return r->counted < r->count;
}

/* ---- the screen ------------------------------------------------------ */

typedef struct Place { bool apart; int list_x, list_y, list_w, list_h, x, y, w, h; } Place;

static Place place(const Review *r)
{
    const int w = (int)r->size.columns, h = (int)r->size.rows, head = h >= 18 ? 3 : 1, body = h - head - 1;
    Place p = {.apart = w >= 84};
    if (p.apart) {
        p.list_w = w / 4 < 30 ? 30 : w / 4 > 46 ? 46 : w / 4;
        p.list_x = 1, p.list_y = head, p.list_h = body;
        p.x = p.list_w + 2, p.y = head, p.w = w - p.list_w - 3, p.h = body;
    } else {
        p.list_h = r->count + 2 < body / 3 ? r->count + 2 : body / 3;
        if (p.list_h < 3) p.list_h = 3;
        p.list_w = p.w = w, p.list_y = head, p.y = head + p.list_h, p.h = body - p.list_h;
    }
    return p;
}

/* A file that is only here, or only there, has one side. */
static bool is_beside(const Review *r, const Place *p) { return r->count && r->change[r->at].kind == CHANGE_EDITED && (r->told ? r->beside : p->w >= SIDE_FROM); }
static int rows_of(const Review *r, const Place *p) { return is_beside(r, p) ? r->diff.beside_rows : r->diff.inline_rows; }

static void settle(Review *r)
{
    const Place p = place(r);
    const int listed = p.list_h - 2, room = p.h - 2, rows = rows_of(r, &p);
    if (r->at < r->top) r->top = r->at;
    if (r->at >= r->top + listed) r->top = r->at - listed + 1;
    if (r->top > r->count - listed) r->top = r->count - listed;
    if (r->top < 0) r->top = 0;
    if (r->down > rows - room) r->down = rows - room;
    if (r->down < 0) r->down = 0;
    if (r->across < 0) r->across = 0;
}

/* A line of a file with its number. part is what differs from the other side's line. */
static void source_line(Ink *ink, int x, int y, int w, int number, char sign, Piece text, int across, ArgandRgba color, ArgandRgba back, Part part)
{
    char label[16];
    fill(ink, x, y, w, 1, back);
    if (number) snprintf(label, sizeof label, "%*d", NUMBER - 1, number);
    else snprintf(label, sizeof label, "%*s", NUMBER - 1, "");
    (void)say(ink, x, y, w, label, between(back, color, 0.5));
    if (sign != ' ') glyph(ink, x + NUMBER, y, &sign, 1, 1, color);
    if (w > NUMBER + 2) (void)put(ink, x + NUMBER + 2, y, w - NUMBER - 2, across, text, color, part);
}

/* What two lines that stand for one another do not share. Lines with little in common are not marked in parts. */
static void parts(Piece a, Piece b, Part *out, Part *in)
{
    size_t start, end;
    *out = *in = (Part){0};
    diff_common(a, b, &start, &end);
    if ((start + end) * 3 < (a.count > b.count ? a.count : b.count)) return;
    *out = (Part){start, a.count - end, went_here};
    *in = (Part){start, b.count - end, came_here};
}

static void paint_lines(const Review *r, Ink *ink, const Place *p)
{
    const bool beside = is_beside(r, p);
    const DiffRow *row = beside ? r->diff.beside_row : r->diff.inline_row;
    const int rows = beside ? r->diff.beside_rows : r->diff.inline_rows, x = p->x + 1, w = p->w - 2, half = (w - 1) / 2;
    for (int i = 0; i < p->h - 2 && r->down + i < rows; ++i) {
        const int at = r->down + i, y = p->y + 1 + i;
        const DiffRow is = row[at];
        const Piece a = is.from && is.kind != ROW_GAP ? r->diff.old_line[is.from - 1] : (Piece){"", 0}, b = is.to && is.kind != ROW_GAP ? r->diff.new_line[is.to - 1] : (Piece){"", 0};
        Part out = {0}, in = {0};
        if (is.kind == ROW_GAP) {
            char text[64];
            snprintf(text, sizeof text, "%d line%s the same", is.from, is.from == 1 ? "" : "s");
            fill(ink, x, y, w, 1, none);
            (void)say(ink, x + NUMBER + 2, y, w - NUMBER - 2, text, between(none, quiet, 0.7));
        } else if (beside) {
            const bool both = is.kind == ROW_BOTH && is.from && is.to;
            if (both) parts(a, b, &out, &in);
            if (is.from) source_line(ink, x, y, half, is.from, is.kind == ROW_BOTH ? '-' : ' ', a, r->across, is.kind == ROW_BOTH ? bright : plain, is.kind == ROW_BOTH ? went : panel, out);
            else fill(ink, x, y, half, 1, none);
            if (is.to) source_line(ink, x + half + 1, y, w - half - 1, is.to, is.kind == ROW_BOTH ? '+' : ' ', b, r->across, is.kind == ROW_BOTH ? bright : plain, is.kind == ROW_BOTH ? came : panel, in);
            else fill(ink, x + half + 1, y, w - half - 1, 1, none);
            glyph(ink, x + half, y, "│", 3, 1, line);
        } else if (is.kind == ROW_SAME) source_line(ink, x, y, w, is.to, ' ', b, r->across, plain, panel, out);
        else {
            /* The lines that went stand together above the ones that came: each belongs to the one as far down. */
            int first = at, went_lines = 0;
            while (first && row[first - 1].kind == ROW_ADDED && is.kind == ROW_ADDED) --first;
            while (first && row[first - 1].kind == ROW_REMOVED) --first;
            while (first + went_lines < rows && row[first + went_lines].kind == ROW_REMOVED) ++went_lines;
            const int other = is.kind == ROW_REMOVED ? at + went_lines : at - went_lines;
            if (is.kind == ROW_REMOVED && other < rows && row[other].kind == ROW_ADDED) parts(a, r->diff.new_line[row[other].to - 1], &out, &in);
            if (is.kind == ROW_ADDED && other >= first && row[other].kind == ROW_REMOVED) parts(r->diff.old_line[row[other].from - 1], b, &out, &in);
            if (is.kind == ROW_REMOVED) source_line(ink, x, y, w, is.from, '-', a, r->across, bright, went, out);
            else source_line(ink, x, y, w, is.to, '+', b, r->across, bright, came, in);
        }
    }
    /* Where in the file this is, on the frame. */
    const int room = p->h - 2;
    if (rows > room && room > 0) {
        const int tall = room * room / rows > 1 ? room * room / rows : 1, from = (room - tall) * r->down / (rows - room);
        for (int i = 0; i < tall; ++i) glyph(ink, p->x + p->w - 1, p->y + 1 + from + i, "┃", 3, 1, orange);
    }
}

static void paint_list(const Review *r, Ink *ink, const Place *p)
{
    char title[80];
    snprintf(title, sizeof title, "%d FILE%s", r->count, r->count == 1 ? "" : "S");
    frame(ink, p->list_x, p->list_y, p->list_w, p->list_h, title, quiet);
    for (int i = 0; i < p->list_h - 2 && r->top + i < r->count; ++i) {
        const int at = r->top + i, y = p->list_y + 1 + i, w = p->list_w - 2, x = p->list_x + 1;
        const Change *change = &r->change[at];
        char lines[40] = "", mark[2] = {change->kind == CHANGE_EDITED ? '~' : change->kind == CHANGE_ADDED ? '+' : '-', 0};
        if (at == r->at) fill(ink, x, y, w, 1, chosen);
        (void)say(ink, x + 1, y, 1, mark, change->kind == CHANGE_EDITED ? yellow : change->kind == CHANGE_ADDED ? green : red);
        int wide = 0;
        if (r->lines[at][0] >= 0) {
            char more[20] = "", less[20] = "";
            if (r->lines[at][0]) snprintf(more, sizeof more, "+%d", r->lines[at][0]);
            if (r->lines[at][1]) snprintf(less, sizeof less, "-%d", r->lines[at][1]);
            snprintf(lines, sizeof lines, "%s%s%s", more, *more && *less ? " " : "", less);
            wide = (int)strlen(lines);
            if (wide + 12 > w) wide = 0;
            else {
                (void)say(ink, x + w - 1 - wide, y, wide, more, green);
                (void)say(ink, x + w - 1 - (int)strlen(less), y, wide, less, red);
            }
        }
        /* The end of a path says more than its beginning. */
        const int room = w - 4 - wide - 1, count = (int)strlen(change->path);
        const char *path = change->path;
        int to = x + 3;
        if (count > room && room > 4) {
            path += count - room + 1;
            while (((unsigned char)*path & 0xc0) == 0x80) ++path;
            to += say(ink, to, y, 1, "…", quiet);
        }
        (void)say(ink, to, y, room - (to - x - 3), path, at == r->at ? bright : plain);
    }
}

static ArgandResult paint_all(const void *context, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    const Review *r = context;
    Ink ink = {paint, ARGAND_RESULT_OK};
    const int w = (int)assigned.columns, h = (int)assigned.rows;
    fill(&ink, 0, 0, w, h, ground);
    if (w < 30 || h < 10) { (void)say(&ink, 0, 0, w, "This window is too small.", plain); return ink.result; }
    static const char name[] = "ARGAND";
    static const ArgandRgba colors[] = {{255, 139, 61, 255}, {255, 92, 98, 255}, {255, 92, 158, 255}, {196, 101, 245, 255}, {138, 91, 232, 255}};
    for (int i = 0; i < 6; ++i) glyph(&ink, 2 + i * 2, 0, &name[i], 1, 1, between(colors[i * 4 / 6], colors[i * 4 / 6 + 1], i * 4 % 6 / 6.0));
    char text[SOURCE_PATH + 80];
    const Source *s = r->source;
    (void)say(&ink, 15, 0, w - 16, "/  what is not as it was released", quiet);
    if (h >= 18) {
        /* Both lists by their SHA-256, as much of it as there is room for. */
        snprintf(text, sizeof text, "Release %-8s %.*s", s->release, w >= 90 ? 64 : 12, s->theirs);
        (void)say(&ink, 2, 1, w - 4, text, red);
        snprintf(text, sizeof text, "Yours   %-8s %.*s", s->version, w >= 90 ? 64 : 12, s->yours);
        (void)say(&ink, 2, 2, w - 4, text, green);
    }
    const Place p = place(r);
    if (r->fetch.count) {
        snprintf(text, sizeof text, "RELEASE %s", s->release);
        frame(&ink, 1, p.list_y, w - 2, h - p.list_y - 1, text, quiet);
        const unsigned long kept = r->fetch.lines < LINES_KEPT ? r->fetch.lines : LINES_KEPT;
        for (unsigned long i = 0; i < kept && (int)i < h - p.list_y - 3; ++i)
            (void)say(&ink, 3, p.list_y + 1 + (int)i, w - 6, r->fetch.line[(r->fetch.lines - kept + i) % LINES_KEPT].text, r->fetch.failed ? red : i + 1 == kept ? bright : quiet);
    } else {
        paint_list(r, &ink, &p);
        frame(&ink, p.x, p.y, p.w, p.h, r->count ? r->change[r->at].path : "", bright);
        const ChangeKind kind = r->count ? r->change[r->at].kind : CHANGE_EDITED;
        if (r->unread) (void)say(&ink, p.x + 3, p.y + 2, p.w - 6, "This file cannot be read.", red);
        else if (r->diff.binary) (void)say(&ink, p.x + 3, p.y + 2, p.w - 6, kind == CHANGE_EDITED ? "It is not text, and not the same." : kind == CHANGE_ADDED ? "It is not text. The release does not have it." : "It is not text. Only the release has it.", plain);
        else if (!rows_of(r, &p)) (void)say(&ink, p.x + 3, p.y + 2, p.w - 6, "It is empty.", quiet);
        else if (r->diff.added + r->diff.removed == 0) (void)say(&ink, p.x + 3, p.y + 2, p.w - 6, "Only the ends of its lines differ.", plain);
        else paint_lines(r, &ink, &p);
    }
    const char *keys = r->fetch.count ? r->fetch.failed ? "R try again   Q back" : "Q back" :
                       w >= 110 ? is_beside(r, &p) ? "↑ ↓ file   space, b  page   j k line   n p change   ← → sideways   V one above the other   Q back" : "↑ ↓ file   space, b  page   j k line   n p change   ← → sideways   V side by side   Q back" :
                       w >= 70 ? "↑↓ file  space b page  j k line  n p change  V view  Q back" : "↑↓ file  space page  V view  Q back";
    (void)say(&ink, 2, h - 1, w - 4, keys, yellow);
    return ink.result;
}

/* ---- keys and the pointer -------------------------------------------- */

static void changed(Review *r) { settle(r); (void)argand_tree_invalidate(r->tree, r->node, ARGAND_INVALIDATE_PAINT); }

/* To the next change below, or the one above. */
static void next_change(Review *r, int way)
{
    const Place p = place(r);
    const DiffRow *row = is_beside(r, &p) ? r->diff.beside_row : r->diff.inline_row;
    const int rows = rows_of(r, &p);
    int at = r->down + (way > 0 ? AROUND_A_CHANGE : AROUND_A_CHANGE - 1);
    if (at >= rows) return;
#define CHANGED(i) (row[i].kind != ROW_SAME && row[i].kind != ROW_GAP)
    if (way > 0) {
        while (at < rows && CHANGED(at)) ++at;
        while (at < rows && !CHANGED(at)) ++at;
        if (at >= rows) return;
    } else {
        while (at > 0 && !CHANGED(at)) --at;
        while (at > 0 && CHANGED(at - 1)) --at;
    }
#undef CHANGED
    r->down = at - AROUND_A_CHANGE;
}

static ArgandResult key(void *context, const ArgandEvent *event, ArgandByteView text)
{
    (void)text;
    Review *r = context;
    if (event->data.key.state == ARGAND_KEY_RELEASE) return ARGAND_RESULT_OK;
    const uint32_t pressed = event->data.key.key;
    if (pressed == 'q' || pressed == 'c' || pressed == ARGAND_KEY_ESCAPE) { r->leave = true; return ARGAND_RESULT_OK; }
    if (r->fetch.count) { if (pressed == 'r') run_again(&r->fetch); return ARGAND_RESULT_OK; }
    const Place p = place(r);
    const int page = p.h - 4 > 1 ? p.h - 4 : 1;
    switch (pressed) {
    case ARGAND_KEY_UP: show_file(r, r->at - 1); break;
    case ARGAND_KEY_DOWN: case ARGAND_KEY_TAB: show_file(r, r->at + 1); break;
    case ARGAND_KEY_PAGE_DOWN: case ' ': r->down += page; break;
    case ARGAND_KEY_PAGE_UP: case 'b': r->down -= page; break;
    case 'j': case ARGAND_KEY_ENTER: ++r->down; break;
    case 'k': --r->down; break;
    case ARGAND_KEY_HOME: r->down = 0; break;
    case ARGAND_KEY_END: r->down = rows_of(r, &p); break;
    case ARGAND_KEY_LEFT: r->across -= 8; break;
    case ARGAND_KEY_RIGHT: r->across += 8; break;
    case 'n': next_change(r, 1); break;
    case 'p': next_change(r, -1); break;
    case 'v': {
        if (!r->count || r->change[r->at].kind != CHANGE_EDITED) break;
        /* The line at the top stays in sight. */
        const DiffRow *row = is_beside(r, &p) ? r->diff.beside_row : r->diff.inline_row;
        const int to = r->down < rows_of(r, &p) ? row[r->down].kind == ROW_GAP ? 0 : row[r->down].to : 0;
        r->beside = !is_beside(r, &p);
        r->told = true;
        const int rows = rows_of(r, &p);
        row = r->beside ? r->diff.beside_row : r->diff.inline_row;
        for (int i = 0; to && i < rows; ++i) if (row[i].kind != ROW_GAP && row[i].to == to) { r->down = i; break; }
        break;
    }
    default: break;
    }
    changed(r);
    return ARGAND_RESULT_OK;
}

static ArgandResult pointed(void *context, ArgandEventContext *events, const ArgandEvent *event, ArgandEventReply *reply)
{
    (void)events;
    Review *r = context;
    if (r->fetch.count) return ARGAND_RESULT_OK;
    const Place p = place(r);
    const bool wheel = event->kind == ARGAND_EVENT_WHEEL;
    if (!wheel && event->kind != ARGAND_EVENT_POINTER_DOWN) return ARGAND_RESULT_OK;
    const ArgandCellPoint at = wheel ? event->data.wheel.position : event->data.pointer.position;
    const bool listed = at.x >= p.list_x && at.x < p.list_x + p.list_w && at.y > p.list_y && at.y < p.list_y + p.list_h - 1;
    if (wheel && listed) show_file(r, r->at + (event->data.wheel.dy > 0 ? 1 : -1));
    else if (wheel) { r->down += event->data.wheel.dy > 0 ? 3 : event->data.wheel.dy < 0 ? -3 : 0; r->across += event->data.wheel.dx * 4; }
    else if (listed && r->top + at.y - p.list_y - 1 < r->count) show_file(r, r->top + at.y - p.list_y - 1);
    settle(r);
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    return ARGAND_RESULT_OK;
}

static ArgandResult sized(void *context, ArgandCellSize size)
{
    Review *r = context;
    r->size = size;
    changed(r);
    return ARGAND_RESULT_OK;
}

ArgandResult review_show(const char *self, const char *root, const Source *source, const ArgandPosixTerminalReport *terminal, ArgandPaletteView palette,
                         ArgandMotionPolicy motion, int *signal_number)
{
    static Review review;
    Review *r = &review;
    ArgandPosixHost *host = NULL;
    *r = (Review){.root = root, .source = source, .shown = -1, .size = {80, 24}};
    r->change = source_changes(root, &r->count);
    r->lines = malloc((size_t)(r->count + 1) * sizeof *r->lines);
    if (!r->change || !r->lines) { changes_free(r->change, r->count); free(r->lines); return ARGAND_RESULT_ALLOCATION_FAILED; }
    for (int i = 0; i < r->count; ++i) r->lines[i][0] = r->lines[i][1] = -1;
    r->fetch = (Run){.root = root, .count = 1, .apart = true, .start = run_clock(),
                     .step = {{.title = "Fetch the release", .share = 1, .words = {self, "--root", root, "--fetch-release"}}}};

    const ArgandPanelContentProvider content = {.context = r, .preferred = {80, 24}, .paint = paint_all, .event = pointed};
    ArgandResult result = argand_tree_create(NULL, &r->tree);
    if (result == ARGAND_RESULT_OK) result = argand_panel_content_mount(r->tree, (ArgandNodeId){0}, (ArgandMountOptions){.enabled = true, .hit_testable = true}, &content, &r->node);
    ArgandTerminalCapabilities caps = terminal->capabilities;
    caps.bracketed_paste = false;
    const ArgandPosixHostOptions options = {
        .input_fd = STDIN_FILENO, .output_fd = STDOUT_FILENO, .capabilities = caps, .matte = ground, .palette = palette, .motion = motion, .output_timeout_ms = 5000,
        .alternate_screen = true, .hide_cursor = true, .catch_signals = true, .reserved_key = key, .reserved_context = r,
        .color_reason = terminal->color_reason, .ask_color = terminal->ask_color,
    };
    static const ArgandKeyChord keys[] = {{'q', 0}, {'c', ARGAND_MOD_CONTROL}, {ARGAND_KEY_ESCAPE, 0}, {'r', 0}, {ARGAND_KEY_UP, 0}, {ARGAND_KEY_DOWN, 0}, {ARGAND_KEY_TAB, 0}, {ARGAND_KEY_PAGE_DOWN, 0},
                                          {' ', 0}, {ARGAND_KEY_PAGE_UP, 0}, {'b', 0}, {'j', 0}, {ARGAND_KEY_ENTER, 0}, {'k', 0}, {ARGAND_KEY_HOME, 0}, {ARGAND_KEY_END, 0}, {ARGAND_KEY_LEFT, 0},
                                          {ARGAND_KEY_RIGHT, 0}, {'n', 0}, {'p', 0}, {'v', 0}};
    const ArgandDispatchPolicy policy = {.reserved = keys, .reserved_count = sizeof keys / sizeof *keys};
    const double began = run_clock();
    if (result == ARGAND_RESULT_OK) result = argand_posix_host_open(r->tree, 0, NULL, &options, &host);
    if (result == ARGAND_RESULT_OK) result = argand_posix_host_set_after_resize(host, sized, r);
    while (result == ARGAND_RESULT_OK && !r->leave && !*signal_number) {
        bool more = false;
        if (r->fetch.count) {
            const unsigned long said = r->fetch.lines;
            const bool failed = r->fetch.failed;
            if (!run_on(&r->fetch) && !r->fetch.failed) { r->fetch.count = 0; show_file(r, 0); changed(r); }
            else if (said != r->fetch.lines || failed != r->fetch.failed) changed(r);
        } else if (r->counted < r->count) { more = count_more(r, 0.01); changed(r); }
        ArgandPosixStep step = {0};
        result = argand_posix_host_step(host, (ArgandTimeUs)((run_clock() - began) * 1e6), &policy, &step);
        *signal_number = step.signal_number;
        if (result != ARGAND_RESULT_OK || *signal_number || r->leave) break;
        struct pollfd input = {STDIN_FILENO, POLLIN, 0};
        if (poll(&input, 1, more ? 0 : r->fetch.count ? 50 : 200) < 0 && errno != EINTR) result = ARGAND_RESULT_TRANSPORT_FAILED;
    }
    run_stop(&r->fetch);
    if (host) {
        const ArgandResult closed = argand_posix_host_close(host);
        argand_posix_host_destroy(host);
        if (result == ARGAND_RESULT_OK) result = closed;
    }
    argand_tree_destroy(r->tree);
    forget(r);
    changes_free(r->change, r->count);
    free(r->lines);
    return result;
}

/* ---- in lines -------------------------------------------------------- */

/* What a file says cannot tell the terminal to do anything. */
static void print_safe(const char *text, size_t count)
{
    for (size_t i = 0; i < count; ++i) (void)putchar(((unsigned char)text[i] < 32 && text[i] != '\t') || text[i] == 127 ? '?' : text[i]);
}
static void print_path(const char *before, const char *path) { fputs(before, stdout); print_safe(path, strlen(path)); (void)putchar('\n'); }

void review_print(const char *root, const Source *source)
{
    int count;
    Change *change = source_changes(root, &count);
    for (int i = 0; i < count; ++i) print_path((const char[]){(char)change[i].kind, ' ', 0}, change[i].path);
    for (int i = 0; i < count; ++i) {
        char *theirs = NULL, *yours = NULL;
        size_t a = 0, b = 0;
        Diff diff = {0};
        print_path(change[i].kind == CHANGE_ADDED ? "\n--- nothing" : "\n--- release/", change[i].kind == CHANGE_ADDED ? "" : change[i].path);
        print_path(change[i].kind == CHANGE_MISSING ? "+++ nothing" : "+++ yours/", change[i].kind == CHANGE_MISSING ? "" : change[i].path);
        if (!source_files(root, source, &change[i], &theirs, &a, &yours, &b) || !diff_make(&diff, theirs, a, yours, b)) puts("It cannot be read.");
        else if (diff.binary) puts("It is not text, and not the same.");
        for (int row = 0; row < diff.inline_rows; ++row) {
            const DiffRow is = diff.inline_row[row];
            if (is.kind == ROW_GAP) { printf("@@ %d lines the same @@\n", is.from); continue; }
            const Piece text = is.kind == ROW_REMOVED ? diff.old_line[is.from - 1] : diff.new_line[is.to - 1];
            (void)putchar(is.kind == ROW_SAME ? ' ' : is.kind == ROW_ADDED ? '+' : '-');
            print_safe(text.bytes, text.count);
            (void)putchar('\n');
        }
        diff_free(&diff);
        free(theirs);
        free(yours);
    }
    changes_free(change, count);
}
