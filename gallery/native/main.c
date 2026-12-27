/* argand-gallery: the Gallery's manifest (gallery/catalogue.json) browsed
 * in a real terminal through the SDK's POSIX host.
 *
 *   argand-gallery [--root DIR] [--catalogue FILE] [--entry ID] [--time MS]
 *                    [--script FILE] [--size CxR] [--dump PATH] [--report PATH]
 *
 * The screen is stock components: a search editor, the entry list (a choice
 * list), a parameters panel (a choice list of the selected element's fields
 * and the scene's values, generated from the scene registry's field tables,
 * with a value editor), the entry's title, a view of its scene, and a
 * transport row (a play button, the time and a progress bar as the scrub
 * bar). The entry plays in its own ArgandScene at its document's size; the view
 * copies that scene's frame cell for cell. Edits go to the live scene as
 * scene commands.
 *
 * Keys: Tab moves focus. Up and Down choose an entry or a field. Ctrl+F (or
 * "/") searches; Enter or Escape returns to the list. Ctrl+P (or Space
 * outside the scene) plays and pauses; Ctrl+Left and Ctrl+Right (or "," and
 * ".") step 100 ms, "<" and ">" 10 ms; Ctrl+G seeks to a time typed in
 * milliseconds; Ctrl+R returns to the start. In the parameters list,
 * Enter edits the field in the value editor (Enter applies, Escape
 * cancels), "+" and "-" step a number, toggle a boolean or cycle a choice,
 * Page Up and Page Down choose another element. With the scene focused
 * (click it, or Tab to it), keys, text, paste and the pointer go to the
 * scene. A click on the scrub bar seeks. Ctrl+Q quits.
 *
 * --script runs headless instead of on the terminal: a JSON array of steps,
 * each one of {"key": name|char, "modifiers": bits}, {"text": "..."},
 * {"paste": "..."}, {"bytes": "..."} (terminal input bytes, read by the
 * SDK's input decoder as the host reads them), {"click"|"press"|"release"|
 * "move": [x, y]}, {"wheel": [x, y, dy]}, {"wait": ms} (the clock runs),
 * {"resize": [columns, rows]}, {"dump": PATH} (the frame now, and the report
 * as PATH.json). The steps go through the same reserved-key
 * and intent handling as the terminal. --dump writes the final frame as
 * "x y scalar fg bg" per cell (raw: every cell as stored); --report writes
 * {entry, timeUs, view: [x, y, columns, rows], scene: [columns, rows],
 * failures, error, playing, focus, fields}.
 */
#define _POSIX_C_SOURCE 200809L

#include "player.h"

#include <argand/controls.h>
#include <argand/input.h>
#include <argand/posix_host.h>
#include <argand/text.h>
#include <argand/window.h>

#include <errno.h>
#include <math.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#ifndef GALLERY_ROOT
#define GALLERY_ROOT "."
#endif

#define RGB(v) ((ArgandRgba){(uint8_t)((v) >> 16), (uint8_t)((v) >> 8), (uint8_t)(v), 255})
#define TEXT(s) ((ArgandByteView){(s), strlen(s)})

typedef struct Entry {
    char *id, *title, *family, *document, *haystack;
    ArgandTimeUs start, end, initial;
    bool loop;
} Entry;

/* A row of the parameters list: a field of the selected element (a scalar
 * field of its op's table) or a scene value. */
typedef struct Row {
    char name[64], type[16];
    uint32_t field;              /* The field's table in the help document, or NONE for a value. */
    char label[160], value[96];
} Row;

enum { MAX_ROWS = 96, MAX_ELEMENTS = 64 };

typedef enum Action {
    DO_NOTHING, DO_PLAY, DO_FOCUS_SEARCH, DO_FOCUS_LIST, DO_STEP_TIME, DO_STEP_ROW, DO_EDIT, DO_CANCEL, DO_ELEMENT, DO_SEEK
} Action;

typedef struct App {
    ArgandTree *tree;
    ArgandNodeId shell, header, search, list, element, fields, value, about, title, view, play, time, scrub, status;
    ArgandEditor *search_text, *value_text;
    ArgandControlStyle controls;
    Entry *entries;
    size_t count, *shown, shown_count, current;
    ArgandChoiceEntry *choices;
    char **choice_labels;
    char *doc_text;
    ArgandJson *doc, *help, *info;
    Player player;
    char elements[MAX_ELEMENTS][64];
    size_t element_count, element_at;
    Row rows[MAX_ROWS];
    size_t row_count, row_at;
    bool editing, going, playing, quit;
    ArgandTimeUs now, last, scene_time;
    ArgandMotionPolicy motion;
    ArgandJsonWriter *out;
    char root[1024], message[320];
    const char *closing_focus;    /* Focus when the terminal closed (closing clears it). */
    Action action;                /* What the last event asked the shell for. */
    double action_value;
} App;

static const ArgandKeyChord reserved_chords[] = {
    {.key = 'q', .modifiers = ARGAND_MOD_CONTROL}, {.key = 'c', .modifiers = ARGAND_MOD_CONTROL},
    {.key = 'f', .modifiers = ARGAND_MOD_CONTROL}, {.key = 'p', .modifiers = ARGAND_MOD_CONTROL},
    {.key = 'r', .modifiers = ARGAND_MOD_CONTROL}, {.key = 'g', .modifiers = ARGAND_MOD_CONTROL},
    {.key = ARGAND_KEY_LEFT, .modifiers = ARGAND_MOD_CONTROL}, {.key = ARGAND_KEY_RIGHT, .modifiers = ARGAND_MOD_CONTROL},
};
static const ArgandDispatchPolicy policy = {.reserved = reserved_chords, .reserved_count = sizeof reserved_chords / sizeof *reserved_chords,
                                            .traverse_focus = true};

/* ---- small helpers ---- */

static char *slurp(const char *path, size_t *length)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    size_t cap = 1 << 16, n = 0;
    char *data = malloc(cap);
    for (size_t got; data && (got = fread(data + n, 1, cap - n, f)) > 0;) {
        n += got;
        if (n == cap) { char *grown = realloc(data, cap *= 2); if (!grown) { free(data); data = NULL; } else data = grown; }
    }
    fclose(f);
    if (length) *length = n;
    return data;
}

static char *json_string(const ArgandJson *j, uint32_t token)
{
    if (token == ARGAND_JSON_NONE || argand_json_token(j, token)->type != ARGAND_JSON_STRING) return calloc(1, 1);
    const ArgandByteView span = argand_json_span(j, token);
    char *out = malloc(span.count + 1);
    size_t n = 0;
    if (out && argand_json_string(j, token, out, span.count + 1, &n)) out[0] = 0;
    return out;
}

static double json_number(const ArgandJson *j, uint32_t object, const char *key, double fallback)
{
    const uint32_t t = object == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_field(j, object, key);
    return t != ARGAND_JSON_NONE && argand_json_token(j, t)->type == ARGAND_JSON_NUMBER ? argand_json_token(j, t)->number : fallback;
}

static bool same(ArgandNodeId a, ArgandNodeId b) { return a.tree == b.tree && a.slot == b.slot && a.generation == b.generation; }

static ArgandTimeUs monotonic_us(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (ArgandTimeUs)ts.tv_sec * 1000000u + (ArgandTimeUs)(ts.tv_nsec / 1000);
}

static void say(App *app, const char *text)
{
    snprintf(app->message, sizeof app->message, "%s", text);
}

static ArgandJson *parse_view(ArgandByteView text)
{
    ArgandJson *j = NULL;
    const ArgandJsonLimits limits = {.bytes = 0, .tokens = 1u << 22, .depth = 0};
    return argand_json_parse(NULL, text, &limits, &j, NULL) ? NULL : j;
}

/* ---- the manifest ---- */

