#ifndef ARGAND_EXPRESSION_H
#define ARGAND_EXPRESSION_H

#include <argand/json.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Typed values, the numeric and data expression languages and condition
 * trees of the Argand command contract, usable without a scene.
 *
 * A store holds values by absolute path ("/...", as long as the store's
 * options allow: 1023 bytes when they say nothing) in stable slots. A number is a finite double within +-1e12. Boolean, string
 * and JSON values hold one JSON value of at most 4095 bytes, 128 tokens and
 * 8 levels whose root type matches the kind (JSON accepts any root). */
typedef enum ArgandDataKind { ARGAND_DATA_NUMBER, ARGAND_DATA_BOOLEAN, ARGAND_DATA_STRING, ARGAND_DATA_JSON } ArgandDataKind;
enum {
    ARGAND_DATA_PATH_BYTES = 1024, ARGAND_DATA_PAYLOAD_BYTES = 4095, ARGAND_DATA_PAYLOAD_TOKENS = 128,
    ARGAND_DATA_PAYLOAD_DEPTH = 8, ARGAND_EXPRESSION_NODES = 31, ARGAND_EXPRESSION_DEPTH = 8,
    ARGAND_EXPRESSION_CHILDREN = 16, ARGAND_CONDITION_NODES = 31, ARGAND_CONDITION_DEPTH = 8
};
#define ARGAND_DATA_NUMBER_LIMIT 1e12

typedef struct ArgandStore ArgandStore;
/* What a store may hold. Zero members are stock: a path of up to
 * ARGAND_DATA_PATH_BYTES (1024) bytes, its end included. */
typedef struct ArgandStoreOptions { size_t path_bytes; } ArgandStoreOptions;
ArgandResult argand_store_create(const ArgandAllocator *allocator, ArgandStore **out);
/* The same with options; NULL options are stock. A path_bytes of 1 holds no
 * path and is INVALID_ARGUMENT. */
ArgandResult argand_store_create_with(const ArgandAllocator *allocator, const ArgandStoreOptions *options, ArgandStore **out);
/* The longest path the store takes, its end included. */
size_t argand_store_path_bytes(const ArgandStore *store);
void argand_store_destroy(ArgandStore *store);
/* A deep copy that keeps every slot index. */
ArgandResult argand_store_clone(const ArgandStore *store, ArgandStore **out);
/* Define a new path in the lowest free slot. A number takes a JSON number
 * literal, or an empty view for zero. Other kinds require a literal of
 * their own root type. A duplicate path fails. */
ArgandResult argand_store_define(ArgandStore *store, const char *path, ArgandDataKind kind, ArgandByteView literal, uint32_t *slot);
ArgandResult argand_store_remove(ArgandStore *store, uint32_t slot);
/* The slot of a path, or ARGAND_JSON_NONE. */
uint32_t argand_store_find(const ArgandStore *store, const char *path);
/* The same for a path given as bytes, which need no end. */
uint32_t argand_store_find_bytes(const ArgandStore *store, ArgandByteView path);
/* One past the highest slot ever used; iterate and skip unused slots. */
uint32_t argand_store_slots(const ArgandStore *store);
bool argand_store_used(const ArgandStore *store, uint32_t slot);
const char *argand_store_path(const ArgandStore *store, uint32_t slot);
ArgandDataKind argand_store_kind(const ArgandStore *store, uint32_t slot);
double argand_store_number(const ArgandStore *store, uint32_t slot);
/* The typed value as a parsed document (root token 0), NULL for numbers. */
const ArgandJson *argand_store_json(const ArgandStore *store, uint32_t slot);
ArgandResult argand_store_set_number(ArgandStore *store, uint32_t slot, double value);
/* Assign a typed value from one token of a document; the kind is kept. */
ArgandResult argand_store_set_json(ArgandStore *store, uint32_t slot, const ArgandJson *json, uint32_t token);
/* Write a slot's value as JSON (numbers exactly). */
ArgandResult argand_store_write(const ArgandStore *store, uint32_t slot, ArgandJsonWriter *out);

/* A delivered event ("intent") as an expression sees it. Fields absent at
 * the source are zero. The payload document is optional (root token 0). */
typedef struct ArgandExpressionIntent {
    uint64_t id, message_sequence, at_us;
    double value, message_id, action_id;
    const ArgandJson *payload;
} ArgandExpressionIntent;

/* A JSON pointer ("" or "/a/0/~1b") of at most 127 bytes into a payload:
 * object keys after unescaping, array indices below 128 without leading zeros. */
bool argand_payload_path_valid(const char *path);
ArgandResult argand_payload_resolve(const ArgandJson *json, uint32_t root, const char *path, uint32_t *out);

/* NUMERIC is the numeric formula language: numbers within +-1e12, {"path"}
 * of a number value, {"intentField"}, {"intentPath"}, and the operators
 * add subtract multiply divide min max negate abs clamp floor ceil round lerp
 * remap convert. DATA adds literals of any type, {"literal"}, typed paths
 * with "pointer", concat and or not equal if array object lessThan
 * lessOrEqual greaterThan greaterOrEqual, and numeric operators over data;
 * {"text": number, "decimals": 0..9} is a number as text, the shortest form
 * that reads back the same without "decimals", halves away from zero with it.
 * DATA sources are bounded like a payload, without the leaves the host takes:
 * those are the host's to bound. Every intermediate number must
 * stay within +-1e12; any failure fails the whole evaluation. Only "if"
 * evaluates lazily: every other operator evaluates all operands in order. */
