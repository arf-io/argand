/* Mock data (docs/PROJECTS.md): values for the shared fields that a connection or the program
 * sets, worked out from the seed, the field's id and the time, and from nothing else. A value is that of a step of time, so
 * it is the same at any frame rate and after a jump, and in every language; the arithmetic is the library's own. */
#include "scene_project_internal.h"

#include "json_internal.h"

#include <argand/numeric.h>

#include <math.h>
#include <stdio.h>
#include <string.h>

enum { SECOND = 1000000, MOCK_ROWS = 8, MOCK_NUMBERS = 24, MISSING_US = 3 * SECOND, LATE_US = 60 * SECOND };

const char *const scene_project_cases[CASE_COUNT] = {"everyday", "empty", "one", "long", "wide", "missing", "late", "huge", "below-zero", "error", "burst"};

/* ---- chance that can be asked for any moment ---- */

static uint64_t mix(uint64_t x)
{
    x ^= x >> 30; x *= UINT64_C(0xbf58476d1ce4e5b9);
    x ^= x >> 27; x *= UINT64_C(0x94d049bb133111eb);
    return x ^ x >> 31;
}
static uint64_t start_of(uint32_t seed, const char *id)
{
    uint64_t h = UINT64_C(0xcbf29ce484222325);
    for (; *id; id++) h = (h ^ (unsigned char)*id) * UINT64_C(0x100000001b3);
    return mix(h + seed * UINT64_C(0x9e3779b97f4a7c15));
}
static uint64_t within(uint64_t base, uint64_t part) { return mix(base + (part + 1) * UINT64_C(0x9e3779b97f4a7c15)); }
/* From 0 up to 1. */
static double chance(uint64_t base, int64_t at) { return (double)(within(base, (uint64_t)at) >> 11) * (1.0 / 9007199254740992.0); }
/* The same, going smoothly from one whole number to the next. */
static double smooth(uint64_t base, double x)
{
    const double whole = floor(x), way = x - whole;
    const double a = chance(base, (int64_t)whole), b = chance(base, (int64_t)whole + 1);
    return a + (b - a) * way * way * (3 - 2 * way);
}

/* ---- numbers ---- */

/* What is past an end comes back from it. */
static double fold(double v, double low, double high)
{
    if (!(high > low)) return low;
    if (v < low) v = low + (low - v);
    if (v > high) v = high - (v - high);
    return v < low ? low : v > high ? high : v;
}
static double rounded(double v, int decimals)
{
    double unit = 1;
    while (decimals-- > 0) unit *= 10;
    const double scaled = v * unit;
    return fabs(scaled) < 9007199254740992.0 ? floor(scaled + 0.5) / unit : v;
}

typedef struct Range { double low, high, middle, reach; int decimals; } Range;

/* Without a lowest or a highest it stays about as far from its first value as that is from zero. */
static Range range_about(double first, double low, double high, double wild)
{
    const double room = fabs(first) > 1 ? fabs(first) : 50;
    Range r = {low > -ARGAND_DATA_NUMBER_LIMIT ? low : (high < first ? high : first) - room,
               high < ARGAND_DATA_NUMBER_LIMIT ? high : (low > first ? low : first) + room, 0, 0, 0};
    const double span = r.high - r.low;
    r.middle = first >= r.low && first <= r.high ? first : (r.low + r.high) / 2;
    r.reach = span * (0.05 + 0.45 * wild);
    r.decimals = span >= 20 ? 0 : span >= 2 ? 1 : 3;
    return r;
}

/* Seconds in which it goes from one end of its way to the other, about. */
static double pace(double wild) { return 20 - 17.5 * wild; }

