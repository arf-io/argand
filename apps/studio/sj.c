#include "sj.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void sj_put(SjBuffer *buffer, const char *text, size_t count)
{
    if (buffer->failed) return;
    if (buffer->count + count + 1 > buffer->capacity) {
        size_t capacity = buffer->capacity ? buffer->capacity * 2 : 256;
        while (capacity < buffer->count + count + 1) capacity *= 2;
        char *grown = realloc(buffer->text, capacity);
        if (!grown) { buffer->failed = true; return; }
        buffer->text = grown;
        buffer->capacity = capacity;
    }
    memcpy(buffer->text + buffer->count, text, count);
    buffer->count += count;
    buffer->text[buffer->count] = 0;
}

void sj_puts(SjBuffer *buffer, const char *text) { sj_put(buffer, text, strlen(text)); }

void sj_printf(SjBuffer *buffer, const char *format, ...)
{
    char stack[512];
    va_list args;
    va_start(args, format);
    const int count = vsnprintf(stack, sizeof stack, format, args);
    va_end(args);
    if (count < 0) { buffer->failed = true; return; }
    if ((size_t)count < sizeof stack) { sj_put(buffer, stack, (size_t)count); return; }
    char *heap = malloc((size_t)count + 1);
    if (!heap) { buffer->failed = true; return; }
    va_start(args, format);
    vsnprintf(heap, (size_t)count + 1, format, args);
    va_end(args);
    sj_put(buffer, heap, (size_t)count);
    free(heap);
}

void sj_put_string(SjBuffer *buffer, const char *utf8)
{
    sj_put(buffer, "\"", 1);
    for (const unsigned char *p = (const unsigned char *)utf8; *p; ++p) {
        if (*p == '"' || *p == '\\') { char pair[2] = {'\\', (char)*p}; sj_put(buffer, pair, 2); }
        else if (*p == '\n') sj_put(buffer, "\\n", 2);
        else if (*p == '\t') sj_put(buffer, "\\t", 2);
        else if (*p < 0x20) sj_printf(buffer, "\\u%04x", *p);
        else sj_put(buffer, (const char *)p, 1);
    }
    sj_put(buffer, "\"", 1);
}

char *sj_take(SjBuffer *buffer)
{
    char *text = buffer->failed ? NULL : buffer->text ? buffer->text : sj_dup("");
    if (buffer->failed) free(buffer->text);
    memset(buffer, 0, sizeof *buffer);
    return text;
}

char *sj_dup(const char *text)
{
    const size_t n = strlen(text);
    char *copy = malloc(n + 1);
    if (copy) memcpy(copy, text, n + 1);
    return copy;
}

const ArgandJsonLimits sj_limits = {.bytes = 64u << 20, .tokens = 1u << 22, .depth = 64};

static ArgandJson *parse(const char *json)
{
    ArgandJson *parsed = NULL;
    if (!json || argand_json_parse(NULL, (ArgandByteView){json, strlen(json)}, &sj_limits, &parsed, NULL) != ARGAND_RESULT_OK) return NULL;
    return parsed;
}

bool sj_valid(const char *json)
{
    ArgandJson *parsed = parse(json);
    argand_json_destroy(parsed);
    return parsed != NULL;
}

static char *span_dup(const ArgandJson *json, uint32_t index)
{
    const ArgandByteView span = argand_json_span(json, index);
    char *copy = malloc(span.count + 1);
    if (!copy) return NULL;
    memcpy(copy, span.data, span.count);
    copy[span.count] = 0;
    return copy;
}

/* The first path segment; rest points past the dot or to the end. */
static size_t head(const char *path, const char **rest)
{
    const char *dot = strchr(path, '.');
    *rest = dot ? dot + 1 : path + strlen(path);
    return dot ? (size_t)(dot - path) : strlen(path);
}

static uint32_t child(const ArgandJson *json, uint32_t at, const char *name, size_t length)
{
    char segment[128];
    if (length >= sizeof segment) return ARGAND_JSON_NONE;
    memcpy(segment, name, length);
    segment[length] = 0;
    const ArgandJsonToken *token = argand_json_token(json, at);
    if (token->type == ARGAND_JSON_OBJECT) return argand_json_field(json, at, segment);
    if (token->type != ARGAND_JSON_ARRAY) return ARGAND_JSON_NONE;
    char *end;
    const long wanted = strtol(segment, &end, 10);
    if (*end || wanted < 0) return ARGAND_JSON_NONE;
    long i = 0;
    for (uint32_t item = argand_json_first(json, at); item != ARGAND_JSON_NONE; item = argand_json_after(json, at, item), ++i)
        if (i == wanted) return item;
    return ARGAND_JSON_NONE;
}

