/* Live data for a scene, described as data (<argand/scene_feed.h>). */
#include <argand/json.h>
#include <argand/scene_feed.h>
#include <argand/text.h>

#include "heap_internal.h"
#include "scene_internal.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h> /* struct tm and strftime only: the library reads no clock */

enum { FEED_HISTORY = 128, FEED_LINES = 32, FEED_LINE_BYTES = 512 };

typedef enum Source { WALK, SERIES, BARS, CLOCK, COUNTER, CYCLE, LOG, MESSAGES, FOLLOW, SOURCE_COUNT } Source;
static const char *const source_names[SOURCE_COUNT] = {"walk", "series", "bars", "clock", "counter", "cycle", "log", "messages", "follow"};

typedef struct Live {
    char op[32], id[64], field[48], from[64], format[48], member[24], mode[24];
    Source source;
    double min, max, step;
    ArgandTimeUs interval;
    int count, line_count, color_count;
    bool round, restart;
    bool on_change;               /* restart only where the value is not the one written before */
    char *lines[FEED_LINES], *colors[FEED_LINES];
    /* state */
    uint32_t seed, random;
    ArgandTimeUs next, last;
    bool started;
    double value, values[FEED_HISTORY];
    uint64_t tick;                /* writes so far */
    char *recent[FEED_HISTORY];   /* log: the lines written, newest first */
    char *written;                /* on_change: the value the scene took last, as JSON */
} Live;

struct ArgandSceneFeeds {
    ArgandAllocator allocator;
    ArgandSceneFeedOptions options;
    ArgandTimeUs ahead;           /* of the time run is called with: what the clock shows besides */
    Live *feed;
    size_t count;
    char error[300];
};

typedef struct Out { const ArgandAllocator *allocator; char *text; size_t count, capacity; bool failed; } Out;

static void put(Out *out, const char *text, size_t n)
{
    if (out->failed) return;
    if (out->count + n + 1 > out->capacity) {
        size_t capacity = out->capacity ? out->capacity * 2 : 1024;
        while (capacity < out->count + n + 1) capacity *= 2;
        char *grown = argand_heap_resize(out->allocator, out->text, capacity);
        if (!grown) { out->failed = true; return; }
        out->text = grown;
        out->capacity = capacity;
    }
    memcpy(out->text + out->count, text, n);
    out->count += n;
    out->text[out->count] = 0;
}

static void puts_(Out *out, const char *text) { put(out, text, strlen(text)); }

static void number(Out *out, double v)
{
    char text[48];
    if (v == floor(v) && fabs(v) < 1e15) snprintf(text, sizeof text, "%.0f", v);
    else snprintf(text, sizeof text, "%.4g", v);
    puts_(out, text);
}

static void string(Out *out, const char *text)
{
    puts_(out, "\"");
    for (const char *p = text; *p; ++p) {
        char escaped[8];
        if (*p == '"' || *p == '\\') { escaped[0] = '\\'; escaped[1] = *p; put(out, escaped, 2); }
        else if ((unsigned char)*p < 0x20) { snprintf(escaped, sizeof escaped, "\\u%04x", (unsigned char)*p); puts_(out, escaped); }
        else put(out, p, 1);
    }
    puts_(out, "\"");
}

/* ---- reading the list ---------------------------------------------------- */

/* A string member into out; absent is "" and allowed, a non-string or one too long is refused. */
static bool text_of(const ArgandJson *json, uint32_t at, const char *name, char *out, size_t capacity)
{
    out[0] = 0;
    const uint32_t member = argand_json_field(json, at, name);
    if (member == ARGAND_JSON_NONE) return true;
    return argand_json_token(json, member)->type == ARGAND_JSON_STRING && argand_json_string(json, member, out, capacity, NULL) == ARGAND_RESULT_OK;
}

static bool number_of(const ArgandJson *json, uint32_t at, const char *name, double fallback, double *out)
{
    *out = fallback;
    const uint32_t member = argand_json_field(json, at, name);
    if (member == ARGAND_JSON_NONE) return true;
    return argand_json_token(json, member)->type == ARGAND_JSON_NUMBER && argand_json_decimal(argand_json_span(json, member), out) == ARGAND_RESULT_OK;
}