static double number_at(uint64_t base, MockMoves moves, double wild, const Range *r, double seconds)
{
    const double turn = seconds / pace(wild);
    double v = r->middle;
    switch (moves) {
    case MOVES_STEADY: case MOVES_RECORDED: break;
    case MOVES_WANDERS: case MOVES_LIKE_RECORDED:
        v += (0.75 * smooth(base, turn) + 0.25 * smooth(within(base, 1), 2.7 * turn) - 0.5) * 4 * r->reach;
        break;
    case MOVES_WAVES: {
        /* The part of a turn alone, so that a long time loses nothing. */
        const double part = turn / 3 + chance(base, 0);
        v += argand_sin((part - floor(part)) * 6.283185307179586) * r->reach;
        break;
    }
    case MOVES_STEPS: v += (chance(base, (int64_t)floor(turn * 2)) - 0.5) * 4 * r->reach; break;
    }
    return rounded(fold(v, r->low, r->high), r->decimals);
}

/* Which of so many: held for a while, and in their order when it goes in waves. */
static size_t pick(uint64_t base, MockMoves moves, double wild, double seconds, size_t count)
{
    const int64_t block = (int64_t)floor(seconds / pace(wild) * 2);
    return moves == MOVES_WAVES ? (size_t)((uint64_t)block % count) : (size_t)(chance(base, block) * (double)count);
}

/* A server does not know the limits of the field. */
static double awkward(double v, MockCase which, const Range *r, double highest, uint64_t part)
{
    if (which == CASE_BELOW_ZERO) return -fabs(v) - 1;
    if (which != CASE_HUGE) return v;
    const double high = highest < ARGAND_DATA_NUMBER_LIMIT ? highest : (fabs(r->high) > 1 ? fabs(r->high) : 1) * 1000;
    return part % 3 == 0 ? high : part % 3 == 1 ? (high > 0 ? high * 10 : fabs(high) * 10 + 1) : ARGAND_DATA_NUMBER_LIMIT;
}

/* ---- words ---- */

static const char *const messages[] = {
    "All is well", "The first of them is back", "Nothing new, and that is good news", "Somebody left the lights on",
    "Two came in and one went out", "It took a little longer than usual", "The coffee is ready", "Everything is where it was",
    "One more is on its way", "Quiet on all sides", "The count is right again", "Asked twice, answered once"
};
static const char *const words[] = {"Marigold", "Kingfisher", "Old Ben", "Second Wind", "Lantern", "Thistle", "Juniper", "Half Past", "Pebble", "Moonraker", "Clover", "Tin Whistle"};
/* Letters of two cells and of none, letters with marks, and pictures. */
static const char *const wide[] = {
    "\xe6\xb8\xaf\xe3\x81\xae\xe9\xa2\xa8\xe3\x81\xaf\xe5\xbc\xb7\xe3\x81\x84", "\xe4\xbb\x8a\xe5\xa4\xa9\xe6\xb2\xa1\xe6\x9c\x89\xe6\x96\xb0\xe6\xb6\x88\xe6\x81\xaf",
    "P\xc5\x99\xc3\xadli\xc5\xa1 \xc5\xbelu\xc5\xa5ou\xc4\x8dk\xc3\xbd k\xc5\xaf\xc5\x88", "Cafe\xcc\x81 a\xcc\x8angstro\xcc\x88m", "\xe2\x9b\xb5 \xf0\x9f\x8c\x8a \xf0\x9f\x91\xa9\xe2\x80\x8d\xf0\x9f\x9a\x80",
    "\xed\x95\xad\xea\xb5\xac \xec\x86\x8c\xec\x8b\x9d", "\xce\x9f \xce\xac\xce\xbd\xce\xb5\xce\xbc\xce\xbf\xcf\x82"
};
static const char longest_word[] = "Donaudampfschifffahrtsgesellschaftskapitaensmuetzenabzeichenfabrik";
#define COUNT(list) (sizeof(list) / sizeof *(list))

static ArgandResult write_long(ArgandSceneProject *p, ArgandJsonWriter *w, size_t bytes)
{
    char *text = (char *)argand_heap_alloc(&p->allocator, bytes + 1);
    if (!text) return ARGAND_RESULT_ALLOCATION_FAILED;
    for (size_t i = 0; i < bytes; i++) text[i] = longest_word[i % (sizeof longest_word - 1)];
    argand_json_write_string(w, (ArgandByteView){text, bytes});
    argand_heap_free(&p->allocator, text);
    return ARGAND_RESULT_OK;
}

/* ---- one field ---- */

