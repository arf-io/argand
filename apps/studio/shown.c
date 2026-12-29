/* Conditions built from lines: a field, how it is compared, and with what (several.h).
 *
 * In a project a condition is an expression of the scene's data language, which can say far more than lines can. What the
 * lines write is one fixed form, and only that form is read back into lines; anything else is kept as it is. */
#include "several.h"
#include "studio.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const struct { const char *words, *op; bool turned, number; } compares[SHOWN_COMPARES] = {
    {"is above", "greaterThan", false, true}, {"is at least", "greaterOrEqual", false, true},
    {"is below", "lessThan", false, true}, {"is at most", "lessOrEqual", false, true},
    {"is", "equal", false, false}, {"is not", "equal", true, false}, {"has a value", NULL, false, false}, {"has no value yet", NULL, true, false},
};

/* ---- the fields ---- */

void shown_fields(const Project *project, bool own, ShownFields *out)
{
    memset(out, 0, sizeof *out);
    for (int i = 0; i < project_list_count(project->shared) && out->count < SHOWN_FIELDS; ++i) {
        char *field = project_list_at(project->shared, i), id[64];
        ShownField *f = &out->list[out->count];
        sj_text_at(field, "id", id, sizeof id);
        sj_text_at(field, "kind", f->kind, sizeof f->kind);
        /* A list or a table is more than a line compares. */
        if (!id[0] || !strcmp(f->kind, "numbers") || !strcmp(f->kind, "table")) { free(field); continue; }
        snprintf(f->path, sizeof f->path, "/shared/%s", id);
        sj_text_at(field, "name", f->name, sizeof f->name);
        if (!f->name[0]) snprintf(f->name, sizeof f->name, "%s", id);
        sj_text_at(field, "unit", f->unit, sizeof f->unit);
        f->low = sj_number_at(field, "low", 0);
        f->high = sj_number_at(field, "high", 100);
        f->choices = sj_get(field, "choices");
        f->shared = true;
        ++out->count;
        free(field);
    }
    for (int i = 0; own && i < project->command_count && out->count < SHOWN_FIELDS; ++i) {
        if (!project_screen_value(project->commands[i])) continue;
        ShownField *f = &out->list[out->count];
        char *first = sj_get(project->commands[i], "value");
        bool yes;
        double number;
        sj_text_at(project->commands[i], "path", f->path, sizeof f->path);
        if (first && sj_bool(first, &yes)) snprintf(f->kind, sizeof f->kind, "yes-no");
        else if (first && sj_number(first, &number)) snprintf(f->kind, sizeof f->kind, "number");
        else if (first && first[0] == '"') snprintf(f->kind, sizeof f->kind, "text");
        free(first);
        if (!f->path[0] || !f->kind[0]) { memset(f, 0, sizeof *f); continue; }
        path_words(f->path + 1, f->name, sizeof f->name);
        f->low = sj_number_at(project->commands[i], "min", 0);
        f->high = sj_number_at(project->commands[i], "max", 100);
        ++out->count;
    }
}

void shown_fields_free(ShownFields *fields)
{
    for (int i = 0; i < fields->count; ++i) free(fields->list[i].choices);
    fields->count = 0;
}

static const ShownField *field_of(const ShownFields *fields, const char *path)
{
    for (int i = 0; i < fields->count; ++i) if (!strcmp(fields->list[i].path, path)) return &fields->list[i];
    return NULL;
}

/* ---- the lines and their text ---- */

static uint32_t only_member(const ArgandJson *j, uint32_t at, const char *name)
{
    const ArgandJsonToken *t = argand_json_token(j, at);
    return t && t->type == ARGAND_JSON_OBJECT && t->count == 1 ? argand_json_field(j, at, name) : ARGAND_JSON_NONE;
}

