/* What a part gives to the shared data of a project and takes from it (several.h): the row a person chooses in a table on
 * one screen, as a text on another. */
#include "several.h"
#include "studio.h"
#include "tables.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* A longer list of numbers is no value of a scene: it goes to a part as a table does (docs/PROJECTS.md). */
enum { VALUE_NUMBERS = 120 };

/* What a control tells, and what of it a field can hold. take is the member of the field's "from". */
static const Gives gives[] = {
    {"button item", "activated", "is pressed", NULL, NULL, NULL},
    {"table", "row-selected", "has a row chosen", "text", "the chosen row", "Chosen %s"},
    {"table", "row-selected", "has a row chosen", "value", "the number of the chosen row", "Row of %s"},
    {"choice", "choice-changed", "has another choice", "text", "the choice", "Choice of %s"},
    {"choice", "choice-changed", "has another choice", "value", "the number of the choice", "Number of %s"},
    {"checkbox", "checkbox-changed", "is ticked or cleared", "yes-no", "whether it is ticked", "%s is ticked"},
    {"item", "item-changed", "is chosen or left", "yes-no", "whether it is chosen", "%s is chosen"},
    {"slider", "slider-changed", "is moved", "value", "where it stands", "Value of %s"},
    {"tabs", "tab-selected", "shows another tab", "text", "the tab in view", "Tab of %s"},
    {"tabs", "tab-selected", "shows another tab", "value", "the number of the tab", "Tab number of %s"},
    {"menu", "menu-chosen", "has a line chosen", "text", "the chosen line", "Line of %s"},
    {"breadcrumb", "crumb-chosen", "has a step chosen", "text", "the chosen step", "Step of %s"},
    {"pages", "page-chosen", "turns to another page", "value", "the page", "Page of %s"},
    {"editor prompt", "editor-submitted", "has a line entered", "text", "what was entered", "Entered in %s"},
    {"editor prompt", "editor-changed", "is typed into", "text", "what stands in it", "Text of %s"},
    {"color-picker color-field", "color-kept", "has a colour kept", "text", "the colour", "Colour of %s"},
    {"form", "form-submitted", "is sent", NULL, NULL, NULL},
    {"form", "form-cancelled", "is given up", NULL, NULL, NULL},
    {"modal-layer popover window", "dismiss", "is closed", NULL, NULL, NULL},
};

static bool word_in(const char *word, const char *words)
{
    const size_t n = strlen(word);
    for (const char *at = words; n && (at = strstr(at, word)); at += n) if ((at == words || at[-1] == ' ') && (at[n] == ' ' || !at[n])) return true;
    return false;
}

const Gives *gives_at(const char *op, int index)
{
    for (size_t i = 0; i < sizeof gives / sizeof *gives; ++i)
        if (word_in(op, gives[i].ops) && !index--) return &gives[i];
    return NULL;
}

const Gives *gives_of(const char *event, const char *take)
{
    for (size_t i = 0; i < sizeof gives / sizeof *gives; ++i)
        if (!strcmp(gives[i].event, event) && gives[i].take && !strcmp(gives[i].take, take)) return &gives[i];
    return NULL;
}

/* ---- the field a part sets ---- */

const char *given_screen(const Project *project) { return project->screen_count ? project->screens[project->screen_at].id : "screen-1"; }

int given_field(const Project *project, const char *screen, const char *part, const char *event, const char *take)
{
    for (int i = 0; i < project_list_count(project->shared); ++i) {
        char *field = project_list_at(project->shared, i), at[4][64];
        const bool same = sj_text_at(field, "from.screen", at[0], 64) && sj_text_at(field, "from.part", at[1], 64) && sj_text_at(field, "from.event", at[2], 64) &&
                          sj_text_at(field, "from.take", at[3], 64) && !strcmp(at[0], screen) && !strcmp(at[1], part) && !strcmp(at[2], event) && !strcmp(at[3], take);
        free(field);
        if (same) return i;
    }
    return -1;
}