char *sj_get(const char *json, const char *path)
{
    ArgandJson *parsed = parse(json);
    if (!parsed) return NULL;
    uint32_t at = 0;
    while (*path && at != ARGAND_JSON_NONE) {
        const char *rest;
        const size_t length = head(path, &rest);
        at = child(parsed, at, path, length);
        path = rest;
    }
    char *value = at == ARGAND_JSON_NONE ? NULL : span_dup(parsed, at);
    argand_json_destroy(parsed);
    return value;
}

char *sj_member(const char *json, const char *name)
{
    ArgandJson *parsed = json ? parse(json) : NULL;
    if (!parsed) return NULL;
    const uint32_t at = argand_json_field(parsed, 0, name);
    char *value = at == ARGAND_JSON_NONE ? NULL : span_dup(parsed, at);
    argand_json_destroy(parsed);
    return value;
}

static void write_new(SjBuffer *out, const char *path, const char *value)
{
    if (!*path) { sj_puts(out, value); return; }
    const char *rest;
    const size_t length = head(path, &rest);
    char segment[128];
    if (length >= sizeof segment) { out->failed = true; return; }
    memcpy(segment, path, length);
    segment[length] = 0;
    sj_puts(out, "{");
    sj_put_string(out, segment);
    sj_puts(out, ":");
    write_new(out, rest, value);
    sj_puts(out, "}");
}

static void write_set(SjBuffer *out, const ArgandJson *json, uint32_t at, const char *path, const char *value)
{
    const ArgandJsonToken *token = argand_json_token(json, at);
    const char *rest;
    const size_t length = head(path, &rest);
    char segment[128];
    if (length >= sizeof segment) { out->failed = true; return; }
    memcpy(segment, path, length);
    segment[length] = 0;
    if (token->type == ARGAND_JSON_ARRAY) {
        char *end;
        const long wanted = strtol(segment, &end, 10);
        long i = 0;
        bool first = true;
        sj_puts(out, "[");
        for (uint32_t item = argand_json_first(json, at); item != ARGAND_JSON_NONE; item = argand_json_after(json, at, item), ++i) {
            if (i == wanted && !*end && !*rest && !value) continue;
            if (!first) sj_puts(out, ",");
            first = false;
            if (i == wanted && !*end) {
                if (*rest) write_set(out, json, item, rest, value);
                else sj_puts(out, value);
            } else {
                const ArgandByteView span = argand_json_span(json, item);
                sj_put(out, span.data, span.count);
            }
        }
        if (!*end && wanted >= i && value) {
            if (!first) sj_puts(out, ",");
            write_new(out, rest, value);
        }
        sj_puts(out, "]");
        return;
    }
    if (token->type != ARGAND_JSON_OBJECT) {
        /* Something else was here: the path replaces it. */
        if (value) write_new(out, path, value);
        else sj_puts(out, "null");
        return;
    }
    bool first = true, found = false;
    sj_puts(out, "{");
    for (uint32_t name = argand_json_first(json, at); name != ARGAND_JSON_NONE; name = argand_json_after(json, at, name)) {
        const bool match = argand_json_string_equal(json, name, segment);
        if (match) found = true;
        if (match && !*rest && !value) continue;
        if (!first) sj_puts(out, ",");
        first = false;
        const ArgandByteView label = argand_json_span(json, name);
        sj_put(out, label.data, label.count);
        sj_puts(out, ":");
        if (match && *rest) write_set(out, json, name + 1, rest, value);
        else if (match) sj_puts(out, value);
        else {
            const ArgandByteView span = argand_json_span(json, name + 1);
            sj_put(out, span.data, span.count);
        }
    }
    if (!found && value) {
        if (!first) sj_puts(out, ",");
        sj_put_string(out, segment);
        sj_puts(out, ":");
        write_new(out, rest, value);
    }
    sj_puts(out, "}");
}

char *sj_set(const char *json, const char *path, const char *value)
{
    ArgandJson *parsed = parse(json);
    if (!parsed) return NULL;
    SjBuffer out = {0};
    if (!*path) sj_puts(&out, value ? value : "null");
    else write_set(&out, parsed, 0, path, value);
    argand_json_destroy(parsed);
    return sj_take(&out);
}

