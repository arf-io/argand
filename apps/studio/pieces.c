/* The pieces of the screen in their order, the front one first: a list under the bar, beside the shelf and beside the
 * details alike, and all of them on a sheet. Stepping from one to the next, and naming them. */
#include "studio.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { HIT_ROW = 1, HIT_INSIDE };

static bool chosen(const Studio *studio) { return studio->selected >= 0 && studio->selected < studio->project.count; }

/* The list's row of a piece, and the piece of a row: the front one is the last the scene draws. */
static int other_way(const Studio *studio, int at) { return studio->project.count - 1 - at; }

static bool moves(const Piece *piece) { return piece->motion || strstr(piece->fields, "\"track\""); }

/* Bring the selection into view when it has changed, and keep the scroll within the list. */
static void settle(const Studio *studio, int *scroll, int *seen, int rows)
{
    if (studio->selected != *seen && chosen(studio)) {
        const int row = other_way(studio, studio->selected);
        if (row < *scroll) *scroll = row;
        if (row >= *scroll + rows) *scroll = row - rows + 1;
    }
    *seen = studio->selected;
    if (*scroll > studio->project.count - rows) *scroll = studio->project.count - rows;
    if (*scroll < 0) *scroll = 0;
}

static void paint_thumb(const ArgandKitInk *ink, int x, int y, int rows, int count, int scroll)
{
    const ArgandKitStory *s = argand_kit_now();
    const ArgandRgba none = {0, 0, 0, 0};
    if (count <= rows) return;
    const int len = rows * rows / count > 1 ? rows * rows / count : 1;
    const int at = (int)((double)scroll / (double)(count - rows) * (rows - len) + 0.5);
    for (int j = 0; j < rows; ++j) {
        const bool on = j >= at && j < at + len;
        argand_kit_glyph(ink, x, y + j, on ? "\xe2\x94\x83" : "\xe2\x94\x82", on ? s->dim : s->line, none);
    }
}

/* ---- naming ---------------------------------------------------------- */

void piece_naming_begin(Studio *studio)
{
    if (!chosen(studio)) { studio_status(studio, false, "Choose a piece first, then R names it."); return; }
    studio_select(studio, studio->selected);    /* its details in view, where the name stands */
    if (studio->part >= 0) { studio->part = -1; studio->desk.focus = -1; studio->desk.scroll = 0; }        /* the piece's name, not the part's */
    studio->pieces.naming = true;
    studio->editing = studio->shelf_typing = false;
    snprintf(studio->pieces.name, sizeof studio->pieces.name, "%s", studio->project.pieces[studio->selected].id);
    studio_status(studio, false, "Type a name for %s and press Enter. Escape keeps the one it has.", studio->project.pieces[studio->selected].id);
}

static void apply_name(Studio *studio, void *context)
{
    char was[64];
    snprintf(was, sizeof was, "%s", studio->project.pieces[studio->selected].id);
    piece_rename_in(&studio->project, studio->selected, context);
    (void)project_piece_renamed(&studio->project, was, context);
}

void piece_naming_end(Studio *studio, bool keep)
{
    if (!studio->pieces.naming) return;
    studio->pieces.naming = false;
    if (!chosen(studio)) return;
    char was[48], to[48], why[240];
    snprintf(was, sizeof was, "%s", studio->project.pieces[studio->selected].id);
    if (!keep || !studio->pieces.name[0] || !strcmp(studio->pieces.name, was)) { studio_status(studio, false, "%s keeps its name.", was); return; }
    snprintf(to, sizeof to, "%s", studio->pieces.name);
    if (!piece_name_free(&studio->project, studio->selected, to, why, sizeof why)) { studio_status(studio, true, "%s", why); return; }
    if (stage_try(studio, apply_name, to, "name")) studio_status(studio, false, "%s is now called %s, here and in the program the screen becomes.", was, to);
}