static bool line_read(const ArgandJson *j, uint32_t at, ShownLine *line)
{
    const uint32_t inner = only_member(j, at, "not");
    const bool turned = inner != ARGAND_JSON_NONE;
    if (turned) at = inner;
    for (int k = 0; k <= SHOWN_IS; ++k) {
        const uint32_t pair = only_member(j, at, compares[k].op);
        if (pair == ARGAND_JSON_NONE || (turned && k != SHOWN_IS)) continue;
        if (argand_json_token(j, pair)->type != ARGAND_JSON_ARRAY || argand_json_token(j, pair)->count != 2) return false;
        const uint32_t left = argand_json_first(j, pair), right = argand_json_after(j, pair, left), path = only_member(j, left, "path");
        if (path == ARGAND_JSON_NONE || argand_json_string(j, path, line->path, sizeof line->path, NULL) != ARGAND_RESULT_OK) return false;
        const ArgandJsonType type = argand_json_token(j, right)->type;
        if (type == ARGAND_JSON_OBJECT || type == ARGAND_JSON_ARRAY || type == ARGAND_JSON_NULL || (compares[k].number && type != ARGAND_JSON_NUMBER)) return false;
        const ArgandByteView value = argand_json_span(j, right);
        if (value.count >= sizeof line->value) return false;
        memcpy(line->value, value.data, value.count);
        line->value[value.count] = 0;
        line->compare = turned ? SHOWN_IS_NOT : (ShownCompare)k;
        if (!strncmp(line->path, "/known/", 7)) {
            /* Whether it has a value at all is a line of its own kind. */
            char shared[sizeof line->path];
            if (turned || k != SHOWN_IS || (type != ARGAND_JSON_TRUE && type != ARGAND_JSON_FALSE)) return false;
            snprintf(shared, sizeof shared, "/shared/%s", line->path + 7);
            snprintf(line->path, sizeof line->path, "%s", shared);
            line->compare = type == ARGAND_JSON_TRUE ? SHOWN_KNOWN : SHOWN_UNKNOWN;
            line->value[0] = 0;
        }
        return true;
    }
    return false;
}

bool shown_read(const char *json, Shown *out)
{
    memset(out, 0, sizeof *out);
    if (!json || !json[0] || !strcmp(json, "true")) return true;
    ArgandJson *j = NULL;
    if (argand_json_parse(NULL, (ArgandByteView){json, strlen(json)}, &sj_limits, &j, NULL) != ARGAND_RESULT_OK) return false;
    uint32_t all = only_member(j, 0, "and"), any = only_member(j, 0, "or"), list = all != ARGAND_JSON_NONE ? all : any;
    bool ok = true;
    if (list == ARGAND_JSON_NONE) ok = line_read(j, 0, &out->lines[out->count++]);
    else {
        out->any = any != ARGAND_JSON_NONE;
        ok = argand_json_token(j, list)->type == ARGAND_JSON_ARRAY && argand_json_token(j, list)->count <= SHOWN_LINES;
        for (uint32_t k = ok ? argand_json_first(j, list) : ARGAND_JSON_NONE; ok && k != ARGAND_JSON_NONE; k = argand_json_after(j, list, k))
            ok = line_read(j, k, &out->lines[out->count++]);
    }
    argand_json_destroy(j);
    if (!ok) memset(out, 0, sizeof *out);
    return ok;
}

char *shown_write(const Shown *shown)
{
    if (!shown->count) return NULL;
    SjBuffer out = {0};
    if (shown->count > 1) sj_puts(&out, shown->any ? "{\"or\":[" : "{\"and\":[");
    for (int i = 0; i < shown->count; ++i) {
        const ShownLine *line = &shown->lines[i];
        const bool known = line->compare == SHOWN_KNOWN || line->compare == SHOWN_UNKNOWN;
        if (i) sj_puts(&out, ",");
        if (known) {
            char path[sizeof line->path + 8];
            snprintf(path, sizeof path, "/known/%s", strncmp(line->path, "/shared/", 8) ? line->path : line->path + 8);
            sj_puts(&out, "{\"equal\":[{\"path\":");
            sj_put_string(&out, path);
            sj_puts(&out, line->compare == SHOWN_KNOWN ? "},true]}" : "},false]}");
            continue;
        }
        if (compares[line->compare].turned) sj_puts(&out, "{\"not\":");
        sj_printf(&out, "{\"%s\":[{\"path\":", compares[line->compare].op);
        sj_put_string(&out, line->path);
        sj_puts(&out, "},");
        sj_puts(&out, line->value);
        sj_puts(&out, compares[line->compare].turned ? "]}}" : "]}");
    }
    if (shown->count > 1) sj_puts(&out, "]}");
    return sj_take(&out);
}