typedef enum ArgandExpressionLanguage { ARGAND_EXPRESSION_NUMERIC, ARGAND_EXPRESSION_DATA } ArgandExpressionLanguage;

/* Extension leaves. compile may claim an object the language does not
 * define: set *claimed, *numeric (it always yields a number) and a
 * reference, or return an error to reject it. evaluate receives the leaf
 * (the expression's own copy of the source and the leaf's token) and the
 * reference, and writes exactly one JSON value. A claimed leaf counts as
 * one node; only a numeric leaf is admitted by NUMERIC and numeric operators. */
typedef struct ArgandExpressionHost {
    void *context;
    ArgandResult (*compile)(void *context, const ArgandJson *json, uint32_t token, bool *claimed, bool *numeric,
                            uint64_t *reference);
    ArgandResult (*evaluate)(void *context, const ArgandJson *json, uint32_t token, uint64_t reference, ArgandJsonWriter *out);
} ArgandExpressionHost;

typedef struct ArgandExpression ArgandExpression;
/* Paths resolve to slots once, against the store given here. host may be NULL. */
ArgandResult argand_expression_compile(const ArgandAllocator *allocator, const ArgandStore *store, ArgandExpressionLanguage language,
                                       const ArgandJson *json, uint32_t token, const ArgandExpressionHost *host,
                                       ArgandExpression **out);
ArgandResult argand_expression_clone(const ArgandExpression *expression, ArgandExpression **out);
void argand_expression_destroy(ArgandExpression *expression);
ArgandExpressionLanguage argand_expression_language(const ArgandExpression *expression);
size_t argand_expression_nodes(const ArgandExpression *expression);
bool argand_expression_uses_intent(const ArgandExpression *expression);
bool argand_expression_uses_slot(const ArgandExpression *expression, uint32_t slot);
bool argand_expression_uses_host(const ArgandExpression *expression);
ArgandByteView argand_expression_source(const ArgandExpression *expression);
/* Evaluate against values (typically a copy taken before a tick). intent
 * may be NULL. The host given here serves claimed leaves. The result is
 * one JSON value; the number form also requires a number within +-1e12. */
ArgandResult argand_expression_evaluate(const ArgandExpression *expression, const ArgandStore *values,
                                        const ArgandExpressionIntent *intent, const ArgandExpressionHost *host,
                                        ArgandJsonWriter *out);
ArgandResult argand_expression_number(const ArgandExpression *expression, const ArgandStore *values,
                                      const ArgandExpressionIntent *intent, const ArgandExpressionHost *host, double *out);

/* Condition trees: {"all":[...]}, {"any":[...]}, {"not":C} and leaves
 * {"path","comparison","value"|"min"+"max","hysteresis"} over number values
 * or {"intentValue":{...}} over the candidate intent's value. Comparisons
 * are above below equal not-equal at-least at-most between. Constants are
 * within +-1e6. Each leaf keeps Schmitt state: its hysteresis applies while
 * it was last true. Every leaf is evaluated (no short circuit). */
typedef enum ArgandComparison {
    ARGAND_COMPARE_ABOVE, ARGAND_COMPARE_BELOW, ARGAND_COMPARE_EQUAL, ARGAND_COMPARE_NOT_EQUAL,
    ARGAND_COMPARE_AT_LEAST, ARGAND_COMPARE_AT_MOST, ARGAND_COMPARE_BETWEEN
} ArgandComparison;
typedef struct ArgandCondition ArgandCondition;
ArgandResult argand_condition_compile(const ArgandAllocator *allocator, const ArgandStore *store, const ArgandJson *json,
                                      uint32_t token, ArgandCondition **out);
/* One leaf over a number slot, as a trigger's scalar source form. */
ArgandResult argand_condition_scalar(const ArgandAllocator *allocator, const ArgandStore *store, uint32_t slot,
                                     ArgandComparison comparison, double value, double hysteresis, ArgandCondition **out);
ArgandResult argand_condition_clone(const ArgandCondition *condition, ArgandCondition **out);
void argand_condition_destroy(ArgandCondition *condition);
size_t argand_condition_nodes(const ArgandCondition *condition);
bool argand_condition_uses_slot(const ArgandCondition *condition, uint32_t slot);
bool argand_condition_uses_intent(const ArgandCondition *condition);
/* Evaluate and update every node's state; candidate may be NULL. */
bool argand_condition_evaluate(ArgandCondition *condition, const ArgandStore *values, const ArgandExpressionIntent *candidate);
/* Last truth of each node in document order, for snapshots. */
size_t argand_condition_state(const ArgandCondition *condition, bool *truth, size_t capacity);
ArgandResult argand_condition_restore(ArgandCondition *condition, const bool *truth, size_t count);

#ifdef __cplusplus
}
#endif
#endif
