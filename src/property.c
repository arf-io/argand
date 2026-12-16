#include "property_internal.h"

#include <argand/text.h>
#include <math.h>
#include <string.h>

ARGAND_DECLARE_ALIGNMENT(ArgandPropertyDescriptor);
ARGAND_DECLARE_ALIGNMENT(ArgandPropertyWrite);

typedef struct ArgandProviderProperty {
    ArgandPropertyInfo info;
    ArgandByteView text;
} ArgandProviderProperty;

typedef struct ArgandPropertyProviderTable {
    ArgandPropertyProvider provider;
    ArgandAllocator allocator;
    ArgandProviderProperty entries[];
} ArgandPropertyProviderTable;

struct ArgandPropertyOutput {
    const ArgandAllocator *allocator;
    ArgandValueKind kind;
    ArgandByteView previous;
    ArgandValue candidate;
    ArgandResult result;
    bool written, replaces_text;
};

typedef union ArgandPropertyProviderAlignment {
    ArgandPropertyProvider provider;
    ArgandAllocator allocator;
    ArgandProviderProperty entry;
} ArgandPropertyProviderAlignment;
ARGAND_DECLARE_ALIGNMENT(ArgandPropertyProviderAlignment);

bool argand_value_kind_valid(ArgandValueKind kind)
{
    return kind >= ARGAND_VALUE_BOOL && kind <= ARGAND_VALUE_RGBA;
}

