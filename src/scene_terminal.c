/* A terminal as an element of a scene: one of its own, or the application's by name, the command that writes to it, what
 * it has to say as events, and its screen in a snapshot. */
#include "controls_internal.h"
#include "present_pictures.h"
#include "scene_fields.h"
#include "scene_internal.h"

#include <argand/terminal_view.h>

#include <stdio.h>

/* How many of the lines above the screen a snapshot holds. */
enum { SAVED_LINES = 1000 };

typedef struct Held {
    ArgandTerminal *terminal;          /* Its own, or NULL. */
    uint64_t sent;                     /* How many bytes for the program were given away, of all there ever were. */
    ArgandCellSize fixed;
    struct { ArgandRgba foreground, background, cursor, palette[256]; size_t count; } colors;
} Held;

/* What events said last, in Element.told: it goes back with a transaction that is refused, and is said again then. */
enum { TOLD_OUTPUT, TOLD_BELLS, TOLD_COPIES, TOLD_TEXTS };

static void held_release(void *memory) { argand_terminal_destroy(((Held *)memory)->terminal); }

static ArgandResult held_of(ArgandSceneContext *c, Held **out) { return argand_scene_context_memory(c, sizeof **out, held_release, (void **)out); }

static const ArgandSceneField terminal_style_fields[] = {
    FLD("foreground", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, "The program's ink. Without it a light gray."),
    FLD("background", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, "What lies under it. Without it that is what stands behind the element."),
    FLD("cursor", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, "The cursor. Without it as the ink."),
    {.name="palette", .type=ARGAND_SCENE_COLOR, .flags=ARGAND_SCENE_LIST, .max_items=256,
     .help="The program's numbered colors from 0 on: first the eight, then their bright ones. Those that are left out are the usual ones."},
    OBJ("selected", style_fields, "Colors of what is selected."),
    OBJ("width", width_fields, "How wide ambiguous characters and emoji are. Used when the element is created."),
};
static const ArgandSceneField terminal_fields[] = {
    FLD("text", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL,
        "What the program wrote so far, with its escape sequences, and with \\r\\n at the end of a line. Used when the element is created; terminal-write goes on from there."),
    CBK("terminal", "terminal", 0, "Registered terminal callback: a terminal of the application, which it writes to and reads from itself."),
    FLD("columns", ARGAND_SCENE_INTEGER, B, 1, 4096, NULL, NULL, "With rows: the size it begins with and prefers. Without them 80 by 24."),
    FLD("rows", ARGAND_SCENE_INTEGER, B, 1, 4096, NULL, NULL, "With columns: the size it begins with and prefers."),
    FLD("fixed", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "It keeps that size, and what has no room is cut off. Otherwise it gets the size of the element, and terminal-resized says so."),
    FLD("scrollback", ARGAND_SCENE_INTEGER, B, 0, ARGAND_TERMINAL_MOST_SCROLLBACK, NULL, "10000", "How many lines stay above the screen. Used when the element is created."),
    FLD("readOnly", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "Nothing a person does reaches the program. Scrolling and copying go on."),
    FLD("tabLeaves", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "Tab goes on to the next element in place of the program."),
    FLD("steady", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "The cursor never blinks."),
    FLD("ignoreCopies", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "The program may not hand over text to copy. Used when the element is created."),
    OBJ("style", terminal_style_fields, "Colors and character widths."),
};

static bool same_colors(const ArgandRgba *a, const ArgandRgba *b, size_t count)
{
    for (size_t i = 0; i < count; ++i)
        if (a[i].red != b[i].red || a[i].green != b[i].green || a[i].blue != b[i].blue || a[i].alpha != b[i].alpha) return false;
    return true;
}

/* What the terminal's own colors become. Said again without a change they are left alone: the program may have set
 * others. */
static bool recolor(Held *held, ArgandSceneArg style)
{
    const ArgandSceneArg list = argand_scene_member(style, "palette");
    const ArgandRgba three[] = {argand_scene_color(argand_scene_member(style, "foreground")), argand_scene_color(argand_scene_member(style, "background")),
                                argand_scene_color(argand_scene_member(style, "cursor"))};
    ArgandRgba palette[256];
    const size_t count = argand_scene_items(list);
    for (size_t i = 0; i < count; ++i) palette[i] = argand_scene_color(argand_scene_item(list, i));
    if (held->colors.count == count && same_colors(three, &held->colors.foreground, 1) && same_colors(three + 1, &held->colors.background, 1) &&
        same_colors(three + 2, &held->colors.cursor, 1) && same_colors(palette, held->colors.palette, count)) return false;
    held->colors.foreground = three[0];
    held->colors.background = three[1];
    held->colors.cursor = three[2];
    held->colors.count = count;
    if (count) memcpy(held->colors.palette, palette, count * sizeof *palette);
    return true;
}

