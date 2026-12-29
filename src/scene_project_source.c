/* What a source sent, read as its connection says and brought to the shared fields. It is
 * data: what is in it is never a command, and nothing in it speaks to the terminal. */
#include "scene_project_internal.h"

#include <stdio.h>
#include <string.h>

enum { ANSWER_TOKENS = 1 << 20 };

static const ArgandAllocator *arg(const ArgandSceneProject *p) { return argand_allocator_arg(&p->allocator); }

void scene_project_source_clear(ArgandSceneProject *p, Source *s)
{
    for (size_t i = 0; i < s->take_count; i++) {
        for (size_t k = 0; k < s->takes[i].each_count; k++) argand_heap_free(&p->allocator, s->takes[i].each[k]);
        argand_heap_free(&p->allocator, s->takes[i].each);
        argand_heap_free(&p->allocator, s->takes[i].from);
    }
    argand_heap_free(&p->allocator, s->takes);
    for (int i = 0; i < 3; i++) argand_heap_free(&p->allocator, s->said[i]);
    memset(s, 0, sizeof *s);
}

/* ---- its state ---- */

static ArgandResult say(ArgandSceneProject *p, Source *s, int part, const char *text)
{
    if (s->said[part] && !strcmp(s->said[part], text)) return ARGAND_RESULT_OK;
    char *copy = scene_project_copy(p, (ArgandByteView){text, strlen(text)});
    if (!copy) return ARGAND_RESULT_ALLOCATION_FAILED;
    argand_heap_free(&p->allocator, s->said[part]);
    s->said[part] = copy;
    s->turns[part] = ++p->turn;
    s->changed = p->waits = true;
    return ARGAND_RESULT_OK;
}

ArgandResult scene_project_source_say(ArgandSceneProject *p, Source *s, SourceState state, const char *why)
{
    static const char *const names[] = {"\"waiting\"", "\"live\"", "\"late\"", "\"failed\"", "\"mock\""};
    const Field text = {.kind = FIELD_TEXT, .longest = 512};
    ArgandJson *j = NULL;
    char *said = NULL;
    const char *wrong;
    s->state = state;
    argand_json_writer_reset(p->out);
    argand_json_write_text(p->out, why ? why : "");
    ArgandResult r = argand_json_writer_status(p->out);
    if (r == ARGAND_RESULT_INVALID_ARGUMENT) {
        argand_json_writer_reset(p->out);
        argand_json_write_text(p->out, "it said why in letters that cannot be read");
        r = argand_json_writer_status(p->out);
    }
    if (!r) r = argand_json_parse(arg(p), argand_json_writer_view(p->out), NULL, &j, NULL);
    if (!r) r = scene_project_value(p, &text, j, 0, true, &said, &wrong);
    if (!r) r = say(p, s, 0, names[state]);
    if (!r) r = say(p, s, 2, said);
    argand_json_destroy(j);
    argand_heap_free(&p->allocator, said);
    return r;
}

ArgandResult scene_project_source_forget(ArgandSceneProject *p, Source *s)
{
    s->arrived = false;
    const ArgandResult r = say(p, s, 1, "0");
    return r ? r : scene_project_source_say(p, s, SOURCE_WAITING, "nothing has come yet");
}

ArgandResult scene_project_sources_age(ArgandSceneProject *p)
{
    ArgandResult r = ARGAND_RESULT_OK;
    for (size_t i = 0; i < p->source_count && !r; i++) {
        Source *s = &p->sources[i];
        if (!s->arrived) continue;
        char age[32];
        snprintf(age, sizeof age, "%lld", (long long)((p->now - s->last) / 1000000));
        r = say(p, s, 1, age);
        if (!r && s->state == SOURCE_LIVE && s->every && p->now - s->last > 2 * s->every) r = scene_project_source_say(p, s, SOURCE_LATE, "nothing new came for twice the time it should take");
    }
    return r;
}

/* ---- bytes ---- */

/* The bytes of one character that begins here, 0 when it is none. */
static size_t character(const unsigned char *s, size_t left)
{
    const unsigned c = s[0];
    if (c < 0x80) return 1;
    const size_t n = c >= 0xc2 && c < 0xe0 ? 2 : c >= 0xe0 && c < 0xf0 ? 3 : c >= 0xf0 && c < 0xf5 ? 4 : 0;
    if (!n || n > left) return 0;
    for (size_t i = 1; i < n; i++) if ((s[i] & 0xc0) != 0x80) return 0;
    if ((c == 0xe0 && s[1] < 0xa0) || (c == 0xed && s[1] > 0x9f) || (c == 0xf0 && s[1] < 0x90) || (c == 0xf4 && s[1] > 0x8f)) return 0;
    return n;
}