/* An id for a name: its letters and digits, with a number after it where another has it. */
static void id_for(const Project *project, const char *name, char out[48])
{
    char base[40];
    size_t n = 0;
    for (const char *p = name; *p && n + 1 < sizeof base; ++p) {
        const char c = (char)(*p >= 'A' && *p <= 'Z' ? *p | 0x20 : *p);
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) base[n++] = c;
        else if (n && base[n - 1] != '-') base[n++] = '-';
    }
    while (n && base[n - 1] == '-') --n;
    base[n] = 0;
    if (!n || (base[0] >= '0' && base[0] <= '9')) snprintf(base, sizeof base, "field");
    snprintf(out, 48, "%s", base);
    for (int k = 2; project_list_find(project->shared, out) >= 0; ++k) snprintf(out, 48, "%s-%d", base, k);
}

/* The fields of a part, on whichever screen it is; malloc'd. */
static char *part_fields(const Project *project, const char *screen, const char *part)
{
    const int at = project->screen_count ? project_screen_find(project, screen) : 0;
    const bool here = !project->screen_count || at == project->screen_at;
    Project *read = here || at < 0 ? NULL : calloc(1, sizeof *read);
    const Project *on = here ? project : read && project_screen_read(project, at, read) ? read : NULL;
    char *fields = NULL, id[64];
    for (int i = 0; on && i < on->count && !fields; ++i) {
        const Piece *piece = &on->pieces[i];
        if (!strcmp(piece->id, part)) fields = sj_dup(piece->fields);
        for (int k = 0; k < piece->part_count && !fields; ++k) if (sj_text_at(piece->parts[k], "id", id, sizeof id) && !strcmp(id, part)) fields = sj_dup(piece->parts[k]);
    }
    if (read) project_clear(read);
    free(read);
    return fields;
}

int given_share(Studio *studio, const char *screen, const char *part, const char *called, const Gives *what)
{
    Project *project = &studio->project;
    const int had = given_field(project, screen, part, what->event, what->take);
    if (had >= 0) return had;
    char name[96], id[48];
    snprintf(name, sizeof name, what->naming, called);
    if (name[0] >= 'a' && name[0] <= 'z') name[0] = (char)(name[0] & ~0x20);
    id_for(project, name, id);
    char *field = sj_dup("{}");
    sj_change_text(&field, "id", id);
    sj_change_text(&field, "name", name);
    sj_change_text(&field, "kind", !strcmp(what->take, "value") ? "number" : what->take);
    sj_change_text(&field, "by", "screens");
    if (!strcmp(what->take, "value")) {
        /* A slider says how far it goes; what is counted from nothing goes as far as a table can. */
        double low = 0, high = 1000;
        if (!strcmp(what->event, "slider-changed")) {
            char *fields = part_fields(project, screen, part);
            low = sj_number_at(fields, "minimum", 0);
            high = sj_number_at(fields, "maximum", 0);
            if (low == 0 && high == 0) high = 1;        /* as the slider has it */
            free(fields);
        }
        sj_change_number(&field, "low", low);
        sj_change_number(&field, "high", high > low ? high : low + 100);
    }
    sj_change_text(&field, "from.screen", screen);
    sj_change_text(&field, "from.part", part);
    sj_change_text(&field, "from.event", what->event);
    sj_change_text(&field, "from.take", what->take);
    const int at = project_list_count(project->shared);
    const bool ok = field && several_list_put(studio, &project->shared, at, field, "Share from here");
    free(field);
    return ok ? at : -1;
}

/* ---- what an option takes ---- */

/* What a list of an option is made of, where a table or a long list can go there; -1: neither can. */
static int listed_as(const Field *target)
{
    if (!target->list) return -1;
    if (target->kind == FIELD_NUMBER || target->kind == FIELD_INTEGER) return TABLE_NUMBERS;
    if (target->kind == FIELD_STRING) return TABLE_TEXTS;
    bool x = false, y = false;
    for (int i = 0; target->kind == FIELD_OBJECT && i < target->field_count; ++i) {
        const char *name = target->fields[i].name;
        if (!strcmp(name, "cells")) return TABLE_ROWS;
        x = x || !strcmp(name, "x");
        y = y || !strcmp(name, "y");
    }
    return x && y ? TABLE_POINTS : -1;
}