bool piece_naming_key(Studio *studio, const ArgandEvent *event)
{
    if (!studio->pieces.naming) return false;
    const uint32_t code = event->data.key.key;
    if (event->data.key.modifiers & ARGAND_MOD_CONTROL) { piece_naming_end(studio, true); return false; }
    if (code == ARGAND_KEY_ENTER) piece_naming_end(studio, true);
    else if (code == ARGAND_KEY_BACKSPACE) {
        size_t n = strlen(studio->pieces.name);
        while (n > 0 && ((unsigned char)studio->pieces.name[n - 1] & 0xc0) == 0x80) --n;
        studio->pieces.name[n ? n - 1 : 0] = 0;
    }
    return true;
}

/* A name has no spaces: the one typed between two words is a hyphen. */
void piece_naming_text(Studio *studio, const char *text, size_t count)
{
    size_t n = strlen(studio->pieces.name);
    for (size_t i = 0; i < count && n + 1 < sizeof studio->pieces.name; ++i)
        if ((unsigned char)text[i] >= ' ') studio->pieces.name[n++] = text[i] == ' ' ? '-' : text[i];
    studio->pieces.name[n] = 0;
}

int piece_name_paint(const Studio *studio, const ArgandKitInk *ink, int x, int y, int w, ArgandRgba fg)
{
    if (!chosen(studio)) return 0;
    if (!studio->pieces.naming) {
        const ArgandKitType name = {.fg = fg, .max = w};
        return argand_kit_type(ink, x, y, studio->project.pieces[studio->selected].id, &name);
    }
    const ArgandKitStory *s = argand_kit_now();
    const ArgandRgba none = {0, 0, 0, 0};
    /* The end of a long name stays in view, where it is typed. */
    const int n = argand_kit_measure(studio->pieces.name, 0), hidden = n > w - 1 ? n - (w - 1) : 0;
    argand_kit_clear(ink, x, y, w, 1, s->ink);
    argand_kit_text(ink, x, y, studio->pieces.name + hidden, s->bright);
    argand_kit_glyph(ink, x + n - hidden, y, "\xe2\x96\x8f", s->c, none);
    return w;
}

/* ---- stepping -------------------------------------------------------- */

void pieces_step(Studio *studio, int down)
{
    const int count = studio->project.count;
    if (!count) { studio_status(studio, false, "There is no piece on the screen yet."); return; }
    const int row = chosen(studio) ? other_way(studio, studio->selected) + down : down > 0 ? 0 : count - 1;
    /* In the details of one piece, the details of the next: at the same place or size, to compare them. */
    const int focus = studio->desk.focus, next = other_way(studio, (row + count) % count);
    const bool inside = chosen(studio) && focus >= 0;
    const bool geometry = inside && focus < studio->desk.count && studio->desk.rows[focus].geometry;
    studio_select(studio, next);
    if (inside) studio->desk.focus = geometry ? focus : DESK_FIRST;
}

void pieces_details(Studio *studio)
{
    if (!chosen(studio)) return;
    if (studio->bar_when && !studio->bar_shelf && !studio->bar_placed && !studio->bar_screens) { several_when_focus(studio); return; }
    studio_select(studio, studio->selected);
    studio_desk_focus(studio, DESK_FIRST);
}

/* The first words the piece shows: its own, or (unless own) those of a part. */
static void words_of(const Piece *piece, bool own, char *out, size_t capacity)
{
    static const char *const members[] = {"text", "label", "title", "title.text", "message", "caption", "placeholder", "prefix", "items.0.label", "items.0.text", "items.0"};
    out[0] = 0;
    for (int k = -1; k < (own ? 0 : piece->part_count) && !out[0]; ++k)
        for (size_t i = 0; i < sizeof members / sizeof members[0] && !out[0]; ++i) {
            char *value = sj_get(k < 0 ? piece->fields : piece->parts[k], members[i]);
            static char whole[4096];
            if (value && value[0] == '"' && sj_string(value, whole, sizeof whole)) snprintf(out, capacity, "%s", whole);
            free(value);
        }
    for (char *p = out; *p; ++p) if ((unsigned char)*p < ' ') *p = ' ';
}

