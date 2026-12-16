#ifndef ARGAND_PROPERTY_H
#define ARGAND_PROPERTY_H

#include <argand/component.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum ArgandValueKind {
    ARGAND_VALUE_BOOL, ARGAND_VALUE_I64, ARGAND_VALUE_U64, ARGAND_VALUE_REAL, ARGAND_VALUE_TEXT, ARGAND_VALUE_RGBA
} ArgandValueKind;

typedef struct ArgandValue {
    ArgandValueKind kind;
    union { bool flag; int64_t i64; uint64_t u64; double real; ArgandByteView text; ArgandRgba rgba; } as;
} ArgandValue;

/* REAL is finite and TEXT is counted, valid UTF-8. Values never coerce. */
ArgandResult argand_value_validate(ArgandValue value);

typedef uint32_t ArgandPropertyId;
enum {
    ARGAND_PROPERTY_TEXT = 1, ARGAND_PROPERTY_VALUE, ARGAND_PROPERTY_CHECKED,
    ARGAND_PROPERTY_SELECTED, ARGAND_PROPERTY_OFFSET, ARGAND_PROPERTY_FOREGROUND, ARGAND_PROPERTY_BACKGROUND
};
typedef struct ArgandPropertyRef { ArgandNodeId node; ArgandPropertyId id; } ArgandPropertyRef;
typedef struct ArgandPropertyInfo {
    ArgandPropertyId id;
    ArgandValueKind kind;
    bool writable;
    ArgandInvalidation invalidation;
} ArgandPropertyInfo;

typedef ArgandResult (*ArgandPropertyRead)(const void *state, ArgandValue *out);
/* Prepare must preserve the component's observable state, even on success.
 * An unsuccessful prepare cleans its own temporary resources. A successful
 * prepare receives one matching finish, with the same borrowed value. */
typedef ArgandResult (*ArgandPropertyPrepare)(const void *state, ArgandValue value, void **prepared);
typedef void (*ArgandPropertyFinish)(void *state, ArgandValue value, void *prepared, bool commit);
typedef struct ArgandPropertyDescriptor {
    ArgandPropertyId id;
    ArgandValueKind kind;
    ArgandInvalidation invalidation;
    ArgandPropertyRead read;
    ArgandPropertyPrepare prepare;
    ArgandPropertyFinish finish;
} ArgandPropertyDescriptor;

/* Register one copied table on a live custom mount. IDs are nonzero and
 * unique per mount. read is required. Omit finish for read-only. An infallible
 * writer may omit prepare and receives a NULL preparation.
 * finish is infallible: on commit it changes only this property; on discard
 * it releases preparation resources while preserving component state.
 * Callbacks receive the mounted state. Tree mutations are guarded. */
ArgandResult argand_tree_define_properties(ArgandTree *tree, ArgandNodeId node,
                                           const ArgandPropertyDescriptor *properties, size_t count);
/* A property provider can dispatch by ID and carries one independent
 * context. The SDK copies the declarations and provider. A successful
 * registration releases the context once, before component disposal.
 * A failed registration leaves the context with the caller. */
typedef struct ArgandPropertyOutput ArgandPropertyOutput;
typedef ArgandResult (*ArgandPropertyProviderRead)(void *context, ArgandPropertyId id, ArgandPropertyOutput *out);
typedef ArgandResult (*ArgandPropertyProviderPrepare)(void *context, ArgandPropertyId id, ArgandValue value, void **prepared);
typedef void (*ArgandPropertyProviderFinish)(void *context, ArgandPropertyId id, ArgandValue value, void *prepared, bool commit);
typedef void (*ArgandPropertyProviderRelease)(void *context);
typedef struct ArgandPropertyProvider {
    void *context;
    ArgandPropertyProviderRead read;
    ArgandPropertyProviderPrepare prepare;
    ArgandPropertyProviderFinish finish;
    ArgandPropertyProviderRelease release;
} ArgandPropertyProvider;

/* Set one result during a provider read. The SDK validates the value and
 * owns a copy of returned text. The output is scoped to this callback. */
ArgandResult argand_property_output_set(ArgandPropertyOutput *out, ArgandValue value);
ArgandResult argand_tree_define_property_provider(ArgandTree *tree, ArgandNodeId node,
    const ArgandPropertyInfo *properties, size_t count, const ArgandPropertyProvider *provider);

ArgandResult argand_tree_property_count(const ArgandTree *tree, ArgandNodeId node, size_t *out);
ArgandResult argand_tree_property_at(const ArgandTree *tree, ArgandNodeId node, size_t index, ArgandPropertyInfo *out);
/* TEXT from a descriptor borrows from the mount until its state next changes.
 * Provider TEXT borrows until a later read replaces its bytes or the mount is
 * disposed. Set borrows its input for the call. A text-writing finish must
 * own its bytes. */
ArgandResult argand_tree_property_get(ArgandTree *tree, ArgandPropertyRef property, ArgandValue *out);
ArgandResult argand_tree_property_set(ArgandTree *tree, ArgandPropertyRef property, ArgandValue value);

typedef struct ArgandPropertyAssignment { ArgandPropertyRef property; ArgandValue value; } ArgandPropertyAssignment;
/* Validate unique live targets and copy text before preparing any write.
 * Commit in assignment order after every preparation succeeds. A failed
 * preparation discards earlier preparations in reverse order. A zero-count
 * batch succeeds on a tree that is outside a callback. */
ArgandResult argand_tree_properties_apply(ArgandTree *tree, const ArgandPropertyAssignment *assignments, size_t count);

#ifdef __cplusplus
}
#endif
#endif
