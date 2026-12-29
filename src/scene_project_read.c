/* Reading the document of a project (argand.screens.v1): it is checked whole, and what it does not know is refused by name. */
#include "scene_project_internal.h"

#include "json_internal.h"

#include <stdio.h>
#include <string.h>

typedef struct Reader { ArgandSceneProject *p; const ArgandJson *j; } Reader;

static ArgandResult no(const Reader *q, const char *where, const char *why) { return scene_project_fail(q->p, ARGAND_RESULT_INVALID_ARGUMENT, where, why); }
static ArgandResult no_memory(const Reader *q) { return scene_project_fail(q->p, ARGAND_RESULT_ALLOCATION_FAILED, "$", "There is no memory for it"); }
static uint32_t field(const Reader *q, uint32_t object, const char *name) { return argand_json_field(q->j, object, name); }
static const ArgandJsonToken *token(const Reader *q, uint32_t at) { return at == ARGAND_JSON_NONE ? NULL : argand_json_token(q->j, at); }
static bool is(const Reader *q, uint32_t at, ArgandJsonType type) { const ArgandJsonToken *t = token(q, at); return t && t->type == type; }
static uint32_t count(const Reader *q, uint32_t at) { const ArgandJsonToken *t = token(q, at); return t ? t->count : 0; }