static int load_manifest(App *app, const char *path)
{
    size_t n;
    char *text = slurp(path, &n);
    ArgandJson *j = text ? parse_view((ArgandByteView){text, n}) : NULL;
    free(text);
    const uint32_t entries = j ? argand_json_field(j, 0, "entries") : ARGAND_JSON_NONE;
    if (entries == ARGAND_JSON_NONE) { fprintf(stderr, "argand-gallery: cannot read the catalogue %s\n", path); argand_json_destroy(j); return 0; }
    app->count = argand_json_token(j, entries)->count;
    app->entries = calloc(app->count ? app->count : 1, sizeof *app->entries);
    app->shown = calloc(app->count ? app->count : 1, sizeof *app->shown);
    app->choices = calloc(app->count ? app->count : 1, sizeof *app->choices);
    app->choice_labels = calloc(app->count ? app->count : 1, sizeof *app->choice_labels);
    size_t i = 0;
    for (uint32_t e = argand_json_first(j, entries); e != ARGAND_JSON_NONE; e = argand_json_after(j, entries, e), i++) {
        Entry *entry = &app->entries[i];
        entry->id = json_string(j, argand_json_field(j, e, "id"));
        entry->title = json_string(j, argand_json_field(j, e, "title"));
        entry->family = json_string(j, argand_json_field(j, e, "family"));
        entry->document = json_string(j, argand_json_field(j, e, "document"));
        char *description = json_string(j, argand_json_field(j, e, "description"));
        size_t length = strlen(entry->id) + strlen(entry->title) + strlen(entry->family) + strlen(description) + 8;
        const uint32_t tags = argand_json_field(j, e, "tags");
        if (tags != ARGAND_JSON_NONE)
            for (uint32_t t = argand_json_first(j, tags); t != ARGAND_JSON_NONE; t = argand_json_after(j, tags, t)) length += argand_json_span(j, t).count + 1;
        entry->haystack = malloc(length);
        int at = snprintf(entry->haystack, length, "%s %s %s %s", entry->id, entry->title, entry->family, description);
        if (tags != ARGAND_JSON_NONE)
            for (uint32_t t = argand_json_first(j, tags); t != ARGAND_JSON_NONE; t = argand_json_after(j, tags, t)) {
                char *tag = json_string(j, t);
                at += snprintf(entry->haystack + at, length - (size_t)at, " %s", tag);
                free(tag);
            }
        for (char *c = entry->haystack; *c; c++) if (*c >= 'A' && *c <= 'Z') *c = (char)(*c - 'A' + 'a');
        free(description);
        const uint32_t tl = argand_json_field(j, e, "timeline");
        entry->start = (ArgandTimeUs)json_number(j, tl, "startUs", 0);
        entry->initial = (ArgandTimeUs)json_number(j, tl, "defaultUs", (double)entry->start);
        const double end = json_number(j, tl, "endUs", -1);
        entry->end = end >= 0 ? (ArgandTimeUs)end : (entry->initial + 2000000 > 4000000 ? entry->initial + 2000000 : 4000000);
        const uint32_t loop = tl == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_field(j, tl, "loop");
        entry->loop = loop == ARGAND_JSON_NONE || argand_json_token(j, loop)->type != ARGAND_JSON_FALSE;
        size_t label = strlen(entry->title) + strlen(entry->family) + 8;
        app->choice_labels[i] = malloc(label);
        snprintf(app->choice_labels[i], label, "%s  \xc2\xb7 %s", entry->title, entry->family);
    }
    argand_json_destroy(j);
    return 1;
}

/* ---- the screen ---- */

static ArgandCellStyle style_of(uint32_t fg, uint32_t bg) { return (ArgandCellStyle){RGB(fg), RGB(bg)}; }

enum { INK = 0xd6dde6, MUTED = 0x8796a6, ACCENT = 0x86d5c0, SCREEN = 0x0b1016, PANEL = 0x101823, FOCUS = 0x1d3140, WARN = 0xe7ad73 };

static ArgandResult label_set(App *app, ArgandNodeId node, const char *text, uint32_t fg, uint32_t bg)
{
    const ArgandLabelOptions o = {.text = TEXT(text), .style = {.width = {ARGAND_WIDTH_ONE, ARGAND_WIDTH_TWO}, .wrap = ARGAND_WRAP_NONE, .tab_stop = 8,
                                                         .ellipsis = true, .color = style_of(fg, bg)}};
    return argand_label_set(app->tree, node, &o);
}

static ArgandResult label(App *app, ArgandNodeId parent, const char *text, uint32_t fg, uint32_t bg, ArgandNodeId *out)
{
    const ArgandLabelOptions o = {.text = TEXT(text), .style = {.width = {ARGAND_WIDTH_ONE, ARGAND_WIDTH_TWO}, .wrap = ARGAND_WRAP_NONE, .tab_stop = 8,
                                                         .ellipsis = true, .color = style_of(fg, bg)}};
    return argand_label_mount(app->tree, parent, (ArgandMountOptions){.enabled = true}, &o, out);
}

static ArgandResult panel(App *app, ArgandNodeId parent, const char *title, ArgandNodeId *out)
{
    const ArgandPanelOptions o = {.fill = RGB(PANEL), .padding = {0, 0, 0, 0}, .framed = true, .border = style_of(0x3a4a5a, PANEL),
                                  .title = {.text = TEXT(title), .style = {.width = {ARGAND_WIDTH_ONE, ARGAND_WIDTH_TWO}, .tab_stop = 8, .color = style_of(MUTED, PANEL)}},
                                  .glyphs = argand_border_glyphs(ARGAND_BORDER_ROUNDED)};
    return argand_panel_mount(app->tree, parent, (ArgandMountOptions){.enabled = true, .hit_testable = true}, &o, out);
}

static ArgandBoxItem fixed(uint32_t columns, uint32_t rows)
{
    return (ArgandBoxItem){.columns = columns ? (ArgandExtentRange){columns, columns, true} : (ArgandExtentRange){0, 0, false},
                           .rows = rows ? (ArgandExtentRange){rows, rows, true} : (ArgandExtentRange){0, 0, false},
                           .grow_columns = !columns, .grow_rows = !rows};
}

static ArgandResult box(App *app, ArgandNodeId parent, ArgandBoxLayoutKind kind, const ArgandBoxItem *items, size_t count, ArgandNodeId *out)
{
    const ArgandBoxLayout layout = {.kind = kind, .fallback = fixed(0, 0), .items = items, .item_count = count};
    return argand_box_layout_mount(app->tree, parent, (ArgandMountOptions){.enabled = true, .hit_testable = true}, &layout, out);
}

/* The root: one child filling the screen, and the keys and pointer input no
 * descendant consumed (bubble phase). */
static ArgandResult shell_measure(const void *state, ArgandMeasureContext *context, ArgandConstraints bounds, ArgandCellSize *out)
{
    (void)state;
    *out = (ArgandCellSize){bounds.columns.bounded ? bounds.columns.max : 80, bounds.rows.bounded ? bounds.rows.max : 24};
    ArgandNodeId child;
    ArgandCellSize ignored;
    const ArgandConstraints exact = {{out->columns, out->columns, true}, {out->rows, out->rows, true}};
    if (!argand_measure_child_count(context)) return ARGAND_RESULT_OK;
    ArgandResult r = argand_measure_child_at(context, 0, &child);
    return r ? r : argand_measure_child(context, child, exact, &ignored);
}

static ArgandResult shell_layout(const void *state, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    (void)state;
    ArgandNodeId child;
    if (!argand_layout_child_count(context)) return ARGAND_RESULT_OK;
    ArgandResult r = argand_layout_child_at(context, 0, &child);
    return r ? r : argand_layout_place(context, child, (ArgandCellRect){{0, 0}, assigned}, 0, NULL);
}

static ArgandResult shell_paint(const void *state, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    (void)state;
    return argand_paint_fill(paint, (ArgandCellRect){{0, 0}, assigned}, RGB(SCREEN));
}

static ArgandResult shell_event(void *state, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply);

static const ArgandComponentOps shell_ops = {.measure = shell_measure, .layout = shell_layout, .paint = shell_paint, .event = shell_event};

/* ---- the scene view: the entry's frame, cell for cell ---- */

static ArgandResult view_paint(const void *context, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    App *app = (App *)context;
    ArgandResult r = argand_paint_fill(paint, (ArgandCellRect){{0, 0}, assigned}, RGB(SCREEN));
    const ArgandFrame *frame;
    if (r || !app->player.scene || player_frame(&app->player, &frame)) return r;
    const ArgandCellSize size = argand_frame_size(frame);
    const uint32_t columns = size.columns < assigned.columns ? size.columns : assigned.columns;
    const uint32_t rows = size.rows < assigned.rows ? size.rows : assigned.rows;
    /* The blend hook (view_blend) stores each written cell exactly as the
     * entry's frame holds it: a fill over the region, the glyphs at their
     * leads, then the second column of each wide glyph for its own
     * background. */
    if (columns && rows) r = argand_paint_fill(paint, (ArgandCellRect){{0, 0}, {columns, rows}}, RGB(SCREEN));
    for (uint32_t y = 0; !r && y < rows; y++)
        for (uint32_t x = 0; !r && x < columns; x++) {
            ArgandCellView cell;
            if ((r = argand_frame_cell(frame, (ArgandCellPoint){(int32_t)x, (int32_t)y}, &cell))) break;
            if (!cell.glyph.count || cell.lead.x != (int32_t)x || cell.lead.y != (int32_t)y) continue;
            if (x + cell.glyph_columns > columns) continue;
            r = argand_paint_glyph(paint, (ArgandCellPoint){(int32_t)x, (int32_t)y}, cell.glyph, cell.glyph_columns, cell.style);
            if (!r && cell.glyph_columns == 2) r = argand_paint_fill(paint, (ArgandCellRect){{(int32_t)x + 1, (int32_t)y}, {1, 1}}, RGB(SCREEN));
        }
    return r;
}

static ArgandResult view_blend(void *user, ArgandPaintBlend *cell)
{
    App *app = user;
    const ArgandFrame *frame = app->player.scene ? argand_tree_frame(argand_scene_tree(app->player.scene)) : NULL;
    ArgandCellView source;
    if (!frame || argand_frame_cell(frame, cell->lead, &source)) return ARGAND_RESULT_OK;
    cell->style.background = source.style.background;
    if (cell->fill) {
        /* A fill clears the cell unless it is the second column of a wide
         * glyph, which keeps its glyph and takes its own background. */
        cell->glyph = (ArgandByteView){0};
        return ARGAND_RESULT_OK;
    }
    cell->glyph = source.glyph;
    cell->style = source.style;
    return ARGAND_RESULT_OK;
}

