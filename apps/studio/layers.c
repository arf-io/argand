/* What opens over Argand Stage: the All options sheet and the pickers.
 *
 * Both are layers pushed on the SDK's modal stack (argand_modal_push), with a
 * component of Argand Stage's own drawing as their content. The stack makes
 * each one a focus scope and gives the input to the top layer; a picker
 * opened from the sheet goes on top of it. Layers are pushed and removed
 * between frames, because the tree is busy while it delivers input. */
#include "connections.h"
#include "studio.h"

#include <argand/modal.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { HIT_TAB = 300, HIT_OPTION, HIT_CLOSE, HIT_INSIDE, HIT_DELETE, HIT_LOOK, HIT_OTHER_LOOKS };

/* ---- measure and layout shared by both layers ------------------------ */

static ArgandResult fill_measure(const void *state, ArgandMeasureContext *context, ArgandConstraints constraints, ArgandCellSize *preferred)
{
    (void)state; (void)context;
    *preferred = (ArgandCellSize){constraints.columns.bounded ? constraints.columns.max : 120, constraints.rows.bounded ? constraints.rows.max : 40};
    return ARGAND_RESULT_OK;
}

static ArgandResult no_layout(const void *state, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    (void)state; (void)context; (void)assigned;
    return ARGAND_RESULT_OK;
}

/* What just happened, over the glass a sheet lays on Argand Stage: without this an answer given while a sheet is open,
 * a save's above all, could not be read until it was closed. */
static void sheet_status(const Studio *studio, const ArgandKitInk *ink)
{
    if (!status_fresh(studio, ink->now)) return;
    const ArgandKitStory *s = argand_kit_now();
    argand_kit_clear(ink, 0, argand_kit_h(ink) - 1, argand_kit_w(ink), 1, s->ink);
    status_lines(ink, studio->status, studio->status_bad ? s->bad : s->text);
}

/* How far a list of so many lines is scrolled in a room of so many: as it was, or just as far as its focus needs. Moving
 * the pointer over what is shown never moves the list under it. */
static int list_follow(int scroll, int focus, int height, int room, int lines)
{
    if (focus + height > scroll + room) scroll = focus + height - room;
    if (focus < scroll) scroll = focus;
    if (scroll > lines - room) scroll = lines - room;
    return scroll < 0 ? 0 : scroll;
}

/* The same, brought to its focus only when that, the list or its room is another: else it stays where the wheel or Tab put it. */
static int list_at(Followed *was, int scroll, int focus, int height, int room, int lines)
{
    if (follows(was, focus, lines, room)) return list_follow(scroll, focus, height, room, lines);
    if (scroll > lines - room) scroll = lines - room;
    return scroll < 0 ? 0 : scroll;
}

/* Tab goes from thing to thing in a sheet: what it meant there before, it means only while that is turned off. */
static bool tab_goes(const ArgandEvent *event) { return argand_kit_key_tabs(event) && !argand_kit_keyboard().tab_off; }

/* A list that shows something of the chosen row beside it, which comes right after that row: Tab goes over the rows and
 * chooses none, or it would never leave the last one's behind. A key that is about a row is about the one Tab is on. */
static bool tab_row(Studio *studio, ArgandNodeId node, int *focus)
{
    ArgandFocusStop stop;
    if (!tab_on(studio, node, &stop) || (stop.id != HIT_OPTION && stop.id != HIT_DELETE) || *focus == (int)stop.data) return false;
    *focus = (int)stop.data;
    return true;
}

/* ---- the All options sheet ------------------------------------------- */

static int layer_counts(Studio *studio, int counts[LAYER_COUNT])
{
    memset(counts, 0, sizeof(int) * LAYER_COUNT);
    if (studio->selected < 0 || studio->selected >= studio->project.count) return 0;
    const Op *op;
    desk_target(studio, &op);
    if (!op) return 0;
    int common_count = 0, total = 0;
    const Field *common = op->element ? vocab_common(&common_count) : NULL;
    for (int i = 0; i < op->field_count; ++i) ++counts[field_layer(&op->fields[i])], ++total;
    for (int i = 0; i < common_count; ++i) ++counts[field_layer(&common[i])], ++total;
    return total;
}

static void sheet_rect(int w, int h, int *sx, int *sy, int *sw, int *sh)
{
    *sw = w - 6 < 150 ? w - 6 : 150;
    *sh = h - 4;
    *sx = (w - *sw) / 2;
    *sy = 2;
}

static ArgandResult options_paint(const void *state, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    Studio *studio = (Studio *)state;
    const ArgandKitStory *s = argand_kit_now();
    ArgandKitInk ink = argand_kit_ink(paint, assigned);
    const int w = argand_kit_w(&ink), h = argand_kit_h(&ink);
    argand_kit_hits_clear(&studio->options_hits);
    /* What is beneath stays in view, quietly. */
    argand_kit_glass(&ink, 0, 0, w, h, s->ink, 0.55);
    if (studio->selected < 0 || studio->selected >= studio->project.count) return ARGAND_RESULT_OK;
    int sx, sy, sw, sh;
    sheet_rect(w, h, &sx, &sy, &sw, &sh);
    argand_kit_clear(&ink, sx, sy, sw, sh, s->deep);
    argand_kit_hits_area(&studio->options_hits, &ink, sx, sy, sw, sh, HIT_INSIDE, 0);
    const ArgandKitFrame frame = {.line = s->line, .line_to = argand_kit_mix(s->line, s->c, 0.5), .sheen = argand_kit_alpha(s->bright, 0.7), .sheen_at = ink.t * 0.05};
    argand_kit_frame(&ink, sx, sy, sw, sh, &frame);
    const Piece *piece = &studio->project.pieces[studio->selected];
    const Op *op;
    char **target = desk_target(studio, &op);
    char id[48] = "";
    char *text = sj_get(*target, "id");
    if (!text || !sj_string(text, id, sizeof id)) snprintf(id, sizeof id, "%s", piece->id);
    free(text);
    int x = sx + 3;
    x += argand_kit_spaced(&ink, x, sy + 1, "ALL OPTIONS", s->dim) + 3;
    x += argand_kit_text(&ink, x, sy + 1, id, s->bright) + 2;
    if (op) {
        x += argand_kit_text(&ink, x, sy + 1, op->name, s->c) + 2;
        const ArgandKitType help = {.fg = s->dim, .max = sx + sw - 12 - x};
        argand_kit_type(&ink, x, sy + 1, op->help, &help);
    }
    argand_kit_text(&ink, sx + sw - 8, sy + 1, "esc \xc3\x97", s->dim);
    argand_kit_hits_add(&studio->options_hits, &ink, sx + sw - 8, sy + 1, 5, 1, HIT_CLOSE, 0);
    /* The layers, as tabs. */
    int counts[LAYER_COUNT];
    layer_counts(studio, counts);
    x = sx + 3;
    for (int i = 0; i < LAYER_COUNT; ++i) {
        char tab[32];
        snprintf(tab, sizeof tab, " %s %d ", layer_names[i], counts[i]);
        const bool on = studio->options.layer == i;
        const int n = argand_kit_measure(tab, 0);
        argand_kit_fill(&ink, x, sy + 3, n, 1, on ? argand_kit_alpha(s->c, 0.92) : argand_kit_alpha(s->raised, counts[i] ? 0.9 : 0.4));
        argand_kit_text(&ink, x, sy + 3, tab, on ? s->ink : counts[i] ? s->text : s->faint);
        argand_kit_hits_add(&studio->options_hits, &ink, x, sy + 3, n, 1, HIT_TAB, i);
        x += n + 1;
    }
    Form *form = &studio->options;
    form_build(studio, form);
    form_paint(studio, form, &ink, sx + 1, sy + 5, sw - 2, sh - 8, &studio->options_hits, sw >= 100);
    const ArgandKitType hint = {.fg = s->faint, .max = sw - 6};
    const char *const keys = !argand_kit_keyboard().tab_off
            ? (sw >= 131 ? "tab: next \xc2\xb7 enter: edit or open \xc2\xb7 drag or arrows: change a number \xc2\xb7 + adds a row \xc2\xb7 delete: back to default \xc2\xb7 esc: close"
               : sw >= 103 ? "tab: next \xc2\xb7 enter: edit or open \xc2\xb7 drag or arrows: a number \xc2\xb7 + adds \xc2\xb7 delete: default \xc2\xb7 esc"
                 : "tab: next \xc2\xb7 enter: edit \xc2\xb7 delete: default \xc2\xb7 esc: close")
            : sw >= 131 ? "tab: next layer \xc2\xb7 enter: edit or open \xc2\xb7 drag or arrows: change a number \xc2\xb7 + adds a row \xc2\xb7 delete: back to default \xc2\xb7 esc: close"
            : sw >= 103 ? "tab: next layer \xc2\xb7 enter: edit or open \xc2\xb7 drag or arrows: a number \xc2\xb7 + adds \xc2\xb7 delete: default \xc2\xb7 esc"
              : "tab: next layer \xc2\xb7 enter: edit \xc2\xb7 delete: default \xc2\xb7 esc: close";
    argand_kit_type(&ink, sx + 3, sy + sh - 2, keys, &hint);
    argand_kit_hits_section(&studio->options_hits, SECTION_KEYS);
    argand_kit_key_hints(&studio->options_hits, &ink, sx + 3, sy + sh - 2, keys);
    sheet_status(studio, &ink);
    return ARGAND_RESULT_OK;
}

static void next_layer(Studio *studio, int direction)
{
    int counts[LAYER_COUNT];
    layer_counts(studio, counts);
    for (int k = 1; k <= LAYER_COUNT; ++k) {
        const int layer = (studio->options.layer + direction * k + LAYER_COUNT * 2) % LAYER_COUNT;
        if (counts[layer]) { studio->options.layer = layer; break; }
    }
    studio->options.focus = -1;
    studio->options.scroll = 0;
}

static ArgandResult options_event(void *state, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    Studio *studio = state;
    if (argand_event_phase(context) != ARGAND_EVENT_TARGET) return ARGAND_RESULT_OK;
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    if (argand_kit_key_pastes(event)) return ARGAND_RESULT_OK;     /* left to the host, which pastes */
    if (argand_kit_event_asks(event)) { reply->consume = studio->editing && studio->edit_form == &studio->options; return ARGAND_RESULT_OK; }
    reply->consume = true;
    ArgandCellPoint at = {0, 0};
    const bool positioned = argand_event_local_position(context, &at);
    Form *form = &studio->options;
    switch (event->kind) {
    case ARGAND_EVENT_KEY: {
        if (event->data.key.state == ARGAND_KEY_RELEASE) break;
        /* What is being typed is kept, and Tab goes on; it stays with a value that cannot be. */
        if (tab_goes(event)) { reply->consume = studio->editing && studio->edit_form == form && !form_commit(studio, true); break; }
        const uint32_t code = event->data.key.key;
        const bool editing = studio->editing && studio->edit_form == form;
        const bool control = (event->data.key.modifiers & ARGAND_MOD_CONTROL) != 0;
        if (control && code == 'c' && !editing && form_copy(studio, form)) break;
        if (control && code == 'x' && !editing) { (void)form_cut(studio, form); break; }
        if (control && (code == 'q' || (code == 'c' && !editing))) {
            (void)form_commit(studio, false);
            (void)studio_leave(studio, LEAVE_QUIT, 0, NULL, NULL, false);
            break;
        }
        if (control && code == 's') { studio_save_asked(studio); break; }
        if (code == ARGAND_KEY_ESCAPE) { studio_escape(studio, event); break; }
        if (code == ARGAND_KEY_TAB && !editing) { next_layer(studio, (event->data.key.modifiers & ARGAND_MOD_SHIFT) ? -1 : 1); break; }
        form_key(studio, form, event);
        /* While editing, and for the key that starts an edit, the character comes as text. */
        if ((editing || (studio->editing && studio->edit_form == form)) && argand_kit_key_types(event)) reply->consume = false;
        break;
    }
    case ARGAND_EVENT_COPY: case ARGAND_EVENT_CUT: case ARGAND_EVENT_SELECT_ALL: {
        const ArgandEvent chord = copying_key(event);
        reply->consume = studio->editing && studio->edit_form == form ? form_key(studio, form, &chord)
                         : event->kind == ARGAND_EVENT_COPY ? form_copy(studio, form) : event->kind == ARGAND_EVENT_CUT && form_cut(studio, form);
        break;
    }
    case ARGAND_EVENT_TEXT:
        if (studio->editing && studio->edit_form == form) form_text(studio, event->data.text.data, event->data.text.count);
        break;
    case ARGAND_EVENT_PASTE:
        if (!form_paste(studio, form, event->data.text.data, event->data.text.count)) studio_status(studio, false, "Choose a value first: a paste goes into it.");
        break;
    case ARGAND_EVENT_POINTER_DOWN: {
        if (!positioned) break;
        reply->capture = ARGAND_CAPTURE_TAKE;
        const ArgandKitHit *hit = argand_kit_hits_at(&studio->options_hits, at.x, at.y);
        if (studio->editing && studio->edit_form == form && (!hit || hit->id != form_hit())) (void)form_commit(studio, false);
        if (!hit || hit->id == HIT_CLOSE) { studio->close_options = true; break; }
        if (hit->id == HIT_TAB) { form->layer = hit->data; form->focus = -1; form->scroll = 0; }
        else if (hit->id == form_hit()) form_press(studio, form, hit->data, at.x, at.y, (event->data.pointer.button & ARGAND_BUTTON_SECONDARY) != 0);
        break;
    }
    case ARGAND_EVENT_POINTER_MOVE:
        if (studio->drag == DRAG_SCRUB && studio->scrub_form == form && positioned) form_scrub(studio, at.x);
        else if (studio->drag == DRAG_SLIDE && studio->scrub_form == form && positioned) form_slide(studio, at.x);
        break;
    case ARGAND_EVENT_POINTER_UP:
        reply->capture = ARGAND_CAPTURE_RELEASE;
        if (studio->drag == DRAG_SCRUB && studio->scrub_form == form) { studio->drag = DRAG_NONE; form_release(studio, at.x); }
        else if (studio->drag == DRAG_SLIDE) {
            if (studio->scrub_form == form && positioned) form_slide(studio, at.x);
            studio->drag = DRAG_NONE;
            edits_release(studio);
        }
        break;
    case ARGAND_EVENT_POINTER_CANCEL: case ARGAND_EVENT_HOST_CANCEL:
        if (studio->drag == DRAG_SCRUB || studio->drag == DRAG_SLIDE) studio->drag = DRAG_NONE;
        edits_release(studio);
        break;
    case ARGAND_EVENT_WHEEL: {
        if (!positioned) break;
        const ArgandKitHit *hit = argand_kit_hits_at(&studio->options_hits, at.x, at.y);
        form_wheel(studio, form, hit && hit->id == form_hit() ? (hit->data >> 8) & 0xffff : -1, event->data.wheel.dy);
        break;
    }
    default: break;
    }
    return ARGAND_RESULT_OK;
}