static ArgandResult op_terminal(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const ArgandSceneArg named = argand_scene_get(a, "terminal"), columns = argand_scene_get(a, "columns"), rows = argand_scene_get(a, "rows");
    const ArgandSceneArg style = argand_scene_get(a, "style"), text = argand_scene_get(a, "text");
    ArgandTree *tree = argand_scene_context_tree(c);
    const ArgandNodeId node = argand_scene_context_node(c);
    if (argand_scene_present(columns) != argand_scene_present(rows))
        return argand_scene_context_fail(c, argand_scene_present(rows) ? "rows" : "columns", "The size needs columns and rows");
    Held *held;
    ArgandResult r = held_of(c, &held);
    if (r) return r;
    ArgandTerminalViewOptions options = {
        .preferred={(uint32_t)argand_scene_integer(columns), (uint32_t)argand_scene_integer(rows)}, .fixed=argand_scene_bool(argand_scene_get(a, "fixed")),
        .read_only=argand_scene_bool(argand_scene_get(a, "readOnly")), .tab_leaves=argand_scene_bool(argand_scene_get(a, "tabLeaves")),
        .steady=argand_scene_bool(argand_scene_get(a, "steady")), .selected=style_of(argand_scene_member(style, "selected"))};
    if (argand_scene_present(named)) {
        static const char *const own[] = {"foreground", "background", "cursor", "palette", "width"};
        if (argand_scene_present(text)) return argand_scene_context_fail(c, "text", "The application writes to its terminal: leave the text out");
        for (size_t i = 0; i < COUNT(own); ++i)
            if (argand_scene_present(argand_scene_member(style, own[i]))) return argand_scene_context_fail(c, "style", "The application's terminal has its own colors: only selected can be given");
        const ArgandSceneCallback *callback = scene_known_callback(c, named);
        if (!callback) return argand_scene_context_fail(c, "terminal", "Unknown callback");
        options.terminal = ((ArgandSceneTerminal)callback->function)(callback->user);
        if (!options.terminal) return argand_scene_context_fail(c, "terminal", "The callback gave no terminal");
    } else {
        const bool made = !held->terminal, colored = recolor(held, style);
        const ArgandTerminalColorScheme colors = {held->colors.foreground, held->colors.background, held->colors.cursor, held->colors.palette, held->colors.count};
        if (made) {
            const uint32_t lines = (uint32_t)argand_scene_integer(argand_scene_get(a, "scrollback"));
            const ArgandTerminalOptions own = {.size=options.preferred, .scrollback=lines ? lines : ARGAND_TERMINAL_NO_SCROLLBACK,
                .widths=width_of(argand_scene_member(style, "width")), .colors=colors, .ignore_copies=argand_scene_bool(argand_scene_get(a, "ignoreCopies"))};
            r = argand_terminal_create(argand_allocator_arg(&c->scene->allocator), &own, &held->terminal);
            if (!r) r = argand_terminal_write(held->terminal, argand_scene_text(text), NULL);
        } else {
            if (colored) r = argand_terminal_set_colors(held->terminal, &colors);
            if (!r && options.fixed && options.preferred.columns && (options.preferred.columns != held->fixed.columns || options.preferred.rows != held->fixed.rows))
                r = argand_terminal_resize(held->terminal, options.preferred);
        }
        if (r) return r;
        held->fixed = options.fixed ? options.preferred : (ArgandCellSize){0};
        options.terminal = held->terminal;
    }
    if (node.tree) return argand_terminal_view_configure(tree, node, &options);
    ArgandNodeId out = {0};
    return scene_place(c, argand_terminal_view_mount(tree, argand_scene_context_parent(c), mount_of(c, a, true), &options, &out), &out);
}

/* ---- what it says ---- */

static ArgandResult told_text(ArgandSceneContext *c, const char *what, double value, const char *const *names, const ArgandByteView *texts, size_t count)
{
    ArgandJsonWriter *w;
    ArgandResult r = argand_json_writer_create(argand_allocator_arg(&c->scene->allocator), 0, &w);
    if (r) return r;
    argand_json_write_begin(w, '{');
    for (size_t i = 0; i < count; ++i) {
        argand_json_write_key(w, names[i]);
        argand_json_write_string(w, texts[i]);
    }
    r = argand_json_write_end(w);
    if (!r) r = argand_scene_context_emit(c, what, value, argand_json_writer_view(w));
    argand_json_writer_destroy(w);
    return r;
}

