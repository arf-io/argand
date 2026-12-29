/* The shared fields of a project: what a value of one may be, how they go into the store and the screens and come back from
 * them, and what is worked out from others. */
#include "scene_project_internal.h"

#include "expression_internal.h"
#include "json_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const ArgandAllocator *arg(const ArgandSceneProject *p) { return argand_allocator_arg(&p->allocator); }

void scene_project_field_clear(ArgandSceneProject *p, Field *f)
{
    for (size_t i = 0; i < f->choice_count; i++) argand_heap_free(&p->allocator, f->choices[i]);
    for (size_t i = 0; i < f->column_count; i++) argand_heap_free(&p->allocator, f->columns[i]);
    argand_heap_free(&p->allocator, f->choices);
    argand_heap_free(&p->allocator, f->columns);
    argand_heap_free(&p->allocator, f->column_kinds);
    for (size_t i = 0; i < f->mock.take_count; i++) argand_heap_free(&p->allocator, f->mock.takes[i].text);
    argand_heap_free(&p->allocator, f->mock.takes);
    argand_heap_free(&p->allocator, f->mock.under);
    argand_heap_free(&p->allocator, f->first);
    argand_heap_free(&p->allocator, f->text);
    argand_heap_free(&p->allocator, f->next);
    argand_heap_free(&p->allocator, f->is_text);
    argand_expression_destroy(f->is);
    memset(f, 0, sizeof *f);
}

/* ---- one value ---- */

/* What a value is read into: why says what was wrong with it. */
typedef struct Reading {
    ArgandSceneProject *p;
    const Field *f;
    const ArgandJson *j;
    ArgandJsonWriter *w;
    bool fit;
    const char *why;
} Reading;

static ArgandResult not_it(Reading *q, const char *why) { q->why = why; return ARGAND_RESULT_INVALID_ARGUMENT; }
static ArgandResult too_much(Reading *q, const char *why) { q->why = why; return ARGAND_RESULT_OUT_OF_RANGE; }

void scene_project_put_number(ArgandJsonWriter *w, double value)
{
    char text[ARGAND_NUMBER_BYTES];
    size_t n = 0;
    if (!argand_json_number_short(value, text, &n)) argand_json_write_raw(w, (ArgandByteView){text, n});
    else argand_json_write_number(w, value);
}

/* A string without its quotes, when it has nothing written with a backslash. */
static ArgandByteView inside(const ArgandJson *j, uint32_t at)
{
    ArgandByteView span = argand_json_span(j, at);
    return span.count >= 2 && !memchr(span.data, '\\', span.count) ? (ArgandByteView){span.data + 1, span.count - 2} : (ArgandByteView){0};
}

static ArgandResult read_number(Reading *q, uint32_t at)
{
    const ArgandJsonToken *t = argand_json_token(q->j, at);
    double v = t->number;
    if (t->type == ARGAND_JSON_STRING && q->fit) {
        ArgandByteView text = inside(q->j, at);
        while (text.count && text.data[0] == ' ') { text.data++; text.count--; }
        while (text.count && text.data[text.count - 1] == ' ') text.count--;
        if (!text.count || argand_json_decimal(text, &v)) return not_it(q, "it is no number");
    } else if (t->type != ARGAND_JSON_NUMBER) return not_it(q, "it is no number");
    if (v < q->f->low || v > q->f->high) {
        if (!q->fit) return too_much(q, "the number is beyond the limits of the field");
        const double low = q->f->beyond ? -ARGAND_DATA_NUMBER_LIMIT : q->f->low, high = q->f->beyond ? ARGAND_DATA_NUMBER_LIMIT : q->f->high;
        v = v < low ? low : v > high ? high : v;
    }
    scene_project_put_number(q->w, v);
    return ARGAND_RESULT_OK;
}

static size_t utf8_put(uint32_t c, char out[4])
{
    if (c < 0x80) return out[0] = (char)c, 1;
    if (c < 0x800) return out[0] = (char)(0xc0 | c >> 6), out[1] = (char)(0x80 | (c & 63)), 2;
    if (c < 0x10000) return out[0] = (char)(0xe0 | c >> 12), out[1] = (char)(0x80 | (c >> 6 & 63)), out[2] = (char)(0x80 | (c & 63)), 3;
    return out[0] = (char)(0xf0 | c >> 18), out[1] = (char)(0x80 | (c >> 12 & 63)), out[2] = (char)(0x80 | (c >> 6 & 63)), out[3] = (char)(0x80 | (c & 63)), 4;
}