static ArgandResult view_event(void *context, ArgandEventContext *event_context, const ArgandEvent *event, ArgandEventReply *reply)
{
    App *app = context;
    if (argand_event_phase(event_context) != ARGAND_EVENT_TARGET || !app->player.scene) return ARGAND_RESULT_OK;
    ArgandEvent local = *event;
    ArgandCellPoint at;
    switch (event->kind) {
    case ARGAND_EVENT_POINTER_DOWN: case ARGAND_EVENT_POINTER_MOVE: case ARGAND_EVENT_POINTER_UP:
        if (!argand_event_local_position(event_context, &at)) return ARGAND_RESULT_OK;
        local.data.pointer.position = at;
        if (event->kind == ARGAND_EVENT_POINTER_DOWN) { reply->focus = true; reply->capture = ARGAND_CAPTURE_TAKE; }
        if (event->kind == ARGAND_EVENT_POINTER_UP && !event->data.pointer.pressed) reply->capture = ARGAND_CAPTURE_RELEASE;
        break;
    case ARGAND_EVENT_WHEEL:
        if (!argand_event_local_position(event_context, &at)) return ARGAND_RESULT_OK;
        local.data.wheel.position = at;
        break;
    case ARGAND_EVENT_KEY: case ARGAND_EVENT_TEXT: case ARGAND_EVENT_PASTE: case ARGAND_EVENT_POINTER_CANCEL:
    case ARGAND_EVENT_FOCUS_GAIN: case ARGAND_EVENT_FOCUS_LOSS:
        break;
    default:
        return ARGAND_RESULT_OK;
    }
    bool consumed = false;
    if (player_dispatch(&app->player, &local, &consumed)) say(app, argand_scene_error(app->player.scene));
    reply->consume = consumed || event->kind != ARGAND_EVENT_KEY;
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    return ARGAND_RESULT_OK;
}

/* ---- the parameters ---- */

static void json_value_text(const ArgandJson *j, uint32_t token, char *out, size_t capacity)
{
    if (token == ARGAND_JSON_NONE) { snprintf(out, capacity, "-"); return; }
    if (argand_json_token(j, token)->type == ARGAND_JSON_STRING) {
        char *s = json_string(j, token);
        snprintf(out, capacity, "%s", s);
        free(s);
        return;
    }
    if (argand_json_token(j, token)->type == ARGAND_JSON_NUMBER) { snprintf(out, capacity, "%.10g", argand_json_token(j, token)->number); return; }
    /* Objects and arrays (an expression, a style) on one line, spaces collapsed. */
    const ArgandByteView span = argand_json_span(j, token);
    size_t n = 0;
    for (size_t i = 0; i < span.count && n + 1 < capacity; i++) {
        const char c = span.data[i] == '\n' || span.data[i] == '\t' ? ' ' : span.data[i];
        if (c == ' ' && (!n || out[n - 1] == ' ')) continue;
        out[n++] = c;
    }
    out[n] = 0;
}

static uint32_t find_element(const ArgandJson *info, const char *id)
{
    const uint32_t elements = info ? argand_json_field(info, 0, "elements") : ARGAND_JSON_NONE;
    if (elements == ARGAND_JSON_NONE) return ARGAND_JSON_NONE;
    for (uint32_t e = argand_json_first(info, elements); e != ARGAND_JSON_NONE; e = argand_json_after(info, elements, e))
        if (argand_json_string_equal(info, argand_json_field(info, e, "id"), id)) return e;
    return ARGAND_JSON_NONE;
}

static uint32_t find_op(const ArgandJson *help, const char *op)
{
    const uint32_t ops = help ? argand_json_field(help, 0, "operations") : ARGAND_JSON_NONE;
    if (ops == ARGAND_JSON_NONE) return ARGAND_JSON_NONE;
    for (uint32_t o = argand_json_first(help, ops); o != ARGAND_JSON_NONE; o = argand_json_after(help, ops, o))
        if (argand_json_string_equal(help, argand_json_field(help, o, "op"), op)) return o;
    return ARGAND_JSON_NONE;
}

/* The op the element's edits are sent as: a catalog record "old.<op>-<id>"
 * (or "old.<op>") of a catalog scene edits the catalog op; any other element
 * its own op. */
static void edit_target(const App *app, const char *id, char *op, size_t capacity, long *record_id)
{
    *record_id = -1;
    const uint32_t e = find_element(app->info, id);
    char *own = e == ARGAND_JSON_NONE ? calloc(1, 1) : json_string(app->info, argand_json_field(app->info, e, "op"));
    if (app->player.catalog && !strncmp(id, "old.", 4)) {
        snprintf(op, capacity, "%s", id + 4);
        char *dash = strrchr(op, '-');
        if (dash && dash[1] >= '0' && dash[1] <= '9') { *record_id = strtol(dash + 1, NULL, 10); *dash = 0; }
    } else snprintf(op, capacity, "%s", own);
    free(own);
}

static bool scalar_type(const char *type)
{
    static const char *const types[] = {"number", "integer", "boolean", "choice", "color", "string", "glyph"};
    for (size_t i = 0; i < sizeof types / sizeof *types; i++) if (!strcmp(type, types[i])) return true;
    return false;
}

static void refresh_info(App *app)
{
    argand_json_destroy(app->info);
    app->info = NULL;
    if (app->player.scene && !argand_scene_info(app->player.scene, app->out)) app->info = parse_view(argand_json_writer_view(app->out));
}

static void list_elements(App *app)
{
    app->element_count = 0;
    const uint32_t elements = app->info ? argand_json_field(app->info, 0, "elements") : ARGAND_JSON_NONE;
    if (elements == ARGAND_JSON_NONE) return;
    for (uint32_t e = argand_json_first(app->info, elements); e != ARGAND_JSON_NONE && app->element_count < MAX_ELEMENTS;
         e = argand_json_after(app->info, elements, e)) {
        char *id = json_string(app->info, argand_json_field(app->info, e, "id"));
        char *op = json_string(app->info, argand_json_field(app->info, e, "op"));
        const bool keep = app->player.catalog ? !strncmp(id, "old.", 4) && strcmp(id, "old.shell") != 0
                                              : strcmp(op, "box") && strcmp(op, "panel");
        if (keep && strlen(id) < 64) snprintf(app->elements[app->element_count++], 64, "%s", id);
        free(id);
        free(op);
    }
    app->element_at = app->element_count ? app->element_count - 1 : 0;
}

static ArgandResult show_rows(App *app)
{
    ArgandChoiceEntry entries[MAX_ROWS];
    for (size_t i = 0; i < app->row_count; i++) entries[i] = (ArgandChoiceEntry){.label = TEXT(app->rows[i].label)};
    const ArgandChoiceOptions o = {.kind = ARGAND_CHOICE_LIST, .entries = entries, .count = app->row_count,
                                   .selected = app->row_count ? app->row_at : ARGAND_CHOICE_NONE, .style = &app->controls};
    return argand_choice_configure(app->tree, app->fields, &o);
}

static void describe_row(App *app)
{
    char text[320] = "";
    if (app->row_count) {
        const Row *row = &app->rows[app->row_at];
        if (row->field == ARGAND_JSON_NONE) snprintf(text, sizeof text, "%s: a scene value (set)", row->name);
        else {
            char *help = json_string(app->help, argand_json_field(app->help, row->field, "help"));
            const double lo = json_number(app->help, row->field, "minimum", NAN), hi = json_number(app->help, row->field, "maximum", NAN);
            int n = snprintf(text, sizeof text, "%s (%s)", row->name, row->type);
            if (lo == lo && hi == hi && strcmp(row->type, "string")) n += snprintf(text + n, sizeof text - (size_t)n, " %g..%g", lo, hi);
            const uint32_t choices = argand_json_field(app->help, row->field, "choices");
            if (choices != ARGAND_JSON_NONE) {
                const ArgandByteView span = argand_json_span(app->help, choices);
                n += snprintf(text + n, sizeof text - (size_t)n, " %.*s", (int)(span.count > 120 ? 120 : span.count), span.data);
            }
            if (*help) snprintf(text + n, sizeof text - (size_t)n, ": %s", help);
            free(help);
        }
    }
    label_set(app, app->about, text, MUTED, PANEL);
}

/* The rows for the selected element: every scalar field of its op's table,
 * with the value the element was authored with (or "-" for the op's
 * fallback), then the scene's values. */