static const ArgandComponentOps options_ops = {.measure = fill_measure, .layout = no_layout, .paint = options_paint, .event = options_event};

/* ---- the picker ------------------------------------------------------ */

static int picker_matches(Studio *studio, int *indexes, int capacity)
{
    const int n = picker_count(studio, &studio->picker_row);
    int count = 0;
    for (int i = 0; i < n && count < capacity; ++i) {
        char label[64], json[160];
        if (!picker_option(studio, &studio->picker_row, i, label, sizeof label, json, sizeof json)) continue;
        /* What the component would refuse as it stands is not offered. */
        if (i < 320 && studio->picker_refused[i]) continue;
        bool match = true;
        if (studio->picker_filter[0]) {
            match = false;
            for (const char *p = label; *p && !match; ++p) {
                size_t k = 0;
                while (studio->picker_filter[k] && p[k] && (p[k] | 0x20) == (studio->picker_filter[k] | 0x20)) ++k;
                match = !studio->picker_filter[k];
            }
        }
        if (match) indexes[count++] = i;
    }
    return count;
}

/* Help in whole lines of at most room columns (at spaces); the lines used. */
int words_in_lines(const char *text, int room, char lines[][240], int capacity)
{
    int n = 0;
    for (const char *p = text; *p && n < capacity;) {
        int k = 0, last = -1;
        while (p[k] && k < room) { if (p[k] == ' ') last = k; ++k; }
        if (p[k] && last > 0) k = last;
        snprintf(lines[n++], 240, "%.*s", k, p);
        p += k;
        while (*p == ' ') ++p;
    }
    return n;
}

/* The colours of a palette a list offers by name: its ground and its accents. */
static bool option_colors(const Row *row, const char *label, ArgandRgba out[6])
{
    static const char *const fields[] = {"colors", "palette", "to"};
    static const int roles[6] = {ARGAND_PAGE_INK, ARGAND_PAGE_A, ARGAND_PAGE_B, ARGAND_PAGE_C, ARGAND_PAGE_D, ARGAND_PAGE_E};
    ArgandPagePalette page;
    bool palette = false;
    for (size_t k = 0; row->field && k < sizeof fields / sizeof fields[0]; ++k) palette = palette || !strcmp(row->field->name, fields[k]);
    if (!palette || !project_palette(label, &page)) return false;
    for (int k = 0; k < 6; ++k) out[k] = page.roles[roles[k]];
    return true;
}

static ArgandResult picker_paint(const void *state, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    Studio *studio = (Studio *)state;
    const ArgandKitStory *s = argand_kit_now();
    const ArgandRgba none = {0, 0, 0, 0};
    ArgandKitInk ink = argand_kit_ink(paint, assigned);
    const int w = argand_kit_w(&ink), h = argand_kit_h(&ink);
    argand_kit_hits_clear(&studio->picker_hits);
    static int indexes[320];
    const int n = picker_matches(studio, indexes, 320), total = picker_count(studio, &studio->picker_row);
    int bw = 22;
    bool helped = false;
    for (int k = 0; k < n; ++k) {
        char label[64], json[160], help[240];
        picker_option(studio, &studio->picker_row, indexes[k], label, sizeof label, json, sizeof json);
        if (argand_kit_measure(label, 0) + 6 > bw) bw = argand_kit_measure(label, 0) + 6;
        helped = helped || picker_help(studio, &studio->picker_row, indexes[k], help, sizeof help);
    }
    /* Room for the count of values the element does not take as it stands. */
    int withheld = 0;
    for (int i = 0; i < total && i < 320; ++i) withheld += studio->picker_refused[i];
    char note[80] = "";
    if (withheld) snprintf(note, sizeof note, " %d not taken with these options ", withheld);
    if (withheld && bw < argand_kit_measure(note, 0) + 4) bw = argand_kit_measure(note, 0) + 4;
    /* Room for a line of help under the list, and for the search hint of a long list. */
    if (helped && bw < 56) bw = 56;
    if (total > 12 && bw < 40) bw = 40;
    if (bw > w - 4) bw = w - 4;
    /* As many lines as the longest help takes. */
    int extra = 0;
    for (int k = 0; helped && k < n; ++k) {
        char help[240], lines[8][240];
        if (picker_help(studio, &studio->picker_row, indexes[k], help, sizeof help)) {
            const int used = words_in_lines(help, (bw > w - 4 ? w - 4 : bw) - 4, lines, 8) + 1;
            if (used > extra) extra = used;
        }
    }
    const int rows = n < 1 ? 1 : n, list_h = rows + 1 + extra < h - 6 ? rows : h - 7 - extra;
    const int bh = list_h + 4 + extra;
    int bx = studio->picker_x, by = studio->picker_y + 1;
    if (bx + bw > w - 1) bx = w - 1 - bw;
    if (by + bh > h - 1) by = studio->picker_y - bh;
    if (by < 1) by = 1;
    if (bx < 1) bx = 1;
    argand_kit_clear(&ink, bx, by, bw, bh, s->raised);
    argand_kit_hits_area(&studio->picker_hits, &ink, bx, by, bw, bh, HIT_INSIDE, 0);
    const ArgandKitFrame frame = {.line = s->c, .line_to = s->b};
    argand_kit_frame(&ink, bx, by, bw, bh, &frame);
    /* The filter. */
    argand_kit_glyph(&ink, bx + 2, by + 1, "/", s->faint, none);
    const ArgandKitType typed = {.fg = studio->picker_filter[0] ? s->bright : s->faint, .max = bw - 6};
    argand_kit_type(&ink, bx + 4, by + 1, studio->picker_filter[0] ? studio->picker_filter : total > 12 ? "type to search" : studio->picker_row.label, &typed);
    if (total > 12) argand_kit_textf(&ink, bx + bw - 12, by + 1, s->faint, "%3d of %d", n, total);
    if (studio->picker_focus >= n) studio->picker_focus = n - 1;
    if (studio->picker_focus < 0) studio->picker_focus = 0;
    studio->picker_scroll = list_at(&studio->followed[FOLLOW_PICKER], studio->picker_scroll, studio->picker_focus, 1, list_h, n);
    char *current = form_value(studio, &studio->picker_row);
    for (int k = 0; k < n; ++k) {
        char label[64], json[160];
        const int ry = by + 3 + k - studio->picker_scroll;
        if (!argand_kit_hits_row(&studio->picker_hits, ROWS_SHEET, &studio->picker_scroll, ry, by + 3, list_h)) continue;
        picker_option(studio, &studio->picker_row, indexes[k], label, sizeof label, json, sizeof json);
        const bool focus = k == studio->picker_focus, chosen = current && !strcmp(current, json);
        if (focus) argand_kit_fill(&ink, bx + 1, ry, bw - 2, 1, argand_kit_alpha(s->c, 0.9));
        argand_kit_glyph(&ink, bx + 2, ry, chosen ? "\xe2\x97\x8f" : " ", focus ? s->ink : s->c, none);
        const ArgandKitType label_type = {.fg = focus ? s->ink : s->text, .max = bw - 6};
        const int end = bx + 4 + argand_kit_type(&ink, bx + 4, ry, label, &label_type);
        ArgandRgba chips[6];
        if (end < bx + bw - 15 && option_colors(&studio->picker_row, label, chips))
            for (int c = 0; c < 6; ++c) argand_kit_fill(&ink, bx + bw - 14 + c * 2, ry, 2, 1, chips[c]);
        argand_kit_hits_add(&studio->picker_hits, &ink, bx + 1, ry, bw - 2, 1, HIT_OPTION, k);
        if (focus && (k || !studio->picker_filter[0])) argand_kit_hits_chosen(&studio->picker_hits, &ink);
        else if (focus) argand_kit_hits_unchosen(&ink);
    }
    if (!n) {
        const ArgandKitType quiet = {.fg = s->dim, .max = bw - 4};
        argand_kit_type(&ink, bx + 2, by + 3, bw < 26 ? "No such name." : "Nothing by that name.", &quiet);
    }
    /* What the focused option is, in two lines. */
    char help[240];
    if (helped && n && picker_help(studio, &studio->picker_row, indexes[studio->picker_focus], help, sizeof help)) {
        const int hy = by + bh - extra, room = bw - 4;
        for (int x = bx + 1; x < bx + bw - 1; ++x) argand_kit_glyph(&ink, x, hy - 1, "\xe2\x94\x80", s->line, none);
        char lines[8][240];
        const int count = words_in_lines(help, room, lines, 8);
        for (int line = 0; line < count; ++line) argand_kit_text(&ink, bx + 2, hy + line, lines[line], s->dim);
    }
    free(current);
    /* How many values the element does not take as it stands, said on the frame. */
    if (withheld) argand_kit_text(&ink, bx + 2, by + bh - 1, note, s->dim);
    sheet_status(studio, &ink);
    return ARGAND_RESULT_OK;
}

static void pick(Studio *studio, int k)
{
    static int indexes[320];
    const int n = picker_matches(studio, indexes, 320);
    if (k < 0 || k >= n) return;
    char label[64], json[160];
    if (!picker_option(studio, &studio->picker_row, indexes[k], label, sizeof label, json, sizeof json)) return;
    const Row row = studio->picker_row;
    studio->close_picker = true;
    form_pick(studio, &row, json);
}

static ArgandResult picker_event(void *state, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    Studio *studio = state;
    if (argand_event_phase(context) != ARGAND_EVENT_TARGET) return ARGAND_RESULT_OK;
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    if (argand_kit_key_pastes(event)) return ARGAND_RESULT_OK;     /* left to the host, which pastes */
    if (argand_kit_event_asks(event)) { reply->consume = true; return ARGAND_RESULT_OK; }
    reply->consume = true;
    ArgandCellPoint at = {0, 0};
    const bool positioned = argand_event_local_position(context, &at);
    if (studio_save_key(studio, event)) return ARGAND_RESULT_OK;
    switch (event->kind) {
    case ARGAND_EVENT_KEY: {
        if (event->data.key.state == ARGAND_KEY_RELEASE) break;
        const uint32_t code = event->data.key.key;
        if (tab_goes(event)) reply->consume = false;
        else if (code == ARGAND_KEY_ESCAPE) studio_escape(studio, event);
        else if (code == ARGAND_KEY_UP) --studio->picker_focus;
        else if (code == ARGAND_KEY_DOWN) ++studio->picker_focus;
        else if (code == ARGAND_KEY_ENTER) pick(studio, studio->picker_focus);
        else if (field_key(studio, event, studio->picker_filter)) studio->picker_focus = 0;
        else if (code == ARGAND_KEY_BACKSPACE) {
            text_drop_last(studio->picker_filter);
        } else if (argand_kit_key_types(event)) reply->consume = false;  /* its text filters */
        break;
    }
    case ARGAND_EVENT_COPY: case ARGAND_EVENT_CUT: case ARGAND_EVENT_SELECT_ALL: {
        const ArgandEvent chord = copying_key(event);
        reply->consume = field_key(studio, &chord, studio->picker_filter);
        break;
    }
    case ARGAND_EVENT_TEXT: case ARGAND_EVENT_PASTE:
        field_take(studio->picker_filter, sizeof studio->picker_filter, event->data.text.data, event->data.text.count);
        studio->picker_focus = 0;
        break;
    case ARGAND_EVENT_POINTER_DOWN: {
        if (!positioned) break;
        const ArgandKitHit *hit = argand_kit_hits_at(&studio->picker_hits, at.x, at.y);
        if (!hit) studio->close_picker = true;
        else if (hit->id == HIT_OPTION) pick(studio, hit->data);
        break;
    }
    case ARGAND_EVENT_POINTER_MOVE: {
        if (!positioned) break;
        const ArgandKitHit *hit = argand_kit_hits_at(&studio->picker_hits, at.x, at.y);
        if (hit && hit->id == HIT_OPTION) studio->picker_focus = hit->data;
        break;
    }
    case ARGAND_EVENT_WHEEL: studio->picker_focus += event->data.wheel.dy; break;
    default: break;
    }
    return ARGAND_RESULT_OK;
}

static const ArgandComponentOps colors_ops = {.measure = fill_measure, .layout = no_layout, .paint = colors_paint, .event = colors_event};
static const ArgandComponentOps picker_ops = {.measure = fill_measure, .layout = no_layout, .paint = picker_paint, .event = picker_event};

/* ---- the samples ----------------------------------------------------- */

/* The chosen one, running beside the list, with its other looks. */
static void samples_show(Studio *studio, ArgandTimeUs now)
{
    const int own = json_sample_count(), at = studio->samples_focus;
    board_show(at >= own ? BOARD_EXAMPLE : BOARD_SAMPLE, at >= own ? at - own : at, &studio->project, now);
}