/* A control character is a space: nothing that was sent can speak to the terminal. The end of a line stays one. */
static ArgandResult read_text(Reading *q, uint32_t at, size_t longest)
{
    const ArgandJsonToken *t = argand_json_token(q->j, at);
    if (t->type != ARGAND_JSON_STRING) {
        if (!q->fit || t->type == ARGAND_JSON_OBJECT || t->type == ARGAND_JSON_ARRAY || t->type == ARGAND_JSON_NULL) return not_it(q, "it is no text");
        const ArgandByteView span = argand_json_span(q->j, at);
        if (span.count > longest) return too_much(q, "the text is too long");
        argand_json_write_string(q->w, span);
        return ARGAND_RESULT_OK;
    }
    size_t count = 0;
    const ArgandResult counted = argand_json_scalars(q->j, at, NULL, 0, &count);
    if (counted && counted != ARGAND_RESULT_INSUFFICIENT_BUFFER) return not_it(q, "the text cannot be read");
    uint32_t *scalars = (uint32_t *)argand_heap_alloc(&q->p->allocator, (count + 1) * sizeof *scalars);
    char *out = (char *)argand_heap_alloc(&q->p->allocator, count * 4 + 1);
    ArgandResult r = scalars && out ? argand_json_scalars(q->j, at, scalars, count + 1, &count) : ARGAND_RESULT_ALLOCATION_FAILED;
    size_t n = 0, written = 2;     /* Its length, and that of the JSON, which has its own limit. */
    for (size_t i = 0; i < count && !r; i++) {
        uint32_t c = scalars[i];
        if (c == '\r' && i + 1 < count && scalars[i + 1] == '\n') continue;
        if (c != '\n' && (c < 32 || (c >= 127 && c < 160))) c = ' ';
        char bytes[4];
        const size_t more = utf8_put(c, bytes), quoted = c == '"' || c == '\\' || c == '\n' ? 2 : more;
        if (n + more > longest || written + quoted > ARGAND_DATA_PAYLOAD_BYTES) {
            if (!q->fit) r = too_much(q, "the text is too long");
            break;
        }
        memcpy(out + n, bytes, more);
        n += more;
        written += quoted;
    }
    if (!r) argand_json_write_string(q->w, (ArgandByteView){out, n});
    argand_heap_free(&q->p->allocator, scalars);
    argand_heap_free(&q->p->allocator, out);
    return r;
}

static ArgandResult read_yes_no(Reading *q, uint32_t at)
{
    const ArgandJsonToken *t = argand_json_token(q->j, at);
    int yes = t->type == ARGAND_JSON_TRUE ? 1 : t->type == ARGAND_JSON_FALSE ? 0 : -1;
    if (q->fit && t->type == ARGAND_JSON_NUMBER && (t->number == 0 || t->number == 1)) yes = t->number == 1;
    static const char *const words[] = {"no", "yes", "false", "true", "off", "on", "0", "1"};
    for (size_t i = 0; q->fit && yes < 0 && i < sizeof words / sizeof *words; i++) if (argand_json_string_equal(q->j, at, words[i])) yes = (int)(i & 1);
    if (yes < 0) return not_it(q, "it is neither yes nor no");
    argand_json_write_bool(q->w, yes);
    return ARGAND_RESULT_OK;
}

static ArgandResult read_one_of(Reading *q, uint32_t at)
{
    const ArgandJsonToken *t = argand_json_token(q->j, at);
    const ArgandByteView span = argand_json_span(q->j, at);
    for (size_t i = 0; i < q->f->choice_count; i++) {
        const char *choice = q->f->choices[i];
        if (argand_json_string_equal(q->j, at, choice) || (q->fit && t->type == ARGAND_JSON_NUMBER && strlen(choice) == span.count && !memcmp(choice, span.data, span.count)))
            return argand_json_write_text(q->w, choice), ARGAND_RESULT_OK;
    }
    return not_it(q, "it is none of the choices");
}

static ArgandResult read_cell(Reading *q, FieldKind kind, uint32_t at)
{
    /* A cell has no limits of its own. */
    const Field free = {.low = -ARGAND_DATA_NUMBER_LIMIT, .high = ARGAND_DATA_NUMBER_LIMIT};
    Reading cell = *q;
    cell.f = &free;
    ArgandResult r = kind == FIELD_NUMBER ? read_number(&cell, at) : kind == FIELD_YES_NO ? read_yes_no(&cell, at) : read_text(&cell, at, PROJECT_TEXT);
    q->why = cell.why;
    return r;
}

static void empty_cell(Reading *q, FieldKind kind)
{
    if (kind == FIELD_NUMBER) argand_json_write_integer(q->w, 0);
    else if (kind == FIELD_YES_NO) argand_json_write_bool(q->w, false);
    else argand_json_write_text(q->w, "");
}