/* ---- in words ---- */

static void value_words(const char *json, const ShownField *field, char *out, size_t capacity)
{
    bool yes;
    double number;
    char text[160];
    if (sj_bool(json, &yes)) snprintf(out, capacity, "%s", yes ? "yes" : "no");
    else if (sj_number(json, &number)) {
        sj_number_text(number, text, sizeof text);
        snprintf(out, capacity, "%s%s%s", text, field && field->unit[0] ? " " : "", field ? field->unit : "");
    } else if (sj_string(json, text, sizeof text)) snprintf(out, capacity, "%s", text[0] ? text : "empty");
    else snprintf(out, capacity, "%s", json);
}

void shown_words(const Project *project, const char *json, char *out, size_t capacity)
{
    Shown shown;
    if (!shown_read(json, &shown)) { snprintf(out, capacity, "a condition written by hand"); return; }
    if (!shown.count) { snprintf(out, capacity, "always"); return; }
    ShownFields *fields = calloc(1, sizeof *fields);
    if (fields) shown_fields(project, true, fields);
    size_t n = 0;
    out[0] = 0;
    for (int i = 0; i < shown.count && n < capacity; ++i) {
        const ShownLine *line = &shown.lines[i];
        const ShownField *field = fields ? field_of(fields, line->path) : NULL;
        char name[140], value[180] = "";
        if (field) snprintf(name, sizeof name, "%s", field->name);
        else path_words(line->path + (line->path[0] == '/'), name, sizeof name);
        if (line->value[0]) value_words(line->value, field, value, sizeof value);
        n += (size_t)snprintf(out + n, capacity - n, "%s%s %s%s%s", i ? (shown.any ? " or " : " and ") : "", name, compares[line->compare].words, value[0] ? " " : "", value);
    }
    if (fields) shown_fields_free(fields);
    free(fields);
}

static void line_for(const ShownField *field, ShownLine *line);

char *shown_first(const Project *project, bool own)
{
    ShownFields *fields = calloc(1, sizeof *fields);
    Shown shown = {0};
    if (!fields) return NULL;
    shown_fields(project, own, fields);
    if (fields->count) line_for(&fields->list[0], &shown.lines[shown.count++]);
    shown_fields_free(fields);
    free(fields);
    return shown.count ? shown_write(&shown) : NULL;
}

void shown_now(const Project *project, const char *json, const char *values, char *out, size_t capacity)
{
    Shown shown;
    size_t n = 0;
    out[0] = 0;
    ShownFields *fields = calloc(1, sizeof *fields);
    if (!fields || !shown_read(json, &shown)) { free(fields); return; }
    shown_fields(project, true, fields);
    for (int i = 0; i < shown.count && n < capacity; ++i) {
        const ShownLine *line = &shown.lines[i];
        const ShownField *field = field_of(fields, line->path);
        bool told = !field;
        for (int k = 0; k < i && !told; ++k) told = !strcmp(shown.lines[k].path, line->path);
        char *value = told ? NULL : sj_member(values, line->path), words[180];
        if (!value) continue;
        value_words(value, field, words, sizeof words);
        n += (size_t)snprintf(out + n, capacity - n, " %s is %s.", field->name, words);
        free(value);
    }
    shown_fields_free(fields);
    free(fields);
}