static ArgandResult samples_paint(const void *state, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    Studio *studio = (Studio *)state;
    const ArgandKitStory *s = argand_kit_now();
    ArgandKitInk ink = argand_kit_ink(paint, assigned);
    const int w = argand_kit_w(&ink), h = argand_kit_h(&ink);
    argand_kit_hits_clear(&studio->picker_hits);
    argand_kit_glass(&ink, 0, 0, w, h, s->ink, 0.6);
    const int n = sample_count();
    const int sw = w - 4, sh = h - 2, sx = 2, sy = 1;
    argand_kit_clear(&ink, sx, sy, sw, sh, s->deep);
    argand_kit_hits_area(&studio->picker_hits, &ink, sx, sy, sw, sh, HIT_INSIDE, 0);
    const ArgandKitFrame frame = {.line = s->line, .line_to = argand_kit_mix(s->line, s->c, 0.5), .sheen = argand_kit_alpha(s->bright, 0.7), .sheen_at = ink.t * 0.05};
    argand_kit_frame(&ink, sx, sy, sw, sh, &frame);
    const int title = argand_kit_spaced(&ink, sx + 3, sy + 1, "SAMPLES", s->dim);
    const ArgandKitType sub = {.fg = s->faint, .max = sw - title - 9};
    argand_kit_type(&ink, sx + 6 + title, sy + 1, "complete screens, made only of what Argand Stage edits", &sub);
    if (studio->samples_focus < 0) studio->samples_focus = 0;
    if (studio->samples_focus >= n) studio->samples_focus = n - 1;
    const int list_w = 24;
    /* A row apart when they fit so, else one a line, scrolled to keep the focused one in view; the Gallery's screens after a heading. */
    const int gallery = sample_count() - example_count();
    const int room = sh - 5, step = (n + 1) * 2 <= room ? 2 : 1;
    const int lines = (n + 1) * step;
    const int focus_line = (studio->samples_focus + (studio->samples_focus >= gallery)) * step;
    const int first_line = studio->samples_scroll = list_at(&studio->followed[FOLLOW_SAMPLES], studio->samples_scroll, focus_line, step, room, lines);
    char chosen_slug[48] = "";
    argand_kit_hits_apart(&studio->picker_hits, ROWS_APART);
    for (int i = 0; i < n; ++i) {
        char slug[48], name[64], note[1024];
        if (!sample_info(i, slug, sizeof slug, name, sizeof name, note, sizeof note)) continue;
        const int at = (i + (i >= gallery)) * step - first_line;
        if (i == gallery && at - step >= 0 && at - step < room) argand_kit_spaced(&ink, sx + 2, sy + 3 + at - step, "GALLERY", s->faint);
        const int ry = sy + 3 + at;
        const bool focus = i == studio->samples_focus;
        if (focus) snprintf(chosen_slug, sizeof chosen_slug, "%s", slug);
        if (!argand_kit_hits_row(&studio->picker_hits, ROWS_SHEET, &studio->samples_scroll, at, 0, room)) continue;
        if (focus) argand_kit_fill(&ink, sx + 1, ry, list_w, 1, argand_kit_alpha(s->c, 0.9));
        argand_kit_text(&ink, sx + 3, ry, name, focus ? s->ink : s->text);
        argand_kit_hits_add(&studio->picker_hits, &ink, sx + 1, ry, list_w, 1, HIT_OPTION, i);
        if (focus) argand_kit_hits_chosen(&studio->picker_hits, &ink);
    }
    /* The focused one itself, running, and in other colours and looks. */
    const int nx = sx + list_w + 4, nw = sx + sw - 3 - nx;
    if (nw >= 20) {
        const int own = json_sample_count();
        const bool example = studio->samples_focus >= own;
        samples_show(studio, ink.now);
        argand_kit_hits_section(&studio->picker_hits, ROWS_SHEET + focus_line * ROWS_APART + 1);
        board_paint(&ink, nx, sy + 3, nw, sh - 6, &studio->picker_hits, HIT_LOOK, HIT_OTHER_LOOKS);
        char line[240];
        snprintf(line, sizeof line, "enter or a click opens it%s \xc2\xb7 right: other looks \xc2\xb7 --sample %s", example ? " \xc2\xb7 p places it on this screen" : "", chosen_slug);
        const ArgandKitType how = {.fg = s->dim, .max = nw};
        argand_kit_type(&ink, nx, sy + sh - 2, line, &how);
        const ArgandKitInk foot = argand_kit_sub(&ink, nx, sy + sh - 2, nw, 1);
        argand_kit_hits_section(&studio->picker_hits, SECTION_KEYS);
        argand_kit_key_hints(&studio->picker_hits, &foot, 0, 0, line);
    }
    sheet_status(studio, &ink);
    return ARGAND_RESULT_OK;
}

static ArgandResult samples_event(void *state, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    Studio *studio = state;
    if (argand_event_phase(context) != ARGAND_EVENT_TARGET) return ARGAND_RESULT_OK;
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    if (argand_kit_key_pastes(event) || argand_kit_event_asks(event)) return ARGAND_RESULT_OK;     /* left to the host, which pastes */
    reply->consume = true;
    ArgandCellPoint at = {0, 0};
    const bool positioned = argand_event_local_position(context, &at);
    if (studio_save_key(studio, event)) return ARGAND_RESULT_OK;
    if (event->kind == ARGAND_EVENT_KEY && event->data.key.state != ARGAND_KEY_RELEASE) {
        const uint32_t code = event->data.key.key;
        if (tab_goes(event)) reply->consume = false;
        else if (code == ARGAND_KEY_ESCAPE) studio_escape(studio, event);
        else if (tab_row(studio, studio->samples_node, &studio->samples_focus) && code == ARGAND_KEY_RIGHT) { samples_show(studio, studio->now); (void)board_key(code); }
        else if ((board_focused() >= 0 || code == ARGAND_KEY_RIGHT) && board_key(code)) { }
        else if (code == ARGAND_KEY_UP) --studio->samples_focus;
        else if (code == ARGAND_KEY_DOWN) ++studio->samples_focus;
        else if (code == ARGAND_KEY_ENTER) { board_choose(board_focused()); (void)studio_leave(studio, LEAVE_SAMPLE, studio->samples_focus, NULL, NULL, false); }
        else if (code == 'p' && studio->samples_focus >= json_sample_count()) studio->close_samples = board_place(studio, board_focused());
    } else if (event->kind == ARGAND_EVENT_POINTER_MOVE && positioned) {
        const ArgandKitHit *hit = argand_kit_hits_at(&studio->picker_hits, at.x, at.y);
        if (hit && hit->id == HIT_LOOK) board_focus(hit->data);
        else if (hit && hit->id == HIT_OPTION) studio->samples_focus = hit->data;
    } else if (event->kind == ARGAND_EVENT_WHEEL && positioned) {
        const ArgandKitHit *hit = argand_kit_hits_at(&studio->picker_hits, at.x, at.y);
        if (hit && hit->id == HIT_LOOK) board_scroll(event->data.wheel.dy);
        else studio->samples_focus += event->data.wheel.dy;
    } else if (event->kind == ARGAND_EVENT_POINTER_DOWN && positioned) {
        const ArgandKitHit *hit = argand_kit_hits_at(&studio->picker_hits, at.x, at.y);
        if (!hit) studio->close_samples = true;
        else if (hit->id == HIT_OTHER_LOOKS) board_shuffle(studio->now);
        else if (hit->id == HIT_LOOK) {
            studio_press(studio, at);
            board_choose(hit->data);
            (void)studio_leave(studio, LEAVE_SAMPLE, studio->samples_focus, NULL, NULL, false);
        } else if (hit->id == HIT_OPTION) {
            studio->samples_focus = hit->data;
            studio_press(studio, at);
            board_choose(-1);
            (void)studio_leave(studio, LEAVE_SAMPLE, hit->data, NULL, NULL, false);
        }
    }
    return ARGAND_RESULT_OK;
}

static const ArgandComponentOps samples_ops = {.measure = fill_measure, .layout = no_layout, .paint = samples_paint, .event = samples_event};

/* ---- the menu --------------------------------------------------------- */

/* Every function of the top bar, in the bar's order from the left: what it is called, what it does, its key.
 * A window under 140 columns has no button for some of them, and nobody finds a key they were not told of. */
enum { MENU_TAB = 1000, MENU_MARK, MENU_FINGER };
static const struct { int function; const char *name, *does, *key; } menu_rows[] = {
    {BUTTON_IMPORT, "import", "open a program's source as a screen", "i"},
    {BUTTON_PACKS, "packs", "ready components to preview and place", "p"},
    {BUTTON_LIBRARY, "library", "your saved screens and their history", "ctrl+l"},
    {BUTTON_SAMPLES, "samples", "complete screens to open and take apart", "ctrl+o"},
    {BUTTON_SAVE, "save", "keep this screen in the library", "ctrl+s"},
    {BUTTON_SAVE_AS, "save as", "keep it under another name, as a screen of its own", ""},
    {BUTTON_EXPORT, "export", "write this screen as a program in five languages", "ctrl+e"},
    {BUTTON_CODE, "code", "the program this screen is, as you change it", "c"},
    /* Three settings of the person's, kept for every program of the kit: a press gives the next choice, and the menu stays. */
    {MENU_TAB, "tab key", NULL, NULL},
    {MENU_MARK, "tab mark", NULL, NULL},
    {MENU_FINGER, "finger", NULL, NULL},
    {BUTTON_HELP, "help", "every key and what it does", "?"},
};
enum { MENU_ROWS = (int)(sizeof menu_rows / sizeof menu_rows[0]) };

/* What a setting's row says as it stands. */
static void menu_said(int i, const char **does, const char **key)
{
    *does = menu_rows[i].does;
    *key = menu_rows[i].key;
    const ArgandKitKeyboard now = argand_kit_keyboard();
    if (menu_rows[i].function == MENU_TAB) {
        *does = now.tab_off ? "it does what it did in each place before" : "it goes to everything that can be clicked";
        *key = now.tab_off ? "off" : "on";
    } else if (menu_rows[i].function == MENU_MARK) {
        *does = now.mark == ARGAND_FOCUS_MARK_NONE ? "what tab is on is not shown" : now.mark == ARGAND_FOCUS_MARK_FILL ? "what tab is on is filled"
                : now.mark == ARGAND_FOCUS_MARK_EDGE ? "what tab is on has a thick frame" : "what tab is on has a thin frame, or is filled when small";
        *key = argand_kit_keyboard_value("focus-mark");
    } else if (menu_rows[i].function == MENU_FINGER) {
        *does = now.finger == 1 ? "a key named on the screen is as large as it is drawn" : "how large a named key is for a finger, in pixels";
        *key = now.finger == 1 ? "as drawn" : argand_kit_keyboard_value("finger");
    }
}

static bool menu_sets(Studio *studio, int function)
{
    static const char *const next[] = {[ARGAND_FOCUS_MARK_AUTOMATIC] = "strong", [ARGAND_FOCUS_MARK_EDGE] = "fill", [ARGAND_FOCUS_MARK_FILL] = "none", [ARGAND_FOCUS_MARK_NONE] = "calm"};
    const ArgandKitKeyboard now = argand_kit_keyboard();
    if (function == MENU_TAB) (void)argand_kit_keyboard_take("tab", now.tab_off ? "on" : "off");
    else if (function == MENU_MARK) (void)argand_kit_keyboard_take("focus-mark", next[now.mark]);
    else if (function == MENU_FINGER)       /* one in between, from the file or an option, goes on to the next larger */
        (void)argand_kit_keyboard_take("finger", now.finger == 0 ? "64" : now.finger < 44 ? "44" : now.finger < 64 ? "64" : now.finger < 88 ? "88" : "1");
    else return false;
    if (!argand_kit_keyboard_keep()) studio_status(studio, false, "Set for now. There is no folder to keep it in for the next time.");
    return true;
}

static ArgandResult menu_paint(const void *state, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    Studio *studio = (Studio *)state;
    const ArgandKitStory *s = argand_kit_now();
    ArgandKitInk ink = argand_kit_ink(paint, assigned);
    const int w = argand_kit_w(&ink), h = argand_kit_h(&ink);
    argand_kit_hits_clear(&studio->picker_hits);
    argand_kit_glass(&ink, 0, 0, w, h, s->ink, 0.6);
    const int sw = w - 6 < 78 ? w - 6 : 78, sh = MENU_ROWS + 6 < h - 2 ? MENU_ROWS + 6 : h - 2, sx = (w - sw) / 2, sy = (h - sh) / 2;
    argand_kit_clear(&ink, sx, sy, sw, sh, s->deep);
    argand_kit_hits_area(&studio->picker_hits, &ink, sx, sy, sw, sh, HIT_INSIDE, 0);
    const ArgandKitFrame frame = {.line = s->line, .line_to = argand_kit_mix(s->line, s->c, 0.5), .sheen = argand_kit_alpha(s->bright, 0.7), .sheen_at = ink.t * 0.05};
    argand_kit_frame(&ink, sx, sy, sw, sh, &frame);
    const int title = argand_kit_spaced(&ink, sx + 3, sy + 1, "MENU", s->bright);
    const ArgandKitType sub = {.fg = s->text, .max = sw - title - 9};
    argand_kit_type(&ink, sx + 6 + title, sy + 1, "everything on the top bar", &sub);
    if (studio->menu_focus < 0) studio->menu_focus = 0;
    if (studio->menu_focus >= MENU_ROWS) studio->menu_focus = MENU_ROWS - 1;
    const int name_w = 10, key_w = 8, room = sh - 5 > 1 ? sh - 5 : 1;
    studio->menu_scroll = list_at(&studio->followed[FOLLOW_MENU], studio->menu_scroll, studio->menu_focus, 1, room, MENU_ROWS);
    for (int i = 0; i < MENU_ROWS; ++i) {
        const int ry = sy + 3 + i - studio->menu_scroll;
        if (!argand_kit_hits_row(&studio->picker_hits, ROWS_SHEET, &studio->menu_scroll, ry, sy + 3, room)) continue;
        const char *said, *key;
        menu_said(i, &said, &key);
        const bool focus = i == studio->menu_focus;
        if (focus) argand_kit_fill(&ink, sx + 1, ry, sw - 2, 1, argand_kit_alpha(s->c, 0.9));
        argand_kit_text(&ink, sx + 3, ry, menu_rows[i].name, focus ? s->ink : s->bright);
        const ArgandKitType does = {.fg = focus ? s->ink : s->text, .max = sw - 6 - name_w - key_w};
        argand_kit_type(&ink, sx + 3 + name_w, ry, said, &does);
        argand_kit_text(&ink, sx + sw - 2 - key_w, ry, key, focus ? s->ink : s->text);
        argand_kit_hits_add(&studio->picker_hits, &ink, sx + 1, ry, sw - 2, 1, HIT_OPTION, i);
        if (focus) argand_kit_hits_chosen(&studio->picker_hits, &ink);
    }
    static const char keys[] = "click one, or arrows and enter \xc2\xb7 escape closes";
    argand_kit_text(&ink, sx + 3, sy + sh - 2, keys, s->text);
    argand_kit_hits_section(&studio->picker_hits, SECTION_KEYS);
    argand_kit_key_hints(&studio->picker_hits, &ink, sx + 3, sy + sh - 2, keys);
    sheet_status(studio, &ink);
    return ARGAND_RESULT_OK;
}