/* As text: what is no character is the sign for that, a zero byte a space, and a mark of the byte order is left out. */
static char *as_text(ArgandSceneProject *p, ArgandByteView bytes, size_t *length)
{
    char *out = (char *)argand_heap_alloc(&p->allocator, bytes.count * 3 + 1);
    if (!out) return NULL;
    const unsigned char *s = (const unsigned char *)bytes.data;
    size_t n = 0, i = bytes.count >= 3 && s[0] == 0xef && s[1] == 0xbb && s[2] == 0xbf ? 3 : 0;
    while (i < bytes.count) {
        const size_t good = character(s + i, bytes.count - i);
        if (!good) { memcpy(out + n, "\xef\xbf\xbd", 3); n += 3; i++; continue; }
        if (s[i]) memcpy(out + n, s + i, good);
        else out[n] = ' ';
        n += good;
        i += good;
    }
    out[n] = 0;
    *length = n;
    return out;
}

static void write_lines(ArgandJsonWriter *w, const char *text, size_t length)
{
    argand_json_write_begin(w, '[');
    for (size_t at = 0; at < length;) {
        const char *end = memchr(text + at, '\n', length - at);
        const size_t stop = end ? (size_t)(end - text) : length;
        argand_json_write_string(w, (ArgandByteView){text + at, stop - at - (stop > at && text[stop - 1] == '\r')});
        at = stop + 1;
    }
    argand_json_write_end(w);
}

/* One cell of a CSV as RFC 4180 has it, taken out of its quotes in place. What ends it is a comma, the end of the row or
 * that of the text. */
static ArgandByteView csv_cell(char *text, size_t length, size_t *at, bool *row_ends)
{
    size_t i = *at, n = i;
    const size_t start = i;
    if (i < length && text[i] == '"') {
        for (i++; i < length; i++) {
            if (text[i] == '"') { if (i + 1 < length && text[i + 1] == '"') i++; else { i++; break; } }
            text[n++] = text[i];
        }
    }
    while (i < length && text[i] != ',' && text[i] != '\n') {
        if (text[i] == '\r' && (i + 1 == length || text[i + 1] == '\n')) { i++; continue; }
        text[n++] = text[i++];
    }
    *row_ends = i >= length || text[i] == '\n';
    *at = i < length ? i + 1 : i;
    return (ArgandByteView){text + start, n - start};
}

typedef struct Names { char *names[256]; size_t count; } Names;

static ArgandResult write_csv(ArgandSceneProject *p, ArgandJsonWriter *w, char *text, size_t length, bool header)
{
    Names *names = (Names *)argand_heap_zalloc(&p->allocator, sizeof *names);
    ArgandResult r = names ? ARGAND_RESULT_OK : ARGAND_RESULT_ALLOCATION_FAILED;
    size_t at = 0;
    if (!r && header) for (bool ends = false; at < length && !ends && !r;) {
        const ArgandByteView cell = csv_cell(text, length, &at, &ends);
        if (names->count == 256) { r = ARGAND_RESULT_OUT_OF_RANGE; break; }
        if (!(names->names[names->count] = argand_heap_strndup(&p->allocator, cell.data, cell.count))) r = ARGAND_RESULT_ALLOCATION_FAILED;
        else names->count++;
    }
    if (!r) argand_json_write_begin(w, '[');
    while (!r && at < length) {
        /* A row with nothing in it is no row. */
        if (text[at] == '\n' || (text[at] == '\r' && at + 1 < length && text[at + 1] == '\n')) { at += text[at] == '\r' ? 2 : 1; continue; }
        argand_json_write_begin(w, header ? '{' : '[');
        bool ends = false;
        for (size_t column = 0; !ends; column++) {
            const ArgandByteView cell = csv_cell(text, length, &at, &ends);
            /* After a comma at the end of the text there is one more, empty. */
            if (header) {
                bool first = column < names->count;
                for (size_t i = 0; i < column && first; i++) first = strcmp(names->names[i], names->names[column]) != 0;
                if (!first) continue;
                argand_json_write_key(w, names->names[column]);
            }
            argand_json_write_string(w, cell);
        }
        argand_json_write_end(w);
        r = argand_json_writer_status(w);
    }
    if (!r) argand_json_write_end(w);
    for (size_t i = 0; names && i < names->count; i++) argand_heap_free(&p->allocator, names->names[i]);
    argand_heap_free(&p->allocator, names);
    return r ? r : argand_json_writer_status(w);
}