typedef struct Making { ArgandSceneProject *p; const Field *f; const ArgandJson *first; ArgandJsonWriter *w; uint64_t base; int64_t step; double seconds; } Making;

static Range range_of(const Making *q, double first, bool own)
{
    const Field *f = q->f;
    Range r = range_about(first, own ? f->mock.low : -ARGAND_DATA_NUMBER_LIMIT, own ? f->mock.high : ARGAND_DATA_NUMBER_LIMIT, f->mock.wild);
    if (own && f->decimals >= 0) r.decimals = f->decimals;
    return r;
}

/* A list goes on at its end, and what was at its beginning leaves. */
static void write_numbers(const Making *q)
{
    const Field *f = q->f;
    const uint32_t have = argand_json_token(q->first, 0)->count;
    size_t n = have ? have : f->longest < MOCK_NUMBERS ? f->longest : MOCK_NUMBERS;
    if (q->p->mock_case == CASE_EMPTY) n = 0;
    if (q->p->mock_case == CASE_ONE) n = 1;
    double middle = 0;
    for (uint32_t i = argand_json_first(q->first, 0); i != ARGAND_JSON_NONE; i = argand_json_after(q->first, 0, i)) middle += argand_json_token(q->first, i)->number / have;
    const Range r = range_of(q, have ? middle : f->mock.low > 0 ? f->mock.low : f->mock.high < 0 ? f->mock.high : 0, true);
    uint32_t item = argand_json_first(q->first, 0);
    argand_json_write_begin(q->w, '[');
    for (size_t i = 0; i < n; i++) {
        const int64_t step = q->step - (int64_t)(n - 1 - i);
        double v = f->mock.moves == MOVES_STEADY && item != ARGAND_JSON_NONE ? argand_json_token(q->first, item)->number
                 : number_at(q->base, f->mock.moves, f->mock.wild, &r, (double)step * ((double)f->mock.every / SECOND));
        scene_project_put_number(q->w, awkward(v, q->p->mock_case, &r, f->high, (uint64_t)step));
        if (item != ARGAND_JSON_NONE) item = argand_json_after(q->first, 0, item);
    }
    argand_json_write_end(q->w);
}

static ArgandResult write_table(const Making *q)
{
    const Field *f = q->f;
    const MockCase which = q->p->mock_case;
    const uint32_t have = argand_json_token(q->first, 0)->count;
    size_t rows = have ? have : f->longest < MOCK_ROWS ? f->longest : MOCK_ROWS;
    if (which == CASE_EMPTY) rows = 0;
    if (which == CASE_ONE) rows = 1;
    uint32_t row = argand_json_first(q->first, 0);
    ArgandResult r = ARGAND_RESULT_OK;
    argand_json_write_begin(q->w, '[');
    for (size_t i = 0; i < rows && !r; i++) {
        uint32_t cell = row == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_first(q->first, row);
        argand_json_write_begin(q->w, '[');
        for (size_t c = 0; c < f->column_count && !r; c++) {
            const uint64_t base = within(q->base, i * PROJECT_COLUMNS + c);
            const ArgandJsonToken *had = cell == ARGAND_JSON_NONE ? NULL : argand_json_token(q->first, cell);
            if (f->column_kinds[c] == FIELD_NUMBER) {
                const double first = had ? had->number : 10 + floor(chance(base, -1) * 80);
                const Range range = range_of(q, first, false);
                const double v = f->mock.moves == MOVES_STEADY ? first : number_at(base, f->mock.moves, f->mock.wild, &range, q->seconds);
                scene_project_put_number(q->w, awkward(v, which, &range, ARGAND_DATA_NUMBER_LIMIT, i + c));
            } else if (f->column_kinds[c] == FIELD_YES_NO) {
                argand_json_write_bool(q->w, f->mock.moves == MOVES_STEADY && had ? had->type == ARGAND_JSON_TRUE : pick(base, f->mock.moves, f->mock.wild, q->seconds, 2) == 1);
            } else if (which == CASE_LONG) {
                const size_t most = PROJECT_TABLE * 3 / 4 / (rows * f->column_count);
                r = write_long(q->p, q->w, most < 240 ? most : 240);
            } else if (which == CASE_WIDE) argand_json_write_text(q->w, wide[(i + c) % COUNT(wide)]);
            else if (had) argand_json_write_raw(q->w, argand_json_span(q->first, cell));
            else argand_json_write_text(q->w, words[(size_t)(chance(q->base, (int64_t)c) * COUNT(words) + (double)i) % COUNT(words)]);
            if (had) cell = argand_json_after(q->first, row, cell);
        }
        argand_json_write_end(q->w);
        if (row != ARGAND_JSON_NONE) row = argand_json_after(q->first, 0, row);
    }
    argand_json_write_end(q->w);
    return r;
}

