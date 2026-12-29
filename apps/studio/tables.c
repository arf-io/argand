/* Tables and long lists in the parts that show them (tables.h). */
#include "tables.h"

#include "lists.h"
#include "project.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const as_words[] = {"rows", "texts", "numbers", "points"};

static int column_of(const char *field, const char *column)
{
    char path[48], id[64];
    for (int c = 0; c < 32; ++c) {
        snprintf(path, sizeof path, "columns.%d.id", c);
        if (!sj_text_at(field, path, id, sizeof id)) return -1;
        if (!strcmp(id, column)) return c;
    }
    return -1;
}

/* Whether the player takes it as a table: one, or a list of numbers. */
static char *field_named(const char *shared, const char *id)
{
    const int at = project_list_find(shared, id);
    char *field = at < 0 ? NULL : project_list_at(shared, at), kind[16];
    sj_text_at(field, "kind", kind, sizeof kind);
    if (field && list_word_in(kind, "table numbers")) return field;
    free(field);
    return NULL;
}

static TableAs shown_as(const char *field, int column, const char *as)
{
    for (int k = 0; k < 4; ++k) if (!strcmp(as, as_words[k])) return (TableAs)k;
    char kind[16], path[48];
    sj_text_at(field, "kind", kind, sizeof kind);
    if (!strcmp(kind, "numbers")) return TABLE_NUMBERS;
    if (column < 0) return TABLE_ROWS;
    snprintf(path, sizeof path, "columns.%d.kind", column);
    sj_text_at(field, path, kind, sizeof kind);
    return !strcmp(kind, "number") ? TABLE_NUMBERS : TABLE_TEXTS;
}

static void cell_put(SjBuffer *out, const ArgandJson *j, uint32_t at)
{
    const ArgandJsonToken *t = argand_json_token(j, at);
    const ArgandByteView text = argand_json_span(j, at);
    if (t->type == ARGAND_JSON_NUMBER) sj_puts(out, "\"");
    if (t->type == ARGAND_JSON_TRUE || t->type == ARGAND_JSON_FALSE) sj_puts(out, t->type == ARGAND_JSON_TRUE ? "\"yes\"" : "\"no\"");
    else sj_put(out, text.data, text.count);
    if (t->type == ARGAND_JSON_NUMBER) sj_puts(out, "\"");
}

char *tables_shown(const char *value, int column, TableAs as)
{
    ArgandJson *j = value ? list_parsed(value) : NULL;
    if (!j) return NULL;
    SjBuffer out = {0};
    int n = 0;
    sj_puts(&out, "[");
    for (uint32_t row = argand_json_first(j, 0); row != ARGAND_JSON_NONE; row = argand_json_after(j, 0, row), ++n) {
        uint32_t cell = row;
        if (n) sj_puts(&out, ",");
        if (argand_json_token(j, row)->type == ARGAND_JSON_ARRAY) {
            cell = argand_json_first(j, row);
            for (int c = 0; c < column && cell != ARGAND_JSON_NONE; ++c) cell = argand_json_after(j, row, cell);
        }
        if (cell == ARGAND_JSON_NONE) { sj_puts(&out, as == TABLE_TEXTS ? "\"\"" : as == TABLE_ROWS ? "{\"cells\":[]}" : "0"); continue; }
        switch (as) {
        case TABLE_POINTS: sj_printf(&out, "{\"x\":%d,\"y\":", n); list_member_put(&out, j, cell); sj_puts(&out, "}"); break;
        case TABLE_NUMBERS: list_member_put(&out, j, cell); break;
        case TABLE_TEXTS: cell_put(&out, j, cell); break;
        case TABLE_ROWS:
            sj_puts(&out, "{\"cells\":[");
            for (uint32_t at = cell; at != ARGAND_JSON_NONE; at = argand_json_after(j, row, at)) { if (at != cell) sj_puts(&out, ","); cell_put(&out, j, at); }
            sj_puts(&out, "]}");
            break;
        }
    }
    argand_json_destroy(j);
    sj_puts(&out, "]");
    return sj_take(&out);
}

