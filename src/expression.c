#include <argand/expression.h>

#include "expression_internal.h"
#include "heap_internal.h"
#include "json_internal.h"

#include <stdio.h>

/* ---- store ---- */

typedef struct Slot {
    bool used;
    char *path;                     /* on the store's allocator */
    ArgandDataKind kind;
    double number;
    ArgandJson *json;
} Slot;

struct ArgandStore {
    ArgandAllocator allocator;
    Slot *slots;
    uint32_t count, capacity;
    size_t path_bytes;              /* the longest path, its end included */
};

/* Numbers stay within +-1e12 (ARGAND_DATA_NUMBER_LIMIT). A formula that reads
 * a clock is wider, because a time in microseconds passes 1e12 after eleven
 * and a half days: its result may be any exact whole number of a double, and
 * its intermediates leave room to scale one. */
#define EXACT_LIMIT 9007199254740991.0
#define CLOCK_LIMIT 1e18
static bool within(double x, double limit) { return x >= -limit && x <= limit; }
static bool bounded(double x) { return within(x, ARGAND_DATA_NUMBER_LIMIT); }

ArgandResult argand_store_create_with(const ArgandAllocator *allocator, const ArgandStoreOptions *options, ArgandStore **out)
{
    ArgandAllocator a;
    if (!out || !argand_allocator_get(allocator, &a)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const size_t path_bytes = options && options->path_bytes ? options->path_bytes : ARGAND_DATA_PATH_BYTES;
    if (path_bytes < 2) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandStore *s = (ArgandStore *)argand_heap_zalloc(&a, sizeof *s);
    if (!s) return ARGAND_RESULT_ALLOCATION_FAILED;
    s->allocator = a;
    s->path_bytes = path_bytes;
    *out = s;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_store_create(const ArgandAllocator *allocator, ArgandStore **out) { return argand_store_create_with(allocator, NULL, out); }

size_t argand_store_path_bytes(const ArgandStore *store) { return store ? store->path_bytes : 0; }

static char *copy_path(const ArgandAllocator *a, const char *path)
{
    const size_t n = strlen(path);
    char *out = (char *)argand_heap_alloc(a, n + 1);
    if (out) memcpy(out, path, n + 1);
    return out;
}

void argand_store_destroy(ArgandStore *store)
{
    if (!store) return;
    for (uint32_t i = 0; i < store->count; i++) { argand_json_destroy(store->slots[i].json); argand_heap_free(&store->allocator, store->slots[i].path); }
    ArgandAllocator a = store->allocator;
    argand_heap_free(&a, store->slots);
    argand_heap_free(&a, store);
}

static ArgandResult copy_json(const ArgandAllocator *a, const ArgandJson *json, uint32_t token, ArgandJson **out)
{
    return argand_json_parse(argand_allocator_arg(a), argand_json_span(json, token), NULL, out, NULL);
}

ArgandResult argand_store_clone(const ArgandStore *store, ArgandStore **out)
{
    if (!store || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandStore *s;
    const ArgandStoreOptions options = {store->path_bytes};
    ArgandResult r = argand_store_create_with(argand_allocator_arg(&store->allocator), &options, &s);
    if (r) return r;
    if (store->count) {
        s->slots = (Slot *)argand_heap_zalloc(&s->allocator, store->count * sizeof *s->slots);
        if (!s->slots) { argand_store_destroy(s); return ARGAND_RESULT_ALLOCATION_FAILED; }
        s->capacity = store->count;
    }
    for (uint32_t i = 0; i < store->count; i++) {
        s->slots[i] = store->slots[i];
        s->slots[i].json = NULL;
        s->slots[i].path = NULL;
        s->count = i + 1;
        if (store->slots[i].path && !(s->slots[i].path = copy_path(&s->allocator, store->slots[i].path))) {
            argand_store_destroy(s);
            return ARGAND_RESULT_ALLOCATION_FAILED;
        }
        if (store->slots[i].json && (r = copy_json(&s->allocator, store->slots[i].json, 0, &s->slots[i].json))) {
            argand_store_destroy(s);
            return r;
        }
    }
    *out = s;
    return ARGAND_RESULT_OK;
}

static int payload_depth(const ArgandJson *j, uint32_t at, int depth, int most)
{
    const ArgandJsonToken *t = argand_json_token(j, at);
    if (!t || depth > most) return 0;
    if (t->type == ARGAND_JSON_ARRAY || t->type == ARGAND_JSON_OBJECT)
        for (uint32_t child = at + 1; child < t->next; child = argand_json_token(j, child)->next)
            if (!payload_depth(j, child, depth + 1, most)) return 0;
    return 1;
}

/* The payload contract: 1..4095 bytes, at most 128 tokens and 8 levels,
 * and every string decodable within 4096 scalars. hosted_bytes and
 * hosted_tokens are what an expression's host claimed of it: those leaves
 * are the host's to bound (a track's 64 keys are more than 128 tokens). */
static bool payload_bounded(const ArgandJson *j, uint32_t at, uint32_t hosted_bytes, uint32_t hosted_tokens, int levels)
{
    const ArgandJsonToken *t = argand_json_token(j, at);
    if (!t) return false;
    const uint32_t length = t->end - t->start;
    if (length < 1 || length - hosted_bytes > ARGAND_DATA_PAYLOAD_BYTES || t->next - at - hosted_tokens > ARGAND_DATA_PAYLOAD_TOKENS ||
        !payload_depth(j, at, 1, levels))
        return false;
    for (uint32_t i = at; i < t->next; i++) {
        size_t count;
        if (argand_json_token(j, i)->type == ARGAND_JSON_STRING && (argand_json_scalars(j, i, NULL, 0, &count) == ARGAND_RESULT_INVALID_ARGUMENT || count > 4096))
            return false;
    }
    return true;
}

/* An operator is an object and the array or the object of its operands: two levels of JSON for one of the formula, which
 * the compiler counts, and at the bottom a literal with levels of its own. */
enum { EXPRESSION_LEVELS = 2 * ARGAND_EXPRESSION_DEPTH + ARGAND_DATA_PAYLOAD_DEPTH };

static bool payload_valid(const ArgandJson *j, uint32_t at) { return payload_bounded(j, at, 0, 0, ARGAND_DATA_PAYLOAD_DEPTH); }

static bool path_valid(const ArgandStore *store, const char *path)
{
    if (!path || path[0] != '/') return false;
    size_t n = 0;                  /* A bounded length; strnlen is not C99. */
    while (n < store->path_bytes && path[n]) ++n;
    return n < store->path_bytes;
}

static bool root_matches(ArgandDataKind kind, ArgandJsonType type)
{
    return kind == ARGAND_DATA_JSON || (kind == ARGAND_DATA_BOOLEAN && (type == ARGAND_JSON_TRUE || type == ARGAND_JSON_FALSE)) ||
           (kind == ARGAND_DATA_STRING && type == ARGAND_JSON_STRING);
}

/* The slot whose path a JSON string token names, read in place: a path is as long as the store allows. */
static uint32_t store_find_token(const ArgandStore *store, const ArgandJson *j, uint32_t token)
{
    if (!store || token == ARGAND_JSON_NONE || argand_json_token(j, token)->type != ARGAND_JSON_STRING) return ARGAND_JSON_NONE;
    for (uint32_t i = 0; i < store->count; i++)
        if (store->slots[i].used && argand_json_string_equal(j, token, store->slots[i].path)) return i;
    return ARGAND_JSON_NONE;
}

uint32_t argand_store_find_bytes(const ArgandStore *store, ArgandByteView path)
{
    if (!store || (!path.data && path.count)) return ARGAND_JSON_NONE;
    for (uint32_t i = 0; i < store->count; i++)
        if (store->slots[i].used && strlen(store->slots[i].path) == path.count && !memcmp(store->slots[i].path, path.data, path.count)) return i;
    return ARGAND_JSON_NONE;
}

uint32_t argand_store_find(const ArgandStore *store, const char *path)
{
    if (!store || !path) return ARGAND_JSON_NONE;
    for (uint32_t i = 0; i < store->count; i++)
        if (store->slots[i].used && !strcmp(store->slots[i].path, path)) return i;
    return ARGAND_JSON_NONE;
}

ArgandResult argand_store_define(ArgandStore *store, const char *path, ArgandDataKind kind, ArgandByteView literal, uint32_t *slot)
{
    if (!store || !path_valid(store, path) || kind > ARGAND_DATA_JSON || (!literal.data && literal.count)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (argand_store_find(store, path) != ARGAND_JSON_NONE) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandJson *json = NULL;
    double number = 0;
    if (literal.count) {
        ArgandResult r = argand_json_parse(argand_allocator_arg(&store->allocator), literal, NULL, &json, NULL);
        if (r) return r;
        const ArgandJsonToken *t = argand_json_token(json, 0);
        if (kind == ARGAND_DATA_NUMBER) {
            const bool ok = t->type == ARGAND_JSON_NUMBER && bounded(t->number);
            number = t->number;
            argand_json_destroy(json);
            json = NULL;
            if (!ok) return ARGAND_RESULT_OUT_OF_RANGE;
        } else if (!root_matches(kind, t->type) || !payload_valid(json, 0)) {
            argand_json_destroy(json);
            return ARGAND_RESULT_INVALID_ARGUMENT;
        }
    } else if (kind != ARGAND_DATA_NUMBER) return ARGAND_RESULT_INVALID_ARGUMENT;
    char *kept = copy_path(&store->allocator, path);
    if (!kept) { argand_json_destroy(json); return ARGAND_RESULT_ALLOCATION_FAILED; }
    uint32_t index = store->count;
    for (uint32_t i = 0; i < store->count; i++) if (!store->slots[i].used) { index = i; break; }
    if (index == store->count && store->count == store->capacity) {
        const uint32_t next = store->capacity ? store->capacity * 2 : 16;
        Slot *grown = (Slot *)argand_heap_resize(&store->allocator, store->slots, next * sizeof *grown);
        if (!grown) { argand_json_destroy(json); argand_heap_free(&store->allocator, kept); return ARGAND_RESULT_ALLOCATION_FAILED; }
        store->slots = grown;
        store->capacity = next;
    }
    Slot *s = &store->slots[index];
    memset(s, 0, sizeof *s);
    s->used = true;
    s->path = kept;
    s->kind = kind;
    s->number = number;
    s->json = json;
    if (index == store->count) store->count++;
    if (slot) *slot = index;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_store_remove(ArgandStore *store, uint32_t slot)
{
    if (!store || slot >= store->count || !store->slots[slot].used) return ARGAND_RESULT_INVALID_ARGUMENT;
    argand_json_destroy(store->slots[slot].json);
    argand_heap_free(&store->allocator, store->slots[slot].path);
    memset(&store->slots[slot], 0, sizeof store->slots[slot]);
    return ARGAND_RESULT_OK;
}

uint32_t argand_store_slots(const ArgandStore *store) { return store ? store->count : 0; }
bool argand_store_used(const ArgandStore *store, uint32_t slot) { return store && slot < store->count && store->slots[slot].used; }
const char *argand_store_path(const ArgandStore *store, uint32_t slot)
{
    return argand_store_used(store, slot) ? store->slots[slot].path : NULL;
}
ArgandDataKind argand_store_kind(const ArgandStore *store, uint32_t slot)
{
    return argand_store_used(store, slot) ? store->slots[slot].kind : ARGAND_DATA_NUMBER;
}
double argand_store_number(const ArgandStore *store, uint32_t slot)
{
    return argand_store_used(store, slot) ? store->slots[slot].number : 0;
}
const ArgandJson *argand_store_json(const ArgandStore *store, uint32_t slot)
{
    return argand_store_used(store, slot) ? store->slots[slot].json : NULL;
}

ArgandResult argand_store_set_number(ArgandStore *store, uint32_t slot, double value)
{
    if (!argand_store_used(store, slot) || store->slots[slot].kind != ARGAND_DATA_NUMBER) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!bounded(value)) return ARGAND_RESULT_OUT_OF_RANGE;
    store->slots[slot].number = value;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_store_set_clock(ArgandStore *store, uint32_t slot, double value)
{
    if (!argand_store_used(store, slot) || store->slots[slot].kind != ARGAND_DATA_NUMBER) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!within(value, EXACT_LIMIT)) return ARGAND_RESULT_OUT_OF_RANGE;
    store->slots[slot].number = value;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_store_set_json(ArgandStore *store, uint32_t slot, const ArgandJson *json, uint32_t token)
{
    if (!argand_store_used(store, slot) || !argand_json_token(json, token)) return ARGAND_RESULT_INVALID_ARGUMENT;
    Slot *s = &store->slots[slot];
    if (s->kind == ARGAND_DATA_NUMBER || !root_matches(s->kind, argand_json_token(json, token)->type) || !payload_valid(json, token))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandJson *copy;
    const ArgandResult r = copy_json(&store->allocator, json, token, &copy);
    if (r) return r;
    argand_json_destroy(s->json);
    s->json = copy;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_store_write(const ArgandStore *store, uint32_t slot, ArgandJsonWriter *out)
{
    if (!argand_store_used(store, slot) || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    const Slot *s = &store->slots[slot];
    return s->json ? argand_json_write_raw(out, argand_json_text(s->json)) : argand_json_write_number(out, s->number);
}

/* ---- payload paths ---- */

bool argand_payload_path_valid(const char *path)
{
    if (!path) return false;
    size_t length = 0;
    while (length < 128 && path[length]) length++;
    if (length == 128 || (length && path[0] != '/')) return false;
    for (size_t i = 0; i < length; i++)
        if (path[i] == '~') {
            if (i + 1 >= length || (path[i + 1] != '0' && path[i + 1] != '1')) return false;
            i++;
        }
    return true;
}

ArgandResult argand_payload_resolve(const ArgandJson *p, uint32_t root, const char *path, uint32_t *out)
{
    const ArgandJsonToken *top = argand_json_token(p, root);
    if (!top || !out || !argand_payload_path_valid(path)) return ARGAND_RESULT_INVALID_ARGUMENT;
    uint32_t at = root;
    size_t pos = 0;
    while (path[pos]) {
        char segment[128];
        size_t length = 0;
        pos++;
        while (path[pos] && path[pos] != '/') {
            char ch = path[pos++];
            if (ch == '~') ch = path[pos++] == '0' ? '~' : '/';
            segment[length++] = ch;
        }
        segment[length] = 0;
        const ArgandJsonToken *t = argand_json_token(p, at);
        uint32_t found = ARGAND_JSON_NONE;
        if (t->type == ARGAND_JSON_OBJECT) {
            for (uint32_t key = at + 1; key < t->next; key = argand_json_token(p, key + 1)->next) {
                char name[128];
                if (argand_json_string(p, key, name, sizeof name, NULL) == ARGAND_RESULT_OK && !strcmp(segment, name)) {
                    found = key + 1;
                    break;
                }
            }
        } else if (t->type == ARGAND_JSON_ARRAY) {
            if (!length || (length > 1 && segment[0] == '0')) return ARGAND_RESULT_INVALID_ARGUMENT;
            unsigned index = 0;
            for (size_t k = 0; k < length; k++) {
                if (segment[k] < '0' || segment[k] > '9') return ARGAND_RESULT_INVALID_ARGUMENT;
                index = index * 10u + (unsigned)(segment[k] - '0');
                if (index >= 128) return ARGAND_RESULT_INVALID_ARGUMENT;
            }
            uint32_t child = at + 1;
            for (unsigned k = 0; k < index && child < t->next; k++) child = argand_json_token(p, child)->next;
            if (child < t->next) found = child;
        }
        if (found == ARGAND_JSON_NONE) return ARGAND_RESULT_INVALID_ARGUMENT;
        at = found;
    }
    *out = at;
    return ARGAND_RESULT_OK;
}

/* ---- formulas ---- */

/* Node kinds. Numeric: 0 literal, 1 path, 2 intentField, 3..17 operators,
 * 18 intentPath, 19 host. Data: 0 literal token, 1 path, 2 intentPath,
 * 3 concat, 4 and, 5 or, 6 not, 7 equal, 8 if, 9 array, 10 object,
 * 11 path with pointer, 12..15 comparisons, 16 text, 20 host, and numeric nodes
 * spliced at 100 + their numeric kind. */
enum { K_NUMERIC_HOST = 19, K_DATA_HOST = 20, K_SPLICE = 100 };

typedef struct Node {
    int kind, ref;
    double value;
    uint8_t count;
    uint8_t children[ARGAND_EXPRESSION_CHILDREN];
    char path[128];
    uint64_t host;
} Node;

struct ArgandExpression {
    ArgandAllocator allocator;
    ArgandExpressionLanguage language;
    ArgandJson *source;
    int count;
    bool intent, host;
    unsigned reads;                /* ARGAND_EXPRESSION_ bits, as its host marked it. */
    ArgandExpressionSample sample;
    Node nodes[ARGAND_EXPRESSION_NODES];
};

typedef struct Compiler {
    const ArgandStore *store;
    const ArgandJson *j;
    const ArgandExpressionHost *host;
    ArgandExpression *f;
    uint32_t hosted_bytes, hosted_tokens;   /* of the leaves the host has claimed */
} Compiler;

typedef struct Unit { const char *name; int dimension; double scale, offset; } Unit;
static const Unit units[] = {
    {"seconds", 0, 1, 0}, {"milliseconds", 0, .001, 0}, {"microseconds", 0, .000001, 0},
    {"nanoseconds", 0, .000000001, 0}, {"minutes", 0, 60, 0}, {"hours", 0, 3600, 0},
    {"meters", 1, 1, 0}, {"centimeters", 1, .01, 0}, {"millimeters", 1, .001, 0}, {"kilometers", 1, 1000, 0},
    {"degrees", 2, .017453292519943295, 0}, {"radians", 2, 1, 0},
    {"celsius", 3, 1, 273.15}, {"fahrenheit", 3, 5.0 / 9.0, 255.37222222222222222}, {"kelvin", 3, 1, 0}
};
static int unit_index(const ArgandJson *j, uint32_t at)
{
    for (int i = 0; i < 15; i++) if (argand_json_string_equal(j, at, units[i].name)) return i;
    return -1;
}
static bool unit_pair(int ref)
{
    const int from = ref / 16, to = ref % 16;
    return ref >= 0 && from < 15 && to < 15 && units[from].dimension == units[to].dimension;
}

static const char *const numeric_names[15] = {"add", "subtract", "multiply", "divide", "min", "max", "negate", "abs",
                                              "clamp", "floor", "ceil", "round", "lerp", "remap", "convert"};
static const char *const data_names[13] = {"concat", "and", "or", "not", "equal", "if", "array", "object",
                                           "lessThan", "lessOrEqual", "greaterThan", "greaterOrEqual", "text"};

static uint32_t field(const ArgandJson *j, uint32_t at, const char *name)
{
    return at == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_field(j, at, name);
}

/* The object has only members named in the space-separated list. */
static bool allowed(const ArgandJson *j, uint32_t at, const char *names)
{
    const ArgandJsonToken *t = argand_json_token(j, at);
    if (!t || t->type != ARGAND_JSON_OBJECT) return false;
    for (uint32_t k = at + 1; k < t->next; k = argand_json_token(j, k + 1)->next) {
        char name[128];
        if (argand_json_string(j, k, name, sizeof name, NULL)) return false;
        const size_t n = strlen(name);
        bool found = false;
        for (const char *p = names; *p;) {
            const char *q = p;
            while (*q && *q != ' ') q++;
            if ((size_t)(q - p) == n && !memcmp(p, name, n)) found = true;
            p = *q ? q + 1 : q;
        }
        if (!found) return false;
    }
    return true;
}

static int type_of(const ArgandJson *j, uint32_t at)
{
    const ArgandJsonToken *t = argand_json_token(j, at);
    return t ? (int)t->type : 0;
}

static int find_number_slot_token(const ArgandStore *s, const ArgandJson *j, uint32_t token)
{
    const uint32_t slot = store_find_token(s, j, token);
    return slot == ARGAND_JSON_NONE ? -1 : (int)slot;
}

static int claim_host(Compiler *c, uint32_t at, bool numeric_only, Node *n)
{
    if (!c->host || !c->host->compile || type_of(c->j, at) != ARGAND_JSON_OBJECT) return 0;
    bool claimed = false, numeric = false;
    uint64_t reference = 0;
    if (c->host->compile(c->host->context, c->j, at, &claimed, &numeric, &reference) != ARGAND_RESULT_OK) return -1;
    if (!claimed || (numeric_only && !numeric)) return 0;
    n->host = reference;
    n->ref = (int)at;
    n->kind = numeric ? K_NUMERIC_HOST : K_DATA_HOST;
    c->f->host = true;
    const ArgandJsonToken *leaf = argand_json_token(c->j, at);
    c->hosted_bytes += leaf->end - leaf->start;
    c->hosted_tokens += leaf->next - at;
    return 1;
}

/* Numeric formula compiler into nodes[base..]; returns the node index or -1. */
static int compile_numeric(Compiler *c, Node *nodes, int *count, uint32_t at, int depth, bool *intent)
{
    const ArgandJson *j = c->j;
    if (at == ARGAND_JSON_NONE || !argand_json_token(j, at) || depth > ARGAND_EXPRESSION_DEPTH || *count >= ARGAND_EXPRESSION_NODES) return -1;
    const int index = (*count)++;
    Node *n = &nodes[index];
    memset(n, 0, sizeof *n);
    n->ref = -1;
    const ArgandJsonToken *t = argand_json_token(j, at);
    if (t->type == ARGAND_JSON_NUMBER) { n->value = t->number; return bounded(n->value) ? index : -1; }
    if (t->type != ARGAND_JSON_OBJECT) return -1;
    uint32_t arg = field(j, at, "path");
    if (arg != ARGAND_JSON_NONE) {
        if (!allowed(j, at, "path") || argand_json_token(j, arg)->type != ARGAND_JSON_STRING) return -1;
        n->kind = 1;
        n->ref = find_number_slot_token(c->store, j, arg);
        return n->ref >= 0 && argand_store_kind(c->store, (uint32_t)n->ref) == ARGAND_DATA_NUMBER ? index : -1;
    }
    arg = field(j, at, "intentField");
    if (arg != ARGAND_JSON_NONE) {
        static const char *const fields[] = {"value", "id", "messageId", "actionId", "messageSequence", "atUs"};
        if (!allowed(j, at, "intentField")) return -1;
        n->kind = 2;
        for (int i = 0; i < 6; i++) if (argand_json_string_equal(j, arg, fields[i])) n->ref = i;
        if (n->ref < 0) return -1;
        *intent = true;
        return index;
    }
    arg = field(j, at, "intentPath");
    if (arg != ARGAND_JSON_NONE) {
        if (!allowed(j, at, "intentPath") || argand_json_string(j, arg, n->path, sizeof n->path, NULL) ||
            !argand_payload_path_valid(n->path)) return -1;
        n->kind = 18;
        *intent = true;
        return index;
    }
    int op = -1;
    for (int k = 0; k < 15; k++) if (field(j, at, numeric_names[k]) != ARGAND_JSON_NONE) { op = k; break; }
    if (op < 0) return claim_host(c, at, true, n) == 1 ? index : -1;
    if (!allowed(j, at, numeric_names[op])) return -1;
    n->kind = op + 3;
    arg = field(j, at, numeric_names[op]);
    uint32_t children[ARGAND_EXPRESSION_CHILDREN];
    int count_children = 0;
    if (op == 6 || op == 7 || (op >= 9 && op <= 11)) children[count_children++] = arg;
    else if (op == 8) {
        if (type_of(j, arg) != ARGAND_JSON_OBJECT || !allowed(j, arg, "value min max")) return -1;
        children[count_children++] = field(j, arg, "value");
        children[count_children++] = field(j, arg, "min");
        children[count_children++] = field(j, arg, "max");
    } else if (op == 12 || op == 13) {
        static const char *const keys3[] = {"from", "to", "amount"};
        static const char *const keys5[] = {"value", "inMin", "inMax", "outMin", "outMax"};
        if (type_of(j, arg) != ARGAND_JSON_OBJECT || !allowed(j, arg, op == 12 ? "from to amount" : "value inMin inMax outMin outMax"))
            return -1;
        count_children = op == 12 ? 3 : 5;
        for (int k = 0; k < count_children; k++) children[k] = field(j, arg, op == 12 ? keys3[k] : keys5[k]);
    } else if (op == 14) {
        if (type_of(j, arg) != ARGAND_JSON_OBJECT || !allowed(j, arg, "value from to")) return -1;
        const int from = unit_index(j, field(j, arg, "from")), to = unit_index(j, field(j, arg, "to"));
        if (from < 0 || to < 0 || units[from].dimension != units[to].dimension) return -1;
        n->ref = from * 16 + to;
        children[count_children++] = field(j, arg, "value");
    } else {
        if (type_of(j, arg) != ARGAND_JSON_ARRAY) return -1;
        count_children = (int)argand_json_token(j, arg)->count;
        if (count_children < 2 || count_children > 16 || ((op == 1 || op == 3) && count_children != 2)) return -1;
        uint32_t child = arg + 1;
        for (int k = 0; k < count_children; k++) { children[k] = child; child = argand_json_token(j, child)->next; }
    }
    n->count = (uint8_t)count_children;
    for (int k = 0; k < count_children; k++) {
        const int child = compile_numeric(c, nodes, count, children[k], depth + 1, intent);
        if (child < 0) return -1;
        nodes[index].children[k] = (uint8_t)child;
    }
    return index;
}

static int compile_data(Compiler *c, uint32_t at, int depth);

static int numeric_children(Compiler *c, uint32_t at, int depth, int index)
{
    const ArgandJson *j = c->j;
    int op = -1;
    for (int k = 0; k < 15; k++) if (field(j, at, numeric_names[k]) != ARGAND_JSON_NONE) { op = k; break; }
    if (op < 0 || !allowed(j, at, numeric_names[op])) {
        Node *n = &c->f->nodes[index];
        return op < 0 && claim_host(c, at, false, n) == 1 ? index : -1;
    }
    Node *n = &c->f->nodes[index];
    n->kind = 103 + op;
    n->ref = -1;
    const uint32_t arg = field(j, at, numeric_names[op]);
    uint32_t children[ARGAND_EXPRESSION_CHILDREN];
    int count = 0;
    if (op == 6 || op == 7 || (op >= 9 && op <= 11)) children[count++] = arg;
    else if (op == 8 || op == 12 || op == 13 || op == 14) {
        static const char *const clamp[] = {"value", "min", "max"}, *const lerp[] = {"from", "to", "amount"},
                                 *const remap[] = {"value", "inMin", "inMax", "outMin", "outMax"};
        if (type_of(j, arg) != ARGAND_JSON_OBJECT) return -1;
        if (op == 14) {
            if (!allowed(j, arg, "value from to")) return -1;
            const int from = unit_index(j, field(j, arg, "from")), to = unit_index(j, field(j, arg, "to"));
            if (from < 0 || to < 0 || units[from].dimension != units[to].dimension) return -1;
            n->ref = from * 16 + to;
            children[count++] = field(j, arg, "value");
        } else {
            if (!allowed(j, arg, op == 8 ? "value min max" : op == 12 ? "from to amount" : "value inMin inMax outMin outMax"))
                return -1;
            count = op == 13 ? 5 : 3;
            for (int k = 0; k < count; k++) children[k] = field(j, arg, op == 8 ? clamp[k] : op == 12 ? lerp[k] : remap[k]);
        }
    } else {
        if (type_of(j, arg) != ARGAND_JSON_ARRAY) return -1;
        count = (int)argand_json_token(j, arg)->count;
        if (count < 2 || count > 16 || ((op == 1 || op == 3) && count != 2)) return -1;
        uint32_t child = arg + 1;
        for (int k = 0; k < count; k++) { children[k] = child; child = argand_json_token(j, child)->next; }
    }
    n->count = (uint8_t)count;
    for (int k = 0; k < count; k++) {
        const int child = compile_data(c, children[k], depth + 1);
        if (child < 0) return -1;
        c->f->nodes[index].children[k] = (uint8_t)child;
    }
    return index;
}

static int compile_data(Compiler *c, uint32_t at, int depth)
{
    const ArgandJson *j = c->j;
    ArgandExpression *f = c->f;
    if (at == ARGAND_JSON_NONE || !argand_json_token(j, at) || depth > ARGAND_EXPRESSION_DEPTH || f->count >= ARGAND_EXPRESSION_NODES) return -1;
    const int index = f->count++;
    Node *n = &f->nodes[index];
    memset(n, 0, sizeof *n);
    n->ref = -1;
    const int type = type_of(j, at);
    if (type != ARGAND_JSON_OBJECT) {
        if (type == ARGAND_JSON_ARRAY) return -1;
        n->ref = (int)at;
        return index;
    }
    uint32_t arg = field(j, at, "literal");
    if (arg != ARGAND_JSON_NONE) {
        if (!allowed(j, at, "literal") || !payload_depth(j, arg, 1, ARGAND_DATA_PAYLOAD_DEPTH)) return -1;
        n->ref = (int)arg;
        return index;
    }
    arg = field(j, at, "path");
    if (arg != ARGAND_JSON_NONE) {
        if (!allowed(j, at, "path pointer") || argand_json_token(j, arg)->type != ARGAND_JSON_STRING) return -1;
        n->kind = 1;
        n->ref = find_number_slot_token(c->store, j, arg);
        const uint32_t pointer = field(j, at, "pointer");
        if (pointer != ARGAND_JSON_NONE) {
            if (n->ref < 0 || argand_store_kind(c->store, (uint32_t)n->ref) == ARGAND_DATA_NUMBER ||
                argand_json_string(j, pointer, n->path, sizeof n->path, NULL) || !argand_payload_path_valid(n->path)) return -1;
            n->kind = 11;
        }
        return n->ref >= 0 ? index : -1;
    }
    arg = field(j, at, "intentPath");
    if (arg != ARGAND_JSON_NONE) {
        if (!allowed(j, at, "intentPath") || argand_json_string(j, arg, n->path, sizeof n->path, NULL) ||
            !argand_payload_path_valid(n->path)) return -1;
        n->kind = 2;
        f->intent = true;
        return index;
    }
    int op = -1;
    for (int k = 0; k < 13; k++) if (field(j, at, data_names[k]) != ARGAND_JSON_NONE) { op = k; break; }
    if (op < 0) {
        Node numeric[ARGAND_EXPRESSION_NODES];
        int count = 0;
        bool intent = false;
        const uint32_t hosted_bytes = c->hosted_bytes, hosted_tokens = c->hosted_tokens;
        if (compile_numeric(c, numeric, &count, at, depth, &intent) != 0) {
            /* Not all numbers: what was claimed on the way is claimed again below. */
            c->hosted_bytes = hosted_bytes;
            c->hosted_tokens = hosted_tokens;
            return numeric_children(c, at, depth, index);
        }
        if (index + count > ARGAND_EXPRESSION_NODES) return -1;
        for (int k = 0; k < count; k++) {
            Node copy = numeric[k];
            copy.kind += K_SPLICE;
            for (int child = 0; child < copy.count; child++) copy.children[child] = (uint8_t)(copy.children[child] + index);
            f->nodes[index + k] = copy;
        }
        f->count = index + count;
        f->intent |= intent;
        return index;
    }
    if (!allowed(j, at, op == 12 ? "text decimals" : data_names[op])) return -1;
    n->kind = op >= 8 ? op + 4 : op + 3;
    arg = field(j, at, data_names[op]);
    uint32_t children[ARGAND_EXPRESSION_CHILDREN];
    int count = 0;
    if (op == 7) {
        if (type_of(j, arg) != ARGAND_JSON_OBJECT || argand_json_token(j, arg)->count > 16) return -1;
        n->ref = (int)arg;
        count = (int)argand_json_token(j, arg)->count;
        uint32_t key = arg + 1;
        for (int k = 0; k < count; k++) { children[k] = key + 1; key = argand_json_token(j, key + 1)->next; }
    } else if (op == 3) children[count++] = arg;
    else if (op == 12) {
        /* ref is the count of decimals, -1 for the shortest form. */
        const uint32_t decimals = field(j, at, "decimals");
        if (decimals != ARGAND_JSON_NONE) {
            const ArgandJsonToken *places = argand_json_token(j, decimals);
            if (places->type != ARGAND_JSON_NUMBER || !(places->number >= 0 && places->number <= 9) ||
                places->number != (double)(int)places->number) return -1;
            n->ref = (int)places->number;
        }
        children[count++] = arg;
    }
    else if (op == 5) {
        if (type_of(j, arg) != ARGAND_JSON_OBJECT || !allowed(j, arg, "condition then else")) return -1;
        children[count++] = field(j, arg, "condition");
        children[count++] = field(j, arg, "then");
        children[count++] = field(j, arg, "else");
    } else {
        if (type_of(j, arg) != ARGAND_JSON_ARRAY) return -1;
        count = (int)argand_json_token(j, arg)->count;
        if (count < (op == 6 ? 0 : 2) || count > 16 || ((op == 4 || op >= 8) && count != 2)) return -1;
        uint32_t child = arg + 1;
        for (int k = 0; k < count; k++) { children[k] = child; child = argand_json_token(j, child)->next; }
    }
    n->count = (uint8_t)count;
    for (int k = 0; k < count; k++) {
        const int child = compile_data(c, children[k], depth + 1);
        if (child < 0) return -1;
        f->nodes[index].children[k] = (uint8_t)child;
    }
    return index;
}

ArgandResult argand_expression_compile(const ArgandAllocator *allocator, const ArgandStore *store, ArgandExpressionLanguage language,
                                       const ArgandJson *json, uint32_t token, const ArgandExpressionHost *host,
                                       ArgandExpression **out)
{
    ArgandAllocator a;
    if (!store || !out || !argand_json_token(json, token) || language > ARGAND_EXPRESSION_DATA || !argand_allocator_get(allocator, &a))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandExpression *f = (ArgandExpression *)argand_heap_zalloc(&a, sizeof *f);
    if (!f) return ARGAND_RESULT_ALLOCATION_FAILED;
    f->allocator = a;
    f->language = language;
    ArgandResult r = copy_json(&a, json, token, &f->source);
    if (r) { argand_heap_free(&a, f); return r; }
    Compiler c = {store, f->source, host, f, 0, 0};
    bool ok;
    if (language == ARGAND_EXPRESSION_NUMERIC) {
        int count = 0;
        bool intent = false;
        ok = compile_numeric(&c, f->nodes, &count, 0, 1, &intent) == 0;
        f->count = count;
        f->intent = intent;
    } else ok = compile_data(&c, 0, 1) == 0 && payload_bounded(json, token, c.hosted_bytes, c.hosted_tokens, EXPRESSION_LEVELS);
    if (!ok) { argand_expression_destroy(f); return ARGAND_RESULT_INVALID_ARGUMENT; }
    *out = f;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_expression_clone(const ArgandExpression *expression, ArgandExpression **out)
{
    if (!expression || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandExpression *f = (ArgandExpression *)argand_heap_alloc(&expression->allocator, sizeof *f);
    if (!f) return ARGAND_RESULT_ALLOCATION_FAILED;
    *f = *expression;
    const ArgandResult r = copy_json(&f->allocator, expression->source, 0, &f->source);
    if (r) { argand_heap_free(&f->allocator, f); return r; }
    *out = f;
    return ARGAND_RESULT_OK;
}

void argand_expression_destroy(ArgandExpression *expression)
{
    if (!expression) return;
    ArgandAllocator a = expression->allocator;
    argand_json_destroy(expression->source);
    argand_heap_free(&a, expression);
}

ArgandExpressionLanguage argand_expression_language(const ArgandExpression *e) { return e ? e->language : ARGAND_EXPRESSION_NUMERIC; }
size_t argand_expression_nodes(const ArgandExpression *e) { return e ? (size_t)e->count : 0; }
bool argand_expression_uses_intent(const ArgandExpression *e) { return e && e->intent; }
bool argand_expression_uses_host(const ArgandExpression *e) { return e && e->host; }
void argand_expression_mark(ArgandExpression *e, unsigned reads, ArgandExpressionSample sample)
{
    if (!e) return;
    e->reads |= reads;
    e->sample = sample;
}
bool argand_expression_moves(const ArgandExpression *e) { return e && (e->reads & ~(unsigned)ARGAND_EXPRESSION_LIVE); }
bool argand_expression_live(const ArgandExpression *e) { return e && (e->reads & ARGAND_EXPRESSION_LIVE); }

/* A clock is read, or a value that holds one (only a clock's formula writes
 * a value beyond 1e12). */
bool argand_expression_wide(const ArgandExpression *e, const ArgandStore *store)
{
    if (!e) return false;
    if (e->reads & ARGAND_EXPRESSION_CLOCK) return true;
    for (int i = 0; i < e->count; i++) {
        const Node *n = &e->nodes[i];
        const bool numeric = e->language == ARGAND_EXPRESSION_NUMERIC;
        if (n->kind == (numeric ? 2 : K_SPLICE + 2) && n->ref == 5) return true;
        if ((n->kind == 1 || (!numeric && n->kind == K_SPLICE + 1)) && !bounded(argand_store_number(store, (uint32_t)n->ref))) return true;
    }
    return false;
}
ArgandByteView argand_expression_source(const ArgandExpression *e) { return e ? argand_json_text(e->source) : (ArgandByteView){0}; }

bool argand_expression_uses_slot(const ArgandExpression *e, uint32_t slot)
{
    if (!e) return false;
    for (int i = 0; i < e->count; i++) {
        const int k = e->nodes[i].kind;
        const bool path = e->language == ARGAND_EXPRESSION_NUMERIC ? k == 1 : (k == 1 || k == 11 || k == 101);
        if (path && e->nodes[i].ref == (int)slot) return true;
    }
    return false;
}

/* Bounded operators shared by both languages. kind is the numeric kind. */
static bool operation(int kind, int ref, const double *args, int count, double limit, double *out)
{
    if (kind < 3 || kind > 17 || count < 1 || count > 16) return false;
    if ((kind == 9 || kind == 10 || (kind >= 12 && kind <= 14) || kind == 17) ? count != 1 :
        (kind == 11 || kind == 15) ? count != 3 : kind == 16 ? count != 5 :
        (kind == 4 || kind == 6) ? count != 2 : count < 2) return false;
    for (int k = 0; k < count; k++) if (!within(args[k], limit)) return false;
    double x = 0;
    if (kind == 9) x = -args[0];
    else if (kind == 10) x = args[0] == 0 ? 0 : args[0] < 0 ? -args[0] : args[0];
    else if (kind == 11) {
        if (args[1] > args[2]) return false;
        x = args[0] < args[1] ? args[1] : args[0] > args[2] ? args[2] : args[0];
    } else if (kind >= 12 && kind <= 14) {
        const double v = kind == 13 ? -args[0] : args[0];
        const int64_t i = (int64_t)v;
        const double fl = (double)i - (v < (double)i);
        x = kind == 12 ? fl : kind == 13 ? -fl : fl;
        if (kind == 14 && args[0] - fl >= .5) x += 1;
    } else if (kind == 15) {
        const double span = args[1] - args[0], scaled = span * args[2];
        if (!within(span, limit) || !within(scaled, limit)) return false;
        x = args[0] + scaled;
    } else if (kind == 16) {
        const double input = args[2] - args[1], output = args[4] - args[3], delta = args[0] - args[1];
        if (input == 0 || !within(input, limit) || !within(output, limit) || !within(delta, limit)) return false;
        const double fraction = delta / input, scaled = fraction * output;
        if (!within(fraction, limit) || !within(scaled, limit)) return false;
        x = args[3] + scaled;
    } else if (kind == 17) {
        if (!unit_pair(ref)) return false;
        const Unit *from = &units[ref / 16], *to = &units[ref % 16];
        const double scaled = args[0] * from->scale, canonical = scaled + from->offset, delta = canonical - to->offset;
        if (!within(scaled, limit) || !within(canonical, limit) || !within(delta, limit)) return false;
        x = delta / to->scale;
    } else {
        x = args[0];
        for (int k = 1; k < count; k++) {
            switch (kind) {
            case 3: x += args[k]; break;
            case 4: x -= args[k]; break;
            case 5: x *= args[k]; break;
            case 6: if (args[k] == 0) return false; x /= args[k]; break;
            case 7: if (args[k] < x) x = args[k]; break;
            case 8: if (args[k] > x) x = args[k]; break;
            default: return false;
            }
            if (!within(x, limit)) return false;
        }
    }
    if (!within(x, limit)) return false;
    *out = x;
    return true;
}

static bool intent_field(const ArgandExpressionIntent *q, int ref, double *x)
{
    if (!q) return false;
    switch (ref) {
    case 0: *x = q->value; return true;
    case 1: *x = (double)q->id; return true;
    case 2: *x = q->message_id; return true;
    case 3: *x = q->action_id; return true;
    case 4: *x = (double)q->message_sequence; return true;
    case 5: *x = (double)q->at_us; return true;
    }
    return false;
}

static bool payload_number(const ArgandExpressionIntent *q, const char *path, double *x)
{
    uint32_t at;
    if (!q || !q->payload || argand_payload_resolve(q->payload, 0, path, &at)) return false;
    const ArgandJsonToken *t = argand_json_token(q->payload, at);
    if (t->type != ARGAND_JSON_NUMBER || !bounded(t->number)) return false;
    *x = t->number;
    return true;
}

typedef struct Eval {
    const ArgandExpression *f;
    const ArgandStore *values;
    const ArgandExpressionIntent *intent;
    const ArgandExpressionHost *host;
    ArgandJson *arena[ARGAND_EXPRESSION_NODES + 1];
    int arena_count;
    ArgandJsonWriter *scratch;
    double limit;
} Eval;

static bool host_value(Eval *e, const Node *n, ArgandJson **out)
{
    if (!e->host || !e->host->evaluate || e->arena_count > ARGAND_EXPRESSION_NODES) return false;
    if (!e->scratch && argand_json_writer_create(argand_allocator_arg(&e->f->allocator), 0, &e->scratch)) return false;
    argand_json_writer_reset(e->scratch);
    if (e->host->evaluate(e->host->context, e->f->source, (uint32_t)n->ref, n->host, e->scratch) ||
        argand_json_writer_status(e->scratch)) return false;
    const ArgandJsonLimits limits = {.bytes = ARGAND_DATA_PAYLOAD_BYTES, .tokens = ARGAND_DATA_PAYLOAD_TOKENS, .depth = ARGAND_DATA_PAYLOAD_DEPTH};
    ArgandJson *json;
    if (argand_json_parse(argand_allocator_arg(&e->f->allocator), argand_json_writer_view(e->scratch), &limits, &json, NULL)) return false;
    e->arena[e->arena_count++] = json;
    *out = json;
    return true;
}

static bool host_number(Eval *e, const Node *n, double *out)
{
    if (e->host && e->f->sample && e->f->sample(e->host->context, e->f->source, (uint32_t)n->ref, n->host, out)) return true;
    ArgandJson *json;
    if (!host_value(e, n, &json) || argand_json_token(json, 0)->type != ARGAND_JSON_NUMBER) return false;
    *out = argand_json_token(json, 0)->number;
    return true;
}

static bool numeric_eval(Eval *e, int at, double *out)
{
    const Node *n = &e->f->nodes[at];
    double x = 0;
    if (n->kind == 0) x = n->value;
    else if (n->kind == 1) {
        if (!argand_store_used(e->values, (uint32_t)n->ref) || argand_store_kind(e->values, (uint32_t)n->ref) != ARGAND_DATA_NUMBER) return false;
        x = argand_store_number(e->values, (uint32_t)n->ref);
    } else if (n->kind == 2) { if (!intent_field(e->intent, n->ref, &x)) return false; }
    else if (n->kind == 18) { if (!payload_number(e->intent, n->path, &x)) return false; }
    else if (n->kind == K_NUMERIC_HOST) { if (!host_number(e, n, &x)) return false; }
    else {
        double args[16];
        for (int k = 0; k < n->count; k++) if (!numeric_eval(e, n->children[k], &args[k])) return false;
        return operation(n->kind, n->ref, args, n->count, e->limit, out);
    }
    if (!within(x, e->limit)) return false;
    *out = x;
    return true;
}

typedef struct Result { int type; double number; const ArgandJson *source; uint32_t token; } Result;

static bool token_result(const ArgandJson *source, uint32_t at, Result *out)
{
    const ArgandJsonToken *t = argand_json_token(source, at);
    if (!t) return false;
    *out = (Result){(int)t->type, t->number, source, at};
    return true;
}

static bool equal(Result a, Result b)
{
    if (a.type != b.type) return false;
    if (a.type == ARGAND_JSON_NUMBER) return a.number == b.number;
    if (a.type == ARGAND_JSON_TRUE || a.type == ARGAND_JSON_FALSE || a.type == ARGAND_JSON_NULL) return true;
    if (!a.source || !b.source) return false;
    return argand_json_equal(a.source, a.token, b.source, b.token);
}

static ArgandResult write_result(ArgandJsonWriter *w, Result v)
{
    if (v.source) return argand_json_write_raw(w, argand_json_span(v.source, v.token));
    if (v.type == ARGAND_JSON_NUMBER) return argand_json_write_number(w, v.number);
    if (v.type == ARGAND_JSON_TRUE || v.type == ARGAND_JSON_FALSE) return argand_json_write_bool(w, v.type == ARGAND_JSON_TRUE);
    if (v.type == ARGAND_JSON_NULL) return argand_json_write_null(w);
    return ARGAND_RESULT_INVALID_ARGUMENT;
}

typedef struct Text { char data[ARGAND_DATA_PAYLOAD_BYTES + 1]; size_t length; bool ok; } Text;

static void append(Text *t, const char *bytes, size_t n)
{
    if (!t->ok || n > ARGAND_DATA_PAYLOAD_BYTES - t->length) { t->ok = false; return; }
    memcpy(t->data + t->length, bytes, n);
    t->length += n;
}

static void append_result(Text *t, Result v)
{
    if (v.source) {
        const ArgandByteView span = argand_json_span(v.source, v.token);
        append(t, span.data, span.count);
    } else if (v.type == ARGAND_JSON_NUMBER) {
        char number[1100];
        size_t n;
        if (argand_json_number_format(v.number, number, sizeof number, &n)) t->ok = false;
        else append(t, number, n);
    } else if (v.type == ARGAND_JSON_TRUE) append(t, "true", 4);
    else if (v.type == ARGAND_JSON_FALSE) append(t, "false", 5);
    else if (v.type == ARGAND_JSON_NULL) append(t, "null", 4);
    else t->ok = false;
}

/* A number with a fixed count of decimals, halves away from zero. No printf:
 * its point follows the program's locale. A zero has no sign. */
static void append_fixed(Text *t, double number, int decimals)
{
    uint64_t scale = 1;
    for (int i = 0; i < decimals; i++) scale *= 10;
    const double size = number < 0 ? -number : number;
    uint64_t whole = (uint64_t)size;
    uint64_t part = (uint64_t)((size - (double)whole) * (double)scale + .5);
    const bool zero = !whole && !part;
    if (part >= scale) { part -= scale; whole++; }
    char digits[40];
    int at = (int)sizeof digits;
    for (int i = 0; i < decimals; i++) { digits[--at] = (char)('0' + part % 10); part /= 10; }
    if (decimals) digits[--at] = '.';
    do { digits[--at] = (char)('0' + whole % 10); whole /= 10; } while (whole);
    if (number < 0 && !zero) digits[--at] = '-';
    append(t, digits + at, sizeof digits - (size_t)at);
}

static bool built(Eval *e, const Text *text, Result *out)
{
    if (!text->ok || e->arena_count > ARGAND_EXPRESSION_NODES) return false;
    const ArgandJsonLimits limits = {.bytes = ARGAND_DATA_PAYLOAD_BYTES, .tokens = ARGAND_DATA_PAYLOAD_TOKENS, .depth = ARGAND_DATA_PAYLOAD_DEPTH};
    ArgandJson *json;
    if (argand_json_parse(argand_allocator_arg(&e->f->allocator), (ArgandByteView){text->data, text->length}, &limits, &json, NULL)) return false;
    e->arena[e->arena_count++] = json;
    return token_result(json, 0, out);
}

static bool truth(Result v, int *out)
{
    if (v.type != ARGAND_JSON_TRUE && v.type != ARGAND_JSON_FALSE) return false;
    *out = v.type == ARGAND_JSON_TRUE;
    return true;
}

static bool data_eval(Eval *e, int at, Result *out)
{
    const ArgandExpression *f = e->f;
    if (at < 0 || at >= f->count) return false;
    const Node *n = &f->nodes[at];
    if (n->kind == 0) return token_result(f->source, (uint32_t)n->ref, out);
    if (n->kind == 1) {
        if (!argand_store_used(e->values, (uint32_t)n->ref)) return false;
        const ArgandJson *typed = argand_store_json(e->values, (uint32_t)n->ref);
        if (typed) return token_result(typed, 0, out);
        *out = (Result){ARGAND_JSON_NUMBER, argand_store_number(e->values, (uint32_t)n->ref), NULL, 0};
        return true;
    }
    if (n->kind == 11) {
        const ArgandJson *typed = argand_store_json(e->values, (uint32_t)n->ref);
        uint32_t selected;
        return typed && !argand_payload_resolve(typed, 0, n->path, &selected) && token_result(typed, selected, out);
    }
    if (n->kind == 2) {
        uint32_t selected;
        return e->intent && e->intent->payload && !argand_payload_resolve(e->intent->payload, 0, n->path, &selected) &&
               token_result(e->intent->payload, selected, out);
    }
    if (n->kind == K_DATA_HOST) {
        ArgandJson *json;
        return host_value(e, n, &json) && token_result(json, 0, out);
    }
    if (n->kind >= K_SPLICE && n->kind <= K_SPLICE + 2) {
        double number = n->value;
        if (n->kind == K_SPLICE + 1) {
            if (!argand_store_used(e->values, (uint32_t)n->ref) || argand_store_kind(e->values, (uint32_t)n->ref) != ARGAND_DATA_NUMBER) return false;
            number = argand_store_number(e->values, (uint32_t)n->ref);
        }
        if (n->kind == K_SPLICE + 2 && !intent_field(e->intent, n->ref, &number)) return false;
        if (!within(number, e->limit)) return false;
        *out = (Result){ARGAND_JSON_NUMBER, number, NULL, 0};
        return true;
    }
    if (n->kind == K_SPLICE + 18) {
        uint32_t selected;
        if (!e->intent || !e->intent->payload || argand_payload_resolve(e->intent->payload, 0, n->path, &selected) ||
            !token_result(e->intent->payload, selected, out)) return false;
        return out->type == ARGAND_JSON_NUMBER && within(out->number, e->limit);
    }
    if (n->kind == K_SPLICE + K_NUMERIC_HOST) {
        double number;
        if (!host_number(e, n, &number) || !within(number, e->limit)) return false;
        *out = (Result){ARGAND_JSON_NUMBER, number, NULL, 0};
        return true;
    }
    Result args[16];
    if (n->kind == 8) {
        int condition;
        if (!data_eval(e, n->children[0], &args[0]) || !truth(args[0], &condition)) return false;
        return data_eval(e, n->children[condition ? 1 : 2], out);
    }
    for (int k = 0; k < n->count; k++) if (!data_eval(e, n->children[k], &args[k])) return false;
    if (n->kind == 9 || n->kind == 10) {
        const bool object = n->kind == 10;
        Text text = {{0}, 0, true};
        append(&text, object ? "{" : "[", 1);
        uint32_t key = object ? (uint32_t)n->ref + 1 : 0;
        for (int k = 0; k < n->count; k++) {
            if (k) append(&text, ",", 1);
            if (object) {
                const ArgandByteView name = argand_json_span(f->source, key);
                append(&text, name.data, name.count);
                append(&text, ":", 1);
                key = argand_json_token(f->source, key + 1)->next;
            }
            append_result(&text, args[k]);
        }
        append(&text, object ? "}" : "]", 1);
        return built(e, &text, out);
    }
    if (n->kind >= K_SPLICE + 3 && n->kind <= K_SPLICE + 17) {
        double numbers[16], result;
        for (int k = 0; k < n->count; k++) {
            if (args[k].type != ARGAND_JSON_NUMBER) return false;
            numbers[k] = args[k].number;
        }
        if (!operation(n->kind - K_SPLICE, n->ref, numbers, n->count, e->limit, &result)) return false;
        *out = (Result){ARGAND_JSON_NUMBER, result, NULL, 0};
        return true;
    }
    if (n->kind == 3) {
        Text text = {{0}, 0, true};
        append(&text, "\"", 1);
        for (int k = 0; k < n->count; k++) {
            if (args[k].type != ARGAND_JSON_STRING || !args[k].source) return false;
            const ArgandByteView span = argand_json_span(args[k].source, args[k].token);
            if (text.length + (span.count - 2) + 1 > ARGAND_DATA_PAYLOAD_BYTES) return false;
            append(&text, span.data + 1, span.count - 2);
        }
        append(&text, "\"", 1);
        return built(e, &text, out);
    }
    if (n->kind == 16) {
        if (args[0].type != ARGAND_JSON_NUMBER || !within(args[0].number, EXACT_LIMIT)) return false;
        Text text = {{0}, 0, true};
        append(&text, "\"", 1);
        if (n->ref >= 0) append_fixed(&text, args[0].number, n->ref);
        else {
            char number[ARGAND_NUMBER_BYTES];
            size_t length = 0;
            if (argand_json_number_short(args[0].number, number, &length)) return false;
            append(&text, number, length);
        }
        append(&text, "\"", 1);
        return built(e, &text, out);
    }
    int value = 0;
    if (n->kind >= 12 && n->kind <= 15) {
        if (args[0].type != ARGAND_JSON_NUMBER || args[1].type != ARGAND_JSON_NUMBER) return false;
        const double a = args[0].number, b = args[1].number;
        value = n->kind == 12 ? a < b : n->kind == 13 ? a <= b : n->kind == 14 ? a > b : a >= b;
    } else if (n->kind == 7) value = equal(args[0], args[1]);
    else if (n->kind == 6) { if (!truth(args[0], &value)) return false; value = !value; }
    else if (n->kind == 4 || n->kind == 5) {
        value = n->kind == 4;
        for (int k = 0; k < n->count; k++) {
            int next;
            if (!truth(args[k], &next)) return false;
            value = n->kind == 4 ? (value && next) : (value || next);
        }
    } else return false;
    *out = (Result){value ? ARGAND_JSON_TRUE : ARGAND_JSON_FALSE, 0, NULL, 0};
    return true;
}

static void eval_finish(Eval *e)
{
    for (int i = 0; i < e->arena_count; i++) argand_json_destroy(e->arena[i]);
    argand_json_writer_destroy(e->scratch);
}

ArgandResult argand_expression_evaluate(const ArgandExpression *expression, const ArgandStore *values,
                                        const ArgandExpressionIntent *intent, const ArgandExpressionHost *host,
                                        ArgandJsonWriter *out)
{
    if (!expression || !values || !out || expression->count < 1) return ARGAND_RESULT_INVALID_ARGUMENT;
    const bool wide = argand_expression_wide(expression, values);
    Eval e = {expression, values, intent, host, {0}, 0, NULL, wide ? CLOCK_LIMIT : ARGAND_DATA_NUMBER_LIMIT};
    ArgandResult r;
    if (expression->language == ARGAND_EXPRESSION_NUMERIC) {
        double x;
        r = numeric_eval(&e, 0, &x) && (!wide || within(x, EXACT_LIMIT)) ? argand_json_write_number(out, x) : ARGAND_RESULT_OUT_OF_RANGE;
    } else {
        Result result;
        if (!data_eval(&e, 0, &result)) r = ARGAND_RESULT_OUT_OF_RANGE;
        else if (result.source && argand_json_span(result.source, result.token).count > ARGAND_DATA_PAYLOAD_BYTES) r = ARGAND_RESULT_OUT_OF_RANGE;
        else r = write_result(out, result);
    }
    eval_finish(&e);
    return r;
}

ArgandResult argand_expression_number(const ArgandExpression *expression, const ArgandStore *values,
                                      const ArgandExpressionIntent *intent, const ArgandExpressionHost *host, double *out)
{
    if (!expression || !values || !out || expression->count < 1) return ARGAND_RESULT_INVALID_ARGUMENT;
    const bool wide = argand_expression_wide(expression, values);
    Eval e = {expression, values, intent, host, {0}, 0, NULL, wide ? CLOCK_LIMIT : ARGAND_DATA_NUMBER_LIMIT};
    double x = 0;
    bool ok;
    if (expression->language == ARGAND_EXPRESSION_NUMERIC) ok = numeric_eval(&e, 0, &x);
    else {
        Result result;
        ok = data_eval(&e, 0, &result) && result.type == ARGAND_JSON_NUMBER && within(result.number, e.limit);
        x = result.number;
    }
    if (wide && !within(x, EXACT_LIMIT)) ok = false;
    eval_finish(&e);
    if (!ok) return ARGAND_RESULT_OUT_OF_RANGE;
    *out = x;
    return ARGAND_RESULT_OK;
}

/* ---- conditions ---- */

typedef struct CNode {
    int kind;              /* 0 path leaf, 1 all, 2 any, 3 not, 4 intentValue leaf. */
    int source, comparison, children, end;
    double low, high, hysteresis;
    bool last;
} CNode;

struct ArgandCondition {
    ArgandAllocator allocator;
    int count;
    CNode nodes[ARGAND_CONDITION_NODES];
};

static bool number_at(const ArgandJson *j, uint32_t at, const char *name, double *out, bool required)
{
    const uint32_t n = field(j, at, name);
    if (n == ARGAND_JSON_NONE) return !required;
    const ArgandJsonToken *t = argand_json_token(j, n);
    if (t->type != ARGAND_JSON_NUMBER) return false;
    *out = t->number;
    return *out >= -1000000 && *out <= 1000000;
}

static bool parse_condition(const ArgandStore *s, const ArgandJson *j, uint32_t at, ArgandCondition *t, int depth)
{
    if (depth > ARGAND_CONDITION_DEPTH || t->count >= ARGAND_CONDITION_NODES || type_of(j, at) != ARGAND_JSON_OBJECT) return false;
    const int index = t->count++;
    CNode *c = &t->nodes[index];
    memset(c, 0, sizeof *c);
    c->source = -1;
    static const char *const names[] = {"all", "any", "not"};
    int found = -1;
    uint32_t arg = ARGAND_JSON_NONE;
    for (int k = 0; k < 3; k++)
        if (field(j, at, names[k]) != ARGAND_JSON_NONE) {
            if (found >= 0) return false;
            found = k;
            arg = field(j, at, names[k]);
        }
    if (found >= 0) {
        if (!allowed(j, at, names[found])) return false;
        c->kind = found + 1;
        if (found == 2) {
            c->children = 1;
            if (!parse_condition(s, j, arg, t, depth + 1)) return false;
        } else {
            if (type_of(j, arg) != ARGAND_JSON_ARRAY || argand_json_token(j, arg)->count < 1 || argand_json_token(j, arg)->count > ARGAND_CONDITION_NODES)
                return false;
            t->nodes[index].children = (int)argand_json_token(j, arg)->count;
            uint32_t child = arg + 1;
            for (int k = 0; k < t->nodes[index].children; k++) {
                if (!parse_condition(s, j, child, t, depth + 1)) return false;
                child = argand_json_token(j, child)->next;
            }
        }
        c = &t->nodes[index];
    } else {
        const uint32_t intent_value = field(j, at, "intentValue");
        const uint32_t object = intent_value != ARGAND_JSON_NONE ? intent_value : at;
        if (intent_value != ARGAND_JSON_NONE) {
            if (!allowed(j, at, "intentValue") || type_of(j, intent_value) != ARGAND_JSON_OBJECT ||
                !allowed(j, object, "comparison value min max hysteresis")) return false;
            c->kind = 4;
        } else {
            if (!allowed(j, at, "path comparison value min max hysteresis")) return false;
            const uint32_t p = field(j, at, "path");
            if (p == ARGAND_JSON_NONE || argand_json_token(j, p)->type != ARGAND_JSON_STRING) return false;
            const uint32_t slot = store_find_token(s, j, p);
            if (slot == ARGAND_JSON_NONE || argand_store_kind(s, slot) != ARGAND_DATA_NUMBER) return false;
            c->source = (int)slot;
        }
        const uint32_t q = field(j, object, "comparison");
        if (q == ARGAND_JSON_NONE) return false;
        static const char *const cmp[] = {"above", "below", "equal", "not-equal", "at-least", "at-most", "between"};
        c->comparison = -1;
        for (int k = 0; k < 7; k++) if (argand_json_string_equal(j, q, cmp[k])) c->comparison = k;
        if (c->comparison < 0) return false;
        if (!number_at(j, object, "hysteresis", &c->hysteresis, false) || c->hysteresis < 0 ||
            (intent_value != ARGAND_JSON_NONE && c->hysteresis != 0)) return false;
        if (c->comparison == 6) {
            if (field(j, object, "value") != ARGAND_JSON_NONE || !number_at(j, object, "min", &c->low, true) ||
                !number_at(j, object, "max", &c->high, true) || c->low > c->high) return false;
        } else {
            if (field(j, object, "min") != ARGAND_JSON_NONE || field(j, object, "max") != ARGAND_JSON_NONE ||
                !number_at(j, object, "value", &c->low, true)) return false;
            c->high = c->low;
        }
        if ((c->comparison == 2 || c->comparison == 3) && c->hysteresis != 0) return false;
    }
    c->end = t->count;
    return true;
}

ArgandResult argand_condition_compile(const ArgandAllocator *allocator, const ArgandStore *store, const ArgandJson *json,
                                      uint32_t token, ArgandCondition **out)
{
    ArgandAllocator a;
    if (!store || !out || !argand_json_token(json, token) || !argand_allocator_get(allocator, &a)) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandCondition *c = (ArgandCondition *)argand_heap_zalloc(&a, sizeof *c);
    if (!c) return ARGAND_RESULT_ALLOCATION_FAILED;
    c->allocator = a;
    if (!parse_condition(store, json, token, c, 1)) { argand_heap_free(&a, c); return ARGAND_RESULT_INVALID_ARGUMENT; }
    *out = c;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_condition_scalar(const ArgandAllocator *allocator, const ArgandStore *store, uint32_t slot,
                                     ArgandComparison comparison, double value, double hysteresis, ArgandCondition **out)
{
    ArgandAllocator a;
    if (!out || !argand_store_used(store, slot) || argand_store_kind(store, slot) != ARGAND_DATA_NUMBER ||
        comparison > ARGAND_COMPARE_BETWEEN || !argand_allocator_get(allocator, &a)) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandCondition *c = (ArgandCondition *)argand_heap_zalloc(&a, sizeof *c);
    if (!c) return ARGAND_RESULT_ALLOCATION_FAILED;
    c->allocator = a;
    c->count = 1;
    c->nodes[0] = (CNode){0, (int)slot, (int)comparison, 0, 1, value, value, hysteresis, false};
    *out = c;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_condition_clone(const ArgandCondition *condition, ArgandCondition **out)
{
    if (!condition || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandCondition *c = (ArgandCondition *)argand_heap_alloc(&condition->allocator, sizeof *c);
    if (!c) return ARGAND_RESULT_ALLOCATION_FAILED;
    *c = *condition;
    *out = c;
    return ARGAND_RESULT_OK;
}

void argand_condition_destroy(ArgandCondition *condition)
{
    if (!condition) return;
    ArgandAllocator a = condition->allocator;
    argand_heap_free(&a, condition);
}

size_t argand_condition_nodes(const ArgandCondition *c) { return c ? (size_t)c->count : 0; }

bool argand_condition_uses_slot(const ArgandCondition *c, uint32_t slot)
{
    if (!c) return false;
    for (int i = 0; i < c->count; i++) if (c->nodes[i].kind == 0 && c->nodes[i].source == (int)slot) return true;
    return false;
}

bool argand_condition_uses_intent(const ArgandCondition *c)
{
    if (!c) return false;
    for (int i = 0; i < c->count; i++) if (c->nodes[i].kind == 4) return true;
    return false;
}

static bool leaf(CNode *c, double x)
{
    const double h = c->last ? c->hysteresis : 0;
    switch (c->comparison) {
    case 0: return x > c->low - h;
    case 1: return x < c->low + h;
    case 2: return x == c->low;
    case 3: return x != c->low;
    case 4: return x >= c->low - h;
    case 5: return x <= c->low + h;
    case 6: return x >= c->low - h && x <= c->high + h;
    }
    return false;
}

static bool evaluate_node(ArgandCondition *t, int index, const ArgandStore *values, const ArgandExpressionIntent *candidate)
{
    CNode *c = &t->nodes[index];
    bool truth = false;
    if (c->kind == 0) truth = leaf(c, argand_store_number(values, (uint32_t)c->source));
    else if (c->kind == 4) truth = candidate ? leaf(c, candidate->value) : false;
    else {
        truth = c->kind == 1;
        int child = index + 1;
        for (int k = 0; k < c->children; k++) {
            const bool v = evaluate_node(t, child, values, candidate);
            if (c->kind == 1) truth = truth && v;
            else if (c->kind == 2) truth = truth || v;
            else truth = !v;
            child = t->nodes[child].end;
        }
    }
    c->last = truth;
    return truth;
}

bool argand_condition_evaluate(ArgandCondition *condition, const ArgandStore *values, const ArgandExpressionIntent *candidate)
{
    return condition && values && condition->count && evaluate_node(condition, 0, values, candidate);
}

size_t argand_condition_state(const ArgandCondition *c, bool *truth, size_t capacity)
{
    if (!c) return 0;
    for (int i = 0; i < c->count && (size_t)i < capacity; i++) truth[i] = c->nodes[i].last;
    return (size_t)c->count;
}

ArgandResult argand_condition_restore(ArgandCondition *c, const bool *truth, size_t count)
{
    if (!c || (!truth && count) || count != (size_t)c->count) return ARGAND_RESULT_INVALID_ARGUMENT;
    for (size_t i = 0; i < count; i++) c->nodes[i].last = truth[i];
    return ARGAND_RESULT_OK;
}