/* A row is a list in the order of the columns, or an object with their names. */
static ArgandResult read_row(Reading *q, uint32_t row)
{
    const Field *f = q->f;
    const ArgandJsonToken *t = argand_json_token(q->j, row);
    if (t->type != ARGAND_JSON_ARRAY && t->type != ARGAND_JSON_OBJECT) return not_it(q, "a row is a list or an object");
    if (!q->fit && t->count != f->column_count) return not_it(q, "a row has a value for every column and no other");
    argand_json_write_begin(q->w, '[');
    uint32_t item = t->type == ARGAND_JSON_ARRAY ? argand_json_first(q->j, row) : ARGAND_JSON_NONE;
    for (size_t c = 0; c < f->column_count; c++) {
        const uint32_t at = t->type == ARGAND_JSON_OBJECT ? argand_json_field(q->j, row, f->columns[c]) : item;
        if (item != ARGAND_JSON_NONE) item = argand_json_after(q->j, row, item);
        const ArgandJsonToken *cell = at == ARGAND_JSON_NONE ? NULL : argand_json_token(q->j, at);
        if (q->fit && (!cell || cell->type == ARGAND_JSON_NULL)) empty_cell(q, f->column_kinds[c]);
        else if (!cell) return not_it(q, "a row has no value for one of the columns");
        else {
            const ArgandResult r = read_cell(q, f->column_kinds[c], at);
            if (r) return r;
        }
    }
    argand_json_write_end(q->w);
    return ARGAND_RESULT_OK;
}

static ArgandResult read_list(Reading *q, uint32_t at)
{
    const bool table = q->f->kind == FIELD_TABLE;
    if (argand_json_token(q->j, at)->type != ARGAND_JSON_ARRAY) return not_it(q, table ? "it is no list of rows" : "it is no list of numbers");
    argand_json_write_begin(q->w, '[');
    uint32_t count = 0;
    ArgandJsonWriter *whole = q->w, *row = NULL;
    ArgandResult r = table ? argand_json_writer_create(arg(q->p), 0, &row) : ARGAND_RESULT_OK;
    for (uint32_t i = argand_json_first(q->j, at); i != ARGAND_JSON_NONE && !r; i = argand_json_after(q->j, at, i), count++) {
        if (count == q->f->longest) {
            if (!q->fit) r = too_much(q, table ? "the table has too many rows" : "the list has too many numbers");
            break;
        }
        if (!table) { r = read_number(q, i); continue; }
        argand_json_writer_reset(row);
        q->w = row;
        r = read_row(q, i);
        q->w = whole;
        if (r) break;
        const ArgandByteView text = argand_json_writer_view(row);
        if (argand_json_writer_view(whole).count + text.count + 2 > PROJECT_TABLE) {
            if (!q->fit) r = too_much(q, "the table is too large");
            break;
        }
        argand_json_write_raw(whole, text);
    }
    argand_json_writer_destroy(row);
    argand_json_write_end(q->w);
    return r;
}

ArgandResult scene_project_value(ArgandSceneProject *p, const Field *f, const ArgandJson *j, uint32_t at, bool fit, char **out, const char **why)
{
    Reading q = {.p = p, .f = f, .j = j, .w = p->value, .fit = fit};
    argand_json_writer_reset(p->value);
    ArgandResult r = ARGAND_RESULT_INVALID_ARGUMENT;
    switch (f->kind) {
    case FIELD_NUMBER: r = read_number(&q, at); break;
    case FIELD_TEXT: r = read_text(&q, at, f->longest); break;
    case FIELD_YES_NO: r = read_yes_no(&q, at); break;
    case FIELD_ONE_OF: r = read_one_of(&q, at); break;
    case FIELD_NUMBERS: case FIELD_TABLE: r = read_list(&q, at); break;
    }
    if (!r) r = argand_json_writer_status(p->value);
    const ArgandByteView text = argand_json_writer_view(p->value);
    if (!r && !f->big && text.count > ARGAND_DATA_PAYLOAD_BYTES) r = too_much(&q, "the value is too long");
    *why = q.why ? q.why : "there is no memory for it";
    if (r) return r;
    return (*out = scene_project_copy(p, text)) ? ARGAND_RESULT_OK : ARGAND_RESULT_ALLOCATION_FAILED;
}

/* ---- into the store ---- */

static ArgandResult put_text(ArgandSceneProject *p, ArgandScene *s, Model *m, const char *path, const char *text)
{
    ArgandJson *j = NULL;
    ArgandResult r = argand_json_parse(arg(p), (ArgandByteView){text, strlen(text)}, NULL, &j, NULL);
    if (!r) r = scene_put(s, m, path, j, 0);
    argand_json_destroy(j);
    return r;
}