/* "layer-view" as a person reads it: "Layer view". */
static void in_words(const char *name, char *out, size_t capacity)
{
    size_t n = 0;
    for (const char *p = name; *p && n + 1 < capacity; ++p) out[n++] = *p == '-' || *p == '_' ? ' ' : *p;
    if (capacity) out[n] = 0;
    if (n && out[0] >= 'a' && out[0] <= 'z') out[0] = (char)(out[0] - 'a' + 'A');
}

/* Whether the id is the one a new piece gets by itself: its op without hyphens, and a number. */
static bool given_id(const Piece *piece)
{
    const char *p = piece->id;
    for (const char *o = piece->op; *o; ++o) if (*o != '-' && *p++ != *o) return false;
    if (!*p) return false;
    while (*p >= '0' && *p <= '9') ++p;
    return !*p;
}

void piece_title(const Piece *piece, char *out, size_t capacity)
{
    char words[200], kind[96];
    words_of(piece, piece->part_count == 0, words, sizeof words);
    const size_t spaces = strspn(words, " ");
    memmove(words, words + spaces, strlen(words + spaces) + 1);
    const bool blank = !words[0];
    /* A name somebody gave it; what it says; what it was placed as; what it is made to be; what kind it is. */
    if (!given_id(piece)) { if (piece->called[0] && strcmp(piece->called, piece->id)) snprintf(out, capacity, "%s (%s)", piece->id, piece->called); else snprintf(out, capacity, "%s", piece->id); return; }
    if (piece->called[0] && !blank && piece->part_count) { snprintf(out, capacity, "%s: %s", piece->called, words); return; }
    if (!blank) { snprintf(out, capacity, "%s", words); return; }
    in_words(piece->op, kind, sizeof kind);
    static const char *const members[] = {"value", "kind", "effect.kind", "face", "formula", "layers.0.kind", "layers.0.name", "mesh", "art", "requested", "glyphs.style"};
    char said[96] = "";
    for (size_t i = 0; i < sizeof members / sizeof members[0] && !said[0]; ++i) {
        char *value = sj_get(piece->fields, members[i]);
        double number;
        if (value && value[0] == '"') (void)sj_string(value, said, sizeof said);
        else if (value && sj_number(value, &number)) snprintf(said, sizeof said, "%.20s", value);
        free(value);
    }
    /* The id of a part says nothing to a person. */
    if (!strncmp(said, piece->id, strlen(piece->id))) said[0] = 0;
    if (piece->called[0] && said[0] >= '0' && said[0] <= '9') snprintf(out, capacity, "%s %s", piece->called, said);
    else if (piece->called[0]) snprintf(out, capacity, "%s", piece->called);
    else if (said[0]) snprintf(out, capacity, "%s: %s", kind, said);
    else snprintf(out, capacity, "%s %s", kind, piece->id + strcspn(piece->id, "0123456789"));
}

/* ---- the tab of what is on the screen --------------------------------- */