char *tables_entry_shown(const char *entry, const char *shared, const char *value)
{
    char id[64], column[64], as[12];
    sj_text_at(entry, "table", id, sizeof id);
    sj_text_at(entry, "column", column, sizeof column);
    sj_text_at(entry, "as", as, sizeof as);
    char *field = field_named(shared, id);
    if (!field) return NULL;
    const int at = column[0] ? column_of(field, column) : -1;
    char *shown = tables_shown(value, at < 0 ? 0 : at, shown_as(field, at, as));
    free(field);
    return shown;
}

/* An option that says {"table": ...} of a field that is there. */
static bool entry_of(const ArgandJson *j, uint32_t at, const char *shared)
{
    char id[64];
    if (argand_json_token(j, at)->type != ARGAND_JSON_OBJECT || !list_text(j, at, "table", id, sizeof id)) return false;
    char why[8];
    if (!list_members_ok(j, at, "table column as", "", why, sizeof why)) return false;
    char *field = field_named(shared, id);
    free(field);
    return field != NULL;
}

char *tables_split(char *steps, const char *shared, char **tables)
{
    if (tables) *tables = NULL;
    /* Most projects have none: their steps stay the bytes that they are. */
    if (!steps || !shared || !strstr(steps, "\"table\":") || (!strstr(shared, "\"table\"") && !strstr(shared, "\"numbers\""))) return steps;
    ArgandJson *j = list_parsed(steps);
    if (!j) return steps;
    SjBuffer out = {0}, found = {0};
    int entries = 0, n = 0;
    sj_puts(&out, "[");
    for (uint32_t step = argand_json_first(j, 0); step != ARGAND_JSON_NONE; step = argand_json_after(j, 0, step)) {
        char part[128], op[48], name[64];
        if (n++) sj_puts(&out, ",");
        const bool takes = argand_json_token(j, step)->type == ARGAND_JSON_OBJECT && list_text(j, step, "id", part, sizeof part) && list_text(j, step, "op", op, sizeof op);
        bool any = false;
        for (uint32_t key = takes ? argand_json_first(j, step) : ARGAND_JSON_NONE; key != ARGAND_JSON_NONE && !any; key = argand_json_after(j, step, key)) any = entry_of(j, key + 1, shared);
        if (!any) { list_member_put(&out, j, step); continue; }
        int members = 0;
        sj_puts(&out, "{");
        for (uint32_t key = argand_json_first(j, step); key != ARGAND_JSON_NONE; key = argand_json_after(j, step, key)) {
            if (members++) sj_puts(&out, ",");
            list_member_put(&out, j, key);
            sj_puts(&out, ":");
            if (!entry_of(j, key + 1, shared) || argand_json_string(j, key, name, sizeof name, NULL) != ARGAND_RESULT_OK) { list_member_put(&out, j, key + 1); continue; }
            SjBuffer one = {0};
            sj_puts(&one, "{\"op\":"); sj_put_string(&one, op);
            sj_puts(&one, ",\"part\":"); sj_put_string(&one, part);
            sj_puts(&one, ",\"field\":"); sj_put_string(&one, name);
            sj_puts(&one, ",");
            const ArgandByteView rest = argand_json_span(j, key + 1);
            const char *open = memchr(rest.data, '{', rest.count);
            sj_put(&one, open + 1, rest.count - (size_t)(open + 1 - rest.data));
            char *entry = sj_take(&one), id[64];
            sj_text_at(entry, "table", id, sizeof id);
            char *field = field_named(shared, id), *first = sj_get(field, "first"), *shown = tables_entry_shown(entry, shared, first ? first : "[]");
            sj_puts(&out, shown ? shown : "[]");
            if (entry) { sj_puts(&found, entries++ ? "," : "["); sj_puts(&found, entry); }
            free(entry); free(field); free(first); free(shown);
        }
        sj_puts(&out, "}");
    }
    sj_puts(&out, "]");
    argand_json_destroy(j);
    char *text = sj_take(&out);
    if (entries) sj_puts(&found, "]");
    char *list = sj_take(&found);
    if (!text) { free(list); return steps; }
    free(steps);
    if (tables && entries) *tables = list;
    else free(list);
    return text;
}