ArgandResult argand_value_validate(ArgandValue value)
{
    if (!argand_value_kind_valid(value.kind)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (value.kind == ARGAND_VALUE_TEXT) return argand_utf8_validate(value.as.text, NULL);
    if (value.kind == ARGAND_VALUE_REAL && !isfinite(value.as.real)) return ARGAND_RESULT_OUT_OF_RANGE;
    return ARGAND_RESULT_OK;
}

void argand_property_release_table(const ArgandTree *tree, ArgandNode *node)
{
    if (node->owns_properties)
        argand_release(&tree->allocator, (void *)node->properties,
                       node->property_count * sizeof(*node->properties), ARGAND_ALIGNMENT(ArgandPropertyDescriptor));
}

ArgandResult argand_tree_define_properties(ArgandTree *tree, ArgandNodeId node,
                                           const ArgandPropertyDescriptor *properties, size_t count)
{
    if (!tree || !properties || !count) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    ArgandResult result = argand_node_validate(tree, node);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandNode *mount = &tree->nodes[node.slot];
    if (mount->property_count) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (count > SIZE_MAX / sizeof(*properties)) return ARGAND_RESULT_OUT_OF_RANGE;
    for (size_t i = 0; i < count; ++i) {
        const ArgandPropertyDescriptor *entry = &properties[i];
        if (!entry->id || !argand_value_kind_valid(entry->kind) || !entry->read ||
            (entry->prepare && !entry->finish) ||
            entry->invalidation < ARGAND_INVALIDATE_NONE || entry->invalidation > ARGAND_INVALIDATE_LAYOUT)
            return ARGAND_RESULT_INVALID_ARGUMENT;
        for (size_t j = 0; j < i; ++j)
            if (properties[j].id == entry->id) return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    const size_t bytes = count * sizeof(*properties);
    tree->busy = true;
    ArgandPropertyDescriptor *copy = argand_allocate(&tree->allocator, bytes, ARGAND_ALIGNMENT(ArgandPropertyDescriptor));
    if (copy) {
        memcpy(copy, properties, bytes);
        mount->properties = copy;
        mount->property_count = count;
        mount->owns_properties = true;
    }
    tree->busy = false;
    return copy ? ARGAND_RESULT_OK : ARGAND_RESULT_ALLOCATION_FAILED;
}

static size_t provider_bytes(size_t count)
{
    return sizeof(ArgandPropertyProviderTable) + count * sizeof(ArgandProviderProperty);
}

void argand_property_release_provider(const ArgandTree *tree, ArgandNode *node)
{
    ArgandPropertyProviderTable *table = node->property_provider;
    if (!table) return;
    if (table->provider.release) table->provider.release(table->provider.context);
    for (size_t i = 0; i < node->property_count; ++i) {
        const ArgandByteView text = table->entries[i].text;
        argand_release(&tree->allocator, (void *)text.data, text.count, 1);
    }
    argand_release(&tree->allocator, table, provider_bytes(node->property_count), ARGAND_ALIGNMENT(ArgandPropertyProviderAlignment));
}

ArgandResult argand_tree_define_property_provider(ArgandTree *tree, ArgandNodeId node,
    const ArgandPropertyInfo *properties, size_t count, const ArgandPropertyProvider *provider)
{
    if (!tree || !properties || !count || !provider || !provider->read ||
        (provider->prepare && !provider->finish)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    const ArgandResult valid = argand_node_validate(tree, node);
    if (valid != ARGAND_RESULT_OK) return valid;
    ArgandNode *mount = &tree->nodes[node.slot];
    if (mount->property_count) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (count > (SIZE_MAX - sizeof(ArgandPropertyProviderTable)) / sizeof(ArgandProviderProperty))
        return ARGAND_RESULT_OUT_OF_RANGE;
    for (size_t i = 0; i < count; ++i) {
        const ArgandPropertyInfo prop = properties[i];
        if (!prop.id || !argand_value_kind_valid(prop.kind) || (prop.writable && !provider->finish) ||
            prop.invalidation < ARGAND_INVALIDATE_NONE || prop.invalidation > ARGAND_INVALIDATE_LAYOUT)
            return ARGAND_RESULT_INVALID_ARGUMENT;
        for (size_t j = 0; j < i; ++j)
            if (properties[j].id == prop.id) return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    tree->busy = true;
    ArgandPropertyProviderTable *table = argand_allocate(&tree->allocator, provider_bytes(count),
                                                         ARGAND_ALIGNMENT(ArgandPropertyProviderAlignment));
    if (table) {
        table->provider = *provider;
        table->allocator = tree->allocator;
        for (size_t i = 0; i < count; ++i)
            table->entries[i] = (ArgandProviderProperty){.info=properties[i]};
        mount->property_provider = table;
        mount->property_count = count;
    }
    tree->busy = false;
    return table ? ARGAND_RESULT_OK : ARGAND_RESULT_ALLOCATION_FAILED;
}

static ArgandPropertyInfo property_info(const ArgandNode *mount, size_t index)
{
    if (mount->property_provider) return mount->property_provider->entries[index].info;
    const ArgandPropertyDescriptor *entry = &mount->properties[index];
    return (ArgandPropertyInfo){.id = entry->id, .kind = entry->kind, .writable = entry->finish != NULL, .invalidation = entry->invalidation};
}

ArgandResult argand_tree_property_count(const ArgandTree *tree, ArgandNodeId node, size_t *out)
{
    if (!tree || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandResult result = argand_node_validate(tree, node);
    if (result == ARGAND_RESULT_OK) *out = tree->nodes[node.slot].property_count;
    return result;
}

ArgandResult argand_tree_property_at(const ArgandTree *tree, ArgandNodeId node, size_t index, ArgandPropertyInfo *out)
{
    if (!tree || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandResult result = argand_node_validate(tree, node);
    if (result != ARGAND_RESULT_OK) return result;
    const ArgandNode *mount = &tree->nodes[node.slot];
    if (index >= mount->property_count) return ARGAND_RESULT_OUT_OF_RANGE;
    *out = property_info(mount, index);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_property_lookup(const ArgandTree *tree, ArgandPropertyRef ref, bool write, ArgandAttachedProperty *out)
{
    const ArgandResult result = argand_node_validate(tree, ref.node);
    if (result != ARGAND_RESULT_OK) return result;
    if (!ref.id) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandNode *mount = &tree->nodes[ref.node.slot];
    for (size_t i = 0; i < mount->property_count; ++i) {
        const ArgandPropertyInfo info = property_info(mount, i);
        if (info.id != ref.id) continue;
        if (write && !info.writable) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
        ArgandPropertyProviderTable *table = mount->property_provider;
        *out = (ArgandAttachedProperty){.info=info,.slot=ref.node.slot,.state=mount->state};
        if (table) {
            out->provider = &table->provider;
            out->text = &table->entries[i].text;
            out->state = table;
        } else out->descriptor = &mount->properties[i];
        return ARGAND_RESULT_OK;
    }
    return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
}

ArgandResult argand_value_require_kind(ArgandValue value, ArgandValueKind kind)
{
    return value.kind == kind ? argand_value_validate(value) : ARGAND_RESULT_INVALID_ARGUMENT;
}

ArgandResult argand_value_copy(const ArgandAllocator *allocator, ArgandValue value, ArgandValue *out)
{
    if (value.kind == ARGAND_VALUE_TEXT) {
        char *bytes = NULL;
        if (value.as.text.count) {
            bytes = argand_allocate(allocator, value.as.text.count, 1);
            if (!bytes) return ARGAND_RESULT_ALLOCATION_FAILED;
            memcpy(bytes, value.as.text.data, value.as.text.count);
        }
        value.as.text.data = bytes;
    }
    *out = value;
    return ARGAND_RESULT_OK;
}

void argand_value_release(const ArgandAllocator *allocator, ArgandValue *value)
{
    if (value->kind == ARGAND_VALUE_TEXT) {
        argand_release(allocator, (void *)value->as.text.data, value->as.text.count, 1);
        value->as.text = (ArgandByteView){0};
    }
}

ArgandResult argand_property_output_set(ArgandPropertyOutput *out, ArgandValue value)
{
    if (!out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (out->written) {
        if (out->result == ARGAND_RESULT_OK) out->result = ARGAND_RESULT_INVALID_ARGUMENT;
        return out->result;
    }
    out->written = true;
    out->result = argand_value_require_kind(value, out->kind);
    if (out->result != ARGAND_RESULT_OK) return out->result;
    out->candidate = value;
    if (value.kind == ARGAND_VALUE_TEXT) {
        const ArgandByteView text = value.as.text;
        if (text.count == out->previous.count &&
            (!text.count || !memcmp(text.data, out->previous.data, text.count))) {
            out->candidate.as.text = out->previous;
        } else {
            out->result = argand_value_copy(out->allocator, value, &out->candidate);
            out->replaces_text = out->result == ARGAND_RESULT_OK;
        }
    }
    return out->result;
}

static ArgandResult provider_read(ArgandAttachedProperty property, ArgandValue *out)
{
    const ArgandPropertyProviderTable *table = property.state;
    const ArgandPropertyProvider *provider = property.provider;
    ArgandPropertyOutput output = {.allocator=&table->allocator,.kind=property.info.kind,.previous=*property.text};
    ArgandResult result = provider->read(provider->context, property.info.id, &output);
    if (result == ARGAND_RESULT_OK) result = output.written ? output.result : ARGAND_RESULT_INVALID_ARGUMENT;
    if (result == ARGAND_RESULT_OK) {
        if (output.replaces_text) {
            argand_release(output.allocator, (void *)property.text->data, property.text->count, 1);
            *property.text = output.candidate.as.text;
        }
        *out = output.candidate;
    } else if (output.replaces_text) argand_value_release(output.allocator, &output.candidate);
    return result;
}

ArgandResult argand_property_read(ArgandAttachedProperty property, ArgandValue *out)
{
    if (property.provider) return provider_read(property, out);
    ArgandValue candidate = {.kind = ARGAND_VALUE_RGBA + 1};
    ArgandResult result = property.descriptor->read(property.state, &candidate);
    if (result == ARGAND_RESULT_OK) result = argand_value_require_kind(candidate, property.info.kind);
    if (result == ARGAND_RESULT_OK) *out = candidate;
    return result;
}

ArgandResult argand_tree_property_get(ArgandTree *tree, ArgandPropertyRef ref, ArgandValue *out)
{
    if (!tree || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    ArgandAttachedProperty property;
    ArgandResult result = argand_property_lookup(tree, ref, false, &property);
    if (result != ARGAND_RESULT_OK) return result;
    tree->busy = true;
    result = argand_property_read(property, out);
    tree->busy = false;
    return result;
}

/* Whether a closed stock component already holds the value: writing it again then changes nothing it draws. */
static bool holds(const ArgandTree *tree, const ArgandAttachedProperty *property, ArgandValue value)
{
    const ArgandNode *node = &tree->nodes[property->slot];
    ArgandValue now = {.kind = ARGAND_VALUE_RGBA + 1};
    if (property->provider || node->owns_properties || !node->closed ||
        property->descriptor->read(property->state, &now) != ARGAND_RESULT_OK || now.kind != value.kind) return false;
    switch (value.kind) {
    case ARGAND_VALUE_BOOL: return now.as.flag == value.as.flag;
    case ARGAND_VALUE_I64: return now.as.i64 == value.as.i64;
    case ARGAND_VALUE_U64: return now.as.u64 == value.as.u64;
    case ARGAND_VALUE_RGBA: return !memcmp(&now.as.rgba, &value.as.rgba, sizeof now.as.rgba);
    case ARGAND_VALUE_TEXT:
        return now.as.text.count == value.as.text.count &&
               (!value.as.text.count || !memcmp(now.as.text.data, value.as.text.data, value.as.text.count));
    default: return false;
    }
}

ArgandResult argand_property_write_batch(ArgandTree *tree, ArgandPropertyWrite *writes, size_t count)
{
    size_t prepared = 0;
    ArgandResult result = ARGAND_RESULT_OK;
    while (prepared < count) {
        ArgandPropertyWrite *write = &writes[prepared];
        const ArgandAttachedProperty property = write->property;
        write->prepared = NULL;
        if (property.provider) {
            if (property.provider->prepare)
                result = property.provider->prepare(property.provider->context, property.info.id,
                                                    write->value, &write->prepared);
        } else if (property.descriptor->prepare) {
            result = property.descriptor->prepare(property.state, write->value, &write->prepared);
        }
        if (result != ARGAND_RESULT_OK) break;
        ++prepared;
    }
    const bool commit = result == ARGAND_RESULT_OK;
    for (size_t i = 0; i < prepared; ++i) {
        ArgandPropertyWrite *write = &writes[commit ? i : prepared - i - 1];
        const ArgandAttachedProperty property = write->property;
        const bool same = commit && holds(tree, &property, write->value);
        if (property.provider)
            property.provider->finish(property.provider->context, property.info.id, write->value, write->prepared, commit);
        else property.descriptor->finish(property.state, write->value, write->prepared, commit);
        write->prepared = NULL;
        if (!commit || same) continue;
        /* A stock property changes its own node; one the application defined may change anything. */
        if (property.provider || tree->nodes[property.slot].owns_properties) {
            tree->nodes[property.slot].measures = 0;
            argand_tree_dirty(tree, property.info.invalidation);
        }
        else argand_tree_dirty_stock(tree, property.slot, property.info.invalidation);
    }
    return result;
}

ArgandResult argand_tree_property_set(ArgandTree *tree, ArgandPropertyRef ref, ArgandValue value)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    ArgandAttachedProperty property;
    ArgandResult result = argand_property_lookup(tree, ref, true, &property);
    if (result != ARGAND_RESULT_OK) return result;
    result = argand_value_require_kind(value, property.info.kind);
    if (result != ARGAND_RESULT_OK) return result;
    tree->busy = true;
    ArgandPropertyWrite write = {.property = property, .value = value};
    result = argand_property_write_batch(tree, &write, 1);
    tree->busy = false;
    return result;
}

ArgandResult argand_property_check_assignments(const ArgandTree *tree, const ArgandPropertyAssignment *assignments,
                                               size_t count, ArgandPropertyWrite *writes)
{
    if (count && !assignments) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (count > SIZE_MAX / sizeof(ArgandPropertyWrite) || count > SIZE_MAX / sizeof(*assignments))
        return ARGAND_RESULT_OUT_OF_RANGE;
    for (size_t i = 0; i < count; ++i) {
        const ArgandPropertyAssignment *assignment = &assignments[i];
        for (size_t j = 0; j < i; ++j) {
            const ArgandPropertyRef previous = assignments[j].property;
            if (previous.id == assignment->property.id && argand_node_same(previous.node, assignment->property.node))
                return ARGAND_RESULT_INVALID_ARGUMENT;
        }
        ArgandAttachedProperty property;
        ArgandResult result = argand_property_lookup(tree, assignment->property, true, &property);
        if (result == ARGAND_RESULT_OK)
            result = argand_value_require_kind(assignment->value, property.info.kind);
        if (result != ARGAND_RESULT_OK) return result;
        if (writes) writes[i].property = property;
    }
    return ARGAND_RESULT_OK;
}

ArgandResult argand_property_apply_batch(ArgandTree *tree, const ArgandPropertyAssignment *assignments, size_t count)
{
    if (!count) return ARGAND_RESULT_OK;
    if (!assignments) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (count > SIZE_MAX / sizeof(ArgandPropertyWrite) || count > SIZE_MAX / sizeof(*assignments))
        return ARGAND_RESULT_OUT_OF_RANGE;
    const size_t bytes = count * sizeof(ArgandPropertyWrite);
    ArgandPropertyWrite *writes = argand_allocate(&tree->allocator, bytes, ARGAND_ALIGNMENT(ArgandPropertyWrite));
    if (!writes) return ARGAND_RESULT_ALLOCATION_FAILED;
    ArgandResult result = argand_property_check_assignments(tree, assignments, count, writes);
    size_t copied = 0;
    while (result == ARGAND_RESULT_OK && copied < count) {
        result = argand_value_copy(&tree->allocator, assignments[copied].value, &writes[copied].value);
        if (result == ARGAND_RESULT_OK) ++copied;
    }
    if (result == ARGAND_RESULT_OK) result = argand_property_write_batch(tree, writes, count);
    for (size_t i = 0; i < copied; ++i) argand_value_release(&tree->allocator, &writes[i].value);
    argand_release(&tree->allocator, writes, bytes, ARGAND_ALIGNMENT(ArgandPropertyWrite));
    return result;
}

ArgandResult argand_tree_properties_apply(ArgandTree *tree, const ArgandPropertyAssignment *assignments, size_t count)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    tree->busy = true;
    const ArgandResult result = argand_property_apply_batch(tree, assignments, count);
    tree->busy = false;
    return result;
}