static ArgandResult write_value(const Making *q)
{
    const Field *f = q->f;
    const Mock *m = &f->mock;
    const MockCase which = q->p->mock_case;
    const ArgandByteView first = {f->first, strlen(f->first)};
    if (which == CASE_ERROR) return argand_json_write_raw(q->w, first), ARGAND_RESULT_OK;
    /* The cases that speak of texts and lists have what a recording holds wait. */
    const bool plain = which == CASE_EVERYDAY || which == CASE_MISSING || which == CASE_LATE || which == CASE_BURST;
    if (m->take_count && plain && (m->moves == MOVES_RECORDED || f->kind != FIELD_NUMBER)) {
        size_t take = m->moves == MOVES_RECORDED ? (size_t)(q->step % (int64_t)m->take_count) : pick(q->base, m->moves, m->wild, q->seconds, m->take_count);
        argand_json_write_raw(q->w, (ArgandByteView){m->takes[take].text, strlen(m->takes[take].text)});
        return ARGAND_RESULT_OK;
    }
    const bool steady = m->moves == MOVES_STEADY;
    switch (f->kind) {
    case FIELD_NUMBER: {
        const Range r = range_of(q, argand_json_token(q->first, 0)->number, true);
        const double v = steady ? argand_json_token(q->first, 0)->number : number_at(q->base, m->moves, m->wild, &r, q->seconds);
        scene_project_put_number(q->w, awkward(v, which, &r, f->high, (uint64_t)q->step));
        return ARGAND_RESULT_OK;
    }
    case FIELD_TEXT:
        if (which == CASE_EMPTY) argand_json_write_text(q->w, "");
        else if (which == CASE_LONG) return write_long(q->p, q->w, f->longest);
        else if (which == CASE_WIDE) argand_json_write_text(q->w, wide[(uint64_t)q->step % COUNT(wide)]);
        else if (steady) argand_json_write_raw(q->w, first);
        else argand_json_write_text(q->w, messages[pick(q->base, m->moves, m->wild, q->seconds, COUNT(messages))]);
        return ARGAND_RESULT_OK;
    case FIELD_YES_NO:
        if (steady) argand_json_write_raw(q->w, first);
        else argand_json_write_bool(q->w, pick(q->base, m->moves, m->wild, q->seconds, 2) == 1);
        return ARGAND_RESULT_OK;
    case FIELD_ONE_OF: {
        size_t at = steady ? f->choice_count : pick(q->base, m->moves, m->wild, q->seconds, f->choice_count);
        for (size_t i = 0; i < f->choice_count && which == CASE_LONG; i++) if (at >= f->choice_count || strlen(f->choices[i]) > strlen(f->choices[at])) at = i;
        if (at < f->choice_count) argand_json_write_text(q->w, f->choices[at]);
        else argand_json_write_raw(q->w, first);
        return ARGAND_RESULT_OK;
    }
    case FIELD_NUMBERS: write_numbers(q); return ARGAND_RESULT_OK;
    case FIELD_TABLE: return write_table(q);
    }
    return ARGAND_RESULT_INVALID_ARGUMENT;
}