static const char *yes_no(bool yes) { return yes ? "true" : "false"; }
static const char *const source_parts[3] = {"state", "age", "why"};

static ArgandResult put_known(ArgandSceneProject *p, ArgandScene *s, Model *m, const Field *f, bool known)
{
    char path[PROJECT_PATH];
    snprintf(path, sizeof path, "/known/%s", f->id);
    return put_text(p, s, m, path, yes_no(known));
}

/* What the field is worked out from says, or no: then the last one stays and is not known. */
static bool worked(ArgandSceneProject *p, ArgandScene *s, Model *m, const Field *f, char **out)
{
    const char *why = NULL;
    ArgandJson *j = NULL;
    argand_json_writer_reset(p->out);
    bool ok = !argand_expression_evaluate(f->is, m->store, NULL, scene_host(s), p->out) && !argand_json_writer_status(p->out) &&
              !argand_json_parse(arg(p), argand_json_writer_view(p->out), NULL, &j, NULL);
    if (ok) ok = !scene_project_value(p, f, j, 0, true, out, &why);
    if (!ok) scene_project_note(p, f->id, why ? why : "It cannot be worked out");
    argand_json_destroy(j);
    return ok;
}

static ArgandResult put_store(void *user, ArgandScene *s, Model *m)
{
    ArgandSceneProject *p = user;
    bool knows[PROJECT_FIELDS];
    ArgandResult r = ARGAND_RESULT_OK;
    char path[PROJECT_PATH];
    for (size_t i = 0; i < p->field_count && !r; i++) {
        const Field *f = &p->fields[i];
        knows[i] = f->next_known >= 0 ? f->next_known : f->known;
        if (f->next && !f->big) {
            snprintf(path, sizeof path, "/shared/%s", f->id);
            r = put_text(p, s, m, path, f->next);
        }
        if (!r && f->next_known >= 0) r = put_known(p, s, m, f, f->next_known);
    }
    for (size_t i = 0; i < p->source_count && !r; i++) {
        const Source *source = &p->sources[i];
        for (int k = 0; k < 3 && source->changed && !r; k++) {
            snprintf(path, sizeof path, "/source/%s/%s", source->id, source_parts[k]);
            r = put_text(p, s, m, path, source->said[k]);
        }
    }
    Model *saved = s->eval;
    s->eval = m;
    for (size_t i = 0; i < p->order_count && !r; i++) {
        const Field *f = &p->fields[p->order[i]];
        bool known = true;
        for (size_t k = 0; k < p->field_count && known; k++) if (f->needs[k / 64] >> (k % 64) & 1) known = knows[k];
        char *text = NULL;
        /* From first values it is a first value too: it can be read, but it is not known. */
        known = worked(p, s, m, f, &text) && known;
        if (text) {
            snprintf(path, sizeof path, "/shared/%s", f->id);
            r = put_text(p, s, m, path, text);
            argand_heap_free(&p->allocator, text);
        }
        knows[p->order[i]] = known;
        if (!r) r = put_known(p, s, m, f, known);
    }
    s->eval = saved;
    return r;
}

/* Two spellings of one value: a number has more than one. */
static bool same(const Field *f, const char *a, const char *b)
{
    double x, y;
    if (f->kind == FIELD_NUMBER && !argand_json_decimal((ArgandByteView){a, strlen(a)}, &x) && !argand_json_decimal((ArgandByteView){b, strlen(b)}, &y)) return x == y;
    return !strcmp(a, b);
}

static bool needed(const ArgandSceneProject *p, size_t field)
{
    for (size_t i = 0; i < p->order_count; i++) if ((p->fields[p->order[i]].needs[field / 64] | p->fields[p->order[i]].after[field / 64]) >> (field % 64) & 1) return true;
    return false;
}

/* The JSON of a value of a scene, in the writer. NULL when it is not there. */
static const char *value_text(const ArgandSceneProject *p, const ArgandScene *s, const char *path)
{
    const uint32_t slot = argand_store_find(s->model->store, path);
    if (slot == ARGAND_JSON_NONE) return NULL;
    argand_json_writer_reset(p->value);
    if (argand_store_write(s->model->store, slot, p->value)) return NULL;
    /* As text with an end. */
    const ArgandByteView view = argand_json_writer_view(p->value);
    return view.count ? view.data : NULL;
}