/* ---- its controls ---- */

enum { FIELD, COMPARE, VALUE, REMOVE, ADD, NEEDS, LINES };

/* What a line starts with for a field. */
static void line_for(const ShownField *field, ShownLine *line)
{
    snprintf(line->path, sizeof line->path, "%s", field->path);
    if (!strcmp(field->kind, "number")) {
        line->compare = SHOWN_ABOVE;
        sj_number_text(field->low + (field->high - field->low) / 2, line->value, sizeof line->value);
        return;
    }
    line->compare = SHOWN_IS;
    snprintf(line->value, sizeof line->value, "%s", !strcmp(field->kind, "yes-no") ? "true" : "\"\"");
    ArgandJson *j = NULL;
    if (field->choices && argand_json_parse(NULL, (ArgandByteView){field->choices, strlen(field->choices)}, &sj_limits, &j, NULL) == ARGAND_RESULT_OK) {
        const uint32_t first = argand_json_first(j, 0);
        const ArgandByteView span = first != ARGAND_JSON_NONE ? argand_json_span(j, first) : (ArgandByteView){0};
        if (span.count && span.count < sizeof line->value) { memcpy(line->value, span.data, span.count); line->value[span.count] = 0; }
    }
    argand_json_destroy(j);
}

int shown_panel(Panel *p, const Project *project, int id, int x, int line, int w, const char *json, bool own)
{
    Shown shown;
    if (!shown_read(json, &shown)) {
        /* What lines cannot say is shown as it is, and stays until the person asks for lines. */
        panel_say(p, x, line++, w, PANEL_QUIET, "Written by hand, and more than lines can say:");
        for (size_t at = 0, n = strlen(json); at < n && at < 6 * (size_t)w; at += (size_t)w) panel_say(p, x, line++, w, PANEL_PLAIN, "%.*s", w, json + at);
        (void)panel_button(p, id + LINES, 0, x, line++, "Use lines instead", false);
        return line;
    }
    ShownFields *fields = calloc(1, sizeof *fields);
    if (!fields) return line;
    shown_fields(project, own, fields);
    for (int i = 0; i < shown.count; ++i) {
        const ShownLine *l = &shown.lines[i];
        const ShownField *f = field_of(fields, l->path);
        char name[140];
        if (f) snprintf(name, sizeof name, "%s", f->name);
        else path_words(l->path + (l->path[0] == '/'), name, sizeof name);
        const int half = (w - 5) / 2;
        (void)panel_choice(p, id + FIELD, i, x, line, half, name);
        for (int k = 0; k < fields->count; ++k) panel_option(p, fields->list[k].name, fields->list[k].path);
        (void)panel_choice(p, id + COMPARE, i, x + half + 1, line, w - 5 - half, compares[l->compare].words);
        for (int k = 0; k < SHOWN_COMPARES; ++k) {
            char at[8];
            if ((compares[k].number && f && strcmp(f->kind, "number")) || (k >= SHOWN_KNOWN && f && !f->shared)) continue;
            snprintf(at, sizeof at, "%d", k);
            panel_option(p, compares[k].words, at);
        }
        (void)panel_button(p, id + REMOVE, i, x + w - 3, line++, "x", false);
        if (l->compare >= SHOWN_KNOWN) continue;
        double number;
        char text[180];
        if (sj_number(l->value, &number)) (void)panel_number(p, id + VALUE, i, x + 2, line++, w - 2, number, f ? f->low : 0, f ? f->high : 100, false, f ? f->unit : "");
        else if ((f && !strcmp(f->kind, "yes-no")) || !strcmp(l->value, "true") || !strcmp(l->value, "false")) {
            (void)panel_choice(p, id + VALUE, i, x + 2, line++, w - 2, !strcmp(l->value, "true") ? "yes" : "no");
            panel_option(p, "yes", "true");
            panel_option(p, "no", "false");
        } else {
            value_words(l->value, f, text, sizeof text);
            if (f && f->choices) {
                (void)panel_choice(p, id + VALUE, i, x + 2, line++, w - 2, text);
                ArgandJson *j = NULL;
                if (argand_json_parse(NULL, (ArgandByteView){f->choices, strlen(f->choices)}, &sj_limits, &j, NULL) == ARGAND_RESULT_OK)
                    for (uint32_t k = argand_json_first(j, 0); k != ARGAND_JSON_NONE; k = argand_json_after(j, 0, k)) {
                        char choice[96];
                        if (argand_json_string(j, k, choice, sizeof choice, NULL) != ARGAND_RESULT_OK) continue;
                        char *quoted = sj_quote(choice);
                        if (quoted) panel_option(p, choice, quoted);
                        free(quoted);
                    }
                argand_json_destroy(j);
            } else (void)panel_line(p, id + VALUE, i, x + 2, line++, w - 2, strcmp(l->value, "\"\"") ? text : "", "nothing");
        }
    }
    if (shown.count > 1) {
        panel_say(p, x, line, 6, PANEL_QUIET, "Needs");
        (void)panel_choice(p, id + NEEDS, 0, x + 6, line++, w - 6, shown.any ? "any of them" : "all of them");
        panel_option(p, "all of them", "all");
        panel_option(p, "any of them", "any");
    }
    if (!fields->count) panel_say(p, x, line++, w, PANEL_QUIET, "%s", "No data to ask yet: under WHEN a part can share some.");
    else if (shown.count < SHOWN_LINES) (void)panel_button(p, id + ADD, 0, x, line++, shown.count ? "Add a line" : "Add a condition", false);
    shown_fields_free(fields);
    free(fields);
    return line;
}