bool sj_number(const char *value, double *out)
{
    if (!value) return false;
    char *end;
    const double number = strtod(value, &end);
    while (*end == ' ') ++end;
    if (end == value || *end) return false;
    *out = number;
    return true;
}

bool sj_bool(const char *value, bool *out)
{
    if (!value) return false;
    if (!strcmp(value, "true")) { *out = true; return true; }
    if (!strcmp(value, "false")) { *out = false; return true; }
    return false;
}

bool sj_string(const char *value, char *out, size_t capacity)
{
    ArgandJson *parsed = parse(value);
    if (!parsed) return false;
    const bool ok = argand_json_string(parsed, 0, out, capacity, NULL) == ARGAND_RESULT_OK;
    argand_json_destroy(parsed);
    return ok;
}

char *sj_quote(const char *utf8)
{
    SjBuffer out = {0};
    sj_put_string(&out, utf8);
    return sj_take(&out);
}

void sj_number_text(double value, char *out, size_t capacity)
{
    if (value == floor(value) && fabs(value) < 1e15) snprintf(out, capacity, "%.0f", value);
    else {
        snprintf(out, capacity, "%.4f", value);
        char *end = out + strlen(out) - 1;
        while (end > out && *end == '0') *end-- = 0;
        if (end > out && *end == '.') *end = 0;
    }
}

/* A value on one line, with one space after each comma and colon whatever the text had there: what was laid out once
 * comes back the same. Without a buffer it is only measured; the size leaves those spaces out. */
static size_t on_one_line(SjBuffer *out, ArgandByteView span)
{
    bool string = false;
    size_t size = 0;
    for (size_t i = 0; i < span.count; ++i) {
        const char c = span.data[i];
        if (!string && (c == ' ' || c == '\t' || c == '\n' || c == '\r')) continue;
        if (out) sj_put(out, &c, 1);
        ++size;
        if (string) {
            if (c == '\\' && i + 1 < span.count) {
                ++i;
                if (out) sj_put(out, &span.data[i], 1);
                ++size;
            } else if (c == '"') string = false;
        } else if (c == '"') string = true;
        else if ((c == ',' || c == ':') && out) sj_put(out, " ", 1);
    }
    return size;
}

static void pretty(SjBuffer *out, const ArgandJson *json, uint32_t at, int indent, int level)
{
    const ArgandJsonToken *token = argand_json_token(json, at);
    const ArgandByteView span = argand_json_span(json, at);
    const bool container = token->type == ARGAND_JSON_OBJECT || token->type == ARGAND_JSON_ARRAY;
    if (!container || !token->count || on_one_line(NULL, span) <= 72) {
        (void)on_one_line(out, span);
        return;
    }
    const bool object = token->type == ARGAND_JSON_OBJECT;
    sj_puts(out, object ? "{\n" : "[\n");
    bool first = true;
    for (uint32_t item = argand_json_first(json, at); item != ARGAND_JSON_NONE; item = argand_json_after(json, at, item)) {
        if (!first) sj_puts(out, ",\n");
        first = false;
        sj_printf(out, "%*s", indent * (level + 1), "");
        if (object) {
            const ArgandByteView label = argand_json_span(json, item);
            sj_put(out, label.data, label.count);
            sj_puts(out, ": ");
            pretty(out, json, item + 1, indent, level + 1);
        } else pretty(out, json, item, indent, level + 1);
    }
    sj_printf(out, "\n%*s%s", indent * level, "", object ? "}" : "]");
}

char *sj_pretty(const char *json, int indent)
{
    ArgandJson *parsed = parse(json);
    if (!parsed) return NULL;
    SjBuffer out = {0};
    pretty(&out, parsed, 0, indent, 0);
    argand_json_destroy(parsed);
    return sj_take(&out);
}

static bool name_byte(char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }

char *sj_named_numbers(const char *typed)
{
    char *object = sj_dup("{}");
    const char *p = typed;
    while (object) {
        while (*p == ' ') ++p;
        char name[64];
        size_t n = 0;
        while (name_byte(*p) && n + 1 < sizeof name) name[n++] = *p++;
        name[n] = 0;
        SjBuffer numbers = {0};
        int count = 0;
        bool good = n && !(name[0] >= '0' && name[0] <= '9') && *p == ' ';
        while (good) {
            while (*p == ' ') ++p;
            if (!*p || *p == ',') break;
            char word[48], plain[48];
            size_t length = 0;
            double number;
            while (*p && *p != ' ' && *p != ',' && length + 1 < sizeof word) word[length++] = *p++;
            word[length] = 0;
            good = (!*p || *p == ' ' || *p == ',') && sj_number(word, &number);
            if (!good) break;
            sj_number_text(number, plain, sizeof plain);
            sj_printf(&numbers, "%s%s", count++ ? "," : "", plain);
        }
        char *list = sj_take(&numbers), *before = good ? sj_get(object, name) : NULL, *next = NULL;
        if (good && count && list && !before) {
            SjBuffer whole = {0};
            sj_printf(&whole, count > 1 ? "[%s]" : "%s", list);
            char *value = sj_take(&whole);
            next = value ? sj_set(object, name, value) : NULL;
            free(value);
        }
        free(before);
        free(list);
        free(object);
        object = next;
        if (!object || !*p) break;
        ++p;        /* The comma. */
    }
    return object;
}

bool sj_named_numbers_text(const char *value, char *out, size_t capacity)
{
    ArgandJson *json = parse(value);
    SjBuffer text = {0};
    bool good = json && argand_json_token(json, 0)->type == ARGAND_JSON_OBJECT;
    for (uint32_t key = good ? argand_json_first(json, 0) : ARGAND_JSON_NONE; good && key != ARGAND_JSON_NONE; key = argand_json_after(json, 0, key)) {
        char name[64];
        const uint32_t at = key + 1;
        good = argand_json_string(json, key, name, sizeof name, NULL) == ARGAND_RESULT_OK;
        if (!good) break;
        sj_printf(&text, "%s%s", text.count ? ", " : "", name);
        const bool list = argand_json_token(json, at)->type == ARGAND_JSON_ARRAY;
        for (uint32_t one = list ? argand_json_first(json, at) : at; one != ARGAND_JSON_NONE; one = list ? argand_json_after(json, at, one) : ARGAND_JSON_NONE) {
            if (argand_json_token(json, one)->type != ARGAND_JSON_NUMBER) { good = false; break; }
            const ArgandByteView span = argand_json_span(json, one);
            sj_puts(&text, " ");
            sj_put(&text, span.data, span.count);
        }
    }
    argand_json_destroy(json);
    char *whole = sj_take(&text);
    good = good && whole && strlen(whole) < capacity;
    if (good) memcpy(out, whole, strlen(whole) + 1);
    free(whole);
    return good;
}

/* ---- one member by its path ---- */

bool sj_text_at(const char *json, const char *path, char *out, size_t capacity)
{
    char *value = json ? sj_get(json, path) : NULL;
    const bool ok = value && sj_string(value, out, capacity);
    if (!ok && capacity) out[0] = 0;
    free(value);
    return ok;
}

double sj_number_at(const char *json, const char *path, double otherwise)
{
    char *value = json ? sj_get(json, path) : NULL;
    double number;
    const bool ok = value && sj_number(value, &number);
    free(value);
    return ok ? number : otherwise;
}

bool sj_yes_at(const char *json, const char *path)
{
    char *value = json ? sj_get(json, path) : NULL;
    bool yes = false;
    if (!value || !sj_bool(value, &yes)) yes = false;
    free(value);
    return yes;
}

int sj_members(const char *list)
{
    ArgandJson *j = NULL;
    if (!list || argand_json_parse(NULL, (ArgandByteView){list, strlen(list)}, &sj_limits, &j, NULL) != ARGAND_RESULT_OK) return 0;
    const int n = argand_json_token(j, 0)->type == ARGAND_JSON_ARRAY ? (int)argand_json_token(j, 0)->count : 0;
    argand_json_destroy(j);
    return n;
}

/* A member set (NULL: taken away) in a text that is replaced. */
void sj_change(char **json, const char *path, const char *value)
{
    char *next = *json ? sj_set(*json, path, value) : NULL;
    if (next) { free(*json); *json = next; }
}
void sj_change_text(char **json, const char *path, const char *text)
{
    char *quoted = sj_quote(text);
    if (quoted) sj_change(json, path, quoted);
    free(quoted);
}
void sj_change_number(char **json, const char *path, double number)
{
    char text[40];
    sj_number_text(number, text, sizeof text);
    sj_change(json, path, text);
}