static uint64_t mark_of_text(uint64_t mark, ArgandByteView text)
{
    for (size_t i = 0; i < text.count; ++i) mark = (mark ^ (unsigned char)text.data[i]) * 1099511628211u;
    return (mark ^ text.count) * 1099511628211u;
}

static ArgandResult collect_terminal(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)a; (void)user;
    Held *held;
    ArgandTerminal *terminal;
    ArgandTerminalInfo info;
    ArgandTerminalShown shown;
    const ArgandNodeId node = argand_scene_context_node(c);
    uint64_t *told = c->element->told;
    ArgandResult r = held_of(c, &held);
    if (!r) r = argand_terminal_view_terminal(argand_scene_context_tree(c), node, &terminal);
    if (r || !terminal) return r;
    if (terminal == held->terminal) {
        /* What a transaction gave away goes when the next one begins: only then it is sure that the first one stands. */
        const uint64_t gone = told[TOLD_OUTPUT] - held->sent;
        if (gone && (r = argand_terminal_sent(terminal, (size_t)gone))) return r;
        held->sent += gone;
        const ArgandByteView bytes = argand_terminal_output(terminal);
        /* Always text: what a person types and pastes is checked, and the terminal's own answers are ASCII. */
        if (bytes.count && (r = told_text(c, "terminal-output", (double)bytes.count, (const char *const[]){"text"}, &bytes, 1))) return r;
        told[TOLD_OUTPUT] += bytes.count;
    }
    if ((r = argand_terminal_info(terminal, &info)) || (r = argand_terminal_view_shown(argand_scene_context_tree(c), node, &shown))) return r;
    if (shown.size.columns && shown.size.rows && (info.size.columns != c->element->told_size.columns || info.size.rows != c->element->told_size.rows)) {
        char size[64];
        snprintf(size, sizeof size, "{\"columns\":%u,\"rows\":%u}", (unsigned)info.size.columns, (unsigned)info.size.rows);
        if ((r = argand_scene_context_emit(c, "terminal-resized", info.size.columns, (ArgandByteView){size, strlen(size)}))) return r;
        c->element->told_size = info.size;
    }
    const uint64_t texts = info.title.count || info.directory.count ? mark_of_text(mark_of_text(14695981039346656037u, info.title), info.directory) : 0;
    if (texts != told[TOLD_TEXTS]) {
        if ((r = told_text(c, "terminal-titled", 0, (const char *const[]){"title", "directory"}, (const ArgandByteView[]){info.title, info.directory}, 2))) return r;
        told[TOLD_TEXTS] = texts;
    }
    if (info.bells != told[TOLD_BELLS]) {
        if ((r = argand_scene_context_emit(c, "terminal-bell", (double)(info.bells - told[TOLD_BELLS]), (ArgandByteView){0}))) return r;
        told[TOLD_BELLS] = info.bells;
    }
    if (info.copies != told[TOLD_COPIES]) {
        if ((r = told_text(c, "terminal-copied", (double)info.copied.count, (const char *const[]){"text"}, &info.copied, 1))) return r;
        told[TOLD_COPIES] = info.copies;
    }
    return ARGAND_RESULT_OK;
}

/* What a person did with it. False when there is nothing to say beside what is collected. */
bool scene_terminal_event(const ArgandScene *scene, const Element *owner, ArgandNodeId node, ArgandTerminalViewEvent event, const char **what, double *value)
{
    static const char *const names[] = {"terminal-output", "terminal-scrolled", "terminal-selected"};
    ArgandTerminal *terminal;
    ArgandTerminalInfo info;
    *what = names[event.kind];
    *value = (double)event.count;
    if (event.kind == ARGAND_TERMINAL_VIEW_OUTPUT && owner && owner->memory && ((const Held *)owner->memory->data)->terminal &&
        argand_json_field(owner->args, 0, "terminal") == ARGAND_JSON_NONE) return false;
    if (event.kind == ARGAND_TERMINAL_VIEW_SCROLLED)
        *value = event.line != ARGAND_TERMINAL_END && !argand_terminal_view_terminal(scene->tree, node, &terminal) && terminal &&
                 !argand_terminal_info(terminal, &info) && event.line < info.top ? (double)(info.top - event.line) : 0;
    return true;
}