/* An object with no members but these, which are given as "one two three". */
static ArgandResult object(const Reader *q, uint32_t at, const char *where, const char *members)
{
    if (!is(q, at, ARGAND_JSON_OBJECT)) return no(q, where, "An object is required");
    for (uint32_t key = argand_json_first(q->j, at); key != ARGAND_JSON_NONE; key = argand_json_after(q->j, at, key)) {
        bool known = false;
        for (const char *p = members; *p && !known;) {
            const size_t n = strcspn(p, " ");
            char name[32];
            snprintf(name, sizeof name, "%.*s", (int)n, p);
            known = argand_json_string_equal(q->j, key, name);
            p += n + (p[n] == ' ');
        }
        if (known) continue;
        char name[64], why[160];
        if (argand_json_string(q->j, key, name, sizeof name, NULL)) snprintf(name, sizeof name, "one of them");
        snprintf(why, sizeof why, "It has no member %s; it has %s", name, members);
        return no(q, where, why);
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult list(const Reader *q, uint32_t at, const char *where, size_t most)
{
    if (at == ARGAND_JSON_NONE) return ARGAND_RESULT_OK;
    if (!is(q, at, ARGAND_JSON_ARRAY)) return no(q, where, "A list is required");
    if (count(q, at) <= most) return ARGAND_RESULT_OK;
    char why[64];
    snprintf(why, sizeof why, "At most %zu of them", most);
    return no(q, where, why);
}

static ArgandResult read_id(const Reader *q, uint32_t at, const char *where, char out[PROJECT_ID])
{
    bool good = is(q, at, ARGAND_JSON_STRING) && !argand_json_string(q->j, at, out, PROJECT_ID, NULL) && out[0];
    for (const char *c = out; good && *c; c++)
        good = (*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9') || *c == '_' || *c == '-' || *c == '.';
    if (!good) return no(q, where, "An id is required: letters, digits, _ - and ., at most 63 of them");
    return !strcmp(out, "any") || !strcmp(out, "back") ? no(q, where, "\"any\" and \"back\" are words of the moves, not ids") : ARGAND_RESULT_OK;
}

/* Which of these words it is, or the first when it is not there. */
static ArgandResult word(const Reader *q, uint32_t at, const char *where, const char *const *words, size_t n, int *out)
{
    *out = 0;
    if (at == ARGAND_JSON_NONE) return ARGAND_RESULT_OK;
    for (size_t i = 0; i < n; i++) if (argand_json_string_equal(q->j, at, words[i])) { *out = (int)i; return ARGAND_RESULT_OK; }
    char why[160] = "One of these is required:";
    for (size_t i = 0; i < n; i++) { strncat(why, " ", sizeof why - strlen(why) - 1); strncat(why, words[i], sizeof why - strlen(why) - 1); }
    return no(q, where, why);
}

static ArgandResult number(const Reader *q, uint32_t at, const char *where, double low, double high, bool whole, double *out)
{
    const ArgandJsonToken *t = token(q, at);
    if (!t) return ARGAND_RESULT_OK;
    if (t->type != ARGAND_JSON_NUMBER || t->number < low || t->number > high || (whole && t->number != (double)(int64_t)t->number)) {
        char why[96];
        snprintf(why, sizeof why, "A %s from %lld to %lld is required", whole ? "whole number" : "number", (long long)low, (long long)high);
        return no(q, where, why);
    }
    *out = t->number;
    return ARGAND_RESULT_OK;
}

/* ---- the shared fields ---- */

static const char *const kinds[] = {"number", "text", "yes-no", "one-of", "numbers", "table"};

static ArgandResult read_choices(const Reader *q, uint32_t at, const char *where, Field *f)
{
    ArgandSceneProject *p = q->p;
    char path[128], text[PROJECT_TEXT + 1];
    snprintf(path, sizeof path, "%s.choices", where);
    if (f->kind != FIELD_ONE_OF) return at == ARGAND_JSON_NONE ? ARGAND_RESULT_OK : no(q, path, "Only a one-of has choices");
    ArgandResult r = list(q, at, path, PROJECT_CHOICES);
    if (r) return r;
    if (!count(q, at)) return no(q, path, "A one-of needs at least one choice");
    if (!(f->choices = argand_heap_zalloc(&p->allocator, count(q, at) * sizeof *f->choices))) return no_memory(q);
    for (uint32_t i = argand_json_first(q->j, at); i != ARGAND_JSON_NONE; i = argand_json_after(q->j, at, i)) {
        size_t n;
        if (!is(q, i, ARGAND_JSON_STRING) || argand_json_string(q->j, i, text, sizeof text, &n)) return no(q, path, "A choice is a text");
        for (const char *c = text; *c; c++) if ((unsigned char)*c < 32 || *c == 127) return no(q, path, "A choice has no control characters");
        for (size_t k = 0; k < f->choice_count; k++) if (!strcmp(f->choices[k], text)) return no(q, path, "Two choices are the same");
        if (!(f->choices[f->choice_count] = argand_heap_strndup(&p->allocator, text, n))) return no_memory(q);
        f->choice_count++;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult read_columns(const Reader *q, uint32_t at, const char *where, Field *f)
{
    ArgandSceneProject *p = q->p;
    char path[160], id[PROJECT_ID];
    snprintf(path, sizeof path, "%s.columns", where);
    if (f->kind != FIELD_TABLE) return at == ARGAND_JSON_NONE ? ARGAND_RESULT_OK : no(q, path, "Only a table has columns");
    ArgandResult r = list(q, at, path, PROJECT_COLUMNS);
    if (r) return r;
    const size_t n = count(q, at);
    if (!n) return no(q, path, "A table needs at least one column");
    f->columns = argand_heap_zalloc(&p->allocator, n * sizeof *f->columns);
    f->column_kinds = argand_heap_zalloc(&p->allocator, n * sizeof *f->column_kinds);
    if (!f->columns || !f->column_kinds) return no_memory(q);
    for (uint32_t i = argand_json_first(q->j, at); i != ARGAND_JSON_NONE; i = argand_json_after(q->j, at, i)) {
        int kind;
        snprintf(path, sizeof path, "%s.columns[%zu]", where, f->column_count);
        if ((r = object(q, i, path, "id kind")) || (r = read_id(q, field(q, i, "id"), path, id)) ||
            (r = word(q, field(q, i, "kind"), path, (const char *const[]){"text", "number", "yes-no"}, 3, &kind))) return r;
        for (size_t k = 0; k < f->column_count; k++) if (!strcmp(f->columns[k], id)) return no(q, path, "Two columns have this id");
        if (!(f->columns[f->column_count] = argand_heap_strndup(&p->allocator, id, strlen(id)))) return no_memory(q);
        f->column_kinds[f->column_count++] = kind == 0 ? FIELD_TEXT : kind == 1 ? FIELD_NUMBER : FIELD_YES_NO;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult read_first(const Reader *q, uint32_t at, const char *where, Field *f)
{
    char path[128];
    const char *why;
    snprintf(path, sizeof path, "%s.first", where);
    if (at != ARGAND_JSON_NONE) {
        if (f->by == BY_WORKED_OUT) return no(q, path, "What is worked out has no first value of its own");
        const ArgandResult r = scene_project_value(q->p, f, q->j, at, false, &f->text, &why);
        return r ? scene_project_fail(q->p, r == ARGAND_RESULT_OUT_OF_RANGE ? ARGAND_RESULT_INVALID_ARGUMENT : r, path, why) : ARGAND_RESULT_OK;
    }
    argand_json_writer_reset(q->p->out);
    ArgandJsonWriter *w = q->p->out;
    switch (f->kind) {
    case FIELD_NUMBER: scene_project_put_number(w, f->low > 0 ? f->low : f->high < 0 ? f->high : 0); break;
    case FIELD_TEXT: argand_json_write_text(w, ""); break;
    case FIELD_YES_NO: argand_json_write_bool(w, false); break;
    case FIELD_ONE_OF: argand_json_write_text(w, f->choices[0]); break;
    case FIELD_NUMBERS: case FIELD_TABLE: argand_json_write_begin(w, '['); argand_json_write_end(w); break;
    }
    f->text = argand_json_writer_status(w) ? NULL : scene_project_copy(q->p, argand_json_writer_view(w));
    return f->text ? ARGAND_RESULT_OK : no_memory(q);
}

static ArgandResult read_field(const Reader *q, uint32_t at, const char *where)
{
    ArgandSceneProject *p = q->p;
    Field *f = &p->fields[p->field_count];
    char path[128], id[PROJECT_ID];
    int kind, by;
    ArgandResult r = object(q, at, where, "id kind by first low high beyond longest decimals unit choices columns is");
    if (!r) { snprintf(path, sizeof path, "%s.id", where); r = read_id(q, field(q, at, "id"), path, id); }
    if (r) return r;
    if (scene_project_find_field(p, id) >= 0) return no(q, path, "Two fields have this id");
    p->field_count++;
    snprintf(f->id, sizeof f->id, "%s", id);
    f->turn = ++p->turn;
    f->known_turn = ++p->turn;
    f->next_known = -1;
    snprintf(path, sizeof path, "%s.kind", where);
    if (field(q, at, "kind") == ARGAND_JSON_NONE) return no(q, path, "What it is has to be said");
    if ((r = word(q, field(q, at, "kind"), path, kinds, 6, &kind))) return r;
    f->kind = (FieldKind)kind;
    snprintf(path, sizeof path, "%s.by", where);
    if (field(q, at, "by") == ARGAND_JSON_NONE) return no(q, path, "Who sets it has to be said");
    if ((r = word(q, field(q, at, "by"), path, (const char *const[]){"connection", "screens", "program", "worked-out"}, 4, &by))) return r;
    f->by = (FieldBy)by;

    const bool numbers = f->kind == FIELD_NUMBER || f->kind == FIELD_NUMBERS;
    f->low = -ARGAND_DATA_NUMBER_LIMIT;
    f->high = ARGAND_DATA_NUMBER_LIMIT;
    if (!numbers && (field(q, at, "low") != ARGAND_JSON_NONE || field(q, at, "high") != ARGAND_JSON_NONE)) return no(q, where, "Only numbers have a lowest and a highest");
    snprintf(path, sizeof path, "%s.low", where);
    if ((r = number(q, field(q, at, "low"), path, -ARGAND_DATA_NUMBER_LIMIT, ARGAND_DATA_NUMBER_LIMIT, false, &f->low))) return r;
    snprintf(path, sizeof path, "%s.high", where);
    if ((r = number(q, field(q, at, "high"), path, -ARGAND_DATA_NUMBER_LIMIT, ARGAND_DATA_NUMBER_LIMIT, false, &f->high))) return r;
    if (f->low > f->high) return no(q, path, "The highest is below the lowest");

    /* A server does not know the limits: what it sends is shown as it is, or brought to them. */
    int limited = 0;
    snprintf(path, sizeof path, "%s.beyond", where);
    if (field(q, at, "beyond") != ARGAND_JSON_NONE && (!numbers || f->by != BY_CONNECTION)) return no(q, path, "Only a number that a connection sets can be beyond its limits");
    if ((r = word(q, field(q, at, "beyond"), path, (const char *const[]){"show", "limit"}, 2, &limited))) return r;
    f->beyond = f->by == BY_CONNECTION && !limited;

    const int usual = f->kind == FIELD_TEXT ? PROJECT_TEXT : f->kind == FIELD_NUMBERS ? PROJECT_VALUE_NUMBERS : PROJECT_ROWS;
    const int most = f->kind == FIELD_NUMBERS ? PROJECT_NUMBERS : usual;
    double longest = usual, other = 0;
    snprintf(path, sizeof path, "%s.longest", where);
    if (field(q, at, "longest") != ARGAND_JSON_NONE && f->kind != FIELD_TEXT && f->kind != FIELD_NUMBERS && f->kind != FIELD_TABLE)
        return no(q, path, "Only a text, a list of numbers and a table have a length");
    if ((r = number(q, field(q, at, "longest"), path, 1, most, true, &longest))) return r;
    f->longest = (uint32_t)longest;
    f->big = f->kind == FIELD_TABLE || (f->kind == FIELD_NUMBERS && f->longest > PROJECT_VALUE_NUMBERS);
    if (f->big && (f->by == BY_SCREENS || f->by == BY_WORKED_OUT)) return no(q, where, "A table or a long list comes from a connection or the program");
    snprintf(path, sizeof path, "%s.decimals", where);
    if ((r = number(q, field(q, at, "decimals"), path, 0, 9, true, &other))) return r;
    f->decimals = field(q, at, "decimals") == ARGAND_JSON_NONE ? -1 : (int)other;
    snprintf(path, sizeof path, "%s.unit", where);
    if (field(q, at, "unit") != ARGAND_JSON_NONE && !is(q, field(q, at, "unit"), ARGAND_JSON_STRING)) return no(q, path, "A unit is a text");
    if ((r = read_choices(q, field(q, at, "choices"), where, f)) || (r = read_columns(q, field(q, at, "columns"), where, f)) ||
        (r = read_first(q, field(q, at, "first"), where, f))) return r;
    if (!(f->first = scene_project_copy(p, (ArgandByteView){f->text, strlen(f->text)}))) return no_memory(q);

    snprintf(path, sizeof path, "%s.is", where);
    if ((f->by == BY_WORKED_OUT) != (field(q, at, "is") != ARGAND_JSON_NONE)) return no(q, path, "What is worked out says from what, and nothing else does");
    return f->by != BY_WORKED_OUT || (f->is_text = scene_project_copy(p, argand_json_span(q->j, field(q, at, "is")))) ? ARGAND_RESULT_OK : no_memory(q);
}

/* ---- the connections ---- */

static ArgandResult read_pointer(const Reader *q, uint32_t at, const char *where, char **out)
{
    char text[256];
    size_t n;
    if (!is(q, at, ARGAND_JSON_STRING) || argand_json_string(q->j, at, text, sizeof text, &n) || (text[0] && text[0] != '/'))
        return no(q, where, "The place in the answer is required, such as /current/wind, or \"\" for all of it");
    for (const char *c = text; *c; c++) if (*c == '~' && c[1] != '0' && c[1] != '1') return no(q, where, "~ is written ~0, and / in a name ~1");
    return (*out = argand_heap_strndup(&q->p->allocator, text, n)) ? ARGAND_RESULT_OK : no_memory(q);
}

static ArgandResult read_take(const Reader *q, uint32_t at, const char *where, Source *s)
{
    ArgandSceneProject *p = q->p;
    Take *t = &s->takes[s->take_count++];
    char path[160], id[PROJECT_ID] = "";
    ArgandResult r = object(q, at, where, "from to each");
    t->to = PROJECT_NONE;
    snprintf(path, sizeof path, "%s.from", where);
    if (r || (r = read_pointer(q, field(q, at, "from"), path, &t->from))) return r;
    snprintf(path, sizeof path, "%s.to", where);
    if (!is(q, field(q, at, "to"), ARGAND_JSON_STRING) || argand_json_string(q->j, field(q, at, "to"), id, sizeof id, NULL) ||
        (t->to = scene_project_find_field(p, id)) < 0) return no(q, path, "No shared field has this id");
    const Field *f = &p->fields[t->to];
    if (f->by != BY_CONNECTION) return no(q, path, "The field is not set by a connection");
    for (size_t i = 0; i < p->source_count; i++)
        for (size_t k = 0; k < p->sources[i].take_count; k++)
            if (&p->sources[i].takes[k] != t && p->sources[i].takes[k].to == t->to) return no(q, path, "The field is taken in two places");
    const uint32_t each = field(q, at, "each");
    snprintf(path, sizeof path, "%s.each", where);
    if (each == ARGAND_JSON_NONE) return ARGAND_RESULT_OK;
    if ((r = list(q, each, path, PROJECT_COLUMNS))) return r;
    if (count(q, each) != (f->kind == FIELD_TABLE ? f->column_count : f->kind == FIELD_NUMBERS ? 1 : 0)) return no(q, path, "It has a place for each column of a table, or one for a list of numbers");
    if (!count(q, each)) return ARGAND_RESULT_OK;
    if (!(t->each = argand_heap_zalloc(&p->allocator, count(q, each) * sizeof *t->each))) return no_memory(q);
    for (uint32_t i = argand_json_first(q->j, each); i != ARGAND_JSON_NONE && !r; i = argand_json_after(q->j, each, i)) r = read_pointer(q, i, path, &t->each[t->each_count++]);
    return r;
}

static ArgandResult read_source(const Reader *q, uint32_t at, const char *where)
{
    ArgandSceneProject *p = q->p;
    Source *s = &p->sources[p->source_count];
    char path[128], id[PROJECT_ID];
    int reads;
    double every = 0;
    ArgandResult r = object(q, at, where, "id reads header everyMs webhook take");
    if (!r) { snprintf(path, sizeof path, "%s.id", where); r = read_id(q, field(q, at, "id"), path, id); }
    if (r) return r;
    if (scene_project_find_source(p, id) >= 0) return no(q, path, "Two connections have this id");
    p->source_count++;
    snprintf(s->id, sizeof s->id, "%s", id);
    snprintf(path, sizeof path, "%s.reads", where);
    if ((r = word(q, field(q, at, "reads"), path, (const char *const[]){"json", "lines", "text", "csv"}, 4, &reads))) return r;
    s->reads = (SourceReads)reads;
    const uint32_t header = field(q, at, "header");
    snprintf(path, sizeof path, "%s.header", where);
    if (header != ARGAND_JSON_NONE && (s->reads != READS_CSV || !(is(q, header, ARGAND_JSON_TRUE) || is(q, header, ARGAND_JSON_FALSE)))) return no(q, path, "Whether the first row of a csv names the columns: true or false");
    s->header = is(q, header, ARGAND_JSON_TRUE);
    const uint32_t webhook = field(q, at, "webhook");
    snprintf(path, sizeof path, "%s.webhook", where);
    if (webhook != ARGAND_JSON_NONE && !is(q, webhook, ARGAND_JSON_TRUE) && !is(q, webhook, ARGAND_JSON_FALSE)) return no(q, path, "Whether others call this one: true or false");
    s->webhook = is(q, webhook, ARGAND_JSON_TRUE);
    snprintf(path, sizeof path, "%s.everyMs", where);
    if ((r = number(q, field(q, at, "everyMs"), path, 1, 86400000, true, &every))) return r;
    s->every = (uint64_t)every * 1000;
    const uint32_t takes = field(q, at, "take");
    snprintf(path, sizeof path, "%s.take", where);
    if ((r = list(q, takes, path, PROJECT_TAKES))) return r;
    if (count(q, takes) && !(s->takes = argand_heap_zalloc(&p->allocator, count(q, takes) * sizeof *s->takes))) return no_memory(q);
    for (uint32_t i = argand_json_first(q->j, takes); takes != ARGAND_JSON_NONE && i != ARGAND_JSON_NONE && !r; i = argand_json_after(q->j, takes, i)) {
        snprintf(path, sizeof path, "%s.take[%zu]", where, s->take_count);
        r = read_take(q, i, path, s);
    }
    if (!r) r = scene_project_source_say(p, s, SOURCE_WAITING, "nothing has come yet");
    if (!r && (!(s->said[1] = scene_project_copy(p, (ArgandByteView){"0", 1})))) r = no_memory(q);
    s->turns[1] = ++p->turn;
    return r;
}

/* ---- mock data ---- */

/* What every field that a connection sets has where the document says nothing of it, and one that is named with it. */
static void cover(const Reader *q, Field *f)
{
    f->mock = (Mock){.covers = true, .moves = MOVES_WANDERS, .wild = 0.3, .low = f->low, .high = f->high, .every = q->p->mock_every, .step = -1, .known = -1};
    if (f->kind == FIELD_TEXT && strcmp(f->first, "\"\"")) f->mock.moves = MOVES_STEADY;
}

static ArgandResult read_mocked(const Reader *q, uint32_t key, uint32_t at, char *where, size_t room)
{
    ArgandSceneProject *p = q->p;
    char id[PROJECT_ID] = "", path[160];
    (void)argand_json_string(q->j, key, id, sizeof id, NULL);
    snprintf(where, room, "$.mock.fields.%s", id);
    const int of = scene_project_find_field(p, id);
    if (of < 0) return no(q, where, "No shared field has this id");
    Field *f = &p->fields[of];
    if (f->by != BY_CONNECTION && f->by != BY_PROGRAM) return no(q, where, "Mock data stands in for a connection or the program, not for the screens or what is worked out");
    ArgandResult r = object(q, at, where, "how wild everyUs low high");
    if (r) return r;
    cover(q, f);
    int moves;
    double every = 0;
    snprintf(path, sizeof path, "%s.how", where);
    if ((r = word(q, field(q, at, "how"), path, (const char *const[]){"steady", "wanders", "waves", "steps", "recorded", "like-recorded"}, 6, &moves))) return r;
    if (field(q, at, "how") != ARGAND_JSON_NONE) f->mock.moves = (MockMoves)moves;
    snprintf(path, sizeof path, "%s.wild", where);
    if ((r = number(q, field(q, at, "wild"), path, 0, 1, false, &f->mock.wild))) return r;
    snprintf(path, sizeof path, "%s.everyUs", where);
    if ((r = number(q, field(q, at, "everyUs"), path, 10000, 86400e6, true, &every))) return r;
    if (every > 0) f->mock.every = (uint64_t)every;
    const bool numbers = f->kind == FIELD_NUMBER || f->kind == FIELD_NUMBERS;
    if (!numbers && (field(q, at, "low") != ARGAND_JSON_NONE || field(q, at, "high") != ARGAND_JSON_NONE)) return no(q, where, "Only numbers have a lowest and a highest");
    snprintf(path, sizeof path, "%s.low", where);
    if ((r = number(q, field(q, at, "low"), path, f->low, f->high, false, &f->mock.low))) return r;
    snprintf(path, sizeof path, "%s.high", where);
    if ((r = number(q, field(q, at, "high"), path, f->mock.low, f->high, false, &f->mock.high))) return r;
    return f->mock.low > f->mock.high ? no(q, path, "The highest is below the lowest") : ARGAND_RESULT_OK;
}

/* One time of a recording, and what each field had from then on. */
static ArgandResult read_taken(const Reader *q, uint32_t at, const char *where, uint64_t length, uint32_t most, double *last)
{
    ArgandSceneProject *p = q->p;
    const uint32_t when = is(q, at, ARGAND_JSON_ARRAY) && count(q, at) == 2 ? argand_json_first(q->j, at) : ARGAND_JSON_NONE;
    const uint32_t values = when == ARGAND_JSON_NONE ? when : argand_json_after(q->j, at, when);
    if (!is(q, values, ARGAND_JSON_OBJECT)) return no(q, where, "A time and the values it had are required, such as [1000000, {\"wind\": 12}]");
    double time = 0;
    ArgandResult r = number(q, when, where, 0, (double)(length - 1), true, &time);
    if (r) return r;
    if (time <= *last) return no(q, where, "It is not after the one before");
    *last = time;
    for (uint32_t key = argand_json_first(q->j, values); key != ARGAND_JSON_NONE; key = argand_json_after(q->j, values, key)) {
        char id[PROJECT_ID] = "";
        const char *why;
        (void)argand_json_string(q->j, key, id, sizeof id, NULL);
        const int of = scene_project_find_field(p, id);
        Field *f = of < 0 ? NULL : &p->fields[of];
        if (!f || !f->mock.covers) return no(q, where, f ? "It holds a field that no connection sets" : "It holds a field that is not there");
        if (f->mock.take_count == most || (f->mock.length && f->mock.length != length)) return no(q, where, "It holds a field of another recording");
        if (!f->mock.takes && !(f->mock.takes = argand_heap_zalloc(&p->allocator, most * sizeof *f->mock.takes))) return no_memory(q);
        MockTake *take = &f->mock.takes[f->mock.take_count];
        if ((r = scene_project_value(p, f, q->j, key + 1, true, &take->text, &why))) return scene_project_fail(p, r, where, why);
        take->at = (ArgandTimeUs)time;
        f->mock.take_count++;
        f->mock.length = length;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult read_recording(const Reader *q, uint32_t at, const char *where)
{
    char path[160], id[PROJECT_ID];
    double length = 0, last = -1;
    ArgandResult r = object(q, at, where, "connection lengthUs takes");
    if (r) return r;
    if (argand_json_span(q->j, at).count > PROJECT_RECORDING) return no(q, where, "A recording has at most 256 KiB");
    snprintf(path, sizeof path, "%s.connection", where);
    if ((r = read_id(q, field(q, at, "connection"), path, id))) return r;
    if (scene_project_find_source(q->p, id) < 0) return no(q, path, "No connection has this id");
    const Source *s = &q->p->sources[scene_project_find_source(q->p, id)];
    for (size_t i = 0; i < s->take_count; i++) if (q->p->fields[s->takes[i].to].mock.take_count) return no(q, path, "Two recordings are of this connection");
    snprintf(path, sizeof path, "%s.lengthUs", where);
    if (!is(q, field(q, at, "lengthUs"), ARGAND_JSON_NUMBER)) return no(q, path, "How long it is has to be said");
    if ((r = number(q, field(q, at, "lengthUs"), path, 10000, 86400e6, true, &length))) return r;
    const uint32_t takes = field(q, at, "takes");
    snprintf(path, sizeof path, "%s.takes", where);
    if (!count(q, takes)) return no(q, path, "At least one time with its values is required");
    if ((r = list(q, takes, path, 65536))) return r;
    size_t n = 0;
    for (uint32_t i = argand_json_first(q->j, takes); i != ARGAND_JSON_NONE && !r; i = argand_json_after(q->j, takes, i)) {
        snprintf(path, sizeof path, "%s.takes[%zu]", where, n++);
        r = read_taken(q, i, path, (uint64_t)length, count(q, takes), &last);
    }
    return r;
}

/* New values like the recorded ones: between the lowest and the highest of them, and as often. */
static ArgandResult settle_mock(const Reader *q, Field *f, uint32_t entry)
{
    Mock *m = &f->mock;
    char where[128];
    if (m->moves < MOVES_RECORDED) return ARGAND_RESULT_OK;
    snprintf(where, sizeof where, "$.mock.fields.%s.how", f->id);
    if (!m->take_count) return no(q, where, "No recording holds this field");
    if (m->moves == MOVES_RECORDED) return ARGAND_RESULT_OK;
    if (field(q, entry, "everyUs") == ARGAND_JSON_NONE) m->every = m->length / m->take_count < 10000 ? 10000 : m->length / m->take_count;
    if (f->kind != FIELD_NUMBER) return ARGAND_RESULT_OK;
    double low = 0, high = 0;
    for (size_t i = 0; i < m->take_count; i++) {
        double v = 0;
        (void)argand_json_decimal((ArgandByteView){m->takes[i].text, strlen(m->takes[i].text)}, &v);
        if (!i || v < low) low = v;
        if (!i || v > high) high = v;
    }
    if (field(q, entry, "low") == ARGAND_JSON_NONE) m->low = low;
    if (field(q, entry, "high") == ARGAND_JSON_NONE) m->high = high;
    return m->low > m->high ? no(q, where, "The highest is below the lowest") : ARGAND_RESULT_OK;
}

static ArgandResult read_mock(const Reader *q, uint32_t at)
{
    ArgandSceneProject *p = q->p;
    int which = 0;
    double seed = 2030, every = 1000000;
    char where[128];
    ArgandResult r = at == ARGAND_JSON_NONE ? ARGAND_RESULT_OK : object(q, at, "$.mock", "on case seed everyUs fields recordings");
    const uint32_t none = ARGAND_JSON_NONE, on = at == none ? none : field(q, at, "on"), fields = at == none ? none : field(q, at, "fields"), recordings = at == none ? none : field(q, at, "recordings");
    if (!r && at != none) {
        if (on != none && !is(q, on, ARGAND_JSON_TRUE) && !is(q, on, ARGAND_JSON_FALSE)) r = no(q, "$.mock.on", "true or false is required");
        if (!r) r = word(q, field(q, at, "case"), "$.mock.case", scene_project_cases, CASE_COUNT, &which);
        if (!r) r = number(q, field(q, at, "seed"), "$.mock.seed", 1, 4294967295.0, true, &seed);
        if (!r) r = number(q, field(q, at, "everyUs"), "$.mock.everyUs", 10000, 86400e6, true, &every);
        if (!r && fields != none && !is(q, fields, ARGAND_JSON_OBJECT)) r = no(q, "$.mock.fields", "An object with the ids of fields is required");
        if (!r) r = list(q, recordings, "$.mock.recordings", PROJECT_SOURCES);
    }
    if (r) return r;
    p->mock_every = (uint64_t)every;
    p->mock_said_seed = p->mock_seed = (uint32_t)seed;
    p->mock_said_case = p->mock_case = (MockCase)which;
    p->mock_on = is(q, on, ARGAND_JSON_TRUE);
    for (size_t i = 0; i < p->field_count; i++) if (p->fields[i].by == BY_CONNECTION) cover(q, &p->fields[i]);
    if (fields != none) for (uint32_t key = argand_json_first(q->j, fields); key != none && !r; key = argand_json_after(q->j, fields, key)) r = read_mocked(q, key, key + 1, where, sizeof where);
    if (recordings != none) {
        size_t n = 0;
        for (uint32_t i = argand_json_first(q->j, recordings); i != none && !r; i = argand_json_after(q->j, recordings, i)) {
            snprintf(where, sizeof where, "$.mock.recordings[%zu]", n++);
            r = read_recording(q, i, where);
        }
    }
    for (size_t i = 0; i < p->field_count && !r; i++) if (p->fields[i].mock.covers) r = settle_mock(q, &p->fields[i], fields == none ? none : field(q, fields, p->fields[i].id));
    p->mock_on = p->mock_on && scene_project_mock_covers(p);
    scene_project_mock_anew(p);
    return r;
}

/* ---- the screens ---- */

/* What a text that stands in the commands says of the shared data, if it does. */
bool scene_project_use_of(const ArgandSceneProject *p, const char *path, Use *u)
{
    static const struct { const char *start; UseWhat what; } values[] = {{"/shared/", USE_VALUE}, {"/known/", USE_KNOWN}};
    for (int i = 0; i < 2; i++) {
        const size_t n = strlen(values[i].start);
        if (strncmp(path, values[i].start, n)) continue;
        u->what = values[i].what;
        return (u->of = scene_project_find_field(p, path + n)) >= 0;
    }
    if (strncmp(path, "/source/", 8)) return false;
    static const char *const parts[] = {"state", "age", "why"};
    const char *slash = strchr(path + 8, '/');
    char id[PROJECT_ID];
    if (!slash || (size_t)(slash - path - 8) >= sizeof id) return false;
    snprintf(id, sizeof id, "%.*s", (int)(slash - path - 8), path + 8);
    if ((u->of = scene_project_find_source(p, id)) < 0) return false;
    for (int i = 0; i < 3; i++) if (!strcmp(slash + 1, parts[i])) { u->what = (UseWhat)(USE_STATE + i); return true; }
    return false;
}

static ArgandResult find_uses(const Reader *q, uint32_t commands, const char *where, Screen *screen)
{
    ArgandSceneProject *p = q->p;
    size_t room = 0;
    const uint32_t end = argand_json_token(q->j, commands)->next;
    for (uint32_t i = commands; i < end; i++) {
        char path[PROJECT_PATH];
        Use u = {0};
        const ArgandByteView span = is(q, i, ARGAND_JSON_STRING) ? argand_json_span(q->j, i) : (ArgandByteView){0};
        /* A slash may be written with a backslash before it. */
        if (span.count < 9 || (span.data[1] != '/' && span.data[1] != '\\') || argand_json_string(q->j, i, path, sizeof path, NULL) || !scene_project_use_of(p, path, &u)) continue;
        bool had = false;
        for (size_t k = 0; k < screen->use_count && !had; k++) had = !strcmp(screen->uses[k].path, path);
        if (had) continue;
        if (u.what == USE_VALUE && p->fields[u.of].big) {
            char why[192];
            snprintf(why, sizeof why, "%s is a table or a long list, which no value of a screen can hold: name the part that shows it in tables", p->fields[u.of].id);
            return no(q, where, why);
        }
        if (screen->use_count == room) {
            room = room ? room * 2 : 16;
            Use *more = argand_heap_resize(&p->allocator, screen->uses, room * sizeof *more);
            if (!more) return no_memory(q);
            screen->uses = more;
        }
        snprintf(u.path, sizeof u.path, "%s", path);
        screen->uses[screen->use_count++] = u;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult read_shows(const Reader *q, uint32_t at, const char *where, Shows *show)
{
    ArgandSceneProject *p = q->p;
    char id[PROJECT_ID] = "", text[256], path[160];
    size_t n;
    ArgandResult r = object(q, at, where, "table part field column as");
    if (r) return r;
    snprintf(path, sizeof path, "%s.table", where);
    if (!is(q, field(q, at, "table"), ARGAND_JSON_STRING) || argand_json_string(q->j, field(q, at, "table"), id, sizeof id, NULL) || (show->field = scene_project_find_field(p, id)) < 0)
        return no(q, path, "No shared field has this id");
    const Field *f = &p->fields[show->field];
    if (f->kind != FIELD_TABLE && f->kind != FIELD_NUMBERS) return no(q, path, "It is no table and no list of numbers: a screen reads it at /shared/");
    for (int i = 0; i < 2; i++) {
        const char *name = i ? "field" : "part";
        snprintf(path, sizeof path, "%s.%s", where, name);
        if (!is(q, field(q, at, name), ARGAND_JSON_STRING) || argand_json_string(q->j, field(q, at, name), text, sizeof text, &n) || !n) return no(q, path, i ? "The field of the part that takes it is required" : "The part that shows it is required");
        if (i && (!strcmp(text, "op") || !strcmp(text, "id"))) return no(q, path, "That is no field that can take it");
        if (!(*(i ? &show->into : &show->part) = argand_heap_strndup(&p->allocator, text, n))) return no_memory(q);
    }
    const uint32_t column = field(q, at, "column"), as = field(q, at, "as");
    snprintf(path, sizeof path, "%s.column", where);
    if (column != ARGAND_JSON_NONE) {
        show->column = -1;
        for (size_t i = 0; i < f->column_count; i++) if (argand_json_string_equal(q->j, column, f->columns[i])) show->column = (int)i;
        if (show->column < 0) return no(q, path, "The table has no such column");
    }
    const bool list_of = f->kind == FIELD_NUMBERS || column != ARGAND_JSON_NONE;
    const bool numbers = f->kind == FIELD_NUMBERS || f->column_kinds[show->column] == FIELD_NUMBER;
    int shown = !list_of ? SHOWS_ROWS : numbers ? SHOWS_NUMBERS : SHOWS_TEXTS;
    snprintf(path, sizeof path, "%s.as", where);
    if (as != ARGAND_JSON_NONE && (r = word(q, as, path, (const char *const[]){"rows", "texts", "numbers", "points"}, 4, &shown))) return r;
    if (shown == SHOWS_ROWS ? list_of : !list_of) return no(q, path, "Rows are a whole table, and texts, numbers and points one column of it");
    if (shown >= SHOWS_NUMBERS && !numbers) return no(q, path, "The column has no numbers");
    show->as = (ShowsAs)shown;
    return ARGAND_RESULT_OK;
}

static ArgandResult read_screen(const Reader *q, uint32_t at, const char *where)
{
    ArgandSceneProject *p = q->p;
    Screen *screen = &p->screens[p->screen_count];
    char path[128], id[PROJECT_ID];
    int anew;
    ArgandResult r = object(q, at, where, "id commands live tables onReturn");
    if (!r) { snprintf(path, sizeof path, "%s.id", where); r = read_id(q, field(q, at, "id"), path, id); }
    if (r) return r;
    if (scene_project_find_screen(p, id) >= 0) return no(q, path, "Two screens have this id");
    p->screen_count++;
    snprintf(screen->id, sizeof screen->id, "%s", id);
    snprintf(path, sizeof path, "%s.onReturn", where);
    if ((r = word(q, field(q, at, "onReturn"), path, (const char *const[]){"as-left", "from-the-start"}, 2, &anew))) return r;
    screen->anew = anew;
    const uint32_t commands = field(q, at, "commands"), tables = field(q, at, "tables");
    snprintf(path, sizeof path, "%s.commands", where);
    if (!is(q, commands, ARGAND_JSON_ARRAY)) return no(q, path, "The commands of the screen are required, as a list");
    if (!(screen->commands = scene_project_copy(p, argand_json_span(q->j, commands)))) return no_memory(q);
    if ((r = find_uses(q, commands, path, screen))) return r;
    const uint32_t live = field(q, at, "live");
    snprintf(path, sizeof path, "%s.live", where);
    if (live != ARGAND_JSON_NONE && !is(q, live, ARGAND_JSON_ARRAY)) return no(q, path, "The live data of a screen is a list");
    if (count(q, live) && !(screen->live = scene_project_copy(p, argand_json_span(q->j, live)))) return no_memory(q);
    snprintf(path, sizeof path, "%s.tables", where);
    if ((r = list(q, tables, path, PROJECT_FIELDS))) return r;
    if (count(q, tables) && !(screen->shows = argand_heap_zalloc(&p->allocator, count(q, tables) * sizeof *screen->shows))) return no_memory(q);
    for (uint32_t i = argand_json_first(q->j, tables); tables != ARGAND_JSON_NONE && i != ARGAND_JSON_NONE && !r; i = argand_json_after(q->j, tables, i)) {
        snprintf(path, sizeof path, "%s.tables[%zu]", where, screen->show_count);
        r = read_shows(q, i, path, &screen->shows[screen->show_count++]);
    }
    return r;
}

/* ---- the moves ---- */

/* {"name": ...} with the settings of the transition; null or nothing is at once. */
static ArgandResult read_look(const Reader *q, uint32_t at, const char *where, ArgandMoveLook *look)
{
    ArgandSceneProject *p = q->p;
    memset(look, 0, sizeof *look);
    if (at == ARGAND_JSON_NONE || is(q, at, ARGAND_JSON_NULL)) return ARGAND_RESULT_OK;
    if (!is(q, at, ARGAND_JSON_OBJECT)) return no(q, where, "A transition is an object with its name, or null");
    if (!is(q, field(q, at, "name"), ARGAND_JSON_STRING)) return no(q, where, "The transition needs its name");
    ArgandJsonWriter *w = p->out;
    argand_json_writer_reset(w);
    argand_json_write_begin(w, '{');
    for (uint32_t key = argand_json_first(q->j, at); key != ARGAND_JSON_NONE; key = argand_json_after(q->j, at, key)) {
        char name[64];
        if (argand_json_string(q->j, key, name, sizeof name, NULL) || !strcmp(name, "transition")) return no(q, where, "It has no such member");
        argand_json_write_key(w, !strcmp(name, "name") ? "transition" : name);
        argand_json_write_raw(w, argand_json_span(q->j, field(q, at, name)));
    }
    argand_json_write_end(w);
    ArgandJson *j = NULL;
    ArgandResult r = argand_json_writer_status(w);
    if (!r) r = argand_json_parse(argand_allocator_arg(&p->allocator), argand_json_writer_view(w), NULL, &j, NULL);
    if (r) return r == ARGAND_RESULT_ALLOCATION_FAILED ? no_memory(q) : no(q, where, "It cannot be read");
    r = scene_look_check(p->store, j, 0, where);
    if (!r) scene_look_read(j, 0, look);
    argand_json_destroy(j);
    /* The scene has said where and why. */
    if (r) snprintf(p->error, sizeof p->error, "%s", p->store->error);
    return r;
}

static ArgandResult read_end(const Reader *q, uint32_t at, const char *where, const char *other, int means, int *out)
{
    char id[PROJECT_ID];
    if (is(q, at, ARGAND_JSON_STRING) && !argand_json_string(q->j, at, id, sizeof id, NULL)) {
        if (!strcmp(id, other)) return *out = means, ARGAND_RESULT_OK;
        if ((*out = scene_project_find_screen(q->p, id)) >= 0) return ARGAND_RESULT_OK;
    }
    char why[96];
    snprintf(why, sizeof why, "The id of a screen is required, or \"%s\"", other);
    return no(q, where, why);
}

static ArgandResult read_move(const Reader *q, uint32_t at, const char *where)
{
    ArgandSceneProject *p = q->p;
    Move *m = &p->moves[p->move_count];
    char path[128];
    int anew;
    ArgandResult r = object(q, at, where, "id from to transition back onReturn");
    if (r) return r;
    snprintf(path, sizeof path, "%s.id", where);
    if ((r = read_id(q, field(q, at, "id"), path, m->id))) return r;
    for (size_t i = 0; i < p->move_count; i++) if (!strcmp(p->moves[i].id, m->id)) return no(q, path, "Two moves have this id");
    if (scene_project_find_screen(p, m->id) >= 0) return no(q, path, "A screen has this id, and both can be asked for by it");
    snprintf(path, sizeof path, "%s.from", where);
    if ((r = read_end(q, field(q, at, "from"), path, "any", PROJECT_ANY, &m->from))) return r;
    snprintf(path, sizeof path, "%s.to", where);
    if ((r = read_end(q, field(q, at, "to"), path, "back", PROJECT_NONE, &m->to))) return r;
    snprintf(path, sizeof path, "%s.transition", where);
    if ((r = read_look(q, field(q, at, "transition"), path, &m->look))) return r;
    snprintf(path, sizeof path, "%s.onReturn", where);
    if ((r = word(q, field(q, at, "onReturn"), path, (const char *const[]){"as-left", "from-the-start"}, 2, &anew))) return r;
    m->anew = field(q, at, "onReturn") == ARGAND_JSON_NONE ? -1 : anew;
    const uint32_t back = field(q, at, "back");
    snprintf(path, sizeof path, "%s.back", where);
    m->back.reversed = true;
    if (back != ARGAND_JSON_NONE && !is(q, back, ARGAND_JSON_NULL)) {
        if (m->to == PROJECT_NONE) return no(q, path, "A move that goes back has no way back");
        if ((r = object(q, back, path, "transition"))) return r;
        const uint32_t look = field(q, back, "transition");
        snprintf(path, sizeof path, "%s.back.transition", where);
        if (!argand_json_string_equal(q->j, look, "reversed")) {
            if (look == ARGAND_JSON_NONE) return no(q, path, "\"reversed\", a transition or null is required");
            m->back.reversed = false;
            m->back.given = true;
            if ((r = read_look(q, look, path, &m->back.look))) return r;
        }
    }
    p->move_count++;
    return ARGAND_RESULT_OK;
}

/* ---- all of it ---- */

typedef ArgandResult (*ReadOne)(const Reader *q, uint32_t at, const char *where);
static ArgandResult read_all(const Reader *q, const char *name, size_t most, ReadOne one)
{
    const uint32_t at = field(q, 0, name);
    char where[64];
    snprintf(where, sizeof where, "$.%s", name);
    ArgandResult r = list(q, at, where, most);
    size_t n = 0;
    for (uint32_t i = argand_json_first(q->j, at); at != ARGAND_JSON_NONE && i != ARGAND_JSON_NONE && !r; i = argand_json_after(q->j, at, i)) {
        snprintf(where, sizeof where, "$.%s[%zu]", name, n++);
        r = one(q, i, where);
    }
    return r;
}

/* The shared data of a scene with no parts, and the rules for any screen. */
static ArgandResult read_rules(const Reader *q)
{
    ArgandSceneProject *p = q->p;
    const uint32_t rules = field(q, 0, "rules");
    ArgandResult r = scene_project_store_begin(p);
    if (!r) r = list(q, rules, "$.rules", PROJECT_RULES * 4);
    if (r) return r;
    if (count(q, rules) && (r = argand_scene_command(p->store, argand_json_span(q->j, rules)))) return scene_project_fail(p, r, "$.rules", p->store->error);
    if (p->store->model->element_count) return no(q, "$.rules", "The rules for any screen have no parts to show");
    return scene_project_store_start(p);
}

ArgandResult scene_project_read(ArgandSceneProject *p, ArgandByteView document)
{
    const ArgandJsonLimits given = p->options.document, limits = {
        .bytes = given.bytes ? given.bytes : 16u << 20, .tokens = given.tokens ? given.tokens : 1u << 21, .depth = given.depth ? given.depth : 64};
    ArgandJson *j = NULL;
    ArgandJsonError error = {0};
    ArgandResult r = argand_json_parse(argand_allocator_arg(&p->allocator), document, &limits, &j, &error);
    if (r) {
        char why[160];
        snprintf(why, sizeof why, "%s at byte %zu", error.message, error.offset);
        return scene_project_fail(p, r, "$", why);
    }
    const Reader reader = {p, j}, *q = &reader;
    double columns = 0, rows = 0;
    r = object(q, 0, "$", "schema size opens screens shared rules moves connections mock");
    if (!r && !argand_json_string_equal(j, field(q, 0, "schema"), "argand.screens.v1")) r = no(q, "$.schema", "argand.screens.v1 is required");
    const uint32_t size = field(q, 0, "size");
    if (!r) r = object(q, size, "$.size", "columns rows");
    if (!r) r = number(q, field(q, size, "columns"), "$.size.columns", 1, 1 << 20, true, &columns);
    if (!r) r = number(q, field(q, size, "rows"), "$.size.rows", 1, 1 << 20, true, &rows);
    if (!r && (columns * rows < 1 || columns * rows > 1 << 20)) r = no(q, "$.size", "From 1 to 1048576 cells are required");
    p->size = (ArgandCellSize){(uint32_t)columns, (uint32_t)rows};
    if (!r) r = scene_project_store_make(p);
    if (!r) r = read_all(q, "shared", PROJECT_FIELDS, read_field);
    if (!r) r = read_all(q, "connections", PROJECT_SOURCES, read_source);
    if (!r) r = read_mock(q, field(q, 0, "mock"));
    if (!r) r = read_all(q, "screens", PROJECT_SCREENS, read_screen);
    if (!r && !p->screen_count) r = no(q, "$.screens", "At least one screen is required");
    if (!r) r = read_all(q, "moves", PROJECT_MOVES, read_move);
    if (!r && field(q, 0, "opens") != ARGAND_JSON_NONE) {
        char id[PROJECT_ID];
        const uint32_t opens = field(q, 0, "opens");
        p->opens = is(q, opens, ARGAND_JSON_STRING) && !argand_json_string(j, opens, id, sizeof id, NULL) ? scene_project_find_screen(p, id) : -1;
        if (p->opens < 0) r = no(q, "$.opens", "No screen has this id");
    }
    if (!r) r = read_rules(q);
    argand_json_destroy(j);
    for (size_t i = 0; i < p->screen_count && !r; i++) r = scene_project_build(p, &p->screens[i]);
    return r;
}