/* What the field has at this step waits to be put into the store. */
static ArgandResult make(ArgandSceneProject *p, Field *f, int64_t step, ArgandTimeUs at)
{
    const ArgandAllocator *allocator = argand_allocator_arg(&p->allocator);
    const ArgandJsonLimits limits = {.bytes = PROJECT_TABLE * 2, .tokens = 65536};
    ArgandJson *first = NULL, *j = NULL;
    char *next = NULL;
    const char *why;
    ArgandResult r = argand_json_parse(allocator, (ArgandByteView){f->first, strlen(f->first)}, &limits, &first, NULL);
    argand_json_writer_reset(p->out);
    if (!r) r = write_value(&(Making){p, f, first, p->out, start_of(p->mock_seed, f->id), step, (double)at / SECOND});
    if (!r) r = argand_json_writer_status(p->out);
    if (!r) r = argand_json_parse(allocator, argand_json_writer_view(p->out), &limits, &j, NULL);
    if (!r) r = scene_project_value(p, f, j, 0, true, &next, &why);
    argand_json_destroy(first);
    argand_json_destroy(j);
    if (r) return scene_project_fail(p, r, f->id, "Mock data for it could not be made");
    argand_heap_free(&p->allocator, f->next);
    f->next = next;
    f->mock.step = step;
    p->waits = true;
    return ARGAND_RESULT_OK;
}

/* ---- a frame ---- */

/* The step a time is in, and when that began. */
static int64_t step_at(const ArgandSceneProject *p, const Mock *m, ArgandTimeUs t, ArgandTimeUs *begin)
{
    /* The nearest sixtieth: a frame's time in whole microseconds is a little before or after it, and each is to have its own. */
    if (p->mock_case == CASE_BURST) { *begin = t; return (int64_t)((t * 60 + SECOND / 2) / SECOND); }
    if (m && m->moves == MOVES_RECORDED && m->take_count) {
        const uint64_t round = t / m->length, in = t % m->length;
        size_t take = 0;
        while (take + 1 < m->take_count && m->takes[take + 1].at <= in) take++;
        *begin = round * m->length + (take ? m->takes[take].at : 0);
        return (int64_t)(round * m->take_count + take);
    }
    const uint64_t every = m ? m->every : p->mock_every;
    *begin = t / every * every;
    return (int64_t)(t / every);
}

ArgandResult scene_project_mock_run(ArgandSceneProject *p)
{
    if (!p->mock_on) return ARGAND_RESULT_OK;
    const ArgandTimeUs t = p->mock_case == CASE_LATE ? p->now / LATE_US * LATE_US : p->now;
    size_t covered = 0, nth = 0;
    for (size_t i = 0; i < p->field_count; i++) covered += p->fields[i].mock.covers;
    ArgandResult r = ARGAND_RESULT_OK;
    bool news[PROJECT_FIELDS] = {false};
    ArgandTimeUs begins[PROJECT_FIELDS] = {0};
    for (size_t i = 0; i < p->field_count && !r; i++) {
        Field *f = &p->fields[i];
        if (!f->mock.covers) continue;
        const int64_t step = step_at(p, &f->mock, t, &begins[i]);
        const int known = p->mock_case != CASE_ERROR && (p->mock_case != CASE_MISSING || p->now / MISSING_US % covered != nth);
        nth++;
        if (step != f->mock.step) { news[i] = true; r = make(p, f, step, begins[i]); }
        if (known == f->mock.known) continue;
        f->next_known = f->mock.known = known;
        p->waits = true;
    }
    for (size_t i = 0; i < p->source_count && !r; i++) {
        Source *s = &p->sources[i];
        ArgandTimeUs last = 0;
        uint64_t every = s->take_count ? UINT64_MAX : p->mock_every;
        bool came = false;
        if (!s->take_count || p->mock_case == CASE_ERROR) {
            const int64_t step = step_at(p, NULL, t, &last);
            came = step != s->mock_step;
            s->mock_step = step;
        } else for (size_t k = 0; k < s->take_count; k++) {
            const int to = s->takes[k].to;
            came |= news[to];
            if (begins[to] > last) last = begins[to];
            if (p->fields[to].mock.every < every) every = p->fields[to].mock.every;
        }
        if (p->mock_case == CASE_ERROR) { if (came) r = scene_project_source_fault(p, s, "the server answered 503"); continue; }
        if (came) {
            s->arrived = true;
            s->last = last;
            r = scene_project_source_say(p, s, SOURCE_MOCK, NULL);
            if (!r) r = scene_project_source_arrived(p, s);
        }
        if (!r && p->mock_case == CASE_LATE && s->state == SOURCE_MOCK && p->now - s->last > 2 * every) r = scene_project_source_say(p, s, SOURCE_LATE, "nothing new came for twice the time it should take");
    }
    return r;
}