/* ---- the command that writes ---- */

static const ArgandSceneField terminal_write_fields[] = {
    FLD("id", ARGAND_SCENE_STRING, R, 0, 0, NULL, NULL, "A terminal-view that has a terminal of its own."),
    FLD("text", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "What the program wrote, with its escape sequences. It may be cut anywhere."),
    FLD("base64", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "The same as bytes in base64, for a piece that ends within a character or is no text."),
    FLD("reset", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "Clear everything first, as for a new program."),
};

/* A write waits in the trial until that is committed: a screen cannot take back what it was given. */
static ArgandResult op_terminal_write(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const ArgandSceneArg text = argand_scene_get(a, "text"), coded = argand_scene_get(a, "base64");
    const bool reset = argand_scene_bool(argand_scene_get(a, "reset"));
    uint32_t at;
    const ArgandJson *j = argand_scene_json(argand_scene_get(a, "id"), &at);
    const Element *element = j ? scene_element_at(c->model, j, at) : NULL;
    if (!element || strcmp(element->op, "terminal-view")) return argand_scene_context_fail(c, "id", "No terminal-view has this id");
    if (argand_json_field(element->args, 0, "terminal") != ARGAND_JSON_NONE) return argand_scene_context_fail(c, "id", "The application writes to this terminal");
    if (argand_scene_present(text) && argand_scene_present(coded)) return argand_scene_context_fail(c, "base64", "Give the bytes once, as text or in base64");
    if (!argand_scene_present(text) && !argand_scene_present(coded) && !reset) return argand_scene_context_fail(c, "text", "There is nothing to write");
    ArgandByteView bytes = argand_scene_text(argand_scene_present(coded) ? coded : text);
    size_t count = bytes.count;
    if (argand_scene_present(coded) && argand_base64_decode(bytes, NULL, 0, &count)) return argand_scene_context_fail(c, "base64", "Invalid base64");
    const size_t name = strlen(element->id) + 1;
    TerminalWrite *write = argand_heap_zalloc(&c->scene->allocator, sizeof *write + name + count);
    if (!write) return ARGAND_RESULT_ALLOCATION_FAILED;
    write->id = memcpy(write + 1, element->id, name);
    write->bytes = write->id + name;
    write->count = count;
    write->reset = reset;
    if (argand_scene_present(coded)) (void)argand_base64_decode(bytes, write->bytes, count, &count);
    else if (count) memcpy(write->bytes, bytes.data, count);
    TerminalWrite **end = &c->model->writes;
    while (*end) end = &(*end)->next;
    *end = write;
    return ARGAND_RESULT_OK;
}

void scene_terminal_forget(ArgandScene *scene, Model *m)
{
    while (m->writes) {
        TerminalWrite *next = m->writes->next;
        argand_heap_free(&scene->allocator, m->writes);
        m->writes = next;
    }
}

ArgandResult scene_terminal_writes(ArgandScene *scene, Model *m)
{
    ArgandResult r = ARGAND_RESULT_OK;
    for (const TerminalWrite *write = m->writes; write && !r; write = write->next) {
        const Element *element = scene_element(m, write->id);
        Held *held = element && !strcmp(element->op, "terminal-view") && element->memory ? element->memory->data : NULL;
        if (!held || !held->terminal) continue;          /* Removed after it was written to. */
        if (write->reset) r = argand_terminal_reset(held->terminal);
        if (!r) r = argand_terminal_write(held->terminal, (ArgandByteView){write->bytes, write->count}, NULL);
    }
    scene_terminal_forget(scene, m);
    return r;
}

/* ---- its screen in a snapshot ---- */

typedef struct Text { ArgandAllocator *allocator; char *data; size_t count, room; bool failed; } Text;

static void put(Text *t, ArgandByteView bytes)
{
    if (t->failed || !bytes.count) return;
    if (t->room - t->count < bytes.count) {
        const size_t room = (t->count + bytes.count) * 2 + 256;
        char *grown = argand_heap_resize(t->allocator, t->data, room);
        if (!grown) { t->failed = true; return; }
        t->data = grown;
        t->room = room;
    }
    memcpy(t->data + t->count, bytes.data, bytes.count);
    t->count += bytes.count;
}
static void put_text(Text *t, const char *text) { put(t, (ArgandByteView){text, strlen(text)}); }