bool shown_take(const Project *project, const PanelDone *done, int id, const char *json, bool own, char **out)
{
    const int what = done->id - id;
    *out = NULL;
    if (what < 0 || what >= SHOWN_IDS) return false;
    if (what == LINES) return true;
    Shown shown;
    if (!shown_read(json, &shown)) return false;
    ShownFields *fields = calloc(1, sizeof *fields);
    if (!fields) return false;
    shown_fields(project, own, fields);
    ShownLine *line = done->at >= 0 && done->at < shown.count ? &shown.lines[done->at] : NULL;
    const ShownField *field = line ? field_of(fields, line->path) : NULL;
    bool changed = true;
    if (what == ADD && shown.count < SHOWN_LINES && fields->count) line_for(&fields->list[0], &shown.lines[shown.count++]);
    else if (what == NEEDS) shown.any = !strcmp(done->value, "any");
    else if (!line) changed = false;
    else if (what == FIELD) { if ((field = field_of(fields, done->value))) line_for(field, line); else changed = false; }
    else if (what == COMPARE) {
        const bool had = line->compare < SHOWN_KNOWN;
        const int compare = atoi(done->value);
        if (compare < 0 || compare >= SHOWN_COMPARES) changed = false;
        else {
            if (!had && field) line_for(field, line);
            line->compare = (ShownCompare)compare;
            if (compare >= SHOWN_KNOWN) line->value[0] = 0;
        }
    } else if (what == VALUE) {
        if (done->kind == CONTROL_NUMBER) sj_number_text(done->number, line->value, sizeof line->value);
        else if (done->kind == CONTROL_CHOICE) snprintf(line->value, sizeof line->value, "%s", done->value);
        else {
            char *quoted = sj_quote(done->value);
            if (quoted && strlen(quoted) < sizeof line->value) snprintf(line->value, sizeof line->value, "%s", quoted);
            else changed = false;
            free(quoted);
        }
    } else if (what == REMOVE) {
        --shown.count;
        memmove(line, line + 1, (size_t)(shown.count - done->at) * sizeof *line);
    } else changed = false;
    shown_fields_free(fields);
    free(fields);
    if (changed) *out = shown_write(&shown);
    return changed;
}