/* ---- on and off ---- */

void scene_project_mock_anew(ArgandSceneProject *p)
{
    for (size_t i = 0; i < p->field_count; i++) { p->fields[i].mock.step = -1; p->fields[i].mock.known = -1; }
    for (size_t i = 0; i < p->source_count; i++) p->sources[i].mock_step = -1;
}

/* What a field had before mock data waits for it: that of the program, or its first value. */
static ArgandResult before(ArgandSceneProject *p, Field *f)
{
    const char *text = f->mock.under ? f->mock.under : f->first;
    char *next = scene_project_copy(p, (ArgandByteView){text, strlen(text)});
    if (!next) return ARGAND_RESULT_ALLOCATION_FAILED;
    argand_heap_free(&p->allocator, f->next);
    f->next = next;
    f->next_known = f->mock.under_known;
    p->waits = true;
    return ARGAND_RESULT_OK;
}

bool scene_project_mock_covers(const ArgandSceneProject *p)
{
    for (size_t i = 0; i < p->field_count; i++) if (p->fields[i].mock.covers) return true;
    return false;
}

ArgandResult argand_scene_project_mock(ArgandSceneProject *p, const char *name, uint32_t seed)
{
    if (!p) return ARGAND_RESULT_INVALID_ARGUMENT;
    p->error[0] = 0;
    int which = p->mock_said_case;
    if (name && *name) {
        for (which = 0; which < CASE_COUNT && strcmp(name, scene_project_cases[which]);) which++;
        if (which == CASE_COUNT) {
            char why[256] = "It is no case of mock data; there are";
            for (int i = 0; i < CASE_COUNT; i++) { strcat(why, i ? ", " : " "); strcat(why, scene_project_cases[i]); }
            return scene_project_fail(p, ARGAND_RESULT_INVALID_ARGUMENT, name, why);
        }
    }
    if (!name && !p->mock_on) return ARGAND_RESULT_OK;
    if (name && !scene_project_mock_covers(p))
        return scene_project_fail(p, ARGAND_RESULT_INVALID_ARGUMENT, "mock", "There is nothing to make up: no shared field gets its data from a connection, and none of the program's says how");
    ArgandResult r = ARGAND_RESULT_OK;
    for (size_t i = 0; i < p->field_count && !r; i++) {
        Field *f = &p->fields[i];
        if (!f->mock.covers) continue;
        if (!name) { r = before(p, f); continue; }
        if (p->mock_on || f->by != BY_PROGRAM) continue;
        /* What the program set is there again when mock data goes off. */
        const char *has = f->next ? f->next : f->text;
        char *under = scene_project_copy(p, (ArgandByteView){has, strlen(has)});
        if (!under) return scene_project_fail(p, ARGAND_RESULT_ALLOCATION_FAILED, f->id, "There is no memory for it");
        argand_heap_free(&p->allocator, f->mock.under);
        f->mock.under = under;
        f->mock.under_known = f->next_known >= 0 ? f->next_known : f->known;
    }
    /* Neither what came from outside nor what was made up counts for the other. */
    for (size_t i = 0; i < p->source_count && !r && (!name || !p->mock_on || which == CASE_ERROR || p->mock_case == CASE_ERROR); i++)
        r = scene_project_source_forget(p, &p->sources[i]);
    if (r) return scene_project_fail(p, r, "mock", "There is no memory for it");
    p->mock_on = name != NULL;
    p->mock_case = (MockCase)which;
    p->mock_seed = seed ? seed : p->mock_said_seed;
    scene_project_mock_anew(p);
    return ARGAND_RESULT_OK;
}

const char *argand_scene_project_mocking(const ArgandSceneProject *p) { return p && p->mock_on ? scene_project_cases[p->mock_case] : NULL; }