static ArgandResult menu_event(void *state, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    Studio *studio = state;
    if (argand_event_phase(context) != ARGAND_EVENT_TARGET) return ARGAND_RESULT_OK;
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    if (argand_kit_key_pastes(event) || argand_kit_event_asks(event)) return ARGAND_RESULT_OK;     /* left to the host, which pastes */
    reply->consume = true;
    ArgandCellPoint at = {0, 0};
    const bool positioned = argand_event_local_position(context, &at);
    if (studio_save_key(studio, event)) { studio->close_menu = true; return ARGAND_RESULT_OK; }
    int run = -1;
    if (event->kind == ARGAND_EVENT_KEY && event->data.key.state != ARGAND_KEY_RELEASE) {
        const uint32_t code = event->data.key.key;
        if (code == ARGAND_KEY_ESCAPE) studio_escape(studio, event);
        else if (code == 'm') studio->close_menu = true;
        else if (code == ARGAND_KEY_UP) studio->menu_focus = (studio->menu_focus + MENU_ROWS - 1) % MENU_ROWS;
        else if (code == ARGAND_KEY_DOWN) studio->menu_focus = (studio->menu_focus + 1) % MENU_ROWS;
        else if (code == ARGAND_KEY_ENTER) run = studio->menu_focus;
    } else if (event->kind == ARGAND_EVENT_POINTER_MOVE && positioned) {
        const ArgandKitHit *hit = argand_kit_hits_at(&studio->picker_hits, at.x, at.y);
        if (hit && hit->id == HIT_OPTION) studio->menu_focus = hit->data;
    } else if (event->kind == ARGAND_EVENT_POINTER_DOWN && positioned) {
        const ArgandKitHit *hit = argand_kit_hits_at(&studio->picker_hits, at.x, at.y);
        if (!hit) studio->close_menu = true;
        else if (hit->id == HIT_OPTION) run = hit->data;
    }
    if (run >= 0 && run < MENU_ROWS) {
        studio->menu_focus = run;
        if (menu_sets(studio, menu_rows[run].function)) return ARGAND_RESULT_OK;
        /* The menu closes first (layers_frame removes it before it opens anything), then the function runs as its button does. */
        studio->close_menu = true;
        studio_function(studio, menu_rows[run].function);
    }
    return ARGAND_RESULT_OK;
}

static const ArgandComponentOps menu_ops = {.measure = fill_measure, .layout = no_layout, .paint = menu_paint, .event = menu_event};

void menu_open(Studio *studio) { studio->want_menu = true; studio->menu_focus = studio->menu_scroll = 0; }

/* ---- importing a program ---------------------------------------------- */

/* The report as visual lines at a width: each line wrapped at spaces, its continuations indented. */
enum { IMPORT_LINES = 600 };
typedef struct Wrapped { char text[IMPORT_LINES][200]; bool first[IMPORT_LINES], numbered[IMPORT_LINES]; int count; } Wrapped;

static void wrap_into(Wrapped *out, const char *text, int width, bool lead)
{
    for (const char *p = text ? text : ""; *p && out->count < IMPORT_LINES;) {
        const char *end = strchr(p, '\n');
        const size_t n = end ? (size_t)(end - p) : strlen(p);
        const bool numbered = n > 5 && !strncmp(p, "line ", 5);
        size_t at = 0;
        bool first = true;
        while (at < n && out->count < IMPORT_LINES) {
            const int room = first ? width : width - 2;
            /* As many bytes as fit, by display width, ended at a space when the line goes on. */
            size_t k = at, cut = 0;
            int used = 0;
            while (k < n && used < room) {
                const unsigned char c = (unsigned char)p[k];
                const size_t step = c < 0x80 ? 1 : c < 0xe0 ? 2 : c < 0xf0 ? 3 : 4;
                if (p[k] == ' ') cut = k;
                k += step;
                ++used;
            }
            if (k < n && cut > at) k = cut;
            snprintf(out->text[out->count], sizeof out->text[0], "%s%.*s", first ? "" : "  ", (int)(k - at), p + at);
            out->first[out->count] = first && lead;
            out->numbered[out->count] = numbered;
            ++out->count;
            at = k;
            while (at < n && p[at] == ' ') ++at;
            first = false;
            lead = false;
        }
        p = end ? end + 1 : p + n;
    }
}

bool status_fresh(const Studio *studio, ArgandTimeUs now)
{
    const size_t said = strlen(studio->status);
    return said && now - studio->status_at < 6000000 + (said > 100 ? (ArgandTimeUs)(said - 100) * 50000 : 0);
}

void status_lines(const ArgandKitInk *ink, const char *text, ArgandRgba color)
{
    static Wrapped said;
    const int w = argand_kit_w(ink), h = argand_kit_h(ink);
    said.count = 0;
    wrap_into(&said, text, w > 26 ? w - 6 : 20, false);
    const int most = h > 6 ? h - 4 : 1, rows = said.count < most ? said.count : most;
    if (rows > 1) argand_kit_clear(ink, 0, h - rows, w, rows, argand_kit_now()->ink);
    for (int k = 0; k < rows; ++k) {
        const int end = argand_kit_text(ink, 3, h - rows + k, said.text[k], color);
        if (k == rows - 1 && said.count > rows) argand_kit_text(ink, 3 + end, h - rows + k, "\xe2\x80\xa6", color);
    }
}

void line_back(char *line)
{
    size_t n = strlen(line);
    while (n > 0 && ((unsigned char)line[n - 1] & 0xc0) == 0x80) --n;
    if (n > 0) --n;
    line[n] = 0;
}

void line_add(char *line, size_t capacity, const char *text, size_t count)
{
    size_t length = strlen(line);
    for (size_t i = 0; i < count;) {
        size_t step = 1;
        while (i + step < count && ((unsigned char)text[i + step] & 0xc0) == 0x80) ++step;
        if (length + step + 1 > capacity) break;
        if ((unsigned char)text[i] >= 32 && text[i] != 127) { memcpy(line + length, text + i, step); length += step; }
        i += step;
    }
    line[length] = 0;
}

static ArgandResult import_paint(const void *state, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    Studio *studio = (Studio *)state;
    const ArgandKitStory *s = argand_kit_now();
    ArgandKitInk ink = argand_kit_ink(paint, assigned);
    const int w = argand_kit_w(&ink), h = argand_kit_h(&ink);
    argand_kit_hits_clear(&studio->picker_hits);
    argand_kit_glass(&ink, 0, 0, w, h, s->ink, 0.6);
    const int sw = w - 6 < 120 ? w - 6 : 120, sh = h - 4 < 34 ? h - 4 : 34, sx = (w - sw) / 2, sy = (h - sh) / 2, tw = sw - 6;
    argand_kit_clear(&ink, sx, sy, sw, sh, s->deep);
    argand_kit_hits_area(&studio->picker_hits, &ink, sx, sy, sw, sh, HIT_INSIDE, 0);
    const ArgandKitFrame frame = {.line = s->line, .line_to = argand_kit_mix(s->line, s->c, 0.5), .sheen = argand_kit_alpha(s->bright, 0.7), .sheen_at = ink.t * 0.05};
    argand_kit_frame(&ink, sx, sy, sw, sh, &frame);
    const int title = argand_kit_spaced(&ink, sx + 3, sy + 1, "IMPORT", s->dim);
    const ArgandKitType sub = {.fg = s->faint, .max = sw - title - 9};
    argand_kit_type(&ink, sx + 6 + title, sy + 1, sw >= 100 ? "a design file, or a program in C, Rust, Go, Python or TypeScript, read without running it" : "a design, or a program, not run", &sub);
    /* The path, as typed. */
    argand_kit_text(&ink, sx + 3, sy + 3, "path \xe2\x80\xba", s->dim);
    const int fx = sx + 10, fw = sx + sw - 3 - fx;
    argand_kit_fill(&ink, fx - 1, sy + 3, fw + 1, 1, argand_kit_alpha(s->raised, 0.8));
    argand_kit_hits_add(&studio->picker_hits, &ink, sx + 1, sy + 3, sw - 2, 1, HIT_OPTION, 0);
    const size_t length = strlen(studio->import_path);
    const char *shown = studio->import_path + (length > (size_t)(fw - 2) ? length - (size_t)(fw - 2) : 0);
    const int cx = fx + argand_kit_text(&ink, fx, sy + 3, shown, s->bright);
    if (cx < fx + fw) argand_kit_fill(&ink, cx, sy + 3, 1, 1, argand_kit_alpha(s->c, 0.9));
    static Wrapped notes;
    notes.count = 0;
    wrap_into(&notes, "enter reads it \xc2\xb7 a file dropped on Argand Stage is read too: .json .c .h .rs .go .py .ts .mts .tsx", tw, false);
    if (studio->import_error[0]) wrap_into(&notes, studio->import_error, tw, true);
    else if (studio->import_report) {
        char opened[260];
        snprintf(opened, sizeof opened, "%.200s is open as a new screen, under this sheet. Escape shows it.", studio->import_file);
        wrap_into(&notes, opened, tw, true);
    }
    int y = sy + 5;
    for (int k = 0; k < notes.count && y < sy + sh - 4; ++k, ++y)
        argand_kit_text(&ink, sx + 3, y, notes.text[k], !k ? s->faint : studio->import_error[0] ? s->bad : s->bright);
    /* What the last import read, and each thing it could not, by line: wrapped, never cut. */
    const int top = y + 1, room = sy + sh - 2 - (top + 1);
    argand_kit_spaced(&ink, sx + 3, top, studio->import_report ? "WHAT IT READ" : "NOTHING IMPORTED YET", s->faint);
    static Wrapped report;
    report.count = 0;
    wrap_into(&report, studio->import_report, tw, true);
    const int total = report.count;
    if (studio->import_scroll > total - room) studio->import_scroll = total - room;
    if (studio->import_scroll < 0) studio->import_scroll = 0;
    for (int k = 0; k < room && studio->import_scroll + k < total; ++k) {
        const int i = studio->import_scroll + k;
        argand_kit_text(&ink, sx + 3, top + 1 + k, report.text[i], report.first[i] ? s->bright : report.numbered[i] ? s->text : s->dim);
    }
    if (total > room) argand_kit_textf(&ink, sx + sw - 22, sy + sh - 1, s->dim, " %d-%d of %d \xe2\x86\x91\xe2\x86\x93 ", studio->import_scroll + 1,
                                       studio->import_scroll + room < total ? studio->import_scroll + room : total, total);
    sheet_status(studio, &ink);
    return ARGAND_RESULT_OK;
}

/* Reads what the typed path names. */
static void import_read(Studio *studio)
{
    if (!studio->import_path[0]) return;
    char full[1024];
    file_path_clean(studio->import_path, full, sizeof full);
    (void)studio_leave(studio, LEAVE_IMPORT, 0, full, NULL, true);
}

static ArgandResult import_event(void *state, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    Studio *studio = state;
    if (argand_event_phase(context) != ARGAND_EVENT_TARGET) return ARGAND_RESULT_OK;
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    if (argand_kit_key_pastes(event)) return ARGAND_RESULT_OK;     /* left to the host, which pastes */
    if (argand_kit_event_asks(event)) { reply->consume = true; return ARGAND_RESULT_OK; }
    reply->consume = true;
    ArgandCellPoint at = {0, 0};
    const bool positioned = argand_event_local_position(context, &at);
    if (studio_save_key(studio, event)) return ARGAND_RESULT_OK;
    if (event->kind == ARGAND_EVENT_KEY && event->data.key.state != ARGAND_KEY_RELEASE) {
        const uint32_t code = event->data.key.key;
        if (tab_goes(event)) reply->consume = false;
        else if (code == ARGAND_KEY_ESCAPE) studio_escape(studio, event);
        else if (field_key(studio, event, studio->import_path)) {}
        else if (code == ARGAND_KEY_UP) --studio->import_scroll;
        else if (code == ARGAND_KEY_DOWN) ++studio->import_scroll;
        else if (code == ARGAND_KEY_BACKSPACE) line_back(studio->import_path);
        else if (code == ARGAND_KEY_ENTER) import_read(studio);
        else if (argand_kit_key_types(event)) reply->consume = false;  /* the letter follows as text, whatever alphabet it is of */
    } else if (argand_kit_event_copies(event)) {
        const ArgandEvent chord = copying_key(event);
        reply->consume = field_key(studio, &chord, studio->import_path);
    } else if (event->kind == ARGAND_EVENT_TEXT || event->kind == ARGAND_EVENT_PASTE) {
        line_add(studio->import_path, sizeof studio->import_path, event->data.text.data, event->data.text.count);
    } else if (event->kind == ARGAND_EVENT_POINTER_DOWN && positioned) {
        const ArgandKitHit *hit = argand_kit_hits_at(&studio->picker_hits, at.x, at.y);
        ArgandFocusStop stop;
        if (!hit) studio->close_import = true;
        /* The path is typed into at all times: a click there chooses nothing more, and Enter reads it, with Tab there too. */
        else if (hit->id == HIT_OPTION && tab_on(studio, studio->import_node, &stop)) import_read(studio);
    } else if (event->kind == ARGAND_EVENT_WHEEL) studio->import_scroll += event->data.wheel.dy > 0 ? 3 : -3;
    return ARGAND_RESULT_OK;
}

static const ArgandComponentOps import_ops = {.measure = fill_measure, .layout = no_layout, .paint = import_paint, .event = import_event};

void import_sheet_open(Studio *studio) { studio->want_import = true; studio->import_error[0] = 0; }

void samples_open(Studio *studio) { studio->want_samples = true; }

/* ---- the component packs --------------------------------------------- */

static bool contains_folded(const char *text, const char *word)
{
    for (const char *p = text; *p; ++p) {
        size_t k = 0;
        while (word[k] && p[k] && (p[k] | 32) == (word[k] | 32)) ++k;
        if (!word[k]) return true;
    }
    return false;
}

static bool pack_item_holds(const PackItem *item, const char *words)
{
    return contains_folded(item->title, words) || contains_folded(item->name, words) || contains_folded(item->pack_title, words) ||
           contains_folded(item->description, words) || contains_folded(item->targets, words);
}

