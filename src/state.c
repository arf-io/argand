#include <argand/state.h>
#include <argand/text.h>

#include "property_internal.h"

#include <float.h>
#include <string.h>

enum { HEADER_SIZE = 16, ENTRY_SIZE = 13 };
static const unsigned char magic[] = {0x4e,0x54,0x53,0x54};

struct ArgandStateSnapshot {
    ArgandAllocator allocator;
    size_t bytes, count;
    unsigned char data[];
};

ARGAND_DECLARE_ALIGNMENT(ArgandAllocator);
ARGAND_DECLARE_ALIGNMENT(ArgandPropertyAssignment);

static void store_word(unsigned char *destination, size_t bytes, uint64_t word)
{
    for (size_t i = 0; i < bytes; ++i) {
        destination[i] = (unsigned char)word;
        word >>= 8;
    }
}

static uint64_t load_word(const unsigned char *source, size_t bytes)
{
    uint64_t word = 0;
    while (bytes) word = (word << 8) | source[--bytes];
    return word;
}

static bool binary64(void)
{
    if (sizeof(double) != sizeof(uint64_t) || FLT_RADIX != 2 || DBL_MANT_DIG != 53 || DBL_MAX_EXP != 1024)
        return false;
    const double one = 1.0;
    uint64_t word;
    memcpy(&word, &one, sizeof(word));
    return word == UINT64_C(0x3ff0000000000000);
}

static size_t value_size(ArgandValue value)
{
    switch (value.kind) {
    case ARGAND_VALUE_BOOL: return 1;
    case ARGAND_VALUE_I64:
    case ARGAND_VALUE_U64:
    case ARGAND_VALUE_REAL: return 8;
    case ARGAND_VALUE_TEXT: return value.as.text.count;
    case ARGAND_VALUE_RGBA: return 4;
    }
    return 0;
}

static void store_value(unsigned char *destination, ArgandValue value)
{
    switch (value.kind) {
    case ARGAND_VALUE_BOOL: destination[0] = value.as.flag; break;
    case ARGAND_VALUE_I64: store_word(destination, 8, (uint64_t)value.as.i64); break;
    case ARGAND_VALUE_U64: store_word(destination, 8, value.as.u64); break;
    case ARGAND_VALUE_REAL: {
        uint64_t word;
        memcpy(&word, &value.as.real, sizeof(word));
        store_word(destination, 8, word);
        break;
    }
    case ARGAND_VALUE_TEXT:
        if (value.as.text.count) memcpy(destination, value.as.text.data, value.as.text.count);
        break;
    case ARGAND_VALUE_RGBA:
        destination[0] = value.as.rgba.red;
        destination[1] = value.as.rgba.green;
        destination[2] = value.as.rgba.blue;
        destination[3] = value.as.rgba.alpha;
        break;
    }
}

static ArgandResult read_entry(const unsigned char **cursor, size_t *remaining, ArgandPropertyId *id, ArgandValue *out)
{
    if (*remaining < ENTRY_SIZE) return ARGAND_RESULT_INVALID_ARGUMENT;
    const unsigned char *entry = *cursor, *data = entry + ENTRY_SIZE;
    const uint64_t length = load_word(entry + 5, 8);
    *id = (ArgandPropertyId)load_word(entry, 4);
    if (!*id || !entry[4] || entry[4] > ARGAND_VALUE_RGBA + 1 || length > *remaining - ENTRY_SIZE)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandValue value = {.kind=(ArgandValueKind)(entry[4] - 1)};
    if (value.kind == ARGAND_VALUE_TEXT) {
        value.as.text = (ArgandByteView){length ? (const char *)data : NULL, (size_t)length};
        const ArgandResult result = argand_utf8_validate(value.as.text, NULL);
        if (result != ARGAND_RESULT_OK) return result;
    } else {
        if (length != value_size(value)) return ARGAND_RESULT_INVALID_ARGUMENT;
        switch (value.kind) {
        case ARGAND_VALUE_BOOL:
            if (data[0] > 1) return ARGAND_RESULT_INVALID_ARGUMENT;
            value.as.flag = data[0] != 0;
            break;
        case ARGAND_VALUE_I64: {
            const uint64_t word = load_word(data, 8);
            value.as.i64 = word <= INT64_MAX ? (int64_t)word : -1 - (int64_t)(UINT64_MAX - word);
            break;
        }
        case ARGAND_VALUE_U64: value.as.u64 = load_word(data, 8); break;
        case ARGAND_VALUE_REAL: {
            if (!binary64()) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
            const uint64_t word = load_word(data, 8);
            if (((word >> 52) & 0x7ff) == 0x7ff) return ARGAND_RESULT_OUT_OF_RANGE;
            memcpy(&value.as.real, &word, sizeof(word));
            break;
        }
        case ARGAND_VALUE_RGBA: value.as.rgba = (ArgandRgba){data[0],data[1],data[2],data[3]}; break;
        case ARGAND_VALUE_TEXT: break;
        }
    }
    *cursor = data + (size_t)length;
    *remaining -= ENTRY_SIZE + (size_t)length;
    *out = value;
    return ARGAND_RESULT_OK;
}