/* The store writes out every digit of a number that it holds: the value as a person would write it. */
static ArgandByteView field_text(ArgandSceneProject *p, const Field *f, const char *path)
{
    const char *text = value_text(p, p->store, path);
    if (!text) return (ArgandByteView){0};
    const ArgandByteView held = argand_json_writer_view(p->value);
    if (f->kind != FIELD_NUMBER && f->kind != FIELD_NUMBERS) return held;
    ArgandJson *j = NULL;
    if (argand_json_parse(arg(p), held, NULL, &j, NULL)) return held;
    argand_json_writer_reset(p->out);
    if (f->kind == FIELD_NUMBERS) argand_json_write_begin(p->out, '[');
    const uint32_t first = f->kind == FIELD_NUMBERS ? argand_json_first(j, 0) : 0;
    for (uint32_t at = first; at != ARGAND_JSON_NONE; at = argand_json_after(j, 0, at)) {
        scene_project_put_number(p->out, argand_json_token(j, at)->number);
        if (f->kind == FIELD_NUMBER) break;
    }
    if (f->kind == FIELD_NUMBERS) argand_json_write_end(p->out);
    argand_json_destroy(j);
    return argand_json_writer_status(p->out) ? held : argand_json_writer_view(p->out);
}

ArgandResult scene_project_store_read(ArgandSceneProject *p)
{
    if (p->store->commits == p->store_commits) return ARGAND_RESULT_OK;
    for (size_t i = 0; i < p->field_count; i++) {
        Field *f = &p->fields[i];
        char path[PROJECT_PATH];
        snprintf(path, sizeof path, "/shared/%s", f->id);
        const ArgandByteView is = f->big ? (ArgandByteView){0} : field_text(p, f, path);
        if (is.count && (strlen(f->text) != is.count || memcmp(f->text, is.data, is.count))) {
            char *copy = argand_heap_strndup(&p->allocator, is.data, is.count);
            if (!copy) return ARGAND_RESULT_ALLOCATION_FAILED;
            /* A rule changed it after what follows from it was worked out. */
            if (f->by != BY_WORKED_OUT && !(f->next && same(f, f->next, copy)) && needed(p, i)) p->waits = true;
            argand_heap_free(&p->allocator, f->text);
            f->text = copy;
            f->turn = ++p->turn;
        }
        snprintf(path, sizeof path, "/known/%s", f->id);
        const char *text = value_text(p, p->store, path);
        if (text && f->known != (text[0] == 't')) {
            f->known = !f->known;
            f->known_turn = ++p->turn;
        }
    }
    p->store_commits = p->store->commits;
    return ARGAND_RESULT_OK;
}

ArgandResult scene_project_store_put(ArgandSceneProject *p)
{
    ArgandResult r = ARGAND_RESULT_OK;
    /* Once for what waits, and again when a rule changed what others follow from. */
    for (int round = 0; round < 4 && p->waits && !r; round++) {
        p->waits = false;
        r = scene_change(p->store, p->starting, put_store, p, NULL, 0);
        if (r == ARGAND_RESULT_ALLOCATION_FAILED) { p->waits = true; return r; }
        if (r) {
            /* A rule for any screen failed on it: the values are put in without asking the rules. */
            scene_project_note(p, "rules", p->store->error);
            r = scene_change(p->store, true, put_store, p, NULL, 0);
        }
        if (!r) r = scene_project_store_read(p);
        for (size_t i = 0; i < p->field_count; i++) {
            Field *f = &p->fields[i];
            if (f->next && f->big && !r) {
                if (strcmp(f->next, f->text)) f->turn = ++p->turn;
                argand_heap_free(&p->allocator, f->text);
                f->text = f->next;
            } else argand_heap_free(&p->allocator, f->next);
            f->next = NULL;
            f->next_known = -1;
        }
        for (size_t i = 0; i < p->source_count; i++) p->sources[i].changed = false;
    }
    return r;
}

/* ---- events ---- */

ArgandResult scene_project_events(ArgandSceneProject *p, ArgandScene *scene, const SceneGiven *events, size_t count)
{
    bool wanted = false;
    for (size_t i = 0; i < count && !wanted; i++) wanted = scene_listens(scene, events[i].event);
    if (!wanted) return ARGAND_RESULT_OK;
    ArgandResult r = scene_change(scene, false, NULL, NULL, events, count);
    if (!r || r == ARGAND_RESULT_ALLOCATION_FAILED) return r;
    /* One of them is refused: each by itself, so that it stops none of the others. */
    for (size_t i = 0; i < count; i++) {
        if (!scene_listens(scene, events[i].event) || !(r = scene_change(scene, false, NULL, NULL, &events[i], 1))) continue;
        if (r == ARGAND_RESULT_ALLOCATION_FAILED) return r;
        scene_project_note(p, events[i].event, scene->error);
    }
    return ARGAND_RESULT_OK;
}

/* ---- the screens ---- */

