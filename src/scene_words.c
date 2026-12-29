/* What a control says when it is used: the words of the row, the tab or the button, and an editor's text. An event has them
 * as its payload only when a rule that waits for it asks for them, so events stay what they were for everybody else. */
#include "scene_internal.h"

#include "component_internal.h"
#include "controls_internal.h"

#include <argand/editor.h>
#include <argand/text.h>
#include <string.h>

/* The longest words, as JSON writes them: a value of the scene takes 4095 bytes. */
enum { WORDS_BYTES = 4000 };

/* ---- who asks ---- */

/* Whether an expression in here reads the words of the event. */
static bool asks(const ArgandJson *j)
{
    const uint32_t count = (uint32_t)argand_json_count(j);
    for (uint32_t i = 0; i < count; i++) {
        if (argand_json_token(j, i)->type != ARGAND_JSON_OBJECT) continue;
        const uint32_t from = argand_json_field(j, i, "intentPath");
        if (from == ARGAND_JSON_NONE || argand_json_token(j, from)->type != ARGAND_JSON_STRING) continue;
        const ArgandByteView path = argand_json_span(j, from);
        if (argand_json_string_equal(j, from, "/text") || argand_json_string_equal(j, from, "/cells") ||
            (path.count > 8 && !memcmp(path.data, "\"/cells/", 8))) return true;
    }
    return false;
}

static bool wanted(const ArgandScene *s, const Model *m, const char *event)
{
    for (uint32_t i = 0; i < s->options.triggers; i++) {
        const Trigger *t = &m->triggers[i];
        if (t->used && t->event && !strcmp(t->event, event) && t->command && asks(t->command)) return true;
    }
    return false;
}

/* ---- the words ---- */

/* The beginning of a text that a value has room for, up to a whole character. */
static ArgandByteView fitting(ArgandByteView text, size_t room)
{
    size_t end = 0, whole = 0;
    for (size_t written = 0; end < text.count; end++) {
        const unsigned char c = (unsigned char)text.data[end];
        if ((c & 0xc0) != 0x80) whole = end;
        written += c < 0x20 || c == 0x7f ? 6 : c == '"' || c == '\\' ? 2 : 1;
        if (written > room) return (ArgandByteView){text.data, whole};
    }
    return text;
}

static void say(ArgandJsonWriter *w, ArgandByteView words)
{
    argand_json_write_key(w, "text");
    argand_json_write_string(w, fitting(words, WORDS_BYTES));
}

/* A string of a document; anything else says nothing. */
static ArgandResult say_token(const ArgandScene *s, const ArgandJson *j, uint32_t token, ArgandJsonWriter *w)
{
    if (token == ARGAND_JSON_NONE || argand_json_token(j, token)->type != ARGAND_JSON_STRING) { say(w, (ArgandByteView){"", 0}); return ARGAND_RESULT_OK; }
    const size_t room = argand_json_span(j, token).count + 1;
    size_t length = 0;
    char *text = (char *)argand_heap_alloc(&s->allocator, room);
    if (!text) return ARGAND_RESULT_ALLOCATION_FAILED;
    const ArgandResult r = argand_json_string(j, token, text, room, &length);
    if (!r) say(w, (ArgandByteView){text, length});
    argand_heap_free(&s->allocator, text);
    return r;
}

static uint32_t nth(const ArgandJson *j, uint32_t list, double at)
{
    if (list == ARGAND_JSON_NONE || !(at >= 0)) return ARGAND_JSON_NONE;
    uint32_t child = argand_json_first(j, list);
    for (double i = 0; child != ARGAND_JSON_NONE && i < at; i++) child = argand_json_after(j, list, child);
    return child;
}

/* The item of a menu that has this number, wherever it hangs. */
static uint32_t menu_item(const ArgandJson *j, uint32_t menu, double id)
{
    const uint32_t items = argand_json_field(j, menu, "items");
    if (items == ARGAND_JSON_NONE) return ARGAND_JSON_NONE;
    for (uint32_t child = argand_json_first(j, items); child != ARGAND_JSON_NONE; child = argand_json_after(j, items, child)) {
        const uint32_t number = argand_json_field(j, child, "id");
        if (number != ARGAND_JSON_NONE && argand_json_token(j, number)->number == id) return child;
        const uint32_t below = menu_item(j, child, id);
        if (below != ARGAND_JSON_NONE) return below;
    }
    return ARGAND_JSON_NONE;
}