static ArgandStateSnapshot *allocate_snapshot(const ArgandAllocator *allocator, size_t size, size_t count)
{
    ArgandStateSnapshot *snapshot = argand_allocate(allocator, sizeof(*snapshot) + size, ARGAND_ALIGNMENT(ArgandAllocator));
    if (snapshot) {
        snapshot->allocator = *allocator;
        snapshot->bytes = size;
        snapshot->count = count;
    }
    return snapshot;
}

void argand_state_snapshot_destroy(ArgandStateSnapshot *snapshot)
{
    if (snapshot) {
        const ArgandAllocator allocator = snapshot->allocator;
        argand_release(&allocator, snapshot, sizeof(*snapshot) + snapshot->bytes, ARGAND_ALIGNMENT(ArgandAllocator));
    }
}

ArgandByteView argand_state_snapshot_bytes(const ArgandStateSnapshot *snapshot)
{
    return snapshot ? (ArgandByteView){(const char *)snapshot->data, snapshot->bytes} : (ArgandByteView){0};
}

ArgandResult argand_state_snapshot_import(const ArgandAllocator *allocator, ArgandByteView bytes, ArgandStateSnapshot **out)
{
    ArgandAllocator selected;
    if (!out || !argand_allocator_get(allocator, &selected) || !bytes.data || bytes.count < HEADER_SIZE)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (bytes.count > SIZE_MAX - sizeof(ArgandStateSnapshot)) return ARGAND_RESULT_OUT_OF_RANGE;
    const unsigned char *data = (const unsigned char *)bytes.data;
    if (memcmp(data, magic, sizeof(magic))) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (load_word(data + 4, 4) != ARGAND_STATE_SCHEMA_VERSION) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    const uint64_t count = load_word(data + 8, 8);
    size_t remaining = bytes.count - HEADER_SIZE;
    if (count > remaining / ENTRY_SIZE) return ARGAND_RESULT_INVALID_ARGUMENT;
    const unsigned char *cursor = data + HEADER_SIZE;
    for (size_t i = 0; i < (size_t)count; ++i) {
        ArgandPropertyId id;
        ArgandValue value;
        const ArgandResult result = read_entry(&cursor, &remaining, &id, &value);
        if (result != ARGAND_RESULT_OK) return result;
    }
    if (remaining) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandStateSnapshot *snapshot = allocate_snapshot(&selected, bytes.count, (size_t)count);
    if (!snapshot) return ARGAND_RESULT_ALLOCATION_FAILED;
    memcpy(snapshot->data, data, bytes.count);
    *out = snapshot;
    return ARGAND_RESULT_OK;
}