/* Every word of the filter somewhere in the item, in any order: "prompt nebula" finds "Nebula prompt". */
static bool pack_item_holds_words(const PackItem *item, const char *filter)
{
    char words[sizeof ((Studio *)0)->packs_filter];
    snprintf(words, sizeof words, "%s", filter);
    char *save = NULL;
    for (char *word = strtok_r(words, " ", &save); word; word = strtok_r(NULL, " ", &save))
        if (!pack_item_holds(item, word)) return false;
    return true;
}

/* The components the filter shows: those holding the filter as typed, in
 * pack order, then those holding its words in another order. */
static int packs_matches(Studio *studio, const int **out)
{
    /* As many as there are. */
    static int *indexes, room;
    const int count = pack_item_count();
    *out = indexes;
    if (count > room) {
        int *grown = realloc(indexes, (size_t)count * sizeof *grown);
        if (!grown) return 0;
        *out = indexes = grown;
        room = count;
    }
    int n = 0;
    const char *filter = studio->packs_filter;
    for (int pass = 0; pass < (filter[0] ? 2 : 1); ++pass)
        for (int i = 0; i < count; ++i) {
            const PackItem *item = pack_item(i);
            const bool whole = !filter[0] || pack_item_holds(item, filter);
            if (pass ? whole || !pack_item_holds_words(item, filter) : !whole) continue;
            indexes[n++] = i;
        }
    return n;
}

static void packs_show(Studio *studio, const int *indexes, ArgandTimeUs now)
{
    board_show(BOARD_PACK, indexes[studio->packs_focus], &studio->project, now);
}

static ArgandResult packs_paint(const void *state, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    Studio *studio = (Studio *)state;
    const ArgandKitStory *s = argand_kit_now();
    ArgandKitInk ink = argand_kit_ink(paint, assigned);
    const int w = argand_kit_w(&ink), h = argand_kit_h(&ink);
    argand_kit_hits_clear(&studio->picker_hits);
    argand_kit_glass(&ink, 0, 0, w, h, s->ink, 0.6);
    const int sw = w - 4, sh = h - 2, sx = (w - sw) / 2, sy = 1;
    argand_kit_clear(&ink, sx, sy, sw, sh, s->deep);
    argand_kit_hits_area(&studio->picker_hits, &ink, sx, sy, sw, sh, HIT_INSIDE, 0);
    const ArgandKitFrame frame = {.line = s->line, .line_to = argand_kit_mix(s->line, s->c, 0.5), .sheen = argand_kit_alpha(s->bright, 0.7), .sheen_at = ink.t * 0.05};
    argand_kit_frame(&ink, sx, sy, sw, sh, &frame);
    const int title = argand_kit_spaced(&ink, sx + 3, sy + 1, "PACKS", s->dim);
    char line[480];
    snprintf(line, sizeof line, "%d ready components with their motion, palette colours and rules. Type to filter.", pack_item_count());
    /* What could not be taken is said where the count is. */
    const char *trouble = packs_trouble();
    const ArgandKitType sub = {.fg = trouble ? s->bad : s->faint, .max = sw - title - 9};
    argand_kit_type(&ink, sx + 6 + title, sy + 1, trouble ? trouble : line, &sub);
    const int *indexes;
    const int n = packs_matches(studio, &indexes);
    if (studio->packs_focus >= n) studio->packs_focus = n - 1;
    if (studio->packs_focus < 0) studio->packs_focus = 0;
    const int list_w = sw / 3 > 40 ? 40 : sw / 3 > 24 ? sw / 3 : 24, list_y = sy + 3, list_h = sh - 5;
    /* The filter line, then the list with each pack's title over its components. */
    argand_kit_textf(&ink, sx + 3, list_y, studio->packs_filter[0] ? s->text : s->faint, "\xe2\x8c\x95 %s", studio->packs_filter[0] ? studio->packs_filter : "type to filter");
    static int *row_item, room;
    if (n * 2 > room) {     /* a pack's title above an entry, at most */
        int *grown = realloc(row_item, (size_t)n * 2 * sizeof *grown);
        if (!grown) return ARGAND_RESULT_ALLOCATION_FAILED;
        row_item = grown;
        room = n * 2;
    }
    int rows = 0, focus_row = 0;
    const char *pack = "";
    for (int k = 0; k < n; ++k) {
        const PackItem *item = pack_item(indexes[k]);
        if (strcmp(pack, item->pack)) { pack = item->pack; row_item[rows++] = -1 - indexes[k]; }
        if (k == studio->packs_focus) focus_row = rows;
        row_item[rows++] = k;
    }
    const int visible = list_h - 2;
    if (follows(&studio->followed[FOLLOW_PACKS], focus_row, rows, visible)) {
        if (focus_row < studio->packs_scroll + 1) studio->packs_scroll = focus_row > 0 ? focus_row - 1 : 0;
        if (focus_row >= studio->packs_scroll + visible) studio->packs_scroll = focus_row - visible + 1;
    }
    if (studio->packs_scroll > rows - visible) studio->packs_scroll = rows - visible;
    if (studio->packs_scroll < 0) studio->packs_scroll = 0;
    const ArgandKitInk list = argand_kit_sub(&ink, sx + 1, list_y + 2, list_w, visible > 0 ? visible : 1);
    argand_kit_hits_apart(&studio->picker_hits, ROWS_APART);
    for (int r = 0; r < rows; ++r) {
        const int y = r - studio->packs_scroll;
        if (row_item[r] < 0) {
            if (y < 0 || y >= visible) continue;
            const PackItem *item = pack_item(-1 - row_item[r]);
            const ArgandKitType heading = {.fg = s->dim, .max = list_w - 2};
            char text[120];
            snprintf(text, sizeof text, "%s%s", item->pack_title, item->own ? " (yours)" : "");
            argand_kit_type(&list, 1, y, text, &heading);
            continue;
        }
        if (!argand_kit_hits_row(&studio->picker_hits, ROWS_SHEET, &studio->packs_scroll, y, 0, visible)) continue;
        const int position = row_item[r];
        const PackItem *item = pack_item(indexes[position]);
        const bool focus = position == studio->packs_focus;
        if (focus) argand_kit_fill(&list, 0, y, list_w, 1, argand_kit_alpha(s->c, 0.9));
        const ArgandKitType name = {.fg = focus ? s->ink : s->text, .max = list_w - 4};
        argand_kit_type(&list, 3, y, item->title, &name);
        argand_kit_hits_add(&studio->picker_hits, &list, 0, y, list_w, 1, HIT_OPTION, position);
        if (focus && position) argand_kit_hits_chosen(&studio->picker_hits, &list);
        else if (focus) argand_kit_hits_unchosen(&list);      /* the first of what was found: Tab comes to it */
    }
    if (!n) { argand_kit_text(&ink, sx + 3, list_y + 2, "Nothing matches the filter.", s->dim); return ARGAND_RESULT_OK; }
    /* The focused component: what it is, what it takes, and itself, running. */
    const PackItem *item = pack_item(indexes[studio->packs_focus]);
    const int dx = sx + list_w + 4, dw = sx + sw - 3 - dx;
    if (dw < 20) return ARGAND_RESULT_OK;
    const bool chosen = studio->selected >= 0 && studio->selected < studio->project.count;
    const bool applies = chosen && pack_applies(item, studio->project.pieces[studio->selected].op);
    const ArgandKitType quiet = {.fg = s->faint, .max = dw};
    int used = snprintf(line, sizeof line, "%s / %s \xc2\xb7 %d\xc3\x97%d cells", item->pack, item->name, item->w, item->h);
    if (item->rules) used += snprintf(line + used, sizeof line - (size_t)used, " \xc2\xb7 %d interaction rule%s", item->rules, item->rules == 1 ? "" : "s");
    if (item->targets[0]) snprintf(line + used, sizeof line - (size_t)used, " \xc2\xb7 applies to a %s%s", item->targets, applies ? ": enter gives it to the selected one" : "");
    const ArgandKitType facts = {.fg = applies ? s->c : s->faint, .max = dw};
    argand_kit_type(&ink, dx, sy + sh - 3, line, &facts);
    /* The component itself, running, and the same in other looks. */
    packs_show(studio, indexes, ink.now);
    argand_kit_hits_section(&studio->picker_hits, ROWS_SHEET + focus_row * ROWS_APART + 1);
    board_paint(&ink, dx, list_y, dw, sy + sh - 4 - list_y, &studio->picker_hits, HIT_LOOK, HIT_OTHER_LOOKS);
    /* A selection placed from a component follows it: say so, and how to take it apart. */
    char tied_pack[64], tied[64], follows[200] = "";
    if (studio->selected >= 0 && studio->selected < studio->project.count &&
        pack_tied(&studio->project.pieces[studio->selected], tied_pack, sizeof tied_pack, tied, sizeof tied))
        snprintf(follows, sizeof follows, " \xc2\xb7 the selection follows %s: ctrl+t takes it apart", tied);
    snprintf(line, sizeof line, "enter %s%s \xc2\xb7 right: other looks \xc2\xb7 ctrl+s saves the selection as a component of your own%s \xc2\xb7 esc closes",
             applies ? "applies it to the selection" : item->standalone ? "places it" : "applies it to a selected piece",
             applies && item->standalone && argand_kit_keyboard().tab_off ? " \xc2\xb7 tab places it on its own" : "", follows);
    argand_kit_type(&ink, dx, sy + sh - 2, line, &quiet);
    const ArgandKitInk foot = argand_kit_sub(&ink, dx, sy + sh - 2, quiet.max, 1);
    argand_kit_hits_section(&studio->picker_hits, SECTION_KEYS);
    argand_kit_key_hints(&studio->picker_hits, &foot, 0, 0, line);
    sheet_status(studio, &ink);
    return ARGAND_RESULT_OK;
}

static ArgandResult packs_event(void *state, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    Studio *studio = state;
    if (argand_event_phase(context) != ARGAND_EVENT_TARGET) return ARGAND_RESULT_OK;
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    if (argand_kit_key_pastes(event)) return ARGAND_RESULT_OK;     /* left to the host, which pastes */
    if (argand_kit_event_asks(event)) { reply->consume = true; return ARGAND_RESULT_OK; }
    reply->consume = true;
    const int *indexes;
    const int n = packs_matches(studio, &indexes);
    ArgandCellPoint at = {0, 0};
    const bool positioned = argand_event_local_position(context, &at);
    if (event->kind == ARGAND_EVENT_KEY && event->data.key.state != ARGAND_KEY_RELEASE) {
        const uint32_t code = event->data.key.key;
        if (tab_goes(event)) reply->consume = false;
        else if (code == ARGAND_KEY_ESCAPE) studio_escape(studio, event);
        else if (field_key(studio, event, studio->packs_filter)) studio->packs_focus = 0;
        else if (tab_row(studio, studio->packs_node, &studio->packs_focus) && code == ARGAND_KEY_RIGHT && n) { packs_show(studio, indexes, studio->now); (void)board_key(code); }
        else if ((board_focused() >= 0 || code == ARGAND_KEY_RIGHT) && board_key(code)) { }
        else if (code == ARGAND_KEY_ENTER && board_focused() >= 0) studio->close_packs = board_place(studio, board_focused());
        else if (code == ARGAND_KEY_UP) --studio->packs_focus;
        else if (code == ARGAND_KEY_DOWN) ++studio->packs_focus;
        else if (code == ARGAND_KEY_PAGE_UP) studio->packs_focus -= 10;
        else if (code == ARGAND_KEY_PAGE_DOWN) studio->packs_focus += 10;
        else if (code == ARGAND_KEY_BACKSPACE) { line_back(studio->packs_filter); studio->packs_focus = 0; }
        else if (code == ARGAND_KEY_ENTER || code == ARGAND_KEY_TAB) {
            /* Enter applies it to the selection when the selection takes it (a flight onto a backdrop); Tab places it on its own. */
            const PackItem *item = n ? pack_item(indexes[studio->packs_focus]) : NULL;
            const bool chosen = studio->selected >= 0 && studio->selected < studio->project.count;
            const bool apply = code == ARGAND_KEY_ENTER && item && chosen && pack_applies(item, studio->project.pieces[studio->selected].op);
            if (item && pack_place(studio, indexes[studio->packs_focus], apply)) studio->close_packs = true;
        } else if (code == 's' && (event->data.key.modifiers & ARGAND_MOD_CONTROL)) {
            char message[400];
            const bool saved = pack_save_selection(studio, message, sizeof message);
            studio_status(studio, !saved, "%s", message);
        } else if (code == 't' && (event->data.key.modifiers & ARGAND_MOD_CONTROL)) {
            char message[300];
            const bool apart = pack_take_apart(studio, message, sizeof message);
            studio_status(studio, !apart, "%s", message);
        } else if (argand_kit_key_types(event)) reply->consume = false;
    } else if (argand_kit_event_copies(event)) {
        const ArgandEvent chord = copying_key(event);
        reply->consume = field_key(studio, &chord, studio->packs_filter);
        studio->packs_focus = 0;
    } else if (event->kind == ARGAND_EVENT_TEXT || event->kind == ARGAND_EVENT_PASTE) {
        line_add(studio->packs_filter, sizeof studio->packs_filter, event->data.text.data, event->data.text.count);
        studio->packs_focus = 0;
    } else if (event->kind == ARGAND_EVENT_POINTER_MOVE && positioned) {
        const ArgandKitHit *hit = argand_kit_hits_at(&studio->picker_hits, at.x, at.y);
        if (hit && hit->id == HIT_LOOK) board_focus(hit->data);
    } else if (event->kind == ARGAND_EVENT_WHEEL && positioned) {
        const ArgandKitHit *hit = argand_kit_hits_at(&studio->picker_hits, at.x, at.y);
        if (hit && hit->id == HIT_LOOK) board_scroll(event->data.wheel.dy);
        else studio->packs_focus += event->data.wheel.dy;
    } else if (event->kind == ARGAND_EVENT_POINTER_DOWN && positioned) {
        const ArgandKitHit *hit = argand_kit_hits_at(&studio->picker_hits, at.x, at.y);
        if (!hit) studio->close_packs = true;
        else if (hit->id == HIT_OTHER_LOOKS) board_shuffle(studio->now);
        else if (hit->id == HIT_LOOK && n) {
            studio_press(studio, at);
            if (hit->data < 0 ? pack_place(studio, indexes[studio->packs_focus], false) : board_place(studio, hit->data)) studio->close_packs = true;
        }
        else if (hit->id == HIT_OPTION) {
            if (studio->packs_focus == hit->data && n) { if (pack_place(studio, indexes[hit->data], false)) studio->close_packs = true; }
            else studio->packs_focus = hit->data;
        }
    }
    return ARGAND_RESULT_OK;
}