/* An option as text can say any field but a list; the others take what is of their own kind. */
bool given_fits(const Field *target, const char *kind)
{
    if (!target) return false;
    const int as = listed_as(target);
    if (target->list) return !strcmp(kind, "table") ? as >= 0 : !strcmp(kind, "numbers") && (as == TABLE_NUMBERS || as == TABLE_POINTS);
    if (!strcmp(kind, "numbers") || !strcmp(kind, "table")) return false;
    switch (target->kind) {
    case FIELD_STRING: return true;
    case FIELD_NUMBER: case FIELD_INTEGER: return !strcmp(kind, "number");
    case FIELD_BOOLEAN: return !strcmp(kind, "yes-no");
    case FIELD_CHOICE: case FIELD_COLOR: case FIELD_GLYPH: return !strcmp(kind, "text") || !strcmp(kind, "one-of");
    default: return false;
    }
}

bool given_read(const char *json, Given *out)
{
    memset(out, 0, sizeof *out);
    out->decimals = -1;
    if (json && json[0] == '{' && sj_text_at(json, "table", out->field, sizeof out->field) && out->field[0]) {
        sj_text_at(json, "column", out->column, sizeof out->column);
        return out->listed = true;
    }
    char *value = json ? sj_get(json, "expression") : NULL, path[96];
    if (!value) return false;
    /* What stands there while there is no value. */
    char *missing = sj_get(value, "if.else");
    if (missing && sj_text_at(value, "if.condition.path", path, sizeof path) && !strncmp(path, "/known/", 7)) {
        char *then = sj_get(value, "if.then");
        out->has_missing = sj_string(missing, out->missing, sizeof out->missing);
        free(value);
        value = then;
        if (!value || !out->has_missing) { free(missing); free(value); return false; }
    }
    free(missing);
    char *first = sj_get(value, "concat.0"), *middle = NULL;
    if (first) {
        char *last = sj_get(value, "concat.2"), *more = sj_get(value, "concat.3");
        const bool ok = last && !more && sj_string(first, out->before, sizeof out->before) && sj_string(last, out->after, sizeof out->after);
        middle = sj_get(value, "concat.1");
        free(last); free(more); free(first);
        if (!ok || !middle) { free(middle); free(value); return false; }
        free(value);
        value = middle;
    }
    char *number = sj_get(value, "text"), *yes = sj_get(value, "if.condition");
    bool ok;
    if (number) { ok = sj_text_at(number, "path", path, sizeof path); out->decimals = (int)sj_number_at(value, "decimals", -1); }
    else if (yes) ok = sj_text_at(yes, "path", path, sizeof path);
    else {
        char *whole = sj_get(value, "round");
        ok = sj_text_at(whole ? whole : value, "path", path, sizeof path);
        free(whole);
    }
    free(number); free(yes); free(value);
    if (!ok || strncmp(path, "/shared/", 8) || strlen(path + 8) >= sizeof out->field) return false;
    snprintf(out->field, sizeof out->field, "%s", path + 8);
    return true;
}