void pieces_tab_paint(Studio *studio, const ArgandKitInk *ink, int x, int y, int w, int h, int hit_row, int hit_area)
{
    const ArgandKitStory *s = argand_kit_now();
    const ArgandRgba none = {0, 0, 0, 0};
    const int count = studio->project.count;
    argand_kit_hits_area(&studio->hits, ink, x, y, w, h, hit_area, 0);
    if (!count) {
        static const char *const lines[] = {"Nothing is on this screen yet.", "BUILD has everything there is to place."};
        for (int k = 0; k < 2; ++k) { const ArgandKitType quiet = {.fg = s->dim, .max = w - 4}; argand_kit_type(ink, x + 2, y + 1 + k, lines[k], &quiet); }
        return;
    }
    const ArgandKitType note = {.fg = s->faint, .max = w - 4};
    argand_kit_type(ink, x + 2, y, "front first; click twice for its details", &note);
    const int top = y + 2, each = (h - 2) / 3 >= count ? 3 : 2, rows = (h - 2) / each > 0 ? (h - 2) / each : 1;
    settle(studio, &studio->pieces.tab_scroll, &studio->pieces.tab_seen, rows);
    for (int i = 0; i < count; ++i) {
        const int k = i - studio->pieces.tab_scroll, index = other_way(studio, i), row = top + k * each;
        if (!argand_kit_hits_row(&studio->hits, ROWS_SHELF, &studio->pieces.tab_scroll, k, 0, rows)) continue;
        const Piece *piece = &studio->project.pieces[index];
        const bool on = index == studio->selected, over = index == studio->hover;
        char title[240], kind[48], line[240];
        piece_title(piece, title, sizeof title);
        in_words(piece->op, kind, sizeof kind);
        if (on || over) argand_kit_fill(ink, x + 1, row, w - 2, 2, on ? argand_kit_alpha(s->c, 0.9) : s->raised);
        char size[32];
        int box[4];
        piece_box(studio, piece, box);
        snprintf(size, sizeof size, "%d\xc3\x97%d", box[2], box[3]);
        const int size_w = argand_kit_measure(size, 0);
        const ArgandKitType name = {.fg = on ? s->ink : s->bright, .max = w - size_w - 7};
        argand_kit_type(ink, x + 2, row, title, &name);
        argand_kit_text(ink, x + w - 3 - size_w, row, size, on ? s->ink : s->dim);
        snprintf(line, sizeof line, "%s \xc2\xb7 %s \xc2\xb7 at %d,%d%s", kind, piece->id, box[0], box[1], piece->part_count ? " \xc2\xb7" : "");
        if (piece->part_count) { const size_t n = strlen(line); snprintf(line + n, sizeof line - n, " %d part%s", piece->part_count, piece->part_count == 1 ? "" : "s"); }
        const ArgandKitType facts = {.fg = on ? s->deep : s->dim, .max = w - 7};
        argand_kit_type(ink, x + 4, row + 1, line, &facts);
        if (moves(piece)) argand_kit_glyph(ink, x + w - 3, row + 1, "\xe2\x97\x86", on ? s->ink : s->d, none);
        argand_kit_hits_add(&studio->hits, ink, x + 1, row, w - 2, 2, hit_row, index);
    }
    paint_thumb(ink, x + w - 1, top, rows * each, count * each, studio->pieces.tab_scroll * each);
}

/* ---- the list under the bar ------------------------------------------ */

/* A rule, the heading, a blank row and the pieces; in a low bar the heading alone stands over them. */
static int head_of(int h) { return h < 30 ? 1 : 3; }

int pieces_height(const Studio *studio, int h)
{
    const int count = studio->project.count;
    if (!count || h < 12) return 0;
    const int most = h < 30 ? (h / 4 > 4 ? h / 4 : 4) : h / 3 < 12 ? h / 3 : 12;
    return count + head_of(h) < most ? count + head_of(h) : most;
}