static const char *use_text(const ArgandSceneProject *p, const Use *u, uint64_t *turn)
{
    if (u->what == USE_VALUE) return *turn = p->fields[u->of].turn, p->fields[u->of].text;
    if (u->what == USE_KNOWN) return *turn = p->fields[u->of].known_turn, yes_no(p->fields[u->of].known);
    const int part = (int)u->what - USE_STATE;
    return *turn = p->sources[u->of].turns[part], p->sources[u->of].said[part];
}

ArgandByteView argand_scene_project_value(const ArgandSceneProject *p, const char *path)
{
    Use u;
    uint64_t turn;
    const char *text = p && path && scene_project_use_of(p, path, &u) ? use_text(p, &u, &turn) : NULL;
    /* An answer that came since the last advance is not there yet: neither are its state, its age and what was wrong. */
    if (text && u.what != USE_VALUE && u.what != USE_KNOWN && p->sources[u.of].changed) text = value_text(p, p->store, path);
    return text ? (ArgandByteView){text, strlen(text)} : (ArgandByteView){0};
}

/* Whether the screen is to be given this: not when it has it, and not while what it wrote itself is on its way. */
static bool due(const ArgandSceneProject *p, const Use *u)
{
    uint64_t turn;
    const char *text = use_text(p, u, &turn);
    if (turn == u->turn || (u->what == USE_VALUE && p->fields[u->of].next)) return false;
    return !u->had || strcmp(u->had, text);
}

/* The rows as the part takes them. */
static ArgandResult show_text(ArgandSceneProject *p, const Shows *show, const char *op, ArgandJsonWriter *w)
{
    const Field *f = &p->fields[show->field];
    const ArgandJsonLimits limits = {.bytes = PROJECT_TABLE * 2, .tokens = 65536};
    ArgandJson *j = NULL;
    ArgandResult r = argand_json_parse(arg(p), (ArgandByteView){f->text, strlen(f->text)}, &limits, &j, NULL);
    if (r) return r;
    argand_json_write_begin(w, '{');
    argand_json_write_key(w, "op");
    argand_json_write_text(w, op);
    argand_json_write_key(w, "id");
    argand_json_write_text(w, show->part);
    argand_json_write_key(w, show->into);
    argand_json_write_begin(w, '[');
    int64_t n = 0;
    for (uint32_t row = argand_json_first(j, 0); row != ARGAND_JSON_NONE; row = argand_json_after(j, 0, row), n++) {
        uint32_t cell = row;
        if (f->kind == FIELD_TABLE) {
            cell = argand_json_first(j, row);
            for (int c = 0; c < show->column; c++) cell = argand_json_after(j, row, cell);
        }
        if (show->as == SHOWS_POINTS) {
            argand_json_write_begin(w, '{');
            argand_json_write_key(w, "x");
            argand_json_write_integer(w, n);
            argand_json_write_key(w, "y");
            argand_json_write_raw(w, argand_json_span(j, cell));
            argand_json_write_end(w);
            continue;
        }
        if (show->as == SHOWS_NUMBERS) { argand_json_write_raw(w, argand_json_span(j, cell)); continue; }
        if (show->as == SHOWS_ROWS) {
            argand_json_write_begin(w, '{');
            argand_json_write_key(w, "cells");
            argand_json_write_begin(w, '[');
        }
        for (uint32_t at = cell; at != ARGAND_JSON_NONE; at = show->as == SHOWS_ROWS ? argand_json_after(j, row, at) : ARGAND_JSON_NONE) {
            const ArgandJsonToken *t = argand_json_token(j, at);
            if (t->type == ARGAND_JSON_STRING) argand_json_write_raw(w, argand_json_span(j, at));
            else if (t->type == ARGAND_JSON_NUMBER) argand_json_write_string(w, argand_json_span(j, at));
            else argand_json_write_text(w, t->type == ARGAND_JSON_TRUE ? "yes" : "no");
        }
        if (show->as == SHOWS_ROWS) { argand_json_write_end(w); argand_json_write_end(w); }
    }
    argand_json_write_end(w);
    argand_json_write_end(w);
    argand_json_destroy(j);
    return argand_json_writer_status(w);
}

typedef struct Putting { ArgandSceneProject *p; Screen *screen; bool shows; } Putting;
static ArgandResult put_screen(void *user, ArgandScene *s, Model *m)
{
    const Putting *put = user;
    ArgandSceneProject *p = put->p;
    ArgandResult r = ARGAND_RESULT_OK;
    uint64_t turn;
    for (size_t i = 0; i < put->screen->use_count && !r; i++) {
        const Use *u = &put->screen->uses[i];
        if (due(p, u)) r = put_text(p, s, m, u->path, use_text(p, u, &turn));
    }
    for (size_t i = 0; i < put->screen->show_count && !r && put->shows; i++) {
        const Shows *show = &put->screen->shows[i];
        const Element *e = scene_element(m, show->part);
        /* A part that a rule took away shows nothing. */
        if (show->turn == p->fields[show->field].turn || !e) continue;
        argand_json_writer_reset(p->out);
        r = show_text(p, show, e->op, p->out);
        if (!r) r = scene_run_text(s, m, argand_json_writer_view(p->out), show->part);
    }
    return r;
}