static void build_rows(App *app)
{
    app->row_count = 0;
    char element_line[160] = "no elements";
    if (app->element_count) {
        const char *id = app->elements[app->element_at];
        char op[64];
        long record_id;
        edit_target(app, id, op, sizeof op, &record_id);
        snprintf(element_line, sizeof element_line, "%s (%s)  %zu of %zu, PgUp/PgDn", id, op, app->element_at + 1, app->element_count);
        const uint32_t table = find_op(app->help, op), e = find_element(app->info, id);
        const uint32_t fields = table == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_field(app->help, table, "fields");
        const uint32_t args = e == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_field(app->info, e, "args");
        if (fields != ARGAND_JSON_NONE)
            for (uint32_t f = argand_json_first(app->help, fields); f != ARGAND_JSON_NONE && app->row_count < MAX_ROWS; f = argand_json_after(app->help, fields, f)) {
                Row *row = &app->rows[app->row_count];
                char *name = json_string(app->help, argand_json_field(app->help, f, "name")), *type = json_string(app->help, argand_json_field(app->help, f, "type"));
                const uint32_t list = argand_json_field(app->help, f, "list");
                const bool ok = scalar_type(type) && strcmp(name, "id") && strcmp(name, "parent") && strlen(name) < sizeof row->name &&
                                strlen(type) < sizeof row->type && (list == ARGAND_JSON_NONE || argand_json_token(app->help, list)->type != ARGAND_JSON_TRUE);
                if (ok) {
                    snprintf(row->name, sizeof row->name, "%s", name);
                    snprintf(row->type, sizeof row->type, "%s", type);
                    row->field = f;
                    json_value_text(app->info, args == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_field(app->info, args, name), row->value, sizeof row->value);
                    snprintf(row->label, sizeof row->label, "%-18s %s", name, row->value);
                    app->row_count++;
                }
                free(name);
                free(type);
            }
    }
    const uint32_t values = app->info ? argand_json_field(app->info, 0, "values") : ARGAND_JSON_NONE;
    if (values != ARGAND_JSON_NONE)
        for (uint32_t k = argand_json_first(app->info, values); k != ARGAND_JSON_NONE && app->row_count < MAX_ROWS; k = argand_json_after(app->info, values, k)) {
            Row *row = &app->rows[app->row_count];
            char *path = json_string(app->info, k);
            if (strlen(path) < sizeof row->name) {
                snprintf(row->name, sizeof row->name, "%s", path);
                snprintf(row->type, sizeof row->type, "value");
                row->field = ARGAND_JSON_NONE;
                json_value_text(app->info, k + 1, row->value, sizeof row->value);
                snprintf(row->label, sizeof row->label, "%-18s %s", path, row->value);
                app->row_count++;
            }
            free(path);
        }
    if (app->row_at >= app->row_count) app->row_at = app->row_count ? app->row_count - 1 : 0;
    label_set(app, app->element, element_line, ACCENT, PANEL);
    show_rows(app);
    describe_row(app);
}

/* Send one field or value to the live scene: {op, id, field: value} merges
 * into the element (a catalog record merges as the catalog's partial
 * update does), {"op":"set"} writes a value. text is parsed by the field's
 * type. */
static void apply_edit(App *app, const char *text)
{
    if (!app->row_count || !app->player.scene) return;
    const Row *row = &app->rows[app->row_at];
    ArgandJsonWriter *w = app->out;
    argand_json_writer_reset(w);
    argand_json_write_begin(w, '{');
    double number = 0;
    const bool numeric = !argand_json_decimal(TEXT(text), &number);
    const bool truth = !strcmp(text, "true"), falsity = !strcmp(text, "false");
    if (row->field == ARGAND_JSON_NONE) {
        argand_json_write_key(w, "op");
        argand_json_write_text(w, "set");
        argand_json_write_key(w, "path");
        argand_json_write_text(w, row->name);
        argand_json_write_key(w, "value");
        if (numeric) argand_json_write_number(w, number);
        else if (truth || falsity) argand_json_write_bool(w, truth);
        else argand_json_write_text(w, text);
    } else {
        char op[64];
        long record_id;
        edit_target(app, app->elements[app->element_at], op, sizeof op, &record_id);
        argand_json_write_key(w, "op");
        argand_json_write_text(w, op);
        if (!app->player.catalog) { argand_json_write_key(w, "id"); argand_json_write_text(w, app->elements[app->element_at]); }
        else if (record_id >= 0) { argand_json_write_key(w, "id"); argand_json_write_integer(w, record_id); }
        argand_json_write_key(w, row->name);
        if (!strcmp(row->type, "number") || !strcmp(row->type, "integer")) {
            if (!numeric) { say(app, "Not applied: a number is needed."); return; }
            argand_json_write_number(w, number);
        } else if (!strcmp(row->type, "boolean")) {
            if (!truth && !falsity) { say(app, "Not applied: true or false is needed."); return; }
            argand_json_write_bool(w, truth);
        } else argand_json_write_text(w, text);
    }
    argand_json_write_end(w);
    if (argand_json_writer_status(w)) { say(app, "Not applied: the command could not be written."); return; }
    const ArgandByteView command = argand_json_writer_view(w);
    char *copy = malloc(command.count + 1);
    if (!copy) return;
    memcpy(copy, command.data, command.count);
    copy[command.count] = 0;
    char note[320];
    if (player_command(&app->player, (ArgandByteView){copy, command.count})) snprintf(note, sizeof note, "Not applied: %s", argand_scene_error(app->player.scene));
    else snprintf(note, sizeof note, "Sent %s", copy);
    say(app, note);
    free(copy);
    const size_t keep = app->row_at, element = app->element_at;
    refresh_info(app);
    build_rows(app);
    app->element_at = element;
    app->row_at = keep < app->row_count ? keep : app->row_at;
    show_rows(app);
    describe_row(app);
    argand_tree_invalidate(app->tree, app->view, ARGAND_INVALIDATE_PAINT);
}

/* "+" and "-": a number by a hundredth of its range (or by one), a boolean
 * toggled, a choice cycled. */
static void step_row(App *app, int direction)
{
    if (!app->row_count) return;
    const Row *row = &app->rows[app->row_at];
    char text[96];
    double v = 0;
    if (!strcmp(row->type, "boolean")) snprintf(text, sizeof text, "%s", strcmp(row->value, "true") ? "true" : "false");
    else if (!strcmp(row->type, "choice")) {
        const uint32_t choices = argand_json_field(app->help, row->field, "choices");
        if (choices == ARGAND_JSON_NONE || !argand_json_token(app->help, choices)->count) return;
        uint32_t at = argand_json_first(app->help, choices), first = at, last = at, previous = ARGAND_JSON_NONE, pick = ARGAND_JSON_NONE;
        for (uint32_t c = first; c != ARGAND_JSON_NONE; previous = c, c = argand_json_after(app->help, choices, c)) {
            last = c;
            if (argand_json_string_equal(app->help, c, row->value)) {
                const uint32_t next = argand_json_after(app->help, choices, c);
                pick = direction > 0 ? (next != ARGAND_JSON_NONE ? next : first) : (previous != ARGAND_JSON_NONE ? previous : ARGAND_JSON_NONE);
                if (pick == ARGAND_JSON_NONE) pick = last;
                if (direction < 0 && previous == ARGAND_JSON_NONE) {
                    for (uint32_t d = c; d != ARGAND_JSON_NONE; d = argand_json_after(app->help, choices, d)) pick = d;
                }
                break;
            }
        }
        if (pick == ARGAND_JSON_NONE) pick = first;
        char *s = json_string(app->help, pick);
        snprintf(text, sizeof text, "%s", s);
        free(s);
        (void)at;
    } else if (!argand_json_decimal(TEXT(row->value), &v) || !strcmp(row->value, "-")) {
        if (!strcmp(row->value, "-")) v = row->field != ARGAND_JSON_NONE ? json_number(app->help, row->field, "default", 0) : 0;
        double lo = row->field != ARGAND_JSON_NONE ? json_number(app->help, row->field, "minimum", NAN) : NAN;
        double hi = row->field != ARGAND_JSON_NONE ? json_number(app->help, row->field, "maximum", NAN) : NAN;
        double by = lo == lo && hi == hi && hi - lo <= 1e6 ? (hi - lo) / 100 : 1;
        if (!strcmp(row->type, "integer") && by < 1) by = 1;
        if (!strcmp(row->type, "integer")) by = (double)(long long)by;
        v += direction * by;
        if (lo == lo && v < lo) v = lo;
        if (hi == hi && v > hi) v = hi;
        size_t n;
        if (argand_json_number_format(v, text, sizeof text, &n)) return;
    } else return;
    apply_edit(app, text);
}

/* ---- entries, time and the transport ---- */

static void show_transport(App *app)
{
    const Entry *e = app->current < app->count ? &app->entries[app->current] : NULL;
    char text[64];
    snprintf(text, sizeof text, "%8.3f s / %.1f s", (double)app->scene_time / 1e6, e ? (double)e->end / 1e6 : 0.0);
    label_set(app, app->time, text, INK, SCREEN);
    const uint32_t span = e && e->end > e->start ? (uint32_t)((e->end - e->start) / 1000) : 1;
    const uint32_t at = e && app->scene_time > e->start ? (uint32_t)((app->scene_time - e->start) / 1000) : 0;
    argand_progress_set(app->tree, app->scrub, (ArgandProgressOptions){.value = at < span ? at : span, .maximum = span,
                                                                .filled = style_of(ACCENT, 0x24323f), .remaining = style_of(0x3a4a5a, 0x18222d)});
    argand_button_configure(app->tree, app->play, TEXT(app->playing ? "Pause" : "Play"), &app->controls);
    char status[400];
    if (app->player.failures)
        snprintf(status, sizeof status, "%zu step(s) failed: %s%s%s", app->player.failures, app->player.error, *app->message ? "  |  " : "", app->message);
    else snprintf(status, sizeof status, "%s", *app->message ? app->message : "Tab focus  / search  Ctrl+P play  Ctrl+Left/Right or , . step  Ctrl+G go to  Enter edit  +/- adjust  Ctrl+Q quit");
    label_set(app, app->status, status, app->player.failures ? WARN : MUTED, SCREEN);
}