void pieces_paint(Studio *studio, const ArgandKitInk *ink, int x, int y, int w, int h, int hit_row, int hit_all, int hit_area)
{
    const ArgandKitStory *s = argand_kit_now();
    const ArgandRgba none = {0, 0, 0, 0};
    const int height = pieces_height(studio, h), head = head_of(h), count = studio->project.count;
    if (!height) return;
    const int top = y + h - height, rows = height - head, heading = top + (head > 1);
    argand_kit_hits_area(&studio->hits, ink, x, top, w, height, hit_area, 0);
    if (head > 1) for (int i = 0; i < w - 4; ++i) argand_kit_glyph(ink, x + 2 + i, top, "\xe2\x94\x80", s->line, none);
    const int tx = x + 4 + argand_kit_spaced(ink, x + 2, heading, "LAYERS", s->dim);
    argand_kit_textf(ink, tx, heading, s->dim, "%d", count);
    if (w >= 34) argand_kit_text(ink, x + w - 2 - argand_kit_measure("see all \xe2\x80\xba", 0), heading, "see all \xe2\x80\xba", s->c);
    argand_kit_hits_add(&studio->hits, ink, x + 1, heading, w - 2, 1, hit_all, 0);
    settle(studio, &studio->pieces.scroll, &studio->pieces.seen, rows);
    for (int i = 0; i < count; ++i) {
        const int index = other_way(studio, i), row = top + head + i - studio->pieces.scroll;
        if (!argand_kit_hits_row(&studio->hits, ROWS_PIECES + 1, &studio->pieces.scroll, row, top + head, rows)) continue;
        const Piece *piece = &studio->project.pieces[index];
        const bool on = index == studio->selected;
        const int name_w = w >= 40 ? w / 2 : w - 5;
        if (on) argand_kit_clear(ink, x + 1, row, w - 2, 1, s->raised);
        const ArgandKitType label = {.fg = on ? s->bright : s->text, .max = name_w};
        if (on && studio->pieces.naming) (void)piece_name_paint(studio, ink, x + 2, row, name_w, s->bright);
        else { char title[240]; piece_title(piece, title, sizeof title); argand_kit_type(ink, x + 2, row, title, &label); }
        const ArgandKitType kind = {.fg = s->dim, .max = w - name_w - 7};
        if (w >= 40) argand_kit_type(ink, x + 3 + name_w, row, piece->id, &kind);
        if (moves(piece)) argand_kit_glyph(ink, x + w - 3, row, "\xe2\x97\x86", s->d, none);
        argand_kit_hits_add(&studio->hits, ink, x + 1, row, w - 2, 1, hit_row, index);
    }
    paint_thumb(ink, x + w - 1, top + head, rows, count, studio->pieces.scroll);
}

/* ---- all of them, on a sheet ----------------------------------------- */

void pieces_sheet_open(Studio *studio)
{
    if (!studio->project.count) { studio_status(studio, false, "There is no piece on the screen yet."); return; }
    studio->pieces.want = true;
    studio->pieces.sheet_seen = -2;
}