static const ArgandComponentOps packs_ops = {.measure = fill_measure, .layout = no_layout, .paint = packs_paint, .event = packs_event};

void packs_open(Studio *studio) { studio->want_packs = true; studio->packs_filter[0] = 0; studio->packs_focus = 0; }

void packs_open_filtered(Studio *studio, const char *filter)
{
    packs_open(studio);
    snprintf(studio->packs_filter, sizeof studio->packs_filter, "%s", filter ? filter : "");
}

static int clampi(int value, int low, int high) { return value > high ? (high < low ? low : high) : value < low ? low : value; }

/* ---- the library ----------------------------------------------------- */

static LibraryEntry *entries;
static int entry_count;
static LibraryVersion versions[200];
static int version_count, versions_for = -1, version_scroll;
static int library_rows = 1;       /* how many screens show at once */

static void library_refresh(Studio *studio)
{
    free(entries);
    entries = library_list(&entry_count);
    if (studio->library_focus >= entry_count) studio->library_focus = entry_count - 1;
    if (studio->library_focus < 0) studio->library_focus = 0;
    studio->library_hover = -1;
    versions_for = -1;
}

/* Which rows of a longer list show, on the frame under it. */
static void list_place(const ArgandKitInk *ink, int x, int y, int first, int shown, int total)
{
    if (total > shown) argand_kit_textf(ink, x, y, argand_kit_now()->text, " %d-%d of %d \xe2\x86\x91\xe2\x86\x93 ", first + 1, first + shown < total ? first + shown : total, total);
}

/* The row under the pointer is the one the keys go on from. */
static void library_settle(Studio *studio)
{
    if (studio->library_hover >= 0 && studio->library_hover < entry_count) studio->library_focus = studio->library_hover;
    studio->library_hover = -1;
}

static void library_versions(Studio *studio)
{
    if (versions_for == studio->library_focus) return;
    versions_for = studio->library_focus;
    version_count = studio->library_focus < entry_count ? library_history(entries[studio->library_focus].file, versions, (int)(sizeof versions / sizeof versions[0])) : 0;
    studio->library_version = version_scroll = 0;
}

static ArgandResult library_paint(const void *state, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    Studio *studio = (Studio *)state;
    const ArgandKitStory *s = argand_kit_now();
    ArgandKitInk ink = argand_kit_ink(paint, assigned);
    const int w = argand_kit_w(&ink), h = argand_kit_h(&ink);
    argand_kit_hits_clear(&studio->picker_hits);
    argand_kit_glass(&ink, 0, 0, w, h, s->ink, 0.6);
    const int sw = w - 6 < 120 ? w - 6 : 120, sh = h - 6, sx = (w - sw) / 2, sy = 3;
    argand_kit_clear(&ink, sx, sy, sw, sh, s->deep);
    argand_kit_hits_area(&studio->picker_hits, &ink, sx, sy, sw, sh, HIT_INSIDE, 0);
    const ArgandKitFrame frame = {.line = s->line, .line_to = argand_kit_mix(s->line, s->c, 0.5), .sheen = argand_kit_alpha(s->bright, 0.7), .sheen_at = ink.t * 0.05};
    argand_kit_frame(&ink, sx, sy, sw, sh, &frame);
    const int title = argand_kit_spaced(&ink, sx + 3, sy + 1, "LIBRARY", s->dim);
    const ArgandKitType where = {.fg = s->faint, .max = sw - title - 9};
    argand_kit_type(&ink, sx + 6 + title, sy + 1, library_path(), &where);
    /* The row under the pointer is lit at once. Its history is read when the pointer rests there: one crossed on the way
     * to the history on the right leaves that as it is, and asks Git nothing. */
    if (studio->library_hover >= 0 && studio->library_hover != studio->library_focus && ink.now - studio->library_hover_at > 250000) {
        studio->library_focus = studio->library_hover;
        studio->library_in_history = false;
    }
    library_versions(studio);
    const int lit = studio->library_hover >= 0 ? studio->library_hover : studio->library_focus;
    const bool in_list = studio->library_hover >= 0 || !studio->library_in_history;
    const int list_w = sw * 2 / 5, hx = sx + list_w + 3, hw = sx + sw - 2 - hx;
    if (studio->file_given) {
        const char *slash = strrchr(studio->file, '/');
        char line[300];
        snprintf(line, sizeof line, "%.120s is open, a file outside this library. \"save as\" in the menu keeps it here too.", slash ? slash + 1 : studio->file);
        const ArgandKitType outside = {.fg = s->warn, .max = sw - 6};
        argand_kit_type(&ink, sx + 3, sy + 2, line, &outside);
    }
    argand_kit_text(&ink, sx + 3, sy + 3, "SCREENS", !studio->library_in_history ? s->c : s->faint);
    argand_kit_text(&ink, hx, sy + 3, "HISTORY", studio->library_in_history ? s->c : s->faint);
    if (!entry_count) {
        char lines[4][240];
        const int n = words_in_lines("Nothing saved yet. Ctrl+S saves the screen here.", list_w - 2, lines, 4);
        for (int k = 0; k < n; ++k) argand_kit_text(&ink, sx + 3, sy + 5 + k, lines[k], s->text);
    }
    const bool narrow = list_w < 44;       /* the name has the first row to itself, and the time the second */
    const int room = sh - 8 > 2 ? sh - 8 : 2, shown = library_rows = room / 2;
    studio->library_scroll = list_at(&studio->followed[FOLLOW_LIBRARY], studio->library_scroll, studio->library_focus, 1, shown, entry_count);
    list_place(&ink, sx + 3, sy + sh - 1, studio->library_scroll, shown, entry_count);
    ArgandFocusStop stop;
    const bool tabbing = tab_on(studio, studio->library_node, &stop);      /* no pointer to light the rows with: all say what they take */
    argand_kit_hits_apart(&studio->picker_hits, ROWS_APART);
    for (int i = 0; i < entry_count; ++i) {
        if (!argand_kit_hits_row(&studio->picker_hits, ROWS_SHEET, &studio->library_scroll, i - studio->library_scroll, 0, shown)) continue;
        const int ry = sy + 5 + (i - studio->library_scroll) * 2;
        const bool focus = i == lit;
        library_detail(&entries[i]);
        if (focus) argand_kit_fill(&ink, sx + 1, ry, list_w, 2, argand_kit_alpha(in_list ? s->c : s->raised, 0.9));
        const ArgandRgba fg = focus && in_list ? s->ink : s->text;
        const ArgandKitType name = {.fg = fg, .max = narrow ? list_w - 3 : list_w - 20};
        argand_kit_type(&ink, sx + 3, ry, entries[i].name, &name);
        if (!narrow) argand_kit_text(&ink, sx + list_w - 17, ry, entries[i].saved, focus && in_list ? s->ink : s->dim);
        const ArgandKitType message = {.fg = focus && in_list ? s->ink : entries[i].gone ? s->warn : s->faint, .max = list_w - (focus || tabbing ? 12 : 4)};
        argand_kit_type(&ink, sx + 3, ry + 1, narrow && !entries[i].gone && entries[i].saved[0] ? entries[i].saved : entries[i].message[0] ? entries[i].message : entries[i].file, &message);
        argand_kit_hits_add(&studio->picker_hits, &ink, sx + 1, ry, list_w, 2, HIT_OPTION, i);
        if (focus && in_list) argand_kit_hits_chosen(&studio->picker_hits, &ink);
        if (focus || tabbing) {
            argand_kit_text(&ink, sx + list_w - 7, ry + 1, "delete", focus && in_list ? s->ink : focus ? s->text : s->faint);
            argand_kit_hits_add(&studio->picker_hits, &ink, sx + list_w - 8, ry + 1, 8, 1, HIT_DELETE, i);
        }
    }
    if (version_count < 0) {
        const ArgandKitType quiet = {.fg = s->dim, .max = hw};
        argand_kit_type(&ink, hx, sy + 5, "Earlier versions need Git, which a page does not have.", &quiet);
    }
    version_scroll = list_at(&studio->followed[FOLLOW_VERSIONS], version_scroll, studio->library_version, 1, room, version_count);
    list_place(&ink, hx, sy + sh - 1, version_scroll, room, version_count);
    argand_kit_hits_apart(&studio->picker_hits, 1);
    for (int k = 0; k < version_count; ++k) {
        if (!argand_kit_hits_row(&studio->picker_hits, ROWS_SHEET + studio->library_focus * ROWS_APART + 1, &version_scroll, k - version_scroll, 0, room)) continue;
        const int ry = sy + 5 + k - version_scroll;
        const bool focus = studio->library_in_history && k == studio->library_version;
        if (focus) argand_kit_fill(&ink, hx - 1, ry, hw + 1, 1, argand_kit_alpha(s->c, 0.9));
        const ArgandKitType line = {.fg = focus ? s->ink : s->text, .max = hw - 28};
        argand_kit_text(&ink, hx, ry, versions[k].hash, focus ? s->ink : s->c);
        argand_kit_text(&ink, hx + 9, ry, versions[k].date, focus ? s->ink : s->dim);
        argand_kit_type(&ink, hx + 27, ry, versions[k].message, &line);
        argand_kit_hits_add(&studio->picker_hits, &ink, hx - 1, ry, hw + 1, 1, HIT_TAB, k);
        if (focus) argand_kit_hits_chosen(&studio->picker_hits, &ink);
    }
    char hint[300];
    if (studio->library_in_history) snprintf(hint, sizeof hint, "enter: restore this version \xc2\xb7 \xe2\x86\x90: screens \xc2\xb7 esc: close");
    else if (studio->bringing) snprintf(hint, sizeof hint, "enter: its screens become screens of this project \xc2\xb7 esc: close");
    else snprintf(hint, sizeof hint, "enter: open \xc2\xb7 \xe2\x86\x92: history \xc2\xb7 del: delete \xc2\xb7 s: share \xc2\xb7 esc: close%s", library_has_remote() ? " \xc2\xb7 p: push" : "");
    const ArgandKitType quiet = {.fg = s->faint, .max = sw - 6};
    argand_kit_type(&ink, sx + 3, sy + sh - 2, hint, &quiet);
    const ArgandKitInk foot = argand_kit_sub(&ink, sx + 3, sy + sh - 2, sw - 6, 1);
    argand_kit_hits_section(&studio->picker_hits, SECTION_KEYS);
    argand_kit_key_hints(&studio->picker_hits, &foot, 0, 0, hint);
    sheet_status(studio, &ink);
    return ARGAND_RESULT_OK;
}

static void library_enter(Studio *studio)
{
    if (studio->library_focus >= entry_count) return;
    const LibraryEntry entry = entries[studio->library_focus];
    if (studio->library_in_history) {
        if (studio->library_version < version_count) (void)studio_leave(studio, LEAVE_RESTORE, 0, entry.file, versions[studio->library_version].hash, false);
    } else if (studio->bringing) studio->close_library = library_bring(studio, entry.file);
    else (void)studio_leave(studio, LEAVE_LIBRARY, 0, entry.file, NULL, false);
}

static void library_ask_delete(Studio *studio, int index)
{
    if (studio->library_in_history || index < 0 || index >= entry_count) return;
    studio->library_focus = index;
    snprintf(studio->leave_hash, sizeof studio->leave_hash, "%s", entries[index].name);
    studio_ask(studio, LEAVE_DELETE, entries[index].file);
}