static ArgandResult say_row(ArgandScene *s, const Element *e, double row, ArgandJsonWriter *w)
{
    ArgandByteView *cells = NULL;
    uint32_t count = 0;
    ArgandResult r = row >= 0 && row < UINT32_MAX ? argand_table_row_(s->tree, e->node, (uint32_t)row, &cells, &count) : ARGAND_RESULT_OK;
    if (r) return r;
    say(w, count ? cells[0] : (ArgandByteView){"", 0});
    argand_json_write_key(w, "cells");
    argand_json_write_begin(w, '[');
    for (uint32_t i = 0; i < count; i++) argand_json_write_string(w, fitting(cells[i], WORDS_BYTES));
    argand_json_write_end(w);
    argand_table_row_free_(s->tree, cells, count);
    return ARGAND_RESULT_OK;
}

ArgandResult scene_words(ArgandScene *s, const Model *m, const Element *e, const char *event, const char *what, double value, ArgandJson **out)
{
    static const struct { const char *what, *list, *member; } kinds[] = {
        {"activated", NULL, "label"}, {"item-changed", NULL, "label"}, {"checkbox-changed", NULL, "label"}, {"choice-changed", "entries", "label"},
        {"tab-selected", "names", NULL}, {"crumb-chosen", "parts", NULL}};
    const bool row = !strcmp(what, "row-selected"), menu = !strcmp(what, "menu-chosen"), edited = !strncmp(what, "editor-", 7);
    size_t kind = 0;
    while (kind < sizeof kinds / sizeof *kinds && strcmp(kinds[kind].what, what)) kind++;
    if ((kind == sizeof kinds / sizeof *kinds && !row && !menu && !edited) || !wanted(s, m, event)) return ARGAND_RESULT_OK;
    ArgandJsonWriter *w = NULL;
    ArgandJson *j = NULL;
    ArgandResult r = argand_json_writer_create(argand_allocator_arg(&s->allocator), 0, &w);
    if (!r && !row && !edited && e->realized)
        r = argand_json_parse(argand_allocator_arg(&s->allocator), (ArgandByteView){e->realized, strlen(e->realized)}, &s->options.json, &j, NULL);
    if (!r) argand_json_write_begin(w, '{');
    /* Beside what the event says already. */
    for (uint32_t key = !r && *out ? argand_json_first(*out, 0) : ARGAND_JSON_NONE; key != ARGAND_JSON_NONE; key = argand_json_after(*out, 0, key)) {
        char name[32];
        if (argand_json_string(*out, key, name, sizeof name, NULL)) continue;
        argand_json_write_key(w, name);
        argand_json_write_raw(w, argand_json_span(*out, key + 1));
    }
    if (!r && row) r = say_row(s, e, value, w);
    else if (!r && edited) {
        const ArgandEditor *editor = scene_editor_of(e);
        if (!editor) editor = scene_prompt_editor_of(e);
        /* What is private is not told. */
        say(w, editor && !argand_editor_private(editor) ? argand_text_bytes(argand_editor_text(editor)) : (ArgandByteView){"", 0});
    } else if (!r) {
        uint32_t at = !j ? ARGAND_JSON_NONE : menu ? menu_item(j, 0, value) : kinds[kind].list ? nth(j, argand_json_field(j, 0, kinds[kind].list), value) : 0;
        const char *member = menu ? "label" : kinds[kind].member;
        if (at != ARGAND_JSON_NONE && member) at = argand_json_field(j, at, member);
        r = say_token(s, j, at, w);
    }
    if (!r) r = argand_json_write_end(w);
    ArgandJson *told = NULL;
    if (!r) r = argand_json_parse(argand_allocator_arg(&s->allocator), argand_json_writer_view(w), NULL, &told, NULL);
    if (told) {
        argand_json_destroy(*out);
        *out = told;
    }
    argand_json_destroy(j);
    argand_json_writer_destroy(w);
    return r;
}
