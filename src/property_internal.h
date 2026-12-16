#ifndef ARGAND_INTERNAL_PROPERTY_H
#define ARGAND_INTERNAL_PROPERTY_H

#include <argand/property.h>
#include "component_internal.h"

static inline void argand_property_stock_table(ArgandTree *tree, ArgandNodeId id,
                                              const ArgandPropertyDescriptor *properties, size_t count)
{
    tree->nodes[id.slot].properties = properties;
    tree->nodes[id.slot].property_count = count;
}

void argand_property_release_table(const ArgandTree *tree, ArgandNode *node);
void argand_property_release_provider(const ArgandTree *tree, ArgandNode *node);
typedef struct ArgandAttachedProperty {
    ArgandPropertyInfo info;
    uint32_t slot;              /* Its node's. */
    const ArgandPropertyDescriptor *descriptor;
    void *state;
    const ArgandPropertyProvider *provider;
    ArgandByteView *text;
} ArgandAttachedProperty;

typedef struct ArgandPropertyWrite {
    ArgandAttachedProperty property;
    ArgandValue value;
    void *prepared;
} ArgandPropertyWrite;

/* The tree is guarded, and all attached properties, types and values are valid. */
ArgandResult argand_property_write_batch(ArgandTree *tree, ArgandPropertyWrite *writes, size_t count);
/* The tree is guarded. Validate and copy a caller's full assignment list. */
ArgandResult argand_property_apply_batch(ArgandTree *tree, const ArgandPropertyAssignment *assignments, size_t count);
ArgandResult argand_property_check_assignments(const ArgandTree *tree, const ArgandPropertyAssignment *assignments,
                                               size_t count, ArgandPropertyWrite *writes);

ArgandResult argand_property_lookup(const ArgandTree *tree, ArgandPropertyRef ref, bool write, ArgandAttachedProperty *out);
ArgandResult argand_property_read(ArgandAttachedProperty property, ArgandValue *out);
bool argand_value_kind_valid(ArgandValueKind kind);
ArgandResult argand_value_require_kind(ArgandValue value, ArgandValueKind kind);
/* The source is validated. These helpers own and release copied TEXT bytes. */
ArgandResult argand_value_copy(const ArgandAllocator *allocator, ArgandValue value, ArgandValue *out);
void argand_value_release(const ArgandAllocator *allocator, ArgandValue *value);

#endif