static void seek(App *app, ArgandTimeUs t)
{
    if (!app->doc) return;
    player_close(&app->player);
    player_open(&app->player, app->doc, t, app->motion);
    app->scene_time = t;
    refresh_info(app);
    argand_tree_invalidate(app->tree, app->view, ARGAND_INVALIDATE_PAINT);
}

static void open_entry(App *app, size_t index)
{
    if (index >= app->count || index == app->current) return;
    player_close(&app->player);
    argand_json_destroy(app->doc);
    argand_json_destroy(app->help);
    free(app->doc_text);
    app->doc = app->help = NULL;
    app->doc_text = NULL;
    app->current = index;
    const Entry *e = &app->entries[index];
    char path[2048];
    snprintf(path, sizeof path, "%s/%s", app->root, e->document);
    size_t n;
    app->doc_text = slurp(path, &n);
    app->doc = app->doc_text ? parse_view((ArgandByteView){app->doc_text, n}) : NULL;
    app->message[0] = 0;
    if (!app->doc) {
        snprintf(app->message, sizeof app->message, "cannot read %s", e->document);
    } else {
        seek(app, e->initial);
        if (app->player.scene && !argand_scene_help(app->player.scene, app->out)) app->help = parse_view(argand_json_writer_view(app->out));
    }
    char title[400];
    snprintf(title, sizeof title, "%s  \xc2\xb7 %s  \xc2\xb7 %s  \xc2\xb7 %u x %u", e->title, e->family, e->id,
             app->player.size.columns, app->player.size.rows);
    label_set(app, app->title, title, INK, SCREEN);
    list_elements(app);
    app->row_at = 0;
    build_rows(app);
    show_transport(app);
}

static void set_playing(App *app, bool playing)
{
    app->playing = playing;
    app->last = app->now;
    show_transport(app);
}

static void step_time(App *app, int64_t by)
{
    const Entry *e = app->current < app->count ? &app->entries[app->current] : NULL;
    if (!e) return;
    int64_t t = (int64_t)app->scene_time + by;
    if (t < (int64_t)e->start) t = (int64_t)e->start;
    if (t > (int64_t)e->end) t = (int64_t)e->end;
    app->playing = false;
    seek(app, (ArgandTimeUs)t);
    build_rows(app);
    show_transport(app);
}

/* The clock: a playing scene advances by the time that passed, plays its
 * steps up to there, and loops or stops at the entry's end. */
static void tick(App *app, ArgandTimeUs now)
{
    const ArgandTimeUs elapsed = now > app->last ? now - app->last : 0;
    app->now = now;
    app->last = now;
    if (!app->playing || !app->player.scene || app->current >= app->count) return;
    const Entry *e = &app->entries[app->current];
    ArgandTimeUs t = app->scene_time + elapsed;
    if (t > e->end) {
        if (!e->loop) { app->playing = false; t = e->end; }
        else { seek(app, e->start); show_transport(app); return; }
    }
    if (player_play(&app->player, t, app->motion)) app->playing = false;
    app->scene_time = t;
    argand_tree_invalidate(app->tree, app->view, ARGAND_INVALIDATE_PAINT);
    show_transport(app);
}

/* ---- the list and search ---- */

static void filter(App *app)
{
    char terms[256];
    const ArgandByteView q = argand_text_bytes(argand_editor_text(app->search_text));
    snprintf(terms, sizeof terms, "%.*s", (int)(q.count < 255 ? q.count : 255), q.data);
    for (char *c = terms; *c; c++) if (*c >= 'A' && *c <= 'Z') *c = (char)(*c - 'A' + 'a');
    app->shown_count = 0;
    size_t selected = ARGAND_CHOICE_NONE;
    for (size_t i = 0; i < app->count; i++) {
        bool match = true;
        char copy[256];
        snprintf(copy, sizeof copy, "%s", terms);
        for (char *t = strtok(copy, " "); t && match; t = strtok(NULL, " ")) match = strstr(app->entries[i].haystack, t) != NULL;
        if (!match) continue;
        if (i == app->current) selected = app->shown_count;
        app->choices[app->shown_count] = (ArgandChoiceEntry){.label = TEXT(app->choice_labels[i])};
        app->shown[app->shown_count++] = i;
    }
    const ArgandChoiceOptions o = {.kind = ARGAND_CHOICE_LIST, .entries = app->choices, .count = app->shown_count,
                                   .selected = selected, .style = &app->controls};
    argand_choice_configure(app->tree, app->list, &o);
    char head[160];
    snprintf(head, sizeof head, "Argand Gallery  \xc2\xb7 %zu of %zu entries  \xc2\xb7 every frame rendered live by the SDK",
             app->shown_count, app->count);
    label_set(app, app->header, head, ACCENT, SCREEN);
}

static void focus(App *app, ArgandNodeId node) { argand_tree_set_focus(app->tree, node); }

static void begin_edit(App *app)
{
    if (!app->row_count) return;
    const Row *row = &app->rows[app->row_at];
    const char *v = strcmp(row->value, "-") ? row->value : "";
    argand_editor_replace(app->value_text, (ArgandByteSpan){0, argand_text_bytes(argand_editor_text(app->value_text)).count}, TEXT(v),
                          (ArgandEditorSelection){0});
    argand_editor_move(app->value_text, ARGAND_TEXT_MOVE_DOCUMENT_END, false);
    argand_tree_invalidate(app->tree, app->value, ARGAND_INVALIDATE_PAINT);
    app->editing = true;
    focus(app, app->value);
    char note[160];
    snprintf(note, sizeof note, "Editing %s: Enter applies, Escape cancels.", row->name);
    say(app, note);
    show_transport(app);
}

/* Ctrl+G: the value editor takes a time in milliseconds to seek to. */
static void begin_goto(App *app)
{
    argand_editor_replace(app->value_text, (ArgandByteSpan){0, argand_text_bytes(argand_editor_text(app->value_text)).count}, (ArgandByteView){0},
                          (ArgandEditorSelection){0});
    argand_tree_invalidate(app->tree, app->value, ARGAND_INVALIDATE_PAINT);
    app->editing = false;
    app->going = true;
    focus(app, app->value);
    say(app, "Go to: type a time in milliseconds, Enter seeks, Escape cancels.");
    show_transport(app);
}

/* ---- input ---- */

static void command_key(App *app, const ArgandEvent *event)
{
    const uint32_t key = event->data.key.key;
    if (key == 'q' || key == 'c') app->quit = true;
    else if (key == 'f') focus(app, app->search);
    else if (key == 'p') set_playing(app, !app->playing);
    else if (key == 'r' && app->current < app->count) step_time(app, -(int64_t)app->scene_time);
    else if (key == 'g') begin_goto(app);
    else if (key == ARGAND_KEY_LEFT) step_time(app, -100000);
    else if (key == ARGAND_KEY_RIGHT) step_time(app, 100000);
}

static ArgandResult reserved(void *context, const ArgandEvent *event, ArgandByteView text)
{
    (void)text;
    command_key(context, event);
    return ARGAND_RESULT_OK;
}

/* The tree is busy while it routes an event, so the shell only records
 * what an event asks for; after_input does it once dispatch returns. */
static void defer(App *app, Action action, double value)
{
    app->action = action;
    app->action_value = value;
}

static ArgandResult shell_event(void *state, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    App *app = state;
    const ArgandEventPhase phase = argand_event_phase(context);
    if (phase == ARGAND_EVENT_PREVIEW) return ARGAND_RESULT_OK;
    const ArgandNodeId at = argand_tree_focus(app->tree);
    if (event->kind == ARGAND_EVENT_POINTER_DOWN) {
        ArgandNodeGeometry g;
        ArgandCellPoint p;
        if (!argand_event_local_position(context, &p) || argand_tree_geometry(app->tree, app->scrub, &g) || !g.placed) return ARGAND_RESULT_OK;
        if (p.x >= g.bounds.origin.x && p.x < g.bounds.origin.x + (int32_t)g.bounds.size.columns && p.y == g.bounds.origin.y &&
            app->current < app->count && g.bounds.size.columns) {
            defer(app, DO_SEEK, (double)(p.x - g.bounds.origin.x) / (double)(g.bounds.size.columns > 1 ? g.bounds.size.columns - 1 : 1));
            reply->consume = true;
        }
        return ARGAND_RESULT_OK;
    }
    if (event->kind == ARGAND_EVENT_TEXT && event->data.text.count == 1) {
        const char c = event->data.text.data[0];
        const bool browsing = same(at, app->list) || same(at, app->fields) || same(at, app->play);
        if (!browsing) return ARGAND_RESULT_OK;
        reply->consume = true;
        if (c == ' ') defer(app, DO_PLAY, 0);
        else if (c == '/') defer(app, DO_FOCUS_SEARCH, 0);
        else if (c == ',' || c == '.') defer(app, DO_STEP_TIME, c == ',' ? -100000 : 100000);
        else if (c == '<' || c == '>') defer(app, DO_STEP_TIME, c == '<' ? -10000 : 10000);
        else if ((c == '+' || c == '=' || c == '-') && same(at, app->fields)) defer(app, DO_STEP_ROW, c == '-' ? -1 : 1);
        else reply->consume = false;
        return ARGAND_RESULT_OK;
    }
    if (event->kind != ARGAND_EVENT_KEY || event->data.key.state == ARGAND_KEY_RELEASE) return ARGAND_RESULT_OK;
    const uint32_t key = event->data.key.key;
    reply->consume = true;
    if (key == ARGAND_KEY_ESCAPE) defer(app, app->editing || app->going ? DO_CANCEL : DO_FOCUS_LIST, 0);
    else if (key == ARGAND_KEY_ENTER && same(at, app->fields)) defer(app, DO_EDIT, 0);
    else if (key == ARGAND_KEY_ENTER && same(at, app->search)) defer(app, DO_FOCUS_LIST, 0);
    else if ((key == ARGAND_KEY_PAGE_UP || key == ARGAND_KEY_PAGE_DOWN) && same(at, app->fields) && app->element_count)
        defer(app, DO_ELEMENT, key == ARGAND_KEY_PAGE_UP ? -1 : 1);
    else reply->consume = false;
    return ARGAND_RESULT_OK;
}