static ArgandResult capture_entries(ArgandTree *tree, const ArgandPropertyRef *properties, size_t count,
                                 const ArgandAllocator *allocator, ArgandStateSnapshot **out)
{
    const size_t bytes = count * sizeof(ArgandPropertyAssignment);
    ArgandPropertyAssignment *entries = bytes ? argand_allocate(allocator, bytes, ARGAND_ALIGNMENT(ArgandPropertyAssignment)) : NULL;
    if (bytes && !entries) return ARGAND_RESULT_ALLOCATION_FAILED;
    ArgandResult result = ARGAND_RESULT_OK;
    size_t copied = 0, total = HEADER_SIZE;
    while (copied < count) {
        ArgandAttachedProperty property;
        ArgandValue value;
        result = argand_property_lookup(tree, properties[copied], true, &property);
        if (result == ARGAND_RESULT_OK) result = argand_property_read(property, &value);
        if (result != ARGAND_RESULT_OK) break;
        if (value.kind == ARGAND_VALUE_REAL && !binary64()) {
            result = ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
            break;
        }
        const size_t length = value_size(value);
        const size_t capacity = SIZE_MAX - sizeof(ArgandStateSnapshot) - total;
        if (capacity < ENTRY_SIZE || length > capacity - ENTRY_SIZE) {
            result = ARGAND_RESULT_OUT_OF_RANGE;
            break;
        }
        entries[copied].property = properties[copied];
        result = argand_value_copy(allocator, value, &entries[copied].value);
        if (result != ARGAND_RESULT_OK) break;
        total += ENTRY_SIZE + length;
        ++copied;
    }
    if (result == ARGAND_RESULT_OK) {
        ArgandStateSnapshot *snapshot = allocate_snapshot(allocator, total, count);
        if (!snapshot) result = ARGAND_RESULT_ALLOCATION_FAILED;
        else {
            memcpy(snapshot->data, magic, sizeof(magic));
            store_word(snapshot->data + 4, 4, ARGAND_STATE_SCHEMA_VERSION);
            store_word(snapshot->data + 8, 8, count);
            unsigned char *cursor = snapshot->data + HEADER_SIZE;
            for (size_t i = 0; i < count; ++i) {
                const size_t length = value_size(entries[i].value);
                store_word(cursor, 4, entries[i].property.id);
                cursor[4] = (unsigned char)(entries[i].value.kind + 1);
                store_word(cursor + 5, 8, length);
                store_value(cursor + ENTRY_SIZE, entries[i].value);
                cursor += ENTRY_SIZE + length;
            }
            *out = snapshot;
        }
    }
    for (size_t i = 0; i < copied; ++i) argand_value_release(allocator, &entries[i].value);
    argand_release(allocator, entries, bytes, ARGAND_ALIGNMENT(ArgandPropertyAssignment));
    return result;
}

ArgandResult argand_tree_state_capture(ArgandTree *tree, const ArgandPropertyRef *properties, size_t count,
                                const ArgandAllocator *allocator, ArgandStateSnapshot **out)
{
    ArgandAllocator selected;
    if (!tree || !out || (count && !properties) || !argand_allocator_get(allocator, &selected))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    if (count > SIZE_MAX / sizeof(ArgandPropertyAssignment) || count > SIZE_MAX / sizeof(*properties))
        return ARGAND_RESULT_OUT_OF_RANGE;
    for (size_t i = 0; i < count; ++i) {
        ArgandAttachedProperty property;
        const ArgandResult result = argand_property_lookup(tree, properties[i], true, &property);
        if (result != ARGAND_RESULT_OK) return result;
        for (size_t j = 0; j < i; ++j)
            if (properties[j].id == properties[i].id && argand_node_same(properties[j].node, properties[i].node))
                return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    tree->busy = true;
    const ArgandResult result = capture_entries(tree, properties, count, &selected, out);
    tree->busy = false;
    return result;
}

ArgandResult argand_tree_state_restore(ArgandTree *tree, const ArgandPropertyRef *properties, size_t count,
                                const ArgandStateSnapshot *snapshot)
{
    if (!tree || !snapshot || count != snapshot->count || (count && !properties))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    if (!count) return ARGAND_RESULT_OK;
    if (count > SIZE_MAX / sizeof(ArgandPropertyAssignment) || count > SIZE_MAX / sizeof(*properties))
        return ARGAND_RESULT_OUT_OF_RANGE;
    tree->busy = true;
    const size_t bytes = count * sizeof(ArgandPropertyAssignment);
    ArgandPropertyAssignment *entries = argand_allocate(&tree->allocator, bytes, ARGAND_ALIGNMENT(ArgandPropertyAssignment));
    ArgandResult result = entries ? ARGAND_RESULT_OK : ARGAND_RESULT_ALLOCATION_FAILED;
    const unsigned char *cursor = snapshot->data + HEADER_SIZE;
    size_t remaining = snapshot->bytes - HEADER_SIZE;
    for (size_t i = 0; i < count && result == ARGAND_RESULT_OK; ++i) {
        ArgandPropertyId id;
        entries[i].property = properties[i];
        result = read_entry(&cursor, &remaining, &id, &entries[i].value);
        if (result == ARGAND_RESULT_OK && id != properties[i].id) result = ARGAND_RESULT_INVALID_ARGUMENT;
    }
    if (result == ARGAND_RESULT_OK) result = argand_property_apply_batch(tree, entries, count);
    argand_release(&tree->allocator, entries, bytes, ARGAND_ALIGNMENT(ArgandPropertyAssignment));
    tree->busy = false;
    return result;
}