char *given_write(const Project *project, const Given *given, const Field *target)
{
    const int at = project_list_find(project->shared, given->field);
    if (at < 0 || !target) return NULL;
    char *field = project_list_at(project->shared, at), kind[16];
    sj_text_at(field, "kind", kind, sizeof kind);
    const double longest = sj_number_at(field, "longest", VALUE_NUMBERS);
    free(field);
    if (!given_fits(target, kind)) return NULL;
    const int as = listed_as(target);
    if (!strcmp(kind, "table") || (target->list && (as == TABLE_POINTS || longest > VALUE_NUMBERS))) {
        SjBuffer table = {0};
        sj_puts(&table, "{\"table\":"); sj_put_string(&table, given->field);
        if (given->column[0]) { sj_puts(&table, ",\"column\":"); sj_put_string(&table, given->column); }
        if (as == TABLE_POINTS) sj_puts(&table, ",\"as\":\"points\"");
        sj_puts(&table, "}");
        return sj_take(&table);
    }
    const bool text = target->kind == FIELD_STRING && !target->list, missing = text && given->has_missing, around = text && (given->before[0] || given->after[0]);
    SjBuffer out = {0};
    sj_puts(&out, "{\"expression\":");
    if (missing) { sj_printf(&out, "{\"if\":{\"condition\":{\"path\":\"/known/%s\"},\"then\":", given->field); }
    if (around) { sj_puts(&out, "{\"concat\":["); sj_put_string(&out, given->before); sj_puts(&out, ","); }
    if (text && !strcmp(kind, "number")) {
        sj_printf(&out, "{\"text\":{\"path\":\"/shared/%s\"}", given->field);
        if (given->decimals >= 0) sj_printf(&out, ",\"decimals\":%d", given->decimals);
        sj_puts(&out, "}");
    } else if (text && !strcmp(kind, "yes-no")) sj_printf(&out, "{\"if\":{\"condition\":{\"path\":\"/shared/%s\"},\"then\":\"yes\",\"else\":\"no\"}}", given->field);
    else if (target->kind == FIELD_INTEGER && !target->list) sj_printf(&out, "{\"round\":{\"path\":\"/shared/%s\"}}", given->field);
    else sj_printf(&out, "{\"path\":\"/shared/%s\"}", given->field);
    if (around) { sj_puts(&out, ","); sj_put_string(&out, given->after); sj_puts(&out, "]}"); }
    if (missing) { sj_puts(&out, ",\"else\":"); sj_put_string(&out, given->missing); sj_puts(&out, "}}"); }
    sj_puts(&out, "}");
    return sj_take(&out);
}

void given_words(const Project *project, const Given *given, char *out, size_t capacity)
{
    const int at = project_list_find(project->shared, given->field);
    char *field = at < 0 ? NULL : project_list_at(project->shared, at), name[96];
    if (!sj_text_at(field, "name", name, sizeof name)) snprintf(name, sizeof name, "%s", given->field);
    free(field);
    if (at < 0) snprintf(out, capacity, "%s, which is not there", name);
    else if (given->listed && given->column[0]) snprintf(out, capacity, "%s, %s", name, given->column);
    else snprintf(out, capacity, "%s%s%s", given->before, name, given->after);
}

/* What an option can take, for a list of choices: the shared fields, then what parts of the other screens give. The value
 * of an option says which, for given_take. */
int given_options(Studio *studio, const Field *target, void (*add)(void *context, const char *label, const char *value), void *context)
{
    const Project *project = &studio->project;
    char label[200], value[200];
    int count = 0;
    for (int i = 0; i < project_list_count(project->shared); ++i) {
        char *field = project_list_at(project->shared, i), id[64], name[96], kind[16];
        sj_text_at(field, "id", id, sizeof id);
        sj_text_at(field, "kind", kind, sizeof kind);
        if (!sj_text_at(field, "name", name, sizeof name)) snprintf(name, sizeof name, "%s", id);
        const int as = !strcmp(kind, "table") ? listed_as(target) : -1;
        if (as >= 0 && as != TABLE_ROWS) {
            /* One column of a table, of those that hold what the list takes. */
            for (int c = 0; c < 32; ++c) {
                char path[48], column[64], of[16];
                snprintf(path, sizeof path, "columns.%d.id", c);
                if (!sj_text_at(field, path, column, sizeof column)) break;
                snprintf(path, sizeof path, "columns.%d.kind", c);
                sj_text_at(field, path, of, sizeof of);
                if (as != TABLE_TEXTS && strcmp(of, "number")) continue;
                snprintf(label, sizeof label, "%s, %s", name, column);
                snprintf(value, sizeof value, "=%s/%s", id, column);
                add(context, label, value);
                ++count;
            }
            free(field);
            continue;
        }
        free(field);
        if (!given_fits(target, kind)) continue;
        snprintf(value, sizeof value, "=%s", id);
        add(context, name, value);
        ++count;
    }
    for (int s = 0; s < project->screen_count; ++s) {
        if (s == project->screen_at) continue;
        const char *id, *name, *op;
        for (int i = 0; several_part(studio, project->screens[s].id, i, &id, &name, &op); ++i)
            for (int k = 0; gives_at(op, k); ++k) {
                const Gives *what = gives_at(op, k);
                if (!what->take || !given_fits(target, !strcmp(what->take, "value") ? "number" : what->take) || given_field(project, project->screens[s].id, id, what->event, what->take) >= 0) continue;
                snprintf(label, sizeof label, "%s: %s, %s", project->screens[s].name, name, what->given);
                snprintf(value, sizeof value, ">%d %d %d", s, i, k);
                add(context, label, value);
                ++count;
            }
    }
    return count;
}