static bool flag_of(const ArgandJson *json, uint32_t at, const char *name, bool *out)
{
    const uint32_t member = argand_json_field(json, at, name);
    *out = member != ARGAND_JSON_NONE && argand_json_token(json, member)->type == ARGAND_JSON_TRUE;
    return member == ARGAND_JSON_NONE || *out || argand_json_token(json, member)->type == ARGAND_JSON_FALSE;
}

static bool strings_of(ArgandSceneFeeds *feeds, const ArgandJson *json, uint32_t at, const char *name, char **out, int *count)
{
    *count = 0;
    const uint32_t list = argand_json_field(json, at, name);
    if (list == ARGAND_JSON_NONE) return true;
    if (argand_json_token(json, list)->type != ARGAND_JSON_ARRAY) return false;
    for (uint32_t item = argand_json_first(json, list); item != ARGAND_JSON_NONE; item = argand_json_after(json, list, item)) {
        char text[FEED_LINE_BYTES];
        size_t length = 0;
        if (*count == FEED_LINES || argand_json_token(json, item)->type != ARGAND_JSON_STRING ||
            argand_json_string(json, item, text, sizeof text, &length) != ARGAND_RESULT_OK || strlen(text) != length)
            return false;
        if (!(out[*count] = argand_heap_strndup(&feeds->allocator, text, length))) return false;
        ++*count;
    }
    return true;
}

/* What an entry wrote: gone with it, and when time goes back. */
static void forget(ArgandSceneFeeds *feeds, Live *f)
{
    for (int k = 0; k < FEED_HISTORY; ++k) { argand_heap_free(&feeds->allocator, f->recent[k]); f->recent[k] = NULL; }
    argand_heap_free(&feeds->allocator, f->written);
    f->written = NULL;
}

static void free_lines(ArgandSceneFeeds *feeds, Live *f)
{
    for (int k = 0; k < f->line_count; ++k) argand_heap_free(&feeds->allocator, f->lines[k]);
    for (int k = 0; k < f->color_count; ++k) argand_heap_free(&feeds->allocator, f->colors[k]);
    forget(feeds, f);
}

static bool read_entry(ArgandSceneFeeds *feeds, const ArgandJson *json, uint32_t at, Live *f, size_t position)
{
    if (argand_json_token(json, at)->type != ARGAND_JSON_OBJECT) return false;
    char source[24];
    double count, interval, seed;
    if (!text_of(json, at, "op", f->op, sizeof f->op) || !text_of(json, at, "id", f->id, sizeof f->id) ||
        !text_of(json, at, "field", f->field, sizeof f->field) || !text_of(json, at, "from", f->from, sizeof f->from) ||
        !text_of(json, at, "format", f->format, sizeof f->format) || !text_of(json, at, "member", f->member, sizeof f->member) ||
        !text_of(json, at, "mode", f->mode, sizeof f->mode) || !text_of(json, at, "source", source, sizeof source))
        return false;
    if (!f->op[0] || !f->id[0] || !f->field[0]) return false;
    f->source = SOURCE_COUNT;
    for (int k = 0; k < SOURCE_COUNT; ++k)
        if (!strcmp(source, source_names[k])) f->source = (Source)k;
    if (f->source == SOURCE_COUNT) return false;
    if (!number_of(json, at, "min", 0.0, &f->min) || !number_of(json, at, "max", 100.0, &f->max) ||
        !number_of(json, at, "step", 1.0, &f->step) || !number_of(json, at, "intervalUs", 500000.0, &interval) ||
        !number_of(json, at, "count", 24.0, &count) ||
        !number_of(json, at, "seed", (double)(position + 1) * 7919.0 + 17.0, &seed))
        return false;
    if (!(interval >= 0.0 && interval <= 3.6e12) || !(count > -1e9 && count < 1e9) || !(seed >= 0.0 && seed <= 4294967295.0))
        return false;
    f->interval = (ArgandTimeUs)interval < 16000 ? 16000 : (ArgandTimeUs)interval;
    f->count = (int)count;
    if (f->count < 1) f->count = 1;
    if (f->count > FEED_HISTORY) f->count = FEED_HISTORY;
    f->seed = (uint32_t)seed;
    const uint32_t restart = argand_json_field(json, at, "restart");
    f->on_change = restart != ARGAND_JSON_NONE && argand_json_token(json, restart)->type == ARGAND_JSON_STRING && argand_json_string_equal(json, restart, "change");
    if (!flag_of(json, at, "round", &f->round) || (!f->on_change && !flag_of(json, at, "restart", &f->restart))) return false;
    if (!strings_of(feeds, json, at, "lines", f->lines, &f->line_count) ||
        !strings_of(feeds, json, at, "colors", f->colors, &f->color_count))
        return false;
    if (!f->member[0]) snprintf(f->member, sizeof f->member, "label");
    if (!f->format[0]) snprintf(f->format, sizeof f->format, "%%H:%%M:%%S");
    return true;
}