static void put_color(Text *t, const char *lead, ArgandRgba color, ArgandRgba stock)
{
    char text[40];
    if (same_colors(&color, &stock, 1) || !color.alpha) return;
    snprintf(text, sizeof text, ";%s;2;%u;%u;%u", lead, (unsigned)color.red, (unsigned)color.green, (unsigned)color.blue);
    put_text(t, text);
}

/* The colors and letters of a cell, when they are others than before. An empty cell has a background only. */
static void put_look(Text *t, const ArgandCellView *cell, const ArgandCellView *stock, ArgandCellView *pen)
{
    static const char *const letters[] = {";1", ";3", ";4", ";9"};
    ArgandCellView look = *cell;
    if (!cell->glyph.count) {
        look = *pen;
        look.style.background = cell->style.background;
    }
    if (!same_colors(&look.style.foreground, &pen->style.foreground, 1) || !same_colors(&look.style.background, &pen->style.background, 1) || look.letters != pen->letters) {
        put_text(t, "\x1b[0");
        for (size_t i = 0; i < COUNT(letters); ++i) if (look.letters >> i & 1u) put_text(t, letters[i]);
        put_color(t, "38", look.style.foreground, stock->style.foreground);
        put_color(t, "48", look.style.background, stock->style.background);
        put_text(t, "m");
    }
    if (!argand_bytes_same(look.link, pen->link)) {
        put_text(t, "\x1b]8;;");
        put(t, look.link);
        put_text(t, "\x1b\\");
    }
    *pen = look;
}

/* The bytes that write a line again. Cells without a glyph stay without one: they are erased and passed over. */
static ArgandResult put_line(Text *t, const ArgandTerminal *terminal, uint64_t at, uint32_t columns, const ArgandCellView *stock, ArgandCellView *pen)
{
    ArgandCellView cell;
    char over[40];
    for (uint32_t x = 0, next; x < columns; x = next) {
        ArgandResult r = argand_terminal_cell(terminal, at, x, &cell);
        if (r) return r;
        next = x + (cell.glyph.count ? cell.glyph_columns : 1);
        put_look(t, &cell, stock, pen);
        if (cell.glyph.count) { put(t, cell.glyph); continue; }
        const ArgandRgba ground = cell.style.background;
        for (; next < columns; ++next) {
            if ((r = argand_terminal_cell(terminal, at, next, &cell))) return r;
            if (cell.glyph.count || !same_colors(&cell.style.background, &ground, 1)) break;
        }
        snprintf(over, sizeof over, "\x1b[%uX\x1b[%uC", (unsigned)(next - x), (unsigned)(next - x));
        put_text(t, over);
    }
    return ARGAND_RESULT_OK;
}

/* Whether the line after a full one goes on with it without being told: a glyph follows, and there is no room for it. */
static ArgandResult goes_on(const ArgandTerminal *terminal, uint64_t at, uint32_t columns, bool *out)
{
    ArgandCellView last, first;
    ArgandResult r = argand_terminal_cell(terminal, at, columns - 1, &last);
    if (!r) r = argand_terminal_cell(terminal, at + 1, 0, &first);
    *out = !r && first.glyph.count && (last.glyph.count || first.glyph_columns == 2);
    return r;
}