static void run_action(App *app)
{
    const Action action = app->action;
    const double v = app->action_value;
    app->action = DO_NOTHING;
    if (action == DO_PLAY) set_playing(app, !app->playing);
    else if (action == DO_FOCUS_SEARCH) focus(app, app->search);
    else if (action == DO_FOCUS_LIST) focus(app, app->list);
    else if (action == DO_STEP_TIME) step_time(app, (int64_t)v);
    else if (action == DO_STEP_ROW) step_row(app, (int)v);
    else if (action == DO_EDIT) begin_edit(app);
    else if (action == DO_CANCEL) { app->editing = app->going = false; say(app, "Cancelled."); show_transport(app); focus(app, app->fields); }
    else if (action == DO_ELEMENT) {
        app->element_at = (app->element_at + (v < 0 ? app->element_count - 1 : 1)) % app->element_count;
        app->row_at = 0;
        build_rows(app);
    } else if (action == DO_SEEK && app->current < app->count) {
        const Entry *e = &app->entries[app->current];
        app->playing = false;
        seek(app, e->start + (ArgandTimeUs)((double)(e->end - e->start) * v / 1000.0) * 1000);
        build_rows(app);
        show_transport(app);
    }
}

/* Every control intent since the last input: list and search drive the
 * entry, the play button the clock, the parameters the live scene. */
static ArgandResult after_input(void *context, const ArgandDispatchResult *dispatch)
{
    (void)dispatch;
    App *app = context;
    run_action(app);
    ArgandIntentView intent;
    while (argand_tree_peek_intent(app->tree, &intent)) {
        ArgandControlEvent c;
        if (!argand_control_event_decode(intent, &c)) {
            if (same(intent.source, app->list) && c.kind == ARGAND_CONTROL_CHOICE_CHANGED && c.value < app->shown_count) open_entry(app, app->shown[c.value]);
            else if (same(intent.source, app->search) && c.kind == ARGAND_CONTROL_EDITOR_CHANGED) filter(app);
            else if (same(intent.source, app->search) && c.kind == ARGAND_CONTROL_EDITOR_SUBMITTED) focus(app, app->list);
            else if (same(intent.source, app->play) && c.kind == ARGAND_CONTROL_ACTIVATED) set_playing(app, !app->playing);
            else if (same(intent.source, app->fields) && c.kind == ARGAND_CONTROL_CHOICE_CHANGED) { app->row_at = (size_t)c.value; describe_row(app); }
            else if (same(intent.source, app->value) && c.kind == ARGAND_CONTROL_EDITOR_SUBMITTED && (app->editing || app->going)) {
                const ArgandByteView v = argand_text_bytes(argand_editor_text(app->value_text));
                char text[256];
                snprintf(text, sizeof text, "%.*s", (int)(v.count < 255 ? v.count : 255), v.data);
                double ms = 0;
                if (app->going && !argand_json_decimal(TEXT(text), &ms) && ms >= 0) {
                    app->message[0] = 0;
                    step_time(app, (int64_t)(ms * 1000) - (int64_t)app->scene_time);
                } else if (app->going) say(app, "Not a time in milliseconds.");
                else apply_edit(app, text);
                app->editing = app->going = false;
                show_transport(app);
                focus(app, app->fields);
            }
        }
        argand_tree_pop_intent(app->tree);
    }
    return ARGAND_RESULT_OK;
}

/* ---- building ---- */

static int build(App *app)
{
    ArgandTree *tree = app->tree;
    ArgandResult r = argand_tree_mount(tree, (ArgandNodeId){0}, &shell_ops, app, (ArgandMountOptions){.enabled = true, .hit_testable = true}, &app->shell);
    app->controls = argand_control_style_default();
    app->controls.normal = style_of(INK, PANEL);
    app->controls.focused = style_of(0x0b1016, ACCENT);
    app->controls.engaged = style_of(INK, FOCUS);
    app->controls.width = (ArgandWidthPolicy){ARGAND_WIDTH_ONE, ARGAND_WIDTH_TWO};
    const ArgandBoxItem screen_items[] = {fixed(0, 1), fixed(0, 0), fixed(0, 1)};
    const ArgandBoxItem body_items[] = {fixed(40, 0), fixed(0, 0)};
    const ArgandBoxItem left_items[] = {fixed(0, 3), fixed(0, 0), fixed(0, 16)};
    const ArgandBoxItem params_items[] = {fixed(0, 1), fixed(0, 0), fixed(0, 1), fixed(0, 2)};
    const ArgandBoxItem right_items[] = {fixed(0, 1), fixed(0, 0), fixed(0, 1)};
    const ArgandBoxItem transport_items[] = {fixed(9, 1), fixed(24, 1), fixed(0, 1)};
    ArgandNodeId screen, body, left, right, search_panel, list_panel, params_panel, params, scene_panel, transport;
    if (!r) r = box(app, app->shell, ARGAND_BOX_LAYOUT_COLUMN, screen_items, 3, &screen);
    if (!r) r = label(app, screen, "", ACCENT, SCREEN, &app->header);
    if (!r) r = box(app, screen, ARGAND_BOX_LAYOUT_ROW, body_items, 2, &body);
    if (!r) r = label(app, screen, "", MUTED, SCREEN, &app->status);
    if (!r) r = box(app, body, ARGAND_BOX_LAYOUT_COLUMN, left_items, 3, &left);
    if (!r) r = box(app, body, ARGAND_BOX_LAYOUT_COLUMN, right_items, 3, &right);
    if (!r) r = panel(app, left, "Search", &search_panel);
    if (!r) r = panel(app, left, "Catalogue", &list_panel);
    if (!r) r = panel(app, left, "Parameters", &params_panel);
    if (!r) r = argand_editor_create(NULL, (ArgandByteView){0}, &(ArgandEditorOptions){.lines = ARGAND_EDITOR_SINGLE_LINE}, &app->search_text);
    if (!r) r = argand_editor_create(NULL, (ArgandByteView){0}, &(ArgandEditorOptions){.lines = ARGAND_EDITOR_SINGLE_LINE}, &app->value_text);
    const ArgandEditorViewOptions search = {.editor = app->search_text, .keys = argand_editor_stock_keys(), .style = &app->controls,
                                            .wrap = ARGAND_WRAP_NONE, .follow_caret = true, .show_caret = true, .submit_on_enter = true};
    const ArgandEditorViewOptions value = {.editor = app->value_text, .keys = argand_editor_stock_keys(), .style = &app->controls,
                                           .wrap = ARGAND_WRAP_NONE, .follow_caret = true, .show_caret = true, .submit_on_enter = true};
    const ArgandMountOptions focusable = {.enabled = true, .focusable = true, .hit_testable = true};
    if (!r) r = argand_editor_view_mount(tree, search_panel, focusable, &search, &app->search);
    const ArgandChoiceOptions empty = {.kind = ARGAND_CHOICE_LIST, .selected = ARGAND_CHOICE_NONE, .style = &app->controls};
    if (!r) r = argand_choice_mount(tree, list_panel, focusable, &empty, &app->list);
    if (!r) r = box(app, params_panel, ARGAND_BOX_LAYOUT_COLUMN, params_items, 4, &params);
    if (!r) r = label(app, params, "", ACCENT, PANEL, &app->element);
    if (!r) r = argand_choice_mount(tree, params, focusable, &empty, &app->fields);
    if (!r) r = argand_editor_view_mount(tree, params, focusable, &value, &app->value);
    if (!r) r = label(app, params, "", MUTED, PANEL, &app->about);
    if (!r) r = label(app, right, "", INK, SCREEN, &app->title);
    if (!r) r = panel(app, right, "Scene", &scene_panel);
    const ArgandPanelContentProvider provider = {.context = app, .paint = view_paint, .event = view_event};
    if (!r) r = argand_panel_content_mount(tree, scene_panel, focusable, &provider, &app->view);
    const ArgandPaintHook exact = {.blend = view_blend, .user = app};
    if (!r) r = argand_tree_set_paint_hook(tree, app->view, &exact);
    if (!r) r = box(app, right, ARGAND_BOX_LAYOUT_ROW, transport_items, 3, &transport);
    if (!r) r = argand_button_mount(tree, transport, focusable, TEXT("Play"), &app->controls, &app->play);
    if (!r) r = label(app, transport, "", INK, SCREEN, &app->time);
    if (!r) r = argand_progress_mount(tree, transport, (ArgandMountOptions){.enabled = true, .hit_testable = true}, (ArgandProgressOptions){.maximum = 1}, &app->scrub);
    if (r) { fprintf(stderr, "argand-gallery: building the screen failed (%d)\n", (int)r); return 0; }
    filter(app);
    return 1;
}