ArgandResult scene_feeds_read(const ArgandAllocator *allocator, ArgandByteView text, const ArgandSceneFeedOptions *options, ArgandSceneFeeds **out, size_t *bad)
{
    ArgandAllocator a;
    if (bad) *bad = SIZE_MAX;
    if (!out || (!text.data && text.count) || !argand_allocator_get(allocator, &a)) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = NULL;
    ArgandJson *json = NULL;
    const ArgandJsonLimits limits = {.bytes = 4u << 20, .tokens = 1u << 18, .depth = 16};
    ArgandResult r = argand_json_parse(allocator, text, &limits, &json, NULL);
    if (r) return r == ARGAND_RESULT_ALLOCATION_FAILED ? r : ARGAND_RESULT_INVALID_ARGUMENT;
    if (argand_json_token(json, 0)->type != ARGAND_JSON_ARRAY) { argand_json_destroy(json); return ARGAND_RESULT_INVALID_ARGUMENT; }
    ArgandSceneFeeds *feeds = argand_heap_zalloc(&a, sizeof *feeds);
    size_t n = 0;
    for (uint32_t at = argand_json_first(json, 0); at != ARGAND_JSON_NONE; at = argand_json_after(json, 0, at)) ++n;
    if (feeds) {
        feeds->allocator = a;
        if (options) feeds->options = *options;
    }
    if (feeds && n && !(feeds->feed = argand_heap_zalloc(&a, n * sizeof *feeds->feed))) { argand_heap_free(&a, feeds); feeds = NULL; }
    if (!feeds) { argand_json_destroy(json); return ARGAND_RESULT_ALLOCATION_FAILED; }
    for (uint32_t at = argand_json_first(json, 0); at != ARGAND_JSON_NONE; at = argand_json_after(json, 0, at)) {
        Live *f = &feeds->feed[feeds->count];
        const bool ok = read_entry(feeds, json, at, f, feeds->count);
        ++feeds->count;
        if (!ok) {
            if (bad) *bad = feeds->count - 1;
            r = ARGAND_RESULT_INVALID_ARGUMENT;
            break;
        }
    }
    argand_json_destroy(json);
    if (r) { argand_scene_feeds_destroy(feeds); return r; }
    *out = feeds;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_scene_feeds_create(const ArgandAllocator *allocator, ArgandByteView text, const ArgandSceneFeedOptions *options, ArgandSceneFeeds **out)
{
    return scene_feeds_read(allocator, text, options, out, NULL);
}

void argand_scene_feeds_destroy(ArgandSceneFeeds *feeds)
{
    if (!feeds) return;
    ArgandAllocator a = feeds->allocator;
    for (size_t i = 0; i < feeds->count; ++i) free_lines(feeds, &feeds->feed[i]);
    argand_heap_free(&a, feeds->feed);
    argand_heap_free(&a, feeds);
}

size_t argand_scene_feeds_count(const ArgandSceneFeeds *feeds) { return feeds ? feeds->count : 0; }

const char *argand_scene_feeds_error(const ArgandSceneFeeds *feeds) { return feeds ? feeds->error : ""; }

/* ---- running ------------------------------------------------------------- */

static double random_of(Live *f)
{
    uint32_t x = f->random ? f->random : 0x9e3779b9u;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    f->random = x;
    return (double)(x >> 8) / 16777216.0;
}

static double walk(Live *f, double v)
{
    v += (random_of(f) * 2.0 - 1.0) * f->step;
    if (v < f->min) v = f->min + (f->min - v);
    if (v > f->max) v = f->max - (v - f->max);
    if (v < f->min) v = f->min;
    return f->round ? floor(v + 0.5) : v;
}

/* A template with every "#" replaced by a number. */
static void fill(Live *f, const char *line, char *out, size_t capacity)
{
    size_t n = 0;
    for (const char *p = line; *p && n + 24 < capacity; ++p) {
        if (*p != '#') { out[n++] = *p; continue; }
        const double v = f->min + random_of(f) * (f->max - f->min);
        n += (size_t)snprintf(out + n, capacity - n, "%.0f", v);
    }
    out[n] = 0;
}

static void member_text(const ArgandJson *json, uint32_t at, const char *name, char *out, size_t capacity)
{
    const uint32_t member = argand_json_field(json, at, name);
    if (member == ARGAND_JSON_NONE || argand_json_string(json, member, out, capacity, NULL) != ARGAND_RESULT_OK) out[0] = 0;
}

static double member_number(const ArgandJson *json, uint32_t at, const char *name, double fallback)
{
    double value;
    const uint32_t member = argand_json_field(json, at, name);
    return member != ARGAND_JSON_NONE && argand_json_decimal(argand_json_span(json, member), &value) == ARGAND_RESULT_OK ? value : fallback;
}

/* What the person did to an element: its live selection (the property-backed
 * state a snapshot keeps) and its typed text (an editor's saved state). */
static int selection(const ArgandAllocator *allocator, ArgandScene *scene, const char *id, char *typed, size_t capacity)
{
    ArgandJsonWriter *writer = NULL;
    ArgandJson *json = NULL;
    int selected = -1;
    if (typed) typed[0] = 0;
    if (argand_json_writer_create(allocator, 0, &writer) != ARGAND_RESULT_OK) return -1;
    const ArgandJsonLimits limits = {.bytes = 64u << 20, .tokens = 1u << 22, .depth = 64};
    if (argand_scene_snapshot(scene, writer) == ARGAND_RESULT_OK &&
        argand_json_parse(allocator, argand_json_writer_view(writer), &limits, &json, NULL) == ARGAND_RESULT_OK) {
        const uint32_t live = argand_json_field(json, 0, "live");
        const uint32_t saved = live == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_field(json, live, "saved");
        const uint32_t state = saved == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_field(json, saved, id);
        if (typed && state != ARGAND_JSON_NONE) member_text(json, state, "text", typed, capacity);
        const uint32_t elements = live == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_field(json, live, "elements");
        const uint32_t element = elements == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_field(json, elements, id);
        const uint32_t value = element == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_field(json, element, "selected");
        const uint32_t checked = element == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_field(json, element, "checked");
        if (value != ARGAND_JSON_NONE) selected = (int)member_number(json, element, "selected", -1.0);
        else if (checked != ARGAND_JSON_NONE) selected = argand_json_token(json, checked)->type == ARGAND_JSON_TRUE;
        else {
            /* Not moved yet: the authored selection. */
            const uint32_t list = argand_json_field(json, 0, "elements");
            for (uint32_t e = list == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_first(json, list); e != ARGAND_JSON_NONE; e = argand_json_after(json, list, e)) {
                char name[64];
                member_text(json, e, "id", name, sizeof name);
                if (strcmp(name, id)) continue;
                const uint32_t args = argand_json_field(json, e, "args");
                const uint32_t box = args == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_field(json, args, "checked");
                if (box != ARGAND_JSON_NONE) selected = argand_json_token(json, box)->type == ARGAND_JSON_TRUE;
                else if (args != ARGAND_JSON_NONE) selected = (int)member_number(json, args, "selected", 0.0);
            }
        }
    }
    argand_json_destroy(json);
    argand_json_writer_destroy(writer);
    return selected;
}

static void clock_text(const ArgandSceneFeeds *feeds, const Live *f, ArgandTimeUs now, char *line, size_t capacity)
{
    struct tm parts;
    memset(&parts, 0, sizeof parts);
    {
        /* Civil time from days since 1970, without the C library's clock or zone. */
        const int64_t total = feeds->options.wall_seconds + feeds->options.utc_offset_seconds + (int64_t)((now + feeds->ahead) / 1000000);
        int64_t days = total / 86400, seconds = total % 86400;
        if (seconds < 0) { seconds += 86400; --days; }
        parts.tm_hour = (int)(seconds / 3600);
        parts.tm_min = (int)(seconds / 60 % 60);
        parts.tm_sec = (int)(seconds % 60);
        parts.tm_wday = (int)(((days % 7) + 11) % 7);
        const int64_t z = days + 719468, era = (z >= 0 ? z : z - 146096) / 146097;
        const int64_t doe = z - era * 146097, yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
        const int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
        const int64_t day = doy - (153 * mp + 2) / 5 + 1, month = mp < 10 ? mp + 3 : mp - 9;
        const int64_t year = yoe + era * 400 + (month <= 2);
        parts.tm_year = (int)(year - 1900);
        parts.tm_mon = (int)(month - 1);
        parts.tm_mday = (int)day;
        static const int before[12] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
        const bool leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
        parts.tm_yday = before[month - 1] + (int)day - 1 + (leap && month > 2);
    }
    if (!strftime(line, capacity, f->format, &parts)) line[0] = 0;
}

static ArgandResult send(ArgandSceneFeeds *feeds, Live *f, ArgandScene *scene, ArgandTimeUs now)
{
    Out out = {.allocator = &feeds->allocator};
    puts_(&out, "{\"op\":");
    string(&out, f->op);
    puts_(&out, ",\"id\":");
    string(&out, f->id);
    puts_(&out, ",");
    string(&out, f->field);
    puts_(&out, ":");
    const size_t value_at = out.count;
    char line[FEED_LINE_BYTES];
    switch (f->source) {
    case WALK:
        f->value = f->tick ? walk(f, f->value) : (f->round ? floor((f->min + f->max) / 2 + 0.5) : (f->min + f->max) / 2);
        number(&out, f->value);
        break;
    case SERIES:
        if (!f->tick) {
            f->value = (f->min + f->max) / 2;
            for (int k = 0; k < f->count; ++k) f->values[k] = f->value = walk(f, f->value);
        } else {
            memmove(f->values, f->values + 1, (size_t)(f->count - 1) * sizeof f->values[0]);
            f->values[f->count - 1] = f->value = walk(f, f->value);
        }
        puts_(&out, "[");
        for (int k = 0; k < f->count; ++k) {
            puts_(&out, k ? ",{\"x\":" : "{\"x\":");
            number(&out, (double)(f->tick + (uint64_t)k));
            puts_(&out, ",\"y\":");
            number(&out, f->values[k]);
            puts_(&out, "}");
        }
        puts_(&out, "]");
        break;
    case BARS:
        puts_(&out, "[");
        for (int k = 0; k < f->count; ++k) {
            f->values[k] = f->tick ? walk(f, f->values[k]) : f->min + (f->max - f->min) * (0.3 + 0.5 * random_of(f));
            puts_(&out, k ? ",{\"y\":" : "{\"y\":");
            number(&out, f->values[k]);
            if (f->color_count) { puts_(&out, ",\"color\":"); string(&out, f->colors[k % f->color_count]); }
            puts_(&out, "}");
        }
        puts_(&out, "]");
        break;
    case CLOCK:
        clock_text(feeds, f, now, line, sizeof line);
        string(&out, line);
        break;
    case COUNTER:
        f->value = !f->tick ? f->min : f->value + f->step > f->max ? f->min : f->value + f->step;
        number(&out, f->value);
        break;
    case CYCLE:
        string(&out, f->line_count ? f->lines[f->tick % (uint64_t)f->line_count] : "");
        break;
    case LOG: {
        const int lines = f->tick ? 1 : f->count;
        for (int k = 0; k < lines && f->line_count; ++k) {
            fill(f, f->lines[(int)(random_of(f) * f->line_count) % f->line_count], line, sizeof line);
            argand_heap_free(&feeds->allocator, f->recent[FEED_HISTORY - 1]);
            memmove(f->recent + 1, f->recent, (FEED_HISTORY - 1) * sizeof f->recent[0]);
            f->recent[0] = argand_heap_strndup(&feeds->allocator, line, strlen(line));
            if (!f->recent[0]) out.failed = true;
        }
        char filter[128] = "";
        if (f->from[0]) (void)selection(argand_allocator_arg(&feeds->allocator), scene, f->from, filter, sizeof filter);
        puts_(&out, "[");
        int shown = 0;
        for (int k = 0; k < FEED_HISTORY && f->recent[k] && shown < f->count; ++k) {
            if (filter[0]) {
                bool found = false;
                for (const char *p = f->recent[k]; *p && !found; ++p) {
                    size_t i = 0;
                    while (filter[i] && p[i] && (p[i] | 0x20) == (filter[i] | 0x20)) ++i;
                    found = !filter[i];
                }
                if (!found) continue;
            }
            puts_(&out, shown++ ? ",{" : "{");
            string(&out, f->member);
            puts_(&out, ":");
            string(&out, f->recent[k]);
            puts_(&out, "}");
        }
        puts_(&out, "]");
        break;
    }
    case MESSAGES: {
        char head[96];
        puts_(&out, "[{\"id\":");
        number(&out, (double)(f->tick + 1));
        puts_(&out, ",\"text\":");
        if (f->line_count) fill(f, f->lines[f->tick % (uint64_t)f->line_count], line, sizeof line);
        else line[0] = 0;
        string(&out, line);
        snprintf(head, sizeof head, ",\"mode\":\"%s\",\"durationUs\":%lld}]", f->mode[0] ? f->mode : "fade",
                 (long long)(f->interval * 9 / 10));
        puts_(&out, head);
        break;
    }
    case FOLLOW:
    default: {
        const int k = selection(argand_allocator_arg(&feeds->allocator), scene, f->from, NULL, 0);
        const char *chosen = k >= 0 && k < f->line_count ? f->lines[k] : "";
        double value;
        if (!strcmp(chosen, "true") || !strcmp(chosen, "false")) puts_(&out, chosen);
        else if (chosen[0] && argand_json_decimal((ArgandByteView){chosen, strlen(chosen)}, &value) == ARGAND_RESULT_OK) number(&out, value);
        else string(&out, chosen);
        break;
    }
    }
    /* The value as written, kept for the next one to be compared with. */
    char *value = NULL;
    bool changed = false;
    if (f->on_change && !out.failed) {
        changed = !f->written || strlen(f->written) != out.count - value_at || memcmp(f->written, out.text + value_at, out.count - value_at);
        if (changed && !(value = argand_heap_strndup(&feeds->allocator, out.text + value_at, out.count - value_at))) out.failed = true;
    }
    if (f->restart || changed) {
        char start[48];
        snprintf(start, sizeof start, ",\"startUs\":%lld", (long long)now);
        puts_(&out, start);
    }
    puts_(&out, "}");
    ++f->tick;
    if (out.failed) { argand_heap_free(&feeds->allocator, out.text); argand_heap_free(&feeds->allocator, value); return ARGAND_RESULT_ALLOCATION_FAILED; }
    const ArgandResult r = argand_scene_command(scene, (ArgandByteView){out.text, out.count});
    argand_heap_free(&feeds->allocator, out.text);
    if (changed) {
        /* Refused (the element is hidden, say), the value was not shown: the next one starts. */
        argand_heap_free(&feeds->allocator, f->written);
        f->written = r == ARGAND_RESULT_OK ? value : NULL;
        if (r != ARGAND_RESULT_OK) argand_heap_free(&feeds->allocator, value);
    }
    return r;
}

void scene_feeds_clock(ArgandSceneFeeds *feeds, const ArgandSceneFeedOptions *clock, ArgandTimeUs ahead)
{
    if (feeds->ahead == ahead && feeds->options.wall_seconds == clock->wall_seconds && feeds->options.utc_offset_seconds == clock->utc_offset_seconds) return;
    feeds->options = *clock;
    feeds->ahead = ahead;
    /* What a clock shows is wrong now, however long its interval is. */
    for (size_t i = 0; i < feeds->count; ++i) if (feeds->feed[i].source == CLOCK) feeds->feed[i].next = feeds->feed[i].last;
}

ArgandResult argand_scene_feeds_run(ArgandSceneFeeds *feeds, ArgandScene *scene, ArgandTimeUs now)
{
    if (!feeds || !scene) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandResult status = ARGAND_RESULT_OK;
    feeds->error[0] = 0;
    for (size_t i = 0; i < feeds->count; ++i) {
        Live *f = &feeds->feed[i];
        if (f->started && now < f->last) {
            /* Time went back: start over, the same way. */
            f->started = false;
            f->tick = 0;
            forget(feeds, f);
        }
        if (!f->started) { f->started = true; f->random = f->seed * 2654435761u + 1u; f->next = now; }
        f->last = now;
        if (now < f->next) continue;
        /* The slots stay on the interval's grid however late a frame comes, and the ones a long
         * frame passed are dropped, not written in a burst. */
        f->next += ((now - f->next) / f->interval + 1) * f->interval;
        const ArgandResult r = send(feeds, f, scene, now);
        if (r != ARGAND_RESULT_OK && status == ARGAND_RESULT_OK) {
            status = r;
            snprintf(feeds->error, sizeof feeds->error, "%s.%s: %s", f->id, f->field, argand_scene_error(scene));
        }
    }
    return status;
}