bool given_take(Studio *studio, const char *value, Given *given)
{
    Project *project = &studio->project;
    given->column[0] = 0;
    if (value[0] == '=') {
        const size_t n = strcspn(value + 1, "/");
        snprintf(given->field, sizeof given->field, "%.*s", (int)n, value + 1);
        if (value[1 + n]) snprintf(given->column, sizeof given->column, "%s", value + 2 + n);
        return project_list_find(project->shared, given->field) >= 0;
    }
    int s, i, k;
    const char *id, *name, *op;
    if (value[0] != '>' || sscanf(value + 1, "%d %d %d", &s, &i, &k) != 3 || s < 0 || s >= project->screen_count || !several_part(studio, project->screens[s].id, i, &id, &name, &op)) return false;
    const Gives *what = gives_at(op, k);
    const int at = what ? given_share(studio, project->screens[s].id, id, name, what) : -1;
    if (at < 0) return false;
    char *made = project_list_at(project->shared, at);
    const bool ok = sj_text_at(made, "id", given->field, sizeof given->field);
    free(made);
    return ok;
}

/* ---- where a field is used ---- */

/* The parts that take a table by its name, and the connections that bring one. */
static int named(const char *text, const char *member, const char *id)
{
    char wanted[90];
    int count = 0;
    snprintf(wanted, sizeof wanted, "\"%s\"", member);
    for (const char *at = text; at && (at = strstr(at, wanted));) {
        at += strlen(wanted);
        const char *value = at + strspn(at, " \t\r\n");
        if (*value != ':') continue;
        value += 1 + strspn(value + 1, " \t\r\n");
        const size_t n = strlen(id);
        count += value[0] == '"' && !strncmp(value + 1, id, n) && value[1 + n] == '"';
    }
    return count;
}

static int found(const char *text, const char *path)
{
    int count = 0;
    for (const char *at = text; at && (at = strstr(at, path)); at += strlen(path)) ++count;
    return count;
}

int given_uses(Studio *studio, const char *field, char *where, size_t capacity)
{
    const Project *project = &studio->project;
    char shared[90], known[90];
    snprintf(shared, sizeof shared, "\"/shared/%s\"", field);
    snprintf(known, sizeof known, "\"/known/%s\"", field);
    int all = 0;
    size_t n = 0;
    where[0] = 0;
    for (int i = 0; i < (project->screen_count ? project->screen_count : 1); ++i) {
        const bool here = !project->screen_count || i == project->screen_at;
        char *body = here ? project_screen_body(project) : NULL;
        const char *text = here ? body : project->screens[i].body ? project->screens[i].body->text : NULL;
        const int count = text ? found(text, shared) + found(text, known) + named(text, "table", field) : 0;
        free(body);
        if (!count) continue;
        if (n < capacity) n += (size_t)snprintf(where + n, capacity - n, "%s%s", all ? ", " : "", project->screen_count ? project->screens[i].name : "this screen");
        all += count;
    }
    const int moves = project->moves ? found(project->moves, shared) + found(project->moves, known) : 0;
    const int others = project->shared ? found(project->shared, shared) + found(project->shared, known) : 0;
    if (moves && n < capacity) n += (size_t)snprintf(where + n, capacity - n, "%s%s", all ? ", " : "", "the moves");
    all += moves;
    if (others && n < capacity) n += (size_t)snprintf(where + n, capacity - n, "%s%s", all ? ", " : "", "another field");
    all += others;
    const int brings = named(project->connections, "to", field);
    if (brings && n < capacity) (void)snprintf(where + n, capacity - n, "%s%s", all ? ", " : "", "a connection");
    return all + brings;
}