/* ---- headless runs ---- */

static uint32_t named_key(const char *name)
{
    static const struct { const char *name; uint32_t key; } keys[] = {
        {"Escape", ARGAND_KEY_ESCAPE}, {"Enter", ARGAND_KEY_ENTER}, {"Tab", ARGAND_KEY_TAB}, {"Backspace", ARGAND_KEY_BACKSPACE},
        {"Insert", ARGAND_KEY_INSERT}, {"Delete", ARGAND_KEY_DELETE}, {"Home", ARGAND_KEY_HOME}, {"End", ARGAND_KEY_END},
        {"PageUp", ARGAND_KEY_PAGE_UP}, {"PageDown", ARGAND_KEY_PAGE_DOWN}, {"Up", ARGAND_KEY_UP}, {"Down", ARGAND_KEY_DOWN},
        {"Left", ARGAND_KEY_LEFT}, {"Right", ARGAND_KEY_RIGHT}, {"F1", ARGAND_KEY_F1}, {"F5", ARGAND_KEY_F5},
    };
    for (size_t i = 0; i < sizeof keys / sizeof *keys; i++) if (!strcmp(keys[i].name, name)) return keys[i].key;
    return strlen(name) == 1 ? (uint32_t)(unsigned char)name[0] : 0;
}

static ArgandResult deliver_event(App *app, const ArgandEvent *event, ArgandByteView key_text)
{
    ArgandDispatchResult routed = {0};
    ArgandResult r = argand_tree_dispatch(app->tree, event, key_text, &policy, &routed);
    if (!r && routed.reserved) r = reserved(app, event, key_text);
    if (!r) r = after_input(app, &routed);
    return r;
}

static ArgandResult publish(App *app, ArgandCellSize size)
{
    ArgandResult r = argand_tree_tick(app->tree, app->now, app->motion);
    return r ? r : argand_tree_publish(app->tree, size);
}

static int dump(const ArgandFrame *frame, const char *path);
static int report(App *app, const char *path);

static int run_script(App *app, const char *path, ArgandCellSize *size)
{
    size_t n;
    char *text = slurp(path, &n);
    ArgandJson *s = text ? parse_view((ArgandByteView){text, n}) : NULL;
    free(text);
    if (!s || argand_json_token(s, 0)->type != ARGAND_JSON_ARRAY) { fprintf(stderr, "argand-gallery: the script must be a JSON array\n"); argand_json_destroy(s); return 0; }
    ArgandInputDecoder *decoder = NULL;
    if (argand_input_create(NULL, NULL, &decoder)) { argand_json_destroy(s); return 0; }
    ArgandResult r = publish(app, *size);
    if (r) fprintf(stderr, "argand-gallery: the first frame failed (%d)\n", (int)r);
    else focus(app, app->list);
    uint32_t held = 0, index = 0;
    for (uint32_t step = argand_json_first(s, 0); !r && !app->quit && step != ARGAND_JSON_NONE; step = argand_json_after(s, 0, step), index++) {
        const ArgandTimeUs now = app->now;
        ArgandEvent event = {.at = now};
        uint32_t v;
        if ((v = argand_json_field(s, step, "dump")) != ARGAND_JSON_NONE) {
            char *where = json_string(s, v);
            char side[2048];
            snprintf(side, sizeof side, "%s.json", where);
            if (!dump(argand_tree_frame(app->tree), where) || !report(app, side)) r = ARGAND_RESULT_TRANSPORT_FAILED;
            free(where);
        } else if ((v = argand_json_field(s, step, "wait")) != ARGAND_JSON_NONE) {
            tick(app, now + (ArgandTimeUs)(argand_json_token(s, v)->number * 1000));
        } else if ((v = argand_json_field(s, step, "resize")) != ARGAND_JSON_NONE) {
            *size = (ArgandCellSize){(uint32_t)argand_json_token(s, v + 1)->number, (uint32_t)argand_json_token(s, v + 2)->number};
        } else if ((v = argand_json_field(s, step, "key")) != ARGAND_JSON_NONE) {
            char *name = json_string(s, v);
            const uint32_t modifiers = (uint32_t)json_number(s, step, "modifiers", 0);
            event.kind = ARGAND_EVENT_KEY;
            event.data.key = (ArgandKeyInput){.key = argand_json_token(s, v)->type == ARGAND_JSON_NUMBER ? (uint32_t)argand_json_token(s, v)->number : named_key(name),
                                              .modifiers = modifiers, .state = ARGAND_KEY_PRESS};
            free(name);
            r = deliver_event(app, &event, (ArgandByteView){0});
        } else if ((v = argand_json_field(s, step, "text")) != ARGAND_JSON_NONE || (v = argand_json_field(s, step, "paste")) != ARGAND_JSON_NONE) {
            char *value = json_string(s, v);
            event.kind = argand_json_field(s, step, "text") != ARGAND_JSON_NONE ? ARGAND_EVENT_TEXT : ARGAND_EVENT_PASTE;
            event.data.text = TEXT(value);
            r = deliver_event(app, &event, (ArgandByteView){0});
            free(value);
        } else if ((v = argand_json_field(s, step, "bytes")) != ARGAND_JSON_NONE) {
            char *bytes = json_string(s, v);
            ArgandByteView rest = TEXT(bytes);
            /* A trailing lone Escape is delivered once its delay expires. */
            for (int rounds = 0; !r && rounds < 4096; rounds++) {
                ArgandInputRead read;
                if ((r = argand_input_read(decoder, rest, app->now + (rest.count ? 0 : 100000), &read))) break;
                rest.data += read.consumed;
                rest.count -= read.consumed;
                if (read.status == ARGAND_INPUT_READY) r = deliver_event(app, &read.event, read.key_text);
                else if (!read.consumed && !rest.count) break;
                if (!r) r = publish(app, *size);
            }
            free(bytes);
        } else {
            static const char *const kinds[] = {"move", "press", "release", "click", "wheel"};
            int which = -1;
            for (int k = 0; k < 5 && which < 0; k++) if ((v = argand_json_field(s, step, kinds[k])) != ARGAND_JSON_NONE) which = k;
            if (which < 0) { fprintf(stderr, "argand-gallery: script step %u is not understood\n", index); r = ARGAND_RESULT_INVALID_ARGUMENT; break; }
            const ArgandCellPoint at = {(int32_t)argand_json_token(s, v + 1)->number, (int32_t)argand_json_token(s, v + 2)->number};
            if (which == 4) {
                event.kind = ARGAND_EVENT_WHEEL;
                event.data.wheel = (ArgandWheelInput){.position = at, .dx = 0, .dy = (int32_t)argand_json_token(s, v + 3)->number};
                r = deliver_event(app, &event, (ArgandByteView){0});
            } else {
                const ArgandEventKind kind[] = {ARGAND_EVENT_POINTER_MOVE, ARGAND_EVENT_POINTER_DOWN, ARGAND_EVENT_POINTER_UP};
                for (int part = which == 3 ? 1 : which; !r && part <= (which == 3 ? 2 : which); part++) {
                    if (part == 1) held |= ARGAND_BUTTON_PRIMARY;
                    if (part == 2) held &= ~(uint32_t)ARGAND_BUTTON_PRIMARY;
                    event.kind = kind[part];
                    event.data.pointer = (ArgandPointerInput){.id = 1, .position = at, .button = part ? ARGAND_BUTTON_PRIMARY : 0, .pressed = held, .has_position = true};
                    r = deliver_event(app, &event, (ArgandByteView){0});
                    if (!r) r = publish(app, *size);
                }
            }
        }
        if (!r) r = publish(app, *size);
        if (r) fprintf(stderr, "argand-gallery: script step %u failed (%d)\n", index, (int)r);
    }
    argand_input_destroy(decoder);
    argand_json_destroy(s);
    return !r;
}

static uint32_t decode_scalar(ArgandByteView g)
{
    size_t offset = 0;
    uint32_t scalar;
    return argand_utf8_decode(g, &offset, &scalar) == ARGAND_RESULT_OK && offset == g.count ? scalar : 0xfffd;
}

static int dump(const ArgandFrame *frame, const char *path)
{
    FILE *out = fopen(path, "w");
    int ok = out != NULL;
    const ArgandCellSize size = argand_frame_size(frame);
    for (int32_t y = 0; ok && y < (int32_t)size.rows; ++y)
        for (int32_t x = 0; ok && x < (int32_t)size.columns; ++x) {
            ArgandCellView cell;
            ok = argand_frame_cell(frame, (ArgandCellPoint){x, y}, &cell) == ARGAND_RESULT_OK;
            const ArgandRgba f = cell.style.foreground, b = cell.style.background;
            if (ok) fprintf(out, "%d\t%d\t%u\t%u\t%u\t%d\n", x, y, cell.glyph.count ? decode_scalar(cell.glyph) : 32,
                            ((unsigned)f.red << 16) | ((unsigned)f.green << 8) | f.blue,
                            ((unsigned)b.red << 16) | ((unsigned)b.green << 8) | b.blue,
                            cell.glyph.count && cell.lead.x == x ? 1 : 0);
        }
    if (out && fclose(out)) ok = 0;
    return ok;
}