ArgandResult pieces_sheet_paint(const void *state, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    Studio *studio = (Studio *)state;
    const ArgandKitStory *s = argand_kit_now();
    const ArgandRgba none = {0, 0, 0, 0};
    ArgandKitInk ink = argand_kit_ink(paint, assigned);
    const int w = argand_kit_w(&ink), h = argand_kit_h(&ink), count = studio->project.count;
    ArgandKitHits *hits = &studio->pieces.hits;
    argand_kit_hits_clear(hits);
    argand_kit_glass(&ink, 0, 0, w, h, s->ink, 0.6);
    const int sw = w - 4 < 132 ? w - 4 : 132, sh = count + 8 < h - 2 ? count + 8 : h - 2, sx = (w - sw) / 2, sy = (h - sh) / 2;
    if (sw < 30 || sh < 8) return ARGAND_RESULT_OK;
    argand_kit_clear(&ink, sx, sy, sw, sh, s->deep);
    argand_kit_hits_area(hits, &ink, sx, sy, sw, sh, HIT_INSIDE, 0);
    const ArgandKitFrame frame = {.line = s->line, .line_to = argand_kit_mix(s->line, s->c, 0.5)};
    argand_kit_frame(&ink, sx, sy, sw, sh, &frame);
    const int title = argand_kit_spaced(&ink, sx + 3, sy + 1, "LAYERS", s->dim);
    char line[200];
    snprintf(line, sizeof line, count == 1 ? "one piece" : "%d pieces, the one in front first", count);
    const ArgandKitType about = {.fg = s->dim, .max = sw - title - 9};
    argand_kit_type(&ink, sx + 6 + title, sy + 1, line, &about);
    /* Name, kind, place, size, and what it says. */
    const int name_x = sx + 5, name_w = sw >= 100 ? 34 : sw / 3 - 4, kind_x = name_x + name_w + 1, kind_w = 16, place_x = kind_x + kind_w + 1,
              size_x = place_x + 10, words_x = size_x + 10, words_w = sx + sw - 4 - words_x, top = sy + 4, rows = sh - 7;
    argand_kit_text(&ink, name_x, sy + 3, "name", s->dim);
    argand_kit_text(&ink, kind_x, sy + 3, "kind", s->dim);
    argand_kit_text(&ink, place_x, sy + 3, "at", s->dim);
    argand_kit_text(&ink, size_x, sy + 3, "size", s->dim);
    if (words_w >= 8) argand_kit_text(&ink, words_x, sy + 3, "says", s->dim);
    settle(studio, &studio->pieces.sheet_scroll, &studio->pieces.sheet_seen, rows);
    studio->pieces.sheet_rows = rows;
    for (int i = 0; i < count; ++i) {
        const int index = other_way(studio, i), row = top + i - studio->pieces.sheet_scroll;
        if (!argand_kit_hits_row(hits, ROWS_SHEET, &studio->pieces.sheet_scroll, row, top, rows)) continue;
        const Piece *piece = &studio->project.pieces[index];
        const bool on = index == studio->selected;
        const ArgandRgba fg = on ? s->bright : s->text;
        if (on) argand_kit_fill(&ink, sx + 1, row, sw - 2, 1, s->raised);
        if (on) argand_kit_glyph(&ink, sx + 2, row, "\xe2\x80\xba", s->c, none);
        const ArgandKitType name = {.fg = fg, .max = name_w}, kind = {.fg = on ? s->text : s->dim, .max = kind_w}, words = {.fg = on ? s->text : s->dim, .max = words_w};
        if (on) (void)piece_name_paint(studio, &ink, name_x, row, name_w, fg);
        else argand_kit_type(&ink, name_x, row, piece->id, &name);
        argand_kit_type(&ink, kind_x, row, piece->op, &kind);
        int box[4];
        piece_box(studio, piece, box);
        argand_kit_textf(&ink, place_x, row, fg, "%d,%d", box[0], box[1]);
        argand_kit_textf(&ink, size_x, row, fg, "%d\xc3\x97%d", box[2], box[3]);
        if (words_w >= 8) { words_of(piece, false, line, sizeof line); argand_kit_type(&ink, words_x, row, line, &words); }
        if (moves(piece)) argand_kit_glyph(&ink, name_x - 1, row, "\xe2\x97\x86", s->d, none);
        argand_kit_hits_add(hits, &ink, sx + 1, row, sw - 2, 1, HIT_ROW, index);
        if (on) argand_kit_hits_chosen(hits, &ink);
    }
    paint_thumb(&ink, sx + sw - 2, top, rows, count, studio->pieces.sheet_scroll);
    static const char *const hints[] = {
        "up down: choose \xc2\xb7 enter: its details \xc2\xb7 r: name it \xc2\xb7 [ ]: back, forward \xc2\xb7 ctrl+d: copy \xc2\xb7 delete: remove \xc2\xb7 esc: close",
        "up down \xc2\xb7 enter: its details \xc2\xb7 r: name it \xc2\xb7 [ ]: back, forward \xc2\xb7 ctrl+d: copy \xc2\xb7 delete \xc2\xb7 esc: close",
        "enter: details \xc2\xb7 r: name \xc2\xb7 [ ]: back, forward \xc2\xb7 delete \xc2\xb7 esc: close", "enter \xc2\xb7 r: name \xc2\xb7 [ ] \xc2\xb7 delete \xc2\xb7 esc"};
    int says = 0;
    while (says < 3 && argand_kit_measure(hints[says], 0) > sw - 6) ++says;
    const ArgandKitType hint = {.fg = s->dim, .max = sw - 6};
    const char *const keys = studio->pieces.naming ? "type its name \xc2\xb7 enter keeps it \xc2\xb7 esc: as it was" : hints[says];
    argand_kit_type(&ink, sx + 3, sy + sh - 2, keys, &hint);
    argand_kit_hits_section(hits, SECTION_KEYS);
    argand_kit_key_hints(hits, &ink, sx + 3, sy + sh - 2, keys);
    return ARGAND_RESULT_OK;
}