static ArgandResult library_event(void *state, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    Studio *studio = state;
    if (argand_event_phase(context) != ARGAND_EVENT_TARGET) return ARGAND_RESULT_OK;
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    if (argand_kit_key_pastes(event) || argand_kit_event_asks(event)) return ARGAND_RESULT_OK;     /* left to the host, which pastes */
    reply->consume = true;
    ArgandCellPoint at = {0, 0};
    const bool positioned = argand_event_local_position(context, &at);
    if (studio_save_key(studio, event)) return ARGAND_RESULT_OK;
    if (event->kind == ARGAND_EVENT_KEY && event->data.key.state != ARGAND_KEY_RELEASE) {
        const uint32_t code = event->data.key.key;
        if (tab_goes(event)) { reply->consume = false; return ARGAND_RESULT_OK; }
        if (code == ARGAND_KEY_ESCAPE) { studio_escape(studio, event); return ARGAND_RESULT_OK; }
        library_settle(studio);
        if (tab_row(studio, studio->library_node, &studio->library_focus)) studio->library_in_history = false;
        if (code == ARGAND_KEY_TAB) library_versions(studio);
        if (code == ARGAND_KEY_TAB) studio->library_in_history = !studio->library_in_history && version_count > 0;
        else if (code == ARGAND_KEY_LEFT) studio->library_in_history = false;
        else if (code == ARGAND_KEY_RIGHT) { library_versions(studio); studio->library_in_history = version_count > 0; }
        else if (code == ARGAND_KEY_UP || code == ARGAND_KEY_DOWN) {
            const int d = code == ARGAND_KEY_UP ? -1 : 1;
            if (studio->library_in_history) {
                studio->library_version += d;
                if (studio->library_version < 0) studio->library_version = 0;
                if (studio->library_version >= version_count) studio->library_version = version_count - 1;
            } else {
                studio->library_focus += d;
                if (studio->library_focus < 0) studio->library_focus = 0;
                if (studio->library_focus >= entry_count) studio->library_focus = entry_count - 1;
            }
        } else if (code == ARGAND_KEY_PAGE_UP || code == ARGAND_KEY_PAGE_DOWN || code == ARGAND_KEY_HOME || code == ARGAND_KEY_END) {
            const bool history = studio->library_in_history;
            const int total = history ? version_count : entry_count, page = history ? library_rows * 2 : library_rows;
            int *at_row = history ? &studio->library_version : &studio->library_focus;
            *at_row = clampi(code == ARGAND_KEY_HOME ? 0 : code == ARGAND_KEY_END ? total - 1 : *at_row + (code == ARGAND_KEY_PAGE_UP ? -page : page), 0, total - 1);
        } else if (code == ARGAND_KEY_ENTER) library_enter(studio);
        else if (code == ARGAND_KEY_DELETE || code == ARGAND_KEY_BACKSPACE) library_ask_delete(studio, studio->library_focus);
        else if (code == 'p') library_push(studio);
        else if (code == 's') {
            /* Sharing another screen opens it first, which puts the open one away. */
            if (studio->library_focus < entry_count && strcmp(studio->library_file, entries[studio->library_focus].file))
                (void)studio_leave(studio, LEAVE_SHARE, 0, entries[studio->library_focus].file, NULL, false);
            else {
                library_share(studio);
                library_refresh(studio);
            }
        }
    } else if (event->kind == ARGAND_EVENT_POINTER_MOVE && positioned) {
        const ArgandKitHit *hit = argand_kit_hits_at(&studio->picker_hits, at.x, at.y);
        const int over = hit && (hit->id == HIT_OPTION || hit->id == HIT_DELETE) ? hit->data : -1;
        if (over != studio->library_hover) { studio->library_hover = over; studio->library_hover_at = studio->now; }
    } else if (event->kind == ARGAND_EVENT_POINTER_DOWN && positioned) {
        const ArgandKitHit *hit = argand_kit_hits_at(&studio->picker_hits, at.x, at.y);
        if (!hit) studio->close_library = true;
        else if (hit->id == HIT_OPTION) {
            /* One press opens a screen. An earlier version takes two: the first says which, the second restores it. */
            studio_press(studio, at);
            studio->library_focus = hit->data;
            studio->library_hover = -1;
            studio->library_in_history = false;
            library_enter(studio);
        } else if (hit->id == HIT_DELETE) {
            studio_press(studio, at);
            studio->library_hover = -1;
            studio->library_in_history = false;
            library_ask_delete(studio, hit->data);
        } else if (hit->id == HIT_TAB) {
            if (studio->library_in_history && studio->library_version == hit->data) library_enter(studio);
            else { studio->library_version = hit->data; studio->library_in_history = true; }
        }
    } else if (event->kind == ARGAND_EVENT_WHEEL && positioned) {
        /* The list the pointer is over moves, by its rows. */
        const ArgandKitHit *hit = argand_kit_hits_at(&studio->picker_hits, at.x, at.y);
        const int d = (int)event->data.wheel.dy;
        if (hit && hit->id == HIT_TAB) studio->library_version = clampi(studio->library_version + d, 0, version_count - 1);
        else if (entry_count) { studio->library_focus = clampi(studio->library_focus + d, 0, entry_count - 1); studio->library_hover = -1; studio->library_in_history = false; }
    }
    return ARGAND_RESULT_OK;
}

static const ArgandComponentOps library_ops = {.measure = fill_measure, .layout = no_layout, .paint = library_paint, .event = library_event};

void library_sheet_open(Studio *studio) { studio->want_library = true; studio->bringing = false; }

/* ---- unsaved changes --------------------------------------------------- */

/* What was asked for, done. */
static bool leave_do(Studio *studio)
{
    switch (studio->leave_kind) {
    /* The list it was chosen from closes with it. It stays when the screen could not be opened, and under the question. */
    case LEAVE_SAMPLE: return studio->close_samples = studio_open_sample(studio, studio->leave_index);
    case LEAVE_LIBRARY: return studio->close_library = library_open(studio, studio->leave_path);
    case LEAVE_RESTORE: return studio->close_library = library_restore(studio, studio->leave_path, studio->leave_hash);
    case LEAVE_SHARE:
        if (!library_open(studio, studio->leave_path)) return false;
        library_share(studio);
        library_refresh(studio);
        return true;
    case LEAVE_IMPORT: {
        if (!studio->leave_from_sheet) return studio_import(studio, studio->leave_path);
        studio->import_error[0] = 0;
        const bool ok = studio_import(studio, studio->leave_path);
        if (ok) { studio->import_scroll = 0; studio->import_path[0] = 0; studio->close_import = studio_design_path(studio->leave_path); }
        else snprintf(studio->import_error, sizeof studio->import_error, "%s", studio->status);
        return ok;
    }
    case LEAVE_QUIT: argand_kit_app_quit(); return true;
    default: return false;
    }
}

void studio_leave_go(Studio *studio) { (void)leave_do(studio); }

bool studio_leave(Studio *studio, int kind, int index, const char *path, const char *hash, bool from_sheet)
{
    studio->leave_kind = kind;
    studio->leave_index = index;
    studio->leave_from_sheet = from_sheet;
    snprintf(studio->leave_path, sizeof studio->leave_path, "%s", path ? path : "");
    snprintf(studio->leave_hash, sizeof studio->leave_hash, "%s", hash ? hash : "");
    if (!studio->edited) { (void)leave_do(studio); return true; }
    studio->want_leave = true;
    studio->leave_focus = 0;
    return false;
}

void studio_ask(Studio *studio, int kind, const char *path)
{
    studio->leave_kind = kind;
    snprintf(studio->leave_path, sizeof studio->leave_path, "%s", path);
    studio->want_leave = true;
    studio->leave_focus = 0;
}

/* A question over everything else: what it says, and its answers, the safe one first: what each is called, what it does,
 * its key. */
typedef struct Question {
    const char *title;
    char said[320], plain[240];
    int count;
    struct { const char *name, *key; char does[120]; } answers[3];
} Question;

enum { LEAVE_SAVE, LEAVE_DISCARD, LEAVE_STAY };                  /* unsaved changes */
enum { DELETE_KEEP, DELETE_GO };                                 /* a screen of the library */
enum { EXPORT_BESIDE, EXPORT_OVER, EXPORT_NOT };                 /* a folder that is already there */
enum { MOCK_FIRST, MOCK_IN, MOCK_NOT };                          /* data that is only made up */

static void answer(Question *q, const char *name, const char *key, const char *does)
{
    q->answers[q->count].name = name;
    q->answers[q->count].key = key;
    snprintf(q->answers[q->count++].does, sizeof q->answers[0].does, "%s", does);
}

static void question_of(const Studio *studio, Question *q)
{
    memset(q, 0, sizeof *q);
    if (studio->leave_kind == LEAVE_DELETE) {
        q->title = "DELETE FROM THE LIBRARY";
        snprintf(q->said, sizeof q->said, "Delete %s?", studio->leave_hash);
#ifdef ARGAND_KIT_WEB_PAGE
        snprintf(q->plain, sizeof q->plain, "It goes from this browser and cannot be brought back.");
#else
        snprintf(q->plain, sizeof q->plain, "It goes from the list. The library's Git history still has it.");
#endif
        answer(q, "keep it", "esc", "nothing is deleted");
        answer(q, "delete it", "d", studio->leave_path);
        return;
    }
    if (studio->leave_kind == LEAVE_EXPORT) {
        char beside[sizeof studio->leave_path];
        studio_export_beside(studio->leave_path, beside, sizeof beside);
        const char *slash = strrchr(studio->leave_path, '/'), *next = strrchr(beside, '/');
        q->title = "EXPORT";
        snprintf(q->said, sizeof q->said, "%.150s is already there.", slash ? slash + 1 : studio->leave_path);
        snprintf(q->plain, sizeof q->plain, "Writing over it loses what was changed in its programs.");
        answer(q, "export beside it", "b", next ? next + 1 : beside);
        answer(q, "write over it", "w", "its files are replaced");
        answer(q, "do not export", "esc", "nothing is written");
        return;
    }
    if (studio->leave_kind == LEAVE_MOCK) {
        char names[200];
        const int alone = mock_alone(&studio->project, names, sizeof names);
        q->title = "EXPORT WITH MOCK DATA?";
        snprintf(q->said, sizeof q->said, "Nothing brings %s yet.", names);
        snprintf(q->plain, sizeof q->plain, "What is on the stage for %s is made up.", alone == 1 ? "it" : "them");
        answer(q, "leave it out", "l", alone == 1 ? "it stays as it starts, until a program sets it" : "they stay as they start, until a program sets them");
        answer(q, "include it", "i", "the programs show it, and say it is mock data");
        answer(q, "do not export", "esc", "nothing is written");
        return;
    }
    const bool quit = studio->leave_kind == LEAVE_QUIT;
    q->title = "UNSAVED CHANGES";
    snprintf(q->said, sizeof q->said, "%s has changes that are not saved.", studio->project.name[0] ? studio->project.name : "This screen");
    snprintf(q->plain, sizeof q->plain, "%s", quit ? "Leaving Argand Stage now loses them."
             : studio->leave_kind == LEAVE_SAMPLE ? "Opening a sample puts this screen away."
             : studio->leave_kind == LEAVE_IMPORT ? (studio_design_path(studio->leave_path) ? "Opening a design file puts this screen away." : "Importing a program puts this screen away.")
             : studio->leave_kind == LEAVE_RESTORE ? "Restoring an earlier version puts this one away."
             : studio->leave_kind == LEAVE_SHARE ? "Sharing another screen opens it and puts this one away."
             : "Opening another screen puts this one away.");
    answer(q, quit ? "save, then leave" : "save, then go on", "s",
           studio->file_given ? "writes the file first" : studio->library_file[0] ? "keeps it in the library first" : "asks its name, keeps it in the library");
    answer(q, quit ? "leave without saving" : "go on without saving", "d", "the changes are lost");
    answer(q, "stay", "esc", "nothing is put away");
}

static ArgandResult leave_paint(const void *state, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    Studio *studio = (Studio *)state;
    const ArgandKitStory *s = argand_kit_now();
    ArgandKitInk ink = argand_kit_ink(paint, assigned);
    const int w = argand_kit_w(&ink), h = argand_kit_h(&ink);
    Question q;
    question_of(studio, &q);
    argand_kit_hits_clear(&studio->leave_hits);
    argand_kit_glass(&ink, 0, 0, w, h, s->ink, 0.6);
    const int sw = w - 6 < 72 ? w - 6 : 72, sh = 11 < h - 2 ? 11 : h - 2, sx = (w - sw) / 2, sy = (h - sh) / 2;
    argand_kit_clear(&ink, sx, sy, sw, sh, s->deep);
    argand_kit_hits_area(&studio->leave_hits, &ink, sx, sy, sw, sh, HIT_INSIDE, 0);
    const ArgandKitFrame frame = {.line = s->d, .line_to = s->b};
    argand_kit_frame(&ink, sx, sy, sw, sh, &frame);
    argand_kit_spaced(&ink, sx + 3, sy + 1, q.title, s->bright);
    const ArgandKitType said = {.fg = s->bright, .max = sw - 6}, plain = {.fg = s->text, .max = sw - 6};
    argand_kit_type(&ink, sx + 3, sy + 3, q.said, &said);
    argand_kit_type(&ink, sx + 3, sy + 4, q.plain, &plain);
    studio->leave_focus = clampi(studio->leave_focus, 0, q.count - 1);
    const int name_w = 23, key_w = 5;
    for (int i = 0; i < q.count; ++i) {
        const int ry = sy + 6 + i;
        if (ry >= sy + sh - 1) break;
        const bool focus = i == studio->leave_focus;
        if (focus) argand_kit_fill(&ink, sx + 1, ry, sw - 2, 1, argand_kit_alpha(s->c, 0.9));
        argand_kit_text(&ink, sx + 3, ry, q.answers[i].name, focus ? s->ink : s->bright);
        const ArgandKitType note = {.fg = focus ? s->ink : s->text, .max = sw - 6 - name_w - key_w};
        argand_kit_type(&ink, sx + 3 + name_w, ry, q.answers[i].does, &note);
        argand_kit_text(&ink, sx + sw - 2 - key_w, ry, q.answers[i].key, focus ? s->ink : s->text);
        argand_kit_hits_add(&studio->leave_hits, &ink, sx + 1, ry, sw - 2, 1, HIT_OPTION, i);
        if (focus) argand_kit_hits_chosen(&studio->leave_hits, &ink);
    }
    sheet_status(studio, &ink);
    return ARGAND_RESULT_OK;
}

void leave_stay(Studio *studio)
{
    studio_status(studio, false, studio->leave_kind == LEAVE_DELETE ? "Kept. Nothing was deleted."
                  : studio->leave_kind == LEAVE_EXPORT || studio->leave_kind == LEAVE_MOCK ? "Nothing was exported." : "Stayed. Nothing was put away; Ctrl+S saves.");
}

static void leave_answer(Studio *studio, int chosen)
{
    if (studio->leave_kind == LEAVE_DELETE) {
        studio->close_leave = true;
        if (chosen != DELETE_GO) { leave_stay(studio); return; }
        (void)library_delete(studio, studio->leave_path);
        library_refresh(studio);
        return;
    }
    if (studio->leave_kind == LEAVE_EXPORT) {
        studio->close_leave = true;
        char beside[sizeof studio->leave_path];
        studio_export_beside(studio->leave_path, beside, sizeof beside);
        if (chosen == EXPORT_NOT) leave_stay(studio);
        else studio_export_to(studio, chosen == EXPORT_OVER ? studio->leave_path : beside);
        return;
    }
    if (studio->leave_kind == LEAVE_MOCK) {
        studio->close_leave = true;
        if (chosen == MOCK_NOT) leave_stay(studio);
        else studio_export_go(studio, chosen == MOCK_IN);
        return;
    }
    /* A screen with no file yet is asked its name first. The question stays open under that sheet, so that closing it
     * comes back here, and goes with it once the screen is saved. */
    if (chosen == LEAVE_SAVE && studio_save_first(studio)) return;
    /* The sheet closes first (layers_frame removes it before what is under it), then the answer. */
    studio->close_leave = true;
    if (chosen == LEAVE_STAY) { leave_stay(studio); return; }
    if (chosen == LEAVE_SAVE && !studio_save(studio)) return;        /* the status line says why; the screen stays as it is */
    (void)leave_do(studio);
}