static const char *focus_name(const App *app)
{
    if (app->closing_focus) return app->closing_focus;
    const ArgandNodeId f = argand_tree_focus(app->tree);
    return same(f, app->list) ? "list" : same(f, app->search) ? "search" : same(f, app->fields) ? "fields" : same(f, app->value) ? "value"
         : same(f, app->view) ? "scene" : same(f, app->play) ? "play" : "none";
}

static int report(App *app, const char *path)
{
    ArgandJsonWriter *w = app->out;
    ArgandNodeGeometry g = {0};
    argand_tree_geometry(app->tree, app->view, &g);
    argand_json_writer_reset(w);
    argand_json_write_begin(w, '{');
    argand_json_write_key(w, "entry");
    if (app->current < app->count) argand_json_write_text(w, app->entries[app->current].id); else argand_json_write_null(w);
    argand_json_write_key(w, "timeUs");
    argand_json_write_integer(w, (int64_t)(app->player.scene ? argand_scene_time(app->player.scene) : 0));
    argand_json_write_key(w, "view");
    argand_json_write_begin(w, '[');
    argand_json_write_integer(w, g.bounds.origin.x);
    argand_json_write_integer(w, g.bounds.origin.y);
    argand_json_write_integer(w, g.bounds.size.columns);
    argand_json_write_integer(w, g.bounds.size.rows);
    argand_json_write_end(w);
    argand_json_write_key(w, "scene");
    argand_json_write_begin(w, '[');
    argand_json_write_integer(w, app->player.size.columns);
    argand_json_write_integer(w, app->player.size.rows);
    argand_json_write_end(w);
    argand_json_write_key(w, "size");
    argand_json_write_begin(w, '[');
    const ArgandFrame *frame = argand_tree_frame(app->tree);
    argand_json_write_integer(w, frame ? argand_frame_size(frame).columns : 0);
    argand_json_write_integer(w, frame ? argand_frame_size(frame).rows : 0);
    argand_json_write_end(w);
    argand_json_write_key(w, "failures");
    argand_json_write_integer(w, (int64_t)app->player.failures);
    argand_json_write_key(w, "error");
    argand_json_write_text(w, app->player.error);
    argand_json_write_key(w, "message");
    argand_json_write_text(w, app->message);
    argand_json_write_key(w, "playing");
    argand_json_write_bool(w, app->playing);
    argand_json_write_key(w, "focus");
    argand_json_write_text(w, focus_name(app));
    argand_json_write_key(w, "shown");
    argand_json_write_integer(w, (int64_t)app->shown_count);
    argand_json_write_key(w, "element");
    argand_json_write_text(w, app->element_count ? app->elements[app->element_at] : "");
    argand_json_write_key(w, "fields");
    argand_json_write_begin(w, '{');
    for (size_t i = 0; i < app->row_count; i++) {
        argand_json_write_key(w, app->rows[i].name);
        argand_json_write_text(w, app->rows[i].value);
    }
    argand_json_write_end(w);
    argand_json_write_end(w);
    const ArgandByteView v = argand_json_writer_view(w);
    FILE *f = strcmp(path, "-") ? fopen(path, "w") : stdout;
    if (!f) return 0;
    int ok = fwrite(v.data, 1, v.count, f) == v.count && fputc('\n', f) != EOF;
    if (f != stdout) ok = fclose(f) == 0 && ok;
    return ok;
}

/* ---- the terminal ---- */

static int run_terminal(App *app)
{
    ArgandPosixTerminalReport probe;
    if (argand_posix_terminal_probe(STDIN_FILENO, STDOUT_FILENO, NULL, &probe) || !probe.host_available) {
        fputs("argand-gallery: stdin and stdout must be a terminal (or use --script)\n", stderr);
        return 0;
    }
    ArgandTerminalCapabilities caps = probe.capabilities;
    caps.interactive = true;
    caps.pointer = true;
    caps.bracketed_paste = true;
    /* A terminal of 256 colours is written in the reference xterm palette. It is borrowed until the host closes, below. */
    ArgandRgba indexed[ARGAND_XTERM256_COLORS];
    argand_xterm256_palette(indexed, ARGAND_XTERM256_COLORS);
    const ArgandPosixHostOptions options = {.input_fd = STDIN_FILENO, .output_fd = STDOUT_FILENO, .capabilities = caps,
                                            .color_reason = probe.color_reason, .ask_color = probe.ask_color,
                                            .palette = {indexed, ARGAND_XTERM256_COLORS},
                                            .matte = RGB(SCREEN), .motion = app->motion, .output_timeout_ms = 200,
                                            .alternate_screen = true, .hide_cursor = true, .report_focus = true, .catch_signals = true,
                                            .reserved_key = reserved, .reserved_context = app, .after_input = after_input, .input_context = app};
    ArgandPosixHost *host;
    app->now = app->last = monotonic_us();
    if (argand_posix_host_open(app->tree, app->now, NULL, &options, &host)) { fputs("argand-gallery: cannot open the terminal\n", stderr); return 0; }
    int ok = 1;
    for (bool first = true; !app->quit; first = false) {
        tick(app, monotonic_us());
        ArgandPosixStep step;
        const ArgandResult r = argand_posix_host_step(host, app->now, &policy, &step);
        if (r || step.signal_number) { ok = !r; break; }
        if (first) focus(app, app->list);
        ArgandTimeUs deadline;
        int wait = app->playing ? 16 : 250;
        if (argand_posix_host_input_deadline(host, &deadline)) {
            const ArgandTimeUs now = monotonic_us();
            const int until = deadline > now ? (int)((deadline - now) / 1000) + 1 : 0;
            if (until < wait) wait = until;
        }
        struct pollfd in = {.fd = STDIN_FILENO, .events = POLLIN};
        if (poll(&in, 1, wait) < 0 && errno != EINTR) break;
    }
    app->closing_focus = focus_name(app);
    argand_posix_host_close(host);
    argand_posix_host_destroy(host);
    return ok;
}

int main(int argc, char **argv)
{
    static App app;
    const char *catalogue = NULL, *entry = NULL, *script = NULL, *dump_path = NULL, *report_path = NULL;
    long long time_ms = -1;
    ArgandCellSize size = {200, 60};
    snprintf(app.root, sizeof app.root, "%s", GALLERY_ROOT);
    for (int i = 1; i < argc; i++) {
        const bool more = i + 1 < argc;
        if (!strcmp(argv[i], "--root") && more) snprintf(app.root, sizeof app.root, "%s", argv[++i]);
        else if (!strcmp(argv[i], "--catalogue") && more) catalogue = argv[++i];
        else if (!strcmp(argv[i], "--entry") && more) entry = argv[++i];
        else if (!strcmp(argv[i], "--time") && more) time_ms = atoll(argv[++i]);
        else if (!strcmp(argv[i], "--script") && more) script = argv[++i];
        else if (!strcmp(argv[i], "--dump") && more) dump_path = argv[++i];
        else if (!strcmp(argv[i], "--report") && more) report_path = argv[++i];
        else if (!strcmp(argv[i], "--reduced")) app.motion = ARGAND_MOTION_REDUCED;
        else if (!strcmp(argv[i], "--size") && more) {
            unsigned c, r;
            if (sscanf(argv[++i], "%ux%u", &c, &r) != 2 || c < 20 || r < 10) { fputs("argand-gallery: --size CxR (at least 20x10)\n", stderr); return 2; }
            size = (ArgandCellSize){c, r};
        } else {
            fprintf(stderr, "usage: %s [--root DIR] [--catalogue FILE] [--entry ID] [--time MS] [--reduced]"
                            " [--script FILE] [--size CxR] [--dump PATH] [--report PATH]\n", argv[0]);
            return 2;
        }
    }
    char manifest[2048];
    snprintf(manifest, sizeof manifest, "%s/gallery/catalogue.json", app.root);
    app.current = SIZE_MAX;
    if (!load_manifest(&app, catalogue ? catalogue : manifest)) return 2;
    if (argand_tree_create(NULL, &app.tree) || argand_json_writer_create(NULL, 0, &app.out) || !build(&app)) return 1;
    size_t first = 0;
    for (size_t i = 0; entry && i < app.count; i++) if (!strcmp(app.entries[i].id, entry)) first = i + 1;
    if (entry && !first) { fprintf(stderr, "argand-gallery: no entry %s\n", entry); return 2; }
    if (app.count) {
        open_entry(&app, first ? first - 1 : 0);
        filter(&app);
        if (time_ms >= 0) step_time(&app, time_ms * 1000 - (int64_t)app.scene_time);
    }
    int ok;
    if (script) {
        ok = run_script(&app, script, &size);
        if (ok) ok = publish(&app, size) == ARGAND_RESULT_OK;
        if (ok && dump_path) ok = dump(argand_tree_frame(app.tree), dump_path);
        if (report_path && !report(&app, report_path)) ok = 0;
    } else {
        ok = run_terminal(&app);
        if (report_path && !report(&app, report_path)) ok = 0;
    }
    player_close(&app.player);
    argand_tree_destroy(app.tree);
    argand_editor_destroy(app.search_text);
    argand_editor_destroy(app.value_text);
    argand_json_writer_destroy(app.out);
    argand_json_destroy(app.doc);
    argand_json_destroy(app.help);
    argand_json_destroy(app.info);
    free(app.doc_text);
    return ok ? 0 : 1;
}