ArgandResult pieces_sheet_event(void *state, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    Studio *studio = state;
    if (argand_event_phase(context) != ARGAND_EVENT_TARGET) return ARGAND_RESULT_OK;
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    reply->consume = true;
    if (argand_kit_key_pastes(event) || argand_kit_event_asks(event)) {     /* left to the host, which pastes */
        reply->consume = !argand_kit_key_pastes(event) && studio->pieces.naming;
        return ARGAND_RESULT_OK;
    }
    if (argand_kit_event_copies(event)) { reply->consume = false; return ARGAND_RESULT_OK; }
    ArgandCellPoint at = {0, 0};
    const bool positioned = argand_event_local_position(context, &at);
    const int count = studio->project.count;
    if (event->kind == ARGAND_EVENT_KEY && event->data.key.state != ARGAND_KEY_RELEASE) {
        const uint32_t code = event->data.key.key;
        const bool control = (event->data.key.modifiers & ARGAND_MOD_CONTROL) != 0;
        if (code == ARGAND_KEY_ESCAPE) { studio_escape(studio, event); return ARGAND_RESULT_OK; }
        if (argand_kit_key_tabs(event) && !argand_kit_keyboard().tab_off) { if (studio->pieces.naming) piece_naming_end(studio, true); reply->consume = studio->pieces.naming; return ARGAND_RESULT_OK; }
        if (studio->pieces.naming) {
            if (argand_kit_key_types(event)) reply->consume = false;  /* its text is the name */
            else (void)piece_naming_key(studio, event);
            return ARGAND_RESULT_OK;
        }
        if (code == 'l' && !control) studio->pieces.close = true;
        else if (code == ARGAND_KEY_UP || code == ARGAND_KEY_DOWN) {
            /* The ends are ends here: the list is whole, and in view. */
            const int row = chosen(studio) ? other_way(studio, studio->selected) + (code == ARGAND_KEY_DOWN ? 1 : -1) : code == ARGAND_KEY_DOWN ? 0 : count - 1;
            if (row >= 0 && row < count) studio_select(studio, other_way(studio, row));
        } else if (code == ARGAND_KEY_PAGE_UP || code == ARGAND_KEY_PAGE_DOWN || code == ARGAND_KEY_HOME || code == ARGAND_KEY_END) {
            const int page = studio->pieces.sheet_rows > 2 ? studio->pieces.sheet_rows - 1 : 1, from = chosen(studio) ? other_way(studio, studio->selected) : 0;
            int row = code == ARGAND_KEY_HOME ? 0 : code == ARGAND_KEY_END ? count - 1 : from + (code == ARGAND_KEY_PAGE_DOWN ? page : -page);
            row = row >= count ? count - 1 : row < 0 ? 0 : row;
            if (count) studio_select(studio, other_way(studio, row));
        } else if (code == ARGAND_KEY_ENTER) {
            if (chosen(studio)) { pieces_details(studio); studio->pieces.close = true; }
        } else if ((code == 'r' && !control) || code == ARGAND_KEY_F2) piece_naming_begin(studio);
        else if (code == '[' || code == ']' || code == ARGAND_KEY_DELETE || code == ARGAND_KEY_BACKSPACE ||
                 (control && (code == 'd' || code == 'z' || code == 'y' || code == 's' || code == 'q' || code == 'c')))
            studio_stage_key(studio, event);
    } else if (event->kind == ARGAND_EVENT_TEXT || event->kind == ARGAND_EVENT_PASTE) {
        if (studio->pieces.naming) piece_naming_text(studio, event->data.text.data, event->data.text.count);
    } else if (event->kind == ARGAND_EVENT_WHEEL) studio->pieces.sheet_scroll += event->data.wheel.dy * 3;
    else if (event->kind == ARGAND_EVENT_POINTER_DOWN && positioned) {
        const ArgandKitHit *hit = argand_kit_hits_at(&studio->pieces.hits, at.x, at.y);
        const int before = studio->selected;
        piece_naming_end(studio, true);
        if (!hit) studio->pieces.close = true;
        else if (hit->id == HIT_ROW && hit->data < studio->project.count) {
            if (hit->data == before) { pieces_details(studio); studio->pieces.close = true; }
            else studio_select(studio, hit->data);
        }
    }
    return ARGAND_RESULT_OK;
}
