#include <argand/json.h>

#include "heap_internal.h"
#include "json_internal.h"

#include <stdio.h>

struct ArgandJson {
    ArgandAllocator allocator;
    char *text;
    size_t length;
    ArgandJsonToken *tokens;
    size_t count, capacity;
};

typedef struct Parser {
    ArgandJson *json;
    size_t pos, token_limit;
    uint32_t depth, depth_limit;
    ArgandJsonError *error;
    bool failed, memory;
} Parser;

enum { STOCK_BYTES = 16u << 20, STOCK_TOKENS = 65536, STOCK_DEPTH = 24 };

static int fail(Parser *p, const char *message)
{
    if (!p->failed && p->error) {
        p->error->offset = p->pos;
        snprintf(p->error->message, sizeof p->error->message, "%s", message);
    }
    p->failed = true;
    return -1;
}

static void ws(Parser *p)
{
    const char *s = p->json->text;
    while (p->pos < p->json->length && (s[p->pos] == ' ' || s[p->pos] == '\t' || s[p->pos] == '\r' || s[p->pos] == '\n'))
        p->pos++;
}

static int hex(int c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

/* Read one scalar of string content (escape or UTF-8) from s[*p, end). */
static bool scalar(const char *s, size_t end, size_t *p, uint32_t *out)
{
    if (*p >= end) return false;
    uint32_t c = (uint8_t)s[(*p)++];
    if (c == '\\') {
        if (*p >= end) return false;
        const int a = s[(*p)++];
        switch (a) {
        case '"': c = '"'; break;
        case '\\': c = '\\'; break;
        case '/': c = '/'; break;
        case 'b': c = 8; break;
        case 'f': c = 12; break;
        case 'n': c = 10; break;
        case 'r': c = 13; break;
        case 't': c = 9; break;
        case 'u':
            c = 0;
            for (int i = 0; i < 4; i++) {
                if (*p >= end) return false;
                const int n = hex(s[(*p)++]);
                if (n < 0) return false;
                c = c * 16 + (uint32_t)n;
            }
            if (c >= 0xd800 && c <= 0xdbff) {
                if (*p + 6 > end || s[*p] != '\\' || s[*p + 1] != 'u') return false;
                *p += 2;
                uint32_t low = 0;
                for (int i = 0; i < 4; i++) {
                    const int n = hex(s[(*p)++]);
                    if (n < 0) return false;
                    low = low * 16 + (uint32_t)n;
                }
                if (low < 0xdc00 || low > 0xdfff) return false;
                c = 0x10000 + ((c - 0xd800) << 10) + low - 0xdc00;
            } else if (c >= 0xdc00 && c <= 0xdfff) return false;
            break;
        default: return false;
        }
    } else if (c >= 128) {
        int n;
        uint32_t min;
        if (c >= 0xc2 && c <= 0xdf) { n = 1; min = 128; c &= 31; }
        else if (c >= 0xe0 && c <= 0xef) { n = 2; min = 2048; c &= 15; }
        else if (c >= 0xf0 && c <= 0xf4) { n = 3; min = 65536; c &= 7; }
        else return false;
        for (int i = 0; i < n; i++) {
            if (*p >= end) return false;
            const uint32_t b = (uint8_t)s[(*p)++];
            if ((b & 0xc0) != 0x80) return false;
            c = (c << 6) | (b & 63);
        }
        if (c < min || c > 0x10ffff || (c >= 0xd800 && c <= 0xdfff)) return false;
    } else if (c < 32) return false;
    *out = c;
    return true;
}

static bool keys_equal(const ArgandJson *j, uint32_t a, uint32_t b)
{
    const ArgandJsonToken *l = &j->tokens[a], *r = &j->tokens[b];
    size_t x = l->start + 1, y = r->start + 1;
    while (x < l->end - 1 && y < r->end - 1) {
        uint32_t p, q;
        if (!scalar(j->text, l->end - 1, &x, &p) || !scalar(j->text, r->end - 1, &y, &q) || p != q) return false;
    }
    return x == l->end - 1 && y == r->end - 1;
}

/* Repeated keys. An object of up to KEYS_SCANNED members compares each key with those before it as it is read. A
 * larger one sorts its keys by their unescaped text when it closes (a heapsort: n log n comparisons at worst, whatever
 * the keys are) and compares neighbours. No input can make it slower: there is no hash to collide. */
enum { KEYS_SCANNED = 16 };

/* The order of two keys by their unescaped code points: below 0, 0 or above 0. */
static int key_order(const ArgandJson *j, uint32_t a, uint32_t b)
{
    const ArgandJsonToken *l = &j->tokens[a], *r = &j->tokens[b];
    size_t x = l->start + 1, y = r->start + 1;
    /* Valid UTF-8 sorts in scalar order. Most keys can be compared directly. */
    const size_t nx = l->end - 1 - x, ny = r->end - 1 - y;
    if (!memchr(j->text + x, '\\', nx) && !memchr(j->text + y, '\\', ny)) {
        const int cmp = memcmp(j->text + x, j->text + y, nx < ny ? nx : ny);
        return cmp ? cmp : (nx > ny) - (nx < ny);
    }
    for (;;) {
        const bool left = x < l->end - 1, right = y < r->end - 1;
        if (!left || !right) return left - right;
        uint32_t p, q;
        if (!scalar(j->text, l->end - 1, &x, &p) || !scalar(j->text, r->end - 1, &y, &q)) return 0;
        if (p != q) return p < q ? -1 : 1;
    }
}

static void sift(const ArgandJson *j, uint32_t *keys, size_t at, size_t count)
{
    for (;;) {
        size_t child = 2 * at + 1;
        if (child >= count) return;
        if (child + 1 < count && key_order(j, keys[child], keys[child + 1]) < 0) ++child;
        if (key_order(j, keys[at], keys[child]) >= 0) return;
        const uint32_t swap = keys[at];
        keys[at] = keys[child];
        keys[child] = swap;
        at = child;
    }
}

/* The later of two equal keys of the object at index object, or 0 when its keys differ; -2 without memory. */
static int64_t repeated_key(ArgandJson *j, uint32_t object)
{
    const size_t count = j->tokens[object].count;
    uint32_t *keys = (uint32_t *)argand_heap_alloc(&j->allocator, count * sizeof *keys);
    if (!keys) return -2;
    size_t n = 0;
    for (uint32_t k = object + 1; n < count; k = j->tokens[k + 1].next) keys[n++] = k;
    for (size_t at = n / 2; at-- > 0;) sift(j, keys, at, n);
    for (size_t end = n; end > 1; --end) {
        const uint32_t swap = keys[0];
        keys[0] = keys[end - 1];
        keys[end - 1] = swap;
        sift(j, keys, 0, end - 1);
    }
    int64_t later = 0;
    for (size_t at = 1; at < n && !later; ++at)
        if (!key_order(j, keys[at - 1], keys[at])) later = keys[at - 1] > keys[at] ? keys[at - 1] : keys[at];
    argand_heap_free(&j->allocator, keys);
    return later;
}

static int push(Parser *p)
{
    ArgandJson *j = p->json;
    if (j->count == j->capacity) {
        size_t next = j->capacity ? j->capacity * 2 : 64;
        if (next > p->token_limit) next = p->token_limit;
        ArgandJsonToken *grown = (ArgandJsonToken *)argand_heap_resize(&j->allocator, j->tokens, next * sizeof *grown);
        if (!grown) return -2;
        j->tokens = grown;
        j->capacity = next;
    }
    memset(&j->tokens[j->count], 0, sizeof *j->tokens);
    return (int)j->count++;
}

static int parse_value(Parser *p);

/* The members of an object or the items of an array, after its opening bracket. */
static int parse_items(Parser *p, int i, char c)
{
    ArgandJson *j = p->json;
    ws(p);
    const char close = c == '{' ? '}' : ']';
    if (p->pos < j->length && j->text[p->pos] == close) { p->pos++; return i; }
    for (uint32_t members = 0;; ++members) {
        if (c == '{') {
            const int key = parse_value(p);
            if (key < 0) return -1;
            if (j->tokens[key].type != ARGAND_JSON_STRING) return fail(p, "Object key must be string");
            if (members < KEYS_SCANNED)
                for (uint32_t k = (uint32_t)i + 1; k < (uint32_t)key; k = j->tokens[k + 1].next)
                    if (keys_equal(j, k, (uint32_t)key)) return fail(p, "Duplicate object key");
            ws(p);
            if (p->pos >= j->length || j->text[p->pos++] != ':') return fail(p, "Missing colon");
        }
        if (parse_value(p) < 0) return -1;
        j->tokens[i].count++;
        ws(p);
        if (p->pos >= j->length) return fail(p, "Unclosed container");
        const char sep = j->text[p->pos++];
        if (sep == close) {
            if (c == '{' && j->tokens[i].count > KEYS_SCANNED) {
                const int64_t later = repeated_key(j, (uint32_t)i);
                if (later == -2) { p->memory = true; return fail(p, "JSON allocation failed"); }
                if (later) { p->pos = j->tokens[later].start; return fail(p, "Duplicate object key"); }
            }
            return i;
        }
        if (sep != ',') return fail(p, "Missing comma");
    }
}

static int parse_value(Parser *p)
{
    ArgandJson *j = p->json;
    ws(p);
    if (p->depth++ >= p->depth_limit || j->count >= p->token_limit) return fail(p, "JSON depth/token capacity");
    if (p->pos >= j->length) return fail(p, "Missing JSON value");
    const int i = push(p);
    if (i == -2) { p->memory = true; return fail(p, "JSON allocation failed"); }
    j->tokens[i].start = (uint32_t)p->pos;
    const char c = j->text[p->pos++];
    if (c == '{' || c == '[') {
        j->tokens[i].type = c == '{' ? ARGAND_JSON_OBJECT : ARGAND_JSON_ARRAY;
        if (parse_items(p, i, c) < 0) return -1;
    } else if (c == '"') {
        size_t at = p->pos;
        for (;;) {
            if (at >= j->length) return fail(p, "Unclosed string");
            if (j->text[at] == '"') { p->pos = at + 1; break; }
            uint32_t value;
            const size_t before = at;
            if (!scalar(j->text, j->length, &at, &value)) {
                p->pos = before;
                return fail(p, "Invalid Unicode or JSON escape");
            }
        }
        j->tokens[i].type = ARGAND_JSON_STRING;
    } else if (c == 't' || c == 'f' || c == 'n') {
        const char *word = c == 't' ? "true" : c == 'f' ? "false" : "null";
        const size_t length = strlen(word), start = j->tokens[i].start;
        if (start + length > j->length || memcmp(j->text + start, word, length)) {
            p->pos = start;
            return fail(p, "Invalid literal");
        }
        p->pos = start + length;
        j->tokens[i].type = c == 't' ? ARGAND_JSON_TRUE : c == 'f' ? ARGAND_JSON_FALSE : ARGAND_JSON_NULL;
    } else {
        const char *s = j->text;
        const size_t start = j->tokens[i].start, n = j->length;
        size_t q = start;
        p->pos = start;
        if (s[q] == '-') q++;
        if (q >= n) return fail(p, "Invalid number");
        if (s[q] == '0') q++;
        else {
            if (s[q] < '1' || s[q] > '9') return fail(p, "Invalid number");
            while (q < n && s[q] >= '0' && s[q] <= '9') q++;
        }
        if (q < n && s[q] == '.') {
            q++;
            if (q >= n || s[q] < '0' || s[q] > '9') return fail(p, "Invalid decimal");
            while (q < n && s[q] >= '0' && s[q] <= '9') q++;
        }
        if (q < n && (s[q] == 'e' || s[q] == 'E')) {
            q++;
            if (q < n && (s[q] == '-' || s[q] == '+')) q++;
            if (q >= n || s[q] < '0' || s[q] > '9') return fail(p, "Invalid exponent");
            while (q < n && s[q] >= '0' && s[q] <= '9') q++;
        }
        double value;
        if (argand_json_decimal((ArgandByteView){s + start, q - start}, &value) != ARGAND_RESULT_OK)
            return fail(p, "Nonfinite number or numeric range");
        j->tokens[i].type = ARGAND_JSON_NUMBER;
        j->tokens[i].number = value;
        p->pos = q;
    }
    j->tokens[i].end = (uint32_t)p->pos;
    j->tokens[i].next = (uint32_t)j->count;
    p->depth--;
    return i;
}

ArgandResult argand_json_parse(const ArgandAllocator *allocator, ArgandByteView text, const ArgandJsonLimits *limits,
                               ArgandJson **out, ArgandJsonError *error)
{
    ArgandAllocator a;
    if (!out || (!text.data && text.count) || !argand_allocator_get(allocator, &a)) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandJsonLimits l = limits ? *limits : (ArgandJsonLimits){0};
    if (!l.bytes) l.bytes = STOCK_BYTES;
    if (!l.tokens) l.tokens = STOCK_TOKENS;
    if (!l.depth) l.depth = STOCK_DEPTH;
    if (l.bytes > UINT32_MAX - 1) l.bytes = UINT32_MAX - 1;
    if (l.tokens > UINT32_MAX - 1) l.tokens = UINT32_MAX - 1;
    if (error) { error->offset = 0; error->message[0] = 0; }
    if (text.count > l.bytes) {
        if (error) { error->offset = l.bytes; snprintf(error->message, sizeof error->message, "JSON text exceeds limit"); }
        return ARGAND_RESULT_OUT_OF_RANGE;
    }
    ArgandJson *j = (ArgandJson *)argand_heap_zalloc(&a, sizeof *j);
    if (!j) return ARGAND_RESULT_ALLOCATION_FAILED;
    j->allocator = a;
    j->text = argand_heap_strndup(&a, text.data, text.count);
    if (!j->text) { argand_heap_free(&a, j); return ARGAND_RESULT_ALLOCATION_FAILED; }
    j->length = text.count;
    Parser p = {j, 0, l.tokens, 0, l.depth, error, false, false};
    if (parse_value(&p) >= 0) {
        ws(&p);
        if (p.pos != j->length) fail(&p, "Unexpected text after JSON value");
    }
    if (p.failed) {
        const bool memory = p.memory;
        argand_json_destroy(j);
        return memory ? ARGAND_RESULT_ALLOCATION_FAILED : ARGAND_RESULT_INVALID_ARGUMENT;
    }
    *out = j;
    return ARGAND_RESULT_OK;
}

void argand_json_destroy(ArgandJson *json)
{
    if (!json) return;
    ArgandAllocator a = json->allocator;
    argand_heap_free(&a, json->tokens);
    argand_heap_free(&a, json->text);
    argand_heap_free(&a, json);
}

size_t argand_json_count(const ArgandJson *json) { return json ? json->count : 0; }

const ArgandJsonToken *argand_json_token(const ArgandJson *json, uint32_t index)
{
    return json && index < json->count ? &json->tokens[index] : NULL;
}

ArgandByteView argand_json_text(const ArgandJson *json)
{
    return json ? (ArgandByteView){json->text, json->length} : (ArgandByteView){0};
}

ArgandByteView argand_json_span(const ArgandJson *json, uint32_t index)
{
    const ArgandJsonToken *t = argand_json_token(json, index);
    return t ? (ArgandByteView){json->text + t->start, t->end - t->start} : (ArgandByteView){0};
}

uint32_t argand_json_first(const ArgandJson *json, uint32_t container)
{
    const ArgandJsonToken *t = argand_json_token(json, container);
    if (!t || (t->type != ARGAND_JSON_OBJECT && t->type != ARGAND_JSON_ARRAY) || !t->count) return ARGAND_JSON_NONE;
    return container + 1;
}

uint32_t argand_json_after(const ArgandJson *json, uint32_t container, uint32_t child)
{
    const ArgandJsonToken *t = argand_json_token(json, container);
    if (!t || child <= container || child >= t->next) return ARGAND_JSON_NONE;
    const uint32_t next = t->type == ARGAND_JSON_OBJECT ? json->tokens[child + 1].next : json->tokens[child].next;
    return next < t->next ? next : ARGAND_JSON_NONE;
}

ArgandResult argand_json_scalars(const ArgandJson *json, uint32_t index, uint32_t *out, size_t capacity, size_t *count)
{
    const ArgandJsonToken *t = argand_json_token(json, index);
    if (!t || t->type != ARGAND_JSON_STRING || (!out && capacity)) return ARGAND_RESULT_INVALID_ARGUMENT;
    size_t at = t->start + 1, n = 0;
    while (at < t->end - 1) {
        uint32_t value;
        if (!scalar(json->text, t->end - 1, &at, &value)) return ARGAND_RESULT_INVALID_ARGUMENT;
        if (n < capacity) out[n] = value;
        n++;
    }
    if (count) *count = n;
    return n > capacity ? ARGAND_RESULT_INSUFFICIENT_BUFFER : ARGAND_RESULT_OK;
}

static size_t encode(uint32_t c, char *out)
{
    if (c < 128) { out[0] = (char)c; return 1; }
    if (c < 2048) { out[0] = (char)(0xc0 | (c >> 6)); out[1] = (char)(0x80 | (c & 63)); return 2; }
    if (c < 65536) {
        out[0] = (char)(0xe0 | (c >> 12)); out[1] = (char)(0x80 | ((c >> 6) & 63)); out[2] = (char)(0x80 | (c & 63));
        return 3;
    }
    out[0] = (char)(0xf0 | (c >> 18)); out[1] = (char)(0x80 | ((c >> 12) & 63));
    out[2] = (char)(0x80 | ((c >> 6) & 63)); out[3] = (char)(0x80 | (c & 63));
    return 4;
}

ArgandResult argand_json_string(const ArgandJson *json, uint32_t index, char *out, size_t capacity, size_t *length)
{
    const ArgandJsonToken *t = argand_json_token(json, index);
    if (!t || t->type != ARGAND_JSON_STRING || !out || !capacity) return ARGAND_RESULT_INVALID_ARGUMENT;
    size_t at = t->start + 1, k = 0;
    while (at < t->end - 1) {
        uint32_t c;
        char bytes[4];
        if (!scalar(json->text, t->end - 1, &at, &c) || c == 0) return ARGAND_RESULT_INVALID_ARGUMENT;
        const size_t need = encode(c, bytes);
        if (k + need >= capacity) return ARGAND_RESULT_INSUFFICIENT_BUFFER;
        memcpy(out + k, bytes, need);
        k += need;
    }
    out[k] = 0;
    if (length) *length = k;
    return ARGAND_RESULT_OK;
}

bool argand_json_string_equal(const ArgandJson *json, uint32_t index, const char *utf8)
{
    const ArgandJsonToken *t = argand_json_token(json, index);
    if (!t || t->type != ARGAND_JSON_STRING || !utf8) return false;
    size_t at = t->start + 1, k = 0;
    const size_t n = strlen(utf8);
    while (at < t->end - 1) {
        uint32_t c;
        char bytes[4];
        if (!scalar(json->text, t->end - 1, &at, &c)) return false;
        const size_t need = encode(c, bytes);
        if (k + need > n || memcmp(utf8 + k, bytes, need)) return false;
        k += need;
    }
    return k == n;
}

uint32_t argand_json_field(const ArgandJson *json, uint32_t object, const char *key)
{
    const ArgandJsonToken *t = argand_json_token(json, object);
    if (!t || t->type != ARGAND_JSON_OBJECT || !key) return ARGAND_JSON_NONE;
    for (uint32_t k = object + 1; k < t->next; k = json->tokens[k + 1].next)
        if (argand_json_string_equal(json, k, key)) return k + 1;
    return ARGAND_JSON_NONE;
}

static bool strings_equal(const ArgandJson *a, uint32_t ai, const ArgandJson *b, uint32_t bi)
{
    const ArgandJsonToken *l = &a->tokens[ai], *r = &b->tokens[bi];
    size_t x = l->start + 1, y = r->start + 1;
    while (x < l->end - 1 && y < r->end - 1) {
        uint32_t p, q;
        if (!scalar(a->text, l->end - 1, &x, &p) || !scalar(b->text, r->end - 1, &y, &q) || p != q) return false;
    }
    return x == l->end - 1 && y == r->end - 1;
}

bool argand_json_equal(const ArgandJson *a, uint32_t ai, const ArgandJson *b, uint32_t bi)
{
    const ArgandJsonToken *x = argand_json_token(a, ai), *y = argand_json_token(b, bi);
    if (!x || !y || x->type != y->type) return false;
    switch (x->type) {
    case ARGAND_JSON_NUMBER: return x->number == y->number;
    case ARGAND_JSON_TRUE: case ARGAND_JSON_FALSE: case ARGAND_JSON_NULL: return true;
    case ARGAND_JSON_STRING: return strings_equal(a, ai, b, bi);
    case ARGAND_JSON_ARRAY: {
        if (x->count != y->count) return false;
        for (uint32_t l = ai + 1, r = bi + 1, k = 0; k < x->count; k++, l = a->tokens[l].next, r = b->tokens[r].next)
            if (!argand_json_equal(a, l, b, r)) return false;
        return true;
    }
    case ARGAND_JSON_OBJECT: {
        if (x->count != y->count) return false;
        for (uint32_t l = ai + 1, k = 0; k < x->count; k++, l = a->tokens[l + 1].next) {
            uint32_t match = ARGAND_JSON_NONE;
            for (uint32_t r = bi + 1, n = 0; n < y->count; n++, r = b->tokens[r + 1].next)
                if (strings_equal(a, l, b, r)) { match = r; break; }
            if (match == ARGAND_JSON_NONE || !argand_json_equal(a, l + 1, b, match + 1)) return false;
        }
        return true;
    }
    }
    return false;
}

/* ---- writer ---- */

struct ArgandJsonWriter {
    ArgandAllocator allocator;
    char *data;
    size_t length, capacity, limit;
    ArgandResult status;
    uint32_t depth;
    uint64_t comma, keyed, object; /* Per level: a member was written; a key awaits its value; braces. */
};

ArgandResult argand_json_writer_create(const ArgandAllocator *allocator, size_t limit, ArgandJsonWriter **out)
{
    ArgandAllocator a;
    if (!out || !argand_allocator_get(allocator, &a)) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandJsonWriter *w = (ArgandJsonWriter *)argand_heap_zalloc(&a, sizeof *w);
    if (!w) return ARGAND_RESULT_ALLOCATION_FAILED;
    w->allocator = a;
    w->limit = limit ? limit : STOCK_BYTES;
    *out = w;
    return ARGAND_RESULT_OK;
}

void argand_json_writer_destroy(ArgandJsonWriter *writer)
{
    if (!writer) return;
    ArgandAllocator a = writer->allocator;
    argand_heap_free(&a, writer->data);
    argand_heap_free(&a, writer);
}

void argand_json_writer_reset(ArgandJsonWriter *writer)
{
    if (!writer) return;
    writer->length = 0;
    writer->status = ARGAND_RESULT_OK;
    writer->depth = 0;
    writer->comma = writer->keyed = writer->object = 0;
    if (writer->data) writer->data[0] = 0;
}

ArgandResult argand_json_writer_status(const ArgandJsonWriter *writer)
{
    return writer ? writer->status : ARGAND_RESULT_INVALID_ARGUMENT;
}

ArgandByteView argand_json_writer_view(const ArgandJsonWriter *writer)
{
    return writer && writer->data ? (ArgandByteView){writer->data, writer->length} : (ArgandByteView){"", 0};
}

static ArgandResult put(ArgandJsonWriter *w, const char *bytes, size_t n)
{
    if (w->status) return w->status;
    if (n > w->limit || w->length > w->limit - n) return w->status = ARGAND_RESULT_OUT_OF_RANGE;
    if (w->length + n + 1 > w->capacity) {
        size_t next = w->capacity ? w->capacity : 256;
        while (next < w->length + n + 1) next *= 2;
        char *grown = (char *)argand_heap_resize(&w->allocator, w->data, next);
        if (!grown) return w->status = ARGAND_RESULT_ALLOCATION_FAILED;
        w->data = grown;
        w->capacity = next;
    }
    memcpy(w->data + w->length, bytes, n);
    w->length += n;
    w->data[w->length] = 0;
    return ARGAND_RESULT_OK;
}

/* Prepare to write one value at the current level. */
static ArgandResult value(ArgandJsonWriter *w)
{
    if (w->status) return w->status;
    const uint64_t bit = w->depth ? 1ull << ((w->depth - 1) & 63) : 0;
    if (bit && (w->keyed & bit)) { w->keyed &= ~bit; return ARGAND_RESULT_OK; }
    if (bit && (w->comma & bit)) return put(w, ",", 1);
    if (bit) w->comma |= bit;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_json_write_begin(ArgandJsonWriter *writer, char bracket)
{
    if (!writer || (bracket != '{' && bracket != '[')) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (writer->depth >= 64) return writer->status = ARGAND_RESULT_OUT_OF_RANGE;
    if (value(writer) || put(writer, &bracket, 1)) return writer->status;
    writer->depth++;
    const uint64_t bit = 1ull << (writer->depth - 1);
    writer->comma &= ~bit;
    writer->keyed &= ~bit;
    if (bracket == '{') writer->object |= bit; else writer->object &= ~bit;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_json_write_end(ArgandJsonWriter *writer)
{
    if (!writer || !writer->depth) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (writer->status) return writer->status;
    const uint64_t bit = 1ull << (writer->depth - 1);
    if (writer->keyed & bit) return writer->status = ARGAND_RESULT_INVALID_ARGUMENT;
    const char close = (writer->object & bit) ? '}' : ']';
    writer->depth--;
    return put(writer, &close, 1);
}

ArgandResult argand_json_write_key(ArgandJsonWriter *writer, const char *key)
{
    if (!writer || !key || !writer->depth) return ARGAND_RESULT_INVALID_ARGUMENT;
    const uint64_t bit = 1ull << (writer->depth - 1);
    if (!(writer->object & bit) || (writer->keyed & bit)) return writer->status = ARGAND_RESULT_INVALID_ARGUMENT;
    if (argand_json_write_text(writer, key) || put(writer, ":", 1)) return writer->status;
    writer->keyed |= bit;
    return ARGAND_RESULT_OK;
}

static bool utf8_valid(ArgandByteView s)
{
    size_t at = 0;
    while (at < s.count) {
        const uint8_t c = (uint8_t)s.data[at];
        int n;
        uint32_t v, min;
        if (c < 128) { at++; continue; }
        if (c >= 0xc2 && c <= 0xdf) { n = 1; min = 128; v = c & 31; }
        else if (c >= 0xe0 && c <= 0xef) { n = 2; min = 2048; v = c & 15; }
        else if (c >= 0xf0 && c <= 0xf4) { n = 3; min = 65536; v = c & 7; }
        else return false;
        if (s.count - at - 1 < (size_t)n) return false;
        for (int i = 1; i <= n; i++) {
            const uint8_t b = (uint8_t)s.data[at + (size_t)i];
            if ((b & 0xc0) != 0x80) return false;
            v = (v << 6) | (b & 63);
        }
        if (v < min || v > 0x10ffff || (v >= 0xd800 && v <= 0xdfff)) return false;
        at += (size_t)n + 1;
    }
    return true;
}

ArgandResult argand_json_write_string(ArgandJsonWriter *writer, ArgandByteView utf8)
{
    if (!writer || (!utf8.data && utf8.count)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!utf8_valid(utf8)) return writer->status = ARGAND_RESULT_INVALID_ARGUMENT;
    if (value(writer) || put(writer, "\"", 1)) return writer->status;
    size_t run = 0;
    for (size_t i = 0; i < utf8.count; i++) {
        const uint8_t c = (uint8_t)utf8.data[i];
        if (c >= 32 && c != '"' && c != '\\') continue;
        if (put(writer, utf8.data + run, i - run)) return writer->status;
        char escape[8];
        const char *named = c == '"' ? "\\\"" : c == '\\' ? "\\\\" : c == '\n' ? "\\n" : c == '\r' ? "\\r" :
                            c == '\t' ? "\\t" : c == 8 ? "\\b" : c == 12 ? "\\f" : NULL;
        if (!named) { snprintf(escape, sizeof escape, "\\u%04x", c); named = escape; }
        if (put(writer, named, strlen(named))) return writer->status;
        run = i + 1;
    }
    if (run < utf8.count && put(writer, utf8.data + run, utf8.count - run)) return writer->status;
    return put(writer, "\"", 1);
}

ArgandResult argand_json_write_text(ArgandJsonWriter *writer, const char *utf8)
{
    if (!utf8) return ARGAND_RESULT_INVALID_ARGUMENT;
    return argand_json_write_string(writer, (ArgandByteView){utf8, strlen(utf8)});
}

ArgandResult argand_json_number_short(double number, char out[ARGAND_NUMBER_BYTES], size_t *length)
{
    if (!(number >= -1e100 && number <= 1e100)) return ARGAND_RESULT_OUT_OF_RANGE;
    if (number < 0 ? number > -1e-60 : number < 1e-60) number = 0; /* No room for its zeros, and nobody reads them. */
    for (int digits = 15; digits <= 17; digits++) {
        /* The point of printf follows the locale, so only its digits and its exponent are used. */
        char plain[48], figures[24];
        const int n = snprintf(plain, sizeof plain, "%.*e", digits - 1, number < 0 ? -number : number);
        const char *e = n > 0 && n < (int)sizeof plain ? strchr(plain, 'e') : NULL;
        if (!e) return ARGAND_RESULT_OUT_OF_RANGE;
        int count = 0, power = 0;
        for (const char *p = plain; p < e; p++) if (*p >= '0' && *p <= '9' && count < digits) figures[count++] = *p;
        for (const char *p = e + 2; *p >= '0' && *p <= '9'; p++) power = power * 10 + (*p - '0');
        if (e[1] == '-') power = -power;
        while (count > 1 && figures[count - 1] == '0') count--;
        size_t at = 0;
        if (number < 0) out[at++] = '-';
        for (int i = power < 0 ? power : 0; i < count || i <= power; i++) {
            if (i == power + 1) out[at++] = '.';
            out[at++] = i < 0 || i >= count ? '0' : figures[i];
        }
        out[at] = 0;
        double back;
        if (digits == 17 || (argand_json_decimal((ArgandByteView){out, at}, &back) == ARGAND_RESULT_OK && back == number)) {
            *length = at;
            return ARGAND_RESULT_OK;
        }
    }
    return ARGAND_RESULT_OUT_OF_RANGE;
}

ArgandResult argand_json_write_number(ArgandJsonWriter *writer, double number)
{
    if (!writer) return ARGAND_RESULT_INVALID_ARGUMENT;
    char text[1100];
    size_t n;
    if (argand_json_number_format(number, text, sizeof text, &n)) return writer->status = ARGAND_RESULT_OUT_OF_RANGE;
    if (value(writer)) return writer->status;
    return put(writer, text, n);
}

ArgandResult argand_json_write_integer(ArgandJsonWriter *writer, int64_t number)
{
    if (!writer) return ARGAND_RESULT_INVALID_ARGUMENT;
    char text[32];
    const int n = snprintf(text, sizeof text, "%lld", (long long)number);
    if (value(writer)) return writer->status;
    return put(writer, text, (size_t)n);
}

ArgandResult argand_json_write_bool(ArgandJsonWriter *writer, bool flag)
{
    if (!writer) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (value(writer)) return writer->status;
    return flag ? put(writer, "true", 4) : put(writer, "false", 5);
}

ArgandResult argand_json_write_null(ArgandJsonWriter *writer)
{
    if (!writer) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (value(writer)) return writer->status;
    return put(writer, "null", 4);
}

ArgandResult argand_json_write_raw(ArgandJsonWriter *writer, ArgandByteView json)
{
    if (!writer || !json.data || !json.count) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (value(writer)) return writer->status;
    return put(writer, json.data, json.count);
}

static int base64_value(unsigned char c)
{
    return c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 :
           c == '+' ? 62 : c == '/' ? 63 : -1;
}

ArgandResult argand_base64_decode(ArgandByteView text, void *out, size_t capacity, size_t *count)
{
    if ((!text.data && text.count) || !count || text.count % 4) return ARGAND_RESULT_INVALID_ARGUMENT;
    const unsigned char *in = (const unsigned char *)text.data;
    size_t pad = 0;
    if (text.count && in[text.count - 1] == '=') pad++;
    if (text.count > 1 && in[text.count - 2] == '=') pad++;
    const size_t n = text.count / 4 * 3 - pad;
    for (size_t i = 0; i < text.count - pad; i++) if (base64_value(in[i]) < 0) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (pad == 2 && (base64_value(in[text.count - 3]) & 15)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (pad == 1 && (base64_value(in[text.count - 2]) & 3)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!out) { *count = n; return ARGAND_RESULT_OK; }
    if (capacity < n) return ARGAND_RESULT_OUT_OF_RANGE;
    unsigned char *o = out;
    size_t at = 0;
    for (size_t i = 0; i < text.count; i += 4) {
        const uint32_t v = (uint32_t)base64_value(in[i]) << 18 | (uint32_t)base64_value(in[i + 1]) << 12 |
                           (uint32_t)(in[i + 2] == '=' ? 0 : base64_value(in[i + 2])) << 6 |
                           (uint32_t)(in[i + 3] == '=' ? 0 : base64_value(in[i + 3]));
        if (at < n) o[at++] = (unsigned char)(v >> 16);
        if (at < n) o[at++] = (unsigned char)(v >> 8);
        if (at < n) o[at++] = (unsigned char)v;
    }
    *count = n;
    return ARGAND_RESULT_OK;
}