/* The answer as JSON, whatever it came as. */
static ArgandResult read_answer(ArgandSceneProject *p, const Source *s, ArgandByteView bytes, ArgandJson **out)
{
    const ArgandJsonLimits limits = {.bytes = (size_t)PROJECT_ANSWER * 8, .tokens = ANSWER_TOKENS, .depth = 64};
    if (s->reads == READS_JSON) return argand_json_parse(arg(p), bytes, &limits, out, NULL);
    size_t length = 0;
    char *text = as_text(p, bytes, &length);
    if (!text) return ARGAND_RESULT_ALLOCATION_FAILED;
    ArgandJsonWriter *w = NULL;
    ArgandResult r = argand_json_writer_create(arg(p), 0, &w);
    if (!r && s->reads == READS_LINES) write_lines(w, text, length);
    else if (!r && s->reads == READS_TEXT) argand_json_write_string(w, (ArgandByteView){text, length});
    else if (!r) r = write_csv(p, w, text, length, s->header);
    argand_heap_free(&p->allocator, text);
    if (!r) r = argand_json_writer_status(w);
    if (!r) r = argand_json_parse(arg(p), argand_json_writer_view(w), &limits, out, NULL);
    argand_json_writer_destroy(w);
    return r;
}

/* ---- places in it ---- */

/* A JSON pointer; -1 in a list is its last, -2 the one before. ARGAND_JSON_NONE when nothing is there. */
static uint32_t find(const ArgandJson *j, uint32_t at, const char *pointer)
{
    while (*pointer && at != ARGAND_JSON_NONE) {
        char name[256];
        size_t n = 0;
        for (pointer++; *pointer && *pointer != '/'; pointer++) name[n++] = *pointer != '~' ? *pointer : *++pointer == '1' ? '/' : '~';
        name[n] = 0;
        const ArgandJsonToken *t = argand_json_token(j, at);
        if (t->type == ARGAND_JSON_OBJECT) { at = argand_json_field(j, at, name); continue; }
        const char *digits = name + (name[0] == '-');
        size_t index = 0, digit = 0;
        for (; digits[digit] >= '0' && digits[digit] <= '9' && digit < 8; digit++) index = index * 10 + (size_t)(digits[digit] - '0');
        if (t->type != ARGAND_JSON_ARRAY || !digit || digits[digit] || (name[0] == '-' && !index)) return ARGAND_JSON_NONE;
        if (name[0] == '-') index = index <= t->count ? t->count - index : t->count;
        if (index >= t->count) return ARGAND_JSON_NONE;
        uint32_t item = argand_json_first(j, at);
        while (index--) item = argand_json_after(j, at, item);
        at = item;
    }
    return at;
}

/* A list put together from places in each item: the rows of a table, or numbers. */
static ArgandResult gather(ArgandSceneProject *p, const Take *t, const Field *f, const ArgandJson *j, uint32_t at, ArgandJson **out)
{
    ArgandJsonWriter *w = NULL;
    ArgandResult r = argand_json_writer_create(arg(p), 0, &w);
    if (r) return r;
    argand_json_write_begin(w, '[');
    uint32_t rows = 0;
    for (uint32_t item = argand_json_first(j, at); item != ARGAND_JSON_NONE && rows < f->longest; item = argand_json_after(j, at, item)) {
        const bool table = f->kind == FIELD_TABLE;
        if (table) argand_json_write_begin(w, '[');
        for (size_t i = 0; i < t->each_count; i++) {
            const uint32_t cell = find(j, item, t->each[i]);
            if (cell != ARGAND_JSON_NONE) argand_json_write_raw(w, argand_json_span(j, cell));
            else if (table) argand_json_write_null(w);
        }
        if (table) argand_json_write_end(w);
        rows++;
    }
    argand_json_write_end(w);
    const ArgandJsonLimits limits = {.bytes = (size_t)PROJECT_ANSWER * 8, .tokens = ANSWER_TOKENS, .depth = 64};
    r = argand_json_writer_status(w);
    if (!r) r = argand_json_parse(arg(p), argand_json_writer_view(w), &limits, out, NULL);
    argand_json_writer_destroy(w);
    return r;
}

/* ---- the calls ---- */

static ArgandResult raise(ArgandSceneProject *p, const Source *s, const char *what)
{
    char name[PROJECT_PATH];
    snprintf(name, sizeof name, "/data/%s/%s", s->id, what);
    return scene_project_give(p, name, 0, (ArgandByteView){0});
}

ArgandResult scene_project_source_arrived(ArgandSceneProject *p, const Source *s) { return raise(p, s, "arrived"); }