ArgandResult scene_project_screen_put(ArgandSceneProject *p, Screen *screen, bool arriving, const SceneGiven *events, size_t count)
{
    bool wanted = arriving;
    for (size_t i = 0; i < screen->use_count && !wanted; i++) wanted = due(p, &screen->uses[i]);
    for (size_t i = 0; i < screen->show_count && !wanted; i++) wanted = screen->shows[i].turn != p->fields[screen->shows[i].field].turn;
    ArgandResult r = ARGAND_RESULT_OK;
    if (wanted) {
        Putting put = {p, screen, true};
        r = scene_change(screen->scene, arriving, put_screen, &put, NULL, 0);
        if (r && r != ARGAND_RESULT_ALLOCATION_FAILED) {
            /* A rule or a part refuses it. The values go in without asking the rules, and the part keeps what it shows. */
            scene_project_note(p, screen->id, screen->scene->error);
            put.shows = false;
            r = scene_change(screen->scene, true, put_screen, &put, NULL, 0);
        }
        if (r == ARGAND_RESULT_ALLOCATION_FAILED) return r;
    }
    for (size_t i = 0; i < screen->use_count; i++) {
        Use *u = &screen->uses[i];
        uint64_t turn;
        const char *text = use_text(p, u, &turn);
        if (turn == u->turn || (u->what == USE_VALUE && p->fields[u->of].next)) continue;
        if (!u->had || strcmp(u->had, text)) {
            char *had = scene_project_copy(p, (ArgandByteView){text, strlen(text)});
            if (!had) return ARGAND_RESULT_ALLOCATION_FAILED;
            argand_heap_free(&p->allocator, u->had);
            u->had = had;
        }
        u->turn = turn;
    }
    for (size_t i = 0; i < screen->show_count; i++) screen->shows[i].turn = p->fields[screen->shows[i].field].turn;
    const ArgandResult told = scene_project_events(p, screen->scene, events, count);
    return r ? r : told;
}

ArgandResult scene_project_screen_take(ArgandSceneProject *p, Screen *screen)
{
    if (screen->scene->commits == screen->commits) return ARGAND_RESULT_OK;
    for (size_t i = 0; i < screen->use_count; i++) {
        Use *u = &screen->uses[i];
        Field *f = u->what == USE_VALUE ? &p->fields[u->of] : NULL;
        if (!f || f->by != BY_SCREENS) continue;
        const char *text = value_text(p, screen->scene, u->path);
        if (!text) continue;
        const ArgandByteView view = {text, argand_json_writer_view(p->value).count};
        if (u->had && strlen(u->had) == view.count && !memcmp(u->had, view.data, view.count)) continue;
        char *had = scene_project_copy(p, view), *next = NULL;
        ArgandJson *j = NULL;
        const char *why = NULL;
        ArgandResult r = had ? argand_json_parse(arg(p), view, NULL, &j, NULL) : ARGAND_RESULT_ALLOCATION_FAILED;
        if (!r) r = scene_project_value(p, f, j, 0, true, &next, &why);
        argand_json_destroy(j);
        if (r == ARGAND_RESULT_ALLOCATION_FAILED) { argand_heap_free(&p->allocator, had); return r; }
        argand_heap_free(&p->allocator, u->had);
        u->had = had;
        u->turn = 0;               /* What becomes of it may be another value than the screen has. */
        if (r) { scene_project_note(p, f->id, why); continue; }
        argand_heap_free(&p->allocator, f->next);
        f->next = next;
        f->next_known = 1;
        p->waits = true;
    }
    screen->commits = screen->scene->commits;
    return ARGAND_RESULT_OK;
}

/* ---- the values ---- */

static void define(ArgandJsonWriter *w, const char *path, const char *type, const char *value, bool readonly)
{
    argand_json_write_begin(w, '{');
    argand_json_write_key(w, "op");
    argand_json_write_text(w, "define");
    argand_json_write_key(w, "path");
    argand_json_write_text(w, path);
    argand_json_write_key(w, "type");
    argand_json_write_text(w, type);
    argand_json_write_key(w, "value");
    argand_json_write_raw(w, (ArgandByteView){value, strlen(value)});
    if (readonly) {
        argand_json_write_key(w, "readonly");
        argand_json_write_bool(w, true);
    }
    argand_json_write_end(w);
}