static ArgandResult leave_event(void *state, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    Studio *studio = state;
    if (argand_event_phase(context) != ARGAND_EVENT_TARGET) return ARGAND_RESULT_OK;
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    if (argand_kit_key_pastes(event) || argand_kit_event_asks(event)) return ARGAND_RESULT_OK;     /* left to the host, which pastes */
    reply->consume = true;
    ArgandCellPoint at = {0, 0};
    const bool positioned = argand_event_local_position(context, &at);
    Question q;
    question_of(studio, &q);
    int chosen = -1;
    if (event->kind == ARGAND_EVENT_KEY && event->data.key.state != ARGAND_KEY_RELEASE) {
        const uint32_t code = event->data.key.key;
        if (tab_goes(event)) { reply->consume = false; return ARGAND_RESULT_OK; }
        if (event->data.key.modifiers & (ARGAND_MOD_CONTROL | ARGAND_MOD_ALT)) return ARGAND_RESULT_OK;  /* Ctrl+Q again does not answer for the person */
        if (code == ARGAND_KEY_ESCAPE) { studio_escape(studio, event); return ARGAND_RESULT_OK; }
        if (code == ARGAND_KEY_UP) studio->leave_focus = (studio->leave_focus + q.count - 1) % q.count;
        else if (code == ARGAND_KEY_DOWN || code == ARGAND_KEY_TAB) studio->leave_focus = (studio->leave_focus + 1) % q.count;
        else if (code == ARGAND_KEY_ENTER) chosen = studio->leave_focus;
        for (int i = 0; i < q.count; ++i)
            if (!q.answers[i].key[1] && code == (uint32_t)q.answers[i].key[0]) chosen = i;
    } else if (event->kind == ARGAND_EVENT_POINTER_MOVE && positioned) {
        /* A pointer still resting where it chose what to open points at no answer: Enter keeps the first one, which loses nothing. */
        if (studio->pressed && at.x == studio->press_cell.x && at.y == studio->press_cell.y) return ARGAND_RESULT_OK;
        studio->pressed = false;
        const ArgandKitHit *hit = argand_kit_hits_at(&studio->leave_hits, at.x, at.y);
        if (hit && hit->id == HIT_OPTION) studio->leave_focus = hit->data;
    } else if (event->kind == ARGAND_EVENT_POINTER_DOWN && positioned) {
        /* A click beside the sheet is not an answer: the question stays until one is chosen. */
        const ArgandKitHit *hit = argand_kit_hits_at(&studio->leave_hits, at.x, at.y);
        if (hit && hit->id == HIT_OPTION && !studio_press_again(studio, at)) chosen = hit->data;
    }
    if (chosen >= 0) leave_answer(studio, chosen);
    return ARGAND_RESULT_OK;
}

static const ArgandComponentOps leave_ops = {.measure = fill_measure, .layout = no_layout, .paint = leave_paint, .event = leave_event};

/* ---- opening and closing --------------------------------------------- */

void options_open(Studio *studio)
{
    if (studio->selected < 0 || studio->selected >= studio->project.count) {
        studio_status(studio, false, "Select a piece to see all of its options.");
        return;
    }
    studio->want_options = true;
}

void picker_open(Studio *studio, Form *form, const Row *row, int x, int y)
{
    studio->picker_row = *row;
    studio->picker_form = form;
    int index = 0;
    while (index < form->count && row != &form->rows[index]) ++index;
    const bool inside = index < form->count;
    studio->picker_x = x >= 0 ? x : form->paint_x + form->paint_w * 9 / 20;
    studio->picker_y = y > 0 ? y : form->paint_y + (inside ? index - form->scroll : 0);
    studio->picker_filter[0] = 0;
    studio->picker_scroll = 0;
    /* Start on the value it has. */
    studio->picker_focus = 0;
    char *current = form_value(studio, row);
    const int n = picker_count(studio, row);
    /* Each value tried on a copy of the screen: only what the component takes is offered. */
    memset(studio->picker_refused, 0, sizeof studio->picker_refused);
    for (int i = 0; i < n && i < 320 && (row->value_kind == FIELD_CHOICE || row->value_kind == FIELD_CALLBACK || row->value_kind == FIELD_NAMED) && row->special != SPECIAL_NEW; ++i) {
        char label[64], json[160];
        if (!picker_option(studio, row, i, label, sizeof label, json, sizeof json) || json[0] == '\001') continue;
        studio->picker_refused[i] = !form_accepts(studio, row, json, studio->picker_why[i], sizeof studio->picker_why[i]);
    }
    for (int i = 0; current && i < n; ++i) {
        char label[64], json[160];
        if (picker_option(studio, row, i, label, sizeof label, json, sizeof json) && !strcmp(json, current)) studio->picker_focus = i;
    }
    free(current);
    studio->want_picker = true;
}

/* All options: its rows are in a form, which lets go of the row it holds in view. */
static bool options_reveal(void *state, const ArgandFocusReveal *reveal, int32_t *section)
{
    Studio *studio = state;
    if (!argand_kit_hits_reveal(&studio->options_hits, reveal, section)) return false;
    if (!reveal->asking) form_loosen(&studio->options);
    return true;
}

static bool push(Studio *studio, const ArgandComponentOps *ops, ArgandNodeId *layer, ArgandNodeId *node)
{
    memset(studio->followed, 0, sizeof studio->followed);
    const ArgandModalLayerOptions options = {.bounds = {{0, 0}, {0, 0}}, .dismissible = false};
    if (argand_modal_push(studio->tree, studio->stack, &options, layer) != ARGAND_RESULT_OK) return false;
    if (argand_tree_mount(studio->tree, *layer, ops, studio, (ArgandMountOptions){true, true, true}, node) != ARGAND_RESULT_OK) {
        bool removed;
        (void)argand_modal_dismiss(studio->tree, studio->stack, true, &removed);
        return false;
    }
    (void)argand_tree_set_focus(studio->tree, *node);
    ArgandKitHits *hits = ops == &save_ops ? &studio->save_hits : ops == &leave_ops ? &studio->leave_hits
                          : ops->event == pieces_sheet_event ? &studio->pieces.hits : &studio->picker_hits;
    const bool options_sheet = ops == &options_ops;
    if (ops != &colors_ops)
        (void)argand_tree_set_focus_reveal(studio->tree, *node, options_sheet ? options_reveal : argand_kit_hits_reveal, options_sheet ? (void *)studio : (void *)hits);
    return true;
}

static void pop(Studio *studio, ArgandNodeId *layer, ArgandNodeId *node)
{
    bool removed;
    (void)argand_modal_dismiss(studio->tree, studio->stack, true, &removed);
    *layer = *node = (ArgandNodeId){0};
}

static const ArgandComponentOps pieces_ops = {.measure = fill_measure, .layout = no_layout, .paint = pieces_sheet_paint, .event = pieces_sheet_event};

/* Where Tab has come to is what the arrows and the keys of that list go on from: its row is chosen as the arrows choose it.
 * The packs, the samples and the library choose at the key itself (tab_row). */
static void tab_chooses(Studio *studio)
{
    const ArgandNodeId none = {0};
    const ArgandNodeId top = studio->save_node.tree ? studio->save_node : studio->leave_node.tree ? studio->leave_node
                             : studio->picker_node.tree ? studio->picker_node : studio->colors.node.tree ? none
                             : studio->menu_node.tree ? studio->menu_node : studio->pieces.node.tree ? none
                             : studio->options_node.tree ? studio->options_node : studio->library_node.tree ? studio->library_node
                             : studio->packs_node.tree ? studio->packs_node : studio->samples_node.tree ? studio->samples_node
                             : studio->import_node.tree ? none : studio->node;
    ArgandFocusStop stop = {0};
    if (!top.tree || !tab_on(studio, top, &stop)) { studio->tab_node = none; return; }
    const bool same = !memcmp(&studio->tab_node, &top, sizeof top) && studio->tab_stop.id == stop.id && studio->tab_stop.data == stop.data &&
                      studio->tab_stop.section == stop.section;
    studio->tab_node = top;
    studio->tab_stop = stop;
    if (same) return;
    const int id = (int)stop.id, data = (int)stop.data;
    if (top.slot == studio->node.slot) several_follow(studio, false);
    if (studio->save_node.tree) { save_follow(studio, id, data); return; }
    if (id == form_hit() && !studio->editing && (studio->options_node.tree || top.slot == studio->node.slot)) {
        (studio->options_node.tree ? &studio->options : &studio->desk)->focus = (data >> 8) & 0xffff;
        if (!studio->options_node.tree) studio_desk_area();
        return;
    }
    if (id == HIT_LOOK && (studio->packs_node.tree || studio->samples_node.tree)) { board_focus(data); return; }
    if (studio->leave_node.tree) { if (id == HIT_OPTION) studio->leave_focus = data; return; }
    if (studio->picker_node.tree) { if (id == HIT_OPTION) studio->picker_focus = data; return; }
    if (studio->menu_node.tree) { if (id == HIT_OPTION) studio->menu_focus = data; return; }
    if (studio->library_node.tree) {
        if (id != HIT_OPTION && id != HIT_DELETE && id != HIT_TAB) return;
        studio->library_hover = -1;
        studio->library_in_history = id == HIT_TAB;
        if (id == HIT_TAB) studio->library_version = data;
        return;
    }
    if ((studio->packs_node.tree || studio->samples_node.tree) && id == HIT_OPTION) board_focus(-1);
}

static void layers_change(Studio *studio);

void layers_frame(Studio *studio)
{
    layers_change(studio);
    tab_chooses(studio);
}

static void layers_change(Studio *studio)
{
    /* The Save sheet lies over whatever asked for it, the question about unsaved changes included. */
    if (studio->close_save) {
        if (studio->save_node.tree) pop(studio, &studio->save_layer, &studio->save_node);
        studio->close_save = false;
        if (studio->library_node.tree) library_refresh(studio);
    }
    /* The question about unsaved changes lies over everything else: it is removed first and opened last. */
    if (studio->close_leave) {
        if (studio->leave_node.tree) pop(studio, &studio->leave_layer, &studio->leave_node);
        studio->close_leave = false;
    }
    /* The menu is removed before anything it asked for is opened: it is the top layer while it is open. */
    if (studio->close_menu) {
        if (studio->menu_node.tree) pop(studio, &studio->menu_layer, &studio->menu_node);
        studio->close_menu = false;
    }
    if (studio->pieces.close) {
        if (studio->pieces.node.tree) pop(studio, &studio->pieces.layer, &studio->pieces.node);
        studio->pieces.close = false;
    }
    if (studio->close_picker || (studio->close_options && studio->picker_node.tree)) {
        if (studio->picker_node.tree) pop(studio, &studio->picker_layer, &studio->picker_node);
        studio->close_picker = false;
    }
    if (studio->colors.close) {
        if (studio->colors.node.tree) pop(studio, &studio->colors.layer, &studio->colors.node);
        studio->colors.close = false;
    }
    if (studio->close_options) {
        if (studio->options_node.tree) pop(studio, &studio->options_layer, &studio->options_node);
        studio->close_options = false;
        if (studio->editing && studio->edit_form == &studio->options) studio->editing = false;
    }
    if (studio->close_library) {
        if (studio->library_node.tree) pop(studio, &studio->library_layer, &studio->library_node);
        studio->close_library = false;
    }
    if (studio->want_library) {
        studio->want_library = false;
        if (!studio->library_node.tree && !studio->options_node.tree) {
            library_refresh(studio);
            studio->library_in_history = false;
            push(studio, &library_ops, &studio->library_layer, &studio->library_node);
        }
    }
    if (studio->close_packs) {
        if (studio->packs_node.tree) pop(studio, &studio->packs_layer, &studio->packs_node);
        studio->close_packs = false;
    }
    if (studio->want_packs) {
        studio->want_packs = false;
        if (!studio->packs_node.tree && !studio->options_node.tree && packs_load()) push(studio, &packs_ops, &studio->packs_layer, &studio->packs_node);
    }
    if (studio->close_samples) {
        if (studio->samples_node.tree) pop(studio, &studio->samples_layer, &studio->samples_node);
        studio->close_samples = false;
    }
    if (studio->close_import) {
        if (studio->import_node.tree) pop(studio, &studio->import_layer, &studio->import_node);
        studio->close_import = false;
    }
    if (studio->want_import) {
        studio->want_import = false;
        if (!studio->import_node.tree && !studio->options_node.tree) push(studio, &import_ops, &studio->import_layer, &studio->import_node);
    }
    if (studio->want_samples) {
        studio->want_samples = false;
        if (!studio->samples_node.tree && !studio->options_node.tree) push(studio, &samples_ops, &studio->samples_layer, &studio->samples_node);
    }
    if (studio->want_options) {
        studio->want_options = false;
        if (!studio->options_node.tree) {
            studio->options.focus = -1;
            studio->options.scroll = 0;
            int counts[LAYER_COUNT];
            layer_counts(studio, counts);
            if (!counts[studio->options.layer]) studio->options.layer = LAYER_BASICS;
            push(studio, &options_ops, &studio->options_layer, &studio->options_node);
        }
    }
    if (studio->colors.want) {
        studio->colors.want = false;
        if (!studio->colors.node.tree) push(studio, &colors_ops, &studio->colors.layer, &studio->colors.node);
    }
    if (studio->want_picker) {
        studio->want_picker = false;
        if (!studio->picker_node.tree) push(studio, &picker_ops, &studio->picker_layer, &studio->picker_node);
    }
    if (studio->pieces.want) {
        studio->pieces.want = false;
        if (!studio->pieces.node.tree && !studio->options_node.tree) push(studio, &pieces_ops, &studio->pieces.layer, &studio->pieces.node);
    }
    if (studio->want_menu) {
        studio->want_menu = false;
        if (!studio->menu_node.tree && !studio->options_node.tree) push(studio, &menu_ops, &studio->menu_layer, &studio->menu_node);
    }
    if (studio->want_leave) {
        studio->want_leave = false;
        if (!studio->leave_node.tree) push(studio, &leave_ops, &studio->leave_layer, &studio->leave_node);
    }
    if (studio->want_save) {
        studio->want_save = false;
        save_sheet_check(studio);
        if (!studio->save_node.tree) push(studio, &save_ops, &studio->save_layer, &studio->save_node);
    }
}

bool layers_mount(Studio *studio, ArgandNodeId parent, ArgandNodeId *studio_parent)
{
    studio->desk.index = 0;
    studio->options.index = 1;
    studio->options.all = true;
    studio->desk.focus = studio->options.focus = -1;
    if (argand_modal_stack_mount(studio->tree, parent, (ArgandMountOptions){true, false, true}, &studio->stack) != ARGAND_RESULT_OK) return false;
    *studio_parent = studio->stack;
    return true;
}