static ArgandResult save_terminal(ArgandSceneContext *c, ArgandJsonWriter *w, void *user)
{
    (void)user;
    Held *held;
    ArgandTerminalInfo info;
    char place[64];
    ArgandResult r = held_of(c, &held);
    if (r) return r;
    if (!held->terminal || argand_json_field(c->element->args, 0, "terminal") != ARGAND_JSON_NONE) return argand_json_write_null(w);
    if ((r = argand_terminal_info(held->terminal, &info))) return r;
    Text text = {.allocator=&c->scene->allocator};
    const ArgandCellView stock = {.style={.foreground=held->colors.foreground.alpha ? held->colors.foreground : (ArgandRgba){220, 220, 220, 255},
                                  .background=held->colors.background}};
    ArgandCellView pen = stock;
    const uint64_t end = info.top + info.size.rows;
    for (uint64_t at = info.top - info.first > SAVED_LINES ? info.top - SAVED_LINES : info.first; at < end && !r; ++at) {
        ArgandTerminalLine line;
        if (at == info.top && info.alternate) {
            /* What is above goes up as far as it was. */
            for (uint32_t i = 1; i < info.size.rows; ++i) put_text(&text, "\r\n");
            put_text(&text, "\x1b[?1049h\x1b[H");
        }
        if ((r = argand_terminal_line(held->terminal, at, &line))) break;
        bool on = false;
        r = put_line(&text, held->terminal, at, line.columns, &stock, &pen);
        if (!r && at + 1 < end && line.wraps && line.columns == info.size.columns) r = goes_on(held->terminal, at, line.columns, &on);
        if (at + 1 < end && !on) put_text(&text, "\r\n");
    }
    put_text(&text, "\x1b[0m\x1b]8;;\x1b\\");
    if (info.title.count) { put_text(&text, "\x1b]2;"); put(&text, info.title); put_text(&text, "\x1b\\"); }
    if (info.directory.count) { put_text(&text, "\x1b]7;"); put(&text, info.directory); put_text(&text, "\x1b\\"); }
    snprintf(place, sizeof place, "\x1b[%d;%dH%s", (int)info.cursor.y + 1, (int)info.cursor.x + 1, info.cursor_visible ? "" : "\x1b[?25l");
    put_text(&text, place);
    if (!r && text.failed) r = ARGAND_RESULT_ALLOCATION_FAILED;
    if (!r) {
        argand_json_write_begin(w, '{');
        argand_json_write_key(w, "columns");
        argand_json_write_integer(w, info.size.columns);
        argand_json_write_key(w, "rows");
        argand_json_write_integer(w, info.size.rows);
        argand_json_write_key(w, "text");
        argand_json_write_string(w, (ArgandByteView){text.data, text.count});
        r = argand_json_write_end(w);
    }
    argand_heap_free(text.allocator, text.data);
    return r;
}

static bool side_of(const ArgandJson *j, uint32_t token, const char *name, uint32_t *out)
{
    const ArgandJsonToken *t = argand_json_token(j, argand_json_field(j, token, name));
    if (!t || t->type != ARGAND_JSON_NUMBER || !(t->number >= 1 && t->number <= 4096) || t->number != (double)(uint32_t)t->number) return false;
    *out = (uint32_t)t->number;
    return true;
}

static ArgandResult load_terminal(ArgandSceneContext *c, const ArgandJson *j, uint32_t token, void *user)
{
    (void)user;
    Held *held;
    ArgandCellSize size;
    ArgandResult r = held_of(c, &held);
    if (r) return r;
    const bool given = argand_json_field(c->element->args, 0, "terminal") != ARGAND_JSON_NONE;
    const uint32_t at = argand_json_field(j, token, "text");
    const ArgandJsonToken *t = argand_json_token(j, at);
    if (given || !held->terminal || !t || t->type != ARGAND_JSON_STRING || !side_of(j, token, "columns", &size.columns) || !side_of(j, token, "rows", &size.rows))
        return argand_scene_context_fail(c, NULL, "Invalid terminal state");
    const size_t room = t->end - t->start + 1;
    char *bytes = argand_heap_alloc(&c->scene->allocator, room);
    size_t count = 0;
    if (!bytes) return ARGAND_RESULT_ALLOCATION_FAILED;
    r = argand_json_string(j, at, bytes, room, &count);
    if (!r) r = argand_terminal_reset(held->terminal);
    if (!r) r = argand_terminal_resize(held->terminal, size);
    if (!r) r = argand_terminal_write(held->terminal, (ArgandByteView){bytes, count}, NULL);
    argand_heap_free(&c->scene->allocator, bytes);
    return r;
}

ArgandResult scene_register_terminal(ArgandScene *scene)
{
    const ArgandSceneOp ops[] = {
        {.name="terminal-view", .help="The screen of a program: its bytes go in with terminal-write, what a person types comes out as terminal-output events.",
         .kind=ARGAND_SCENE_OP_ELEMENT, .fields=terminal_fields, .field_count=COUNT(terminal_fields), .apply=op_terminal,
         .realizes="argand_terminal_create argand_terminal_view_mount argand_terminal_view_configure", .save=save_terminal, .load=load_terminal, .collect=collect_terminal},
        {.name="terminal-write", .help="Write to a terminal-view what its program wrote.", .kind=ARGAND_SCENE_OP_COMMAND,
         .fields=terminal_write_fields, .field_count=COUNT(terminal_write_fields), .apply=op_terminal_write, .realizes="argand_terminal_write argand_terminal_reset"},
    };
    for (size_t i = 0; i < COUNT(ops); i++) {
        const ArgandResult r = argand_scene_register(scene, &ops[i]);
        if (r) return r;
    }
    return ARGAND_RESULT_OK;
}