static const char *type_of(const Field *f)
{
    return f->kind == FIELD_NUMBER ? "number" : f->kind == FIELD_YES_NO ? "boolean" : f->kind == FIELD_NUMBERS ? "json" : "string";
}

ArgandResult scene_project_define(ArgandSceneProject *p, const Screen *screen, ArgandJsonWriter *w)
{
    static const char *const source_types[3] = {"string", "number", "string"};
    char path[PROJECT_PATH];
    uint64_t turn;
    argand_json_write_begin(w, '[');
    for (size_t i = 0; screen && i < screen->use_count; i++) {
        const Use *u = &screen->uses[i];
        const Field *f = u->what == USE_VALUE ? &p->fields[u->of] : NULL;
        define(w, u->path, f ? type_of(f) : u->what == USE_KNOWN ? "boolean" : source_types[u->what - USE_STATE], use_text(p, u, &turn), !f || f->by != BY_SCREENS);
    }
    for (size_t i = 0; !screen && i < p->field_count; i++) {
        const Field *f = &p->fields[i];
        if (!f->big) {
            snprintf(path, sizeof path, "/shared/%s", f->id);
            define(w, path, type_of(f), f->text, f->by != BY_SCREENS);
        }
        snprintf(path, sizeof path, "/known/%s", f->id);
        define(w, path, "boolean", yes_no(f->known), true);
    }
    for (size_t i = 0; !screen && i < p->source_count; i++)
        for (int k = 0; k < 3; k++) {
            snprintf(path, sizeof path, "/source/%s/%s", p->sources[i].id, source_parts[k]);
            define(w, path, source_types[k], p->sources[i].said[k], true);
        }
    argand_json_write_end(w);
    return argand_json_writer_status(w);
}

ArgandResult scene_project_work_out(ArgandSceneProject *p)
{
    char path[PROJECT_PATH];
    size_t left = 0;
    for (size_t i = 0; i < p->field_count; i++) {
        Field *f = &p->fields[i];
        if (f->by != BY_WORKED_OUT) continue;
        left++;
        ArgandJson *j = NULL;
        ArgandResult r = argand_json_parse(arg(p), (ArgandByteView){f->is_text, strlen(f->is_text)}, NULL, &j, NULL);
        if (!r) r = scene_expression_compile(p->store, p->store->model->store, ARGAND_EXPRESSION_DATA, j, 0, &f->is);
        argand_json_destroy(j);
        if (r) return scene_project_fail(p, r, f->id, "What it is worked out from cannot be read: an operation or a field in it is not there");
        if (argand_expression_moves(f->is) || argand_expression_live(f->is) || argand_expression_uses_intent(f->is))
            return scene_project_fail(p, ARGAND_RESULT_INVALID_ARGUMENT, f->id, "A field is worked out from other fields, not from the time, a part or an event");
        for (size_t k = 0; k < p->field_count; k++) {
            snprintf(path, sizeof path, "/shared/%s", p->fields[k].id);
            const uint32_t value = argand_store_find(p->store->model->store, path);
            snprintf(path, sizeof path, "/known/%s", p->fields[k].id);
            const uint32_t known = argand_store_find(p->store->model->store, path);
            /* One that asks whether a field is known has an answer either way, but comes after it. */
            if (value != ARGAND_JSON_NONE && argand_expression_uses_slot(f->is, value) && !argand_expression_uses_slot(f->is, known)) f->needs[k / 64] |= UINT64_C(1) << (k % 64);
            else if (argand_expression_uses_slot(f->is, known)) f->after[k / 64] |= UINT64_C(1) << (k % 64);
        }
    }
    bool done[PROJECT_FIELDS] = {false};
    for (size_t i = 0; i < p->field_count; i++) done[i] = p->fields[i].by != BY_WORKED_OUT;
    while (left) {
        const size_t before = left;
        for (size_t i = 0; i < p->field_count; i++) {
            const Field *f = &p->fields[i];
            bool ready = !done[i];
            for (size_t k = 0; k < p->field_count && ready; k++) if ((f->needs[k / 64] | f->after[k / 64]) >> (k % 64) & 1) ready = done[k];
            if (!ready) continue;
            done[i] = true;
            p->order[p->order_count++] = (int)i;
            left--;
        }
        if (left == before) {
            for (size_t i = 0; i < p->field_count; i++) if (!done[i]) return scene_project_fail(p, ARGAND_RESULT_INVALID_ARGUMENT, p->fields[i].id, "It is worked out from itself, by way of other fields or at once");
        }
    }
    p->waits = p->order_count > 0;
    return ARGAND_RESULT_OK;
}