ArgandResult scene_project_source_fault(ArgandSceneProject *p, Source *s, const char *why)
{
    const ArgandResult r = scene_project_source_say(p, s, SOURCE_FAILED, why);
    return r ? r : raise(p, s, "failed");
}

/* While mock data is on nothing from outside is taken. */
static ArgandResult shut(ArgandSceneProject *p, const char *name) { return scene_project_fail(p, ARGAND_RESULT_WRONG_PHASE, name, "Mock data is on: nothing from outside is taken"); }

static Source *source(ArgandSceneProject *p, const char *name)
{
    const int at = scene_project_find_source(p, name);
    if (at < 0) (void)scene_project_fail(p, ARGAND_RESULT_INVALID_ARGUMENT, name, "No connection has this id");
    return at < 0 ? NULL : &p->sources[at];
}

ArgandResult argand_scene_project_fault(ArgandSceneProject *p, const char *connection, const char *why)
{
    if (!p || !connection || !why) return ARGAND_RESULT_INVALID_ARGUMENT;
    p->error[0] = 0;
    Source *s = source(p, connection);
    if (!s) return ARGAND_RESULT_INVALID_ARGUMENT;
    return p->mock_on ? shut(p, connection) : scene_project_source_fault(p, s, why);
}

ArgandResult argand_scene_project_deliver(ArgandSceneProject *p, const char *connection, ArgandByteView bytes)
{
    if (!p || !connection || (!bytes.data && bytes.count)) return ARGAND_RESULT_INVALID_ARGUMENT;
    p->error[0] = 0;
    Source *s = source(p, connection);
    if (!s) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (p->mock_on) return shut(p, connection);
    if (bytes.count > PROJECT_ANSWER) return scene_project_source_fault(p, s, "the answer is larger than 1 MiB");
    ArgandJson *j = NULL;
    ArgandResult r = read_answer(p, s, bytes, &j);
    if (r == ARGAND_RESULT_ALLOCATION_FAILED) return r;
    if (r) return scene_project_source_fault(p, s, s->reads == READS_JSON ? "the answer is no JSON that can be read" : "the answer has too much in it");
    char trouble[320] = "";
    size_t taken = 0;
    char **values = (char **)argand_heap_zalloc(&p->allocator, (s->take_count + 1) * sizeof *values);
    r = values ? ARGAND_RESULT_OK : ARGAND_RESULT_ALLOCATION_FAILED;
    for (size_t i = 0; i < s->take_count && !r; i++) {
        const Take *t = &s->takes[i];
        const Field *f = &p->fields[t->to];
        const uint32_t at = find(j, 0, t->from);
        const ArgandJsonToken *token = at == ARGAND_JSON_NONE ? NULL : argand_json_token(j, at);
        const char *why = "it is not in the answer";
        if (token && token->type != ARGAND_JSON_NULL) {
            ArgandJson *own = NULL;
            if (t->each_count && token->type == ARGAND_JSON_ARRAY) r = gather(p, t, f, j, at, &own);
            if (!r) r = scene_project_value(p, f, own ? own : j, own ? 0 : at, true, &values[i], &why);
            argand_json_destroy(own);
            if (r == ARGAND_RESULT_ALLOCATION_FAILED) break;
            r = ARGAND_RESULT_OK;
        }
        if (values[i]) taken++;
        else if (!trouble[0]) snprintf(trouble, sizeof trouble, "%s: %s", t->from[0] ? t->from : "the answer", why);
    }
    argand_json_destroy(j);
    /* An answer that has none of it changes nothing. */
    const bool use = !r && (taken || !s->take_count);
    for (size_t i = 0; i < s->take_count && values; i++) {
        Field *f = &p->fields[s->takes[i].to];
        if (!use) { argand_heap_free(&p->allocator, values[i]); continue; }
        if (values[i]) {
            argand_heap_free(&p->allocator, f->next);
            f->next = values[i];
        }
        f->next_known = values[i] != NULL;
        p->waits = true;
    }
    argand_heap_free(&p->allocator, values);
    if (r) return r;
    if (!use) return scene_project_source_fault(p, s, trouble);
    s->arrived = true;
    s->last = p->now;
    r = scene_project_source_say(p, s, SOURCE_LIVE, trouble);
    if (!r) r = raise(p, s, "arrived");
    if (r || !s->webhook) return r;
    char name[PROJECT_PATH];
    snprintf(name, sizeof name, "/webhook/%s", s->id);
    return scene_project_give(p, name, 0, (ArgandByteView){0});
}
