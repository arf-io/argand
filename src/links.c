#include "links_internal.h"

#include "allocator.h"

#include <string.h>

ARGAND_DECLARE_ALIGNMENT(ArgandLinkEntry);

enum { FIRST_CAPACITY = 16, SWEEP_LEAST = 64 };

void argand_links_init(ArgandLinkTable *table, const ArgandAllocator *allocator)
{
    *table = (ArgandLinkTable){.allocator = *allocator, .sweep_at = SWEEP_LEAST};
}

static size_t block_bytes(size_t capacity)
{
    return capacity * (sizeof(ArgandLinkEntry) + 2 * sizeof(uint32_t));
}

static void release_block(ArgandLinkTable *table)
{
    argand_release(&table->allocator, table->entries, block_bytes(table->capacity), ARGAND_ALIGNMENT(ArgandLinkEntry));
}

void argand_links_release(ArgandLinkTable *table)
{
    for (size_t i = 0; i < table->count; ++i) argand_release(&table->allocator, table->entries[i].address, table->entries[i].bytes, 1);
    release_block(table);
    const ArgandAllocator allocator = table->allocator;
    argand_links_init(table, &allocator);
}

bool argand_link_valid(ArgandByteView address)
{
    if (!address.data || !address.count) return false;
    for (size_t i = 0; i < address.count; ++i)
        if ((unsigned char)address.data[i] <= 0x20 || (unsigned char)address.data[i] >= 0x7f) return false;
    return true;
}

static uint32_t hash_of(ArgandByteView address)
{
    uint32_t hash = UINT32_C(2166136261);
    for (size_t i = 0; i < address.count; ++i) hash = (hash ^ (unsigned char)address.data[i]) * UINT32_C(16777619);
    return hash;
}

static uint32_t *bucket_of(const ArgandLinkTable *table, uint32_t hash)
{
    return &table->buckets[(hash ^ hash >> 15) & (2 * table->capacity - 1)];
}

static void fill_buckets(ArgandLinkTable *table)
{
    memset(table->buckets, 0, 2 * table->capacity * sizeof *table->buckets);
    for (size_t i = 0; i < table->count; ++i) {
        uint32_t *bucket = bucket_of(table, table->entries[i].hash);
        table->entries[i].next = *bucket;
        *bucket = (uint32_t)i + 1;
    }
}

static ArgandResult grow(ArgandLinkTable *table)
{
    const size_t capacity = table->capacity ? table->capacity * 2 : FIRST_CAPACITY;
    if (capacity > UINT32_MAX / 4 || capacity > SIZE_MAX / (sizeof(ArgandLinkEntry) + 2 * sizeof(uint32_t))) return ARGAND_RESULT_OUT_OF_RANGE;
    ArgandLinkEntry *entries = argand_allocate(&table->allocator, block_bytes(capacity), ARGAND_ALIGNMENT(ArgandLinkEntry));
    if (!entries) return ARGAND_RESULT_ALLOCATION_FAILED;
    if (table->count) memcpy(entries, table->entries, table->count * sizeof *entries);
    release_block(table);
    table->entries = entries;
    table->buckets = (uint32_t *)(void *)(entries + capacity);
    table->capacity = capacity;
    fill_buckets(table);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_links_number(ArgandLinkTable *table, ArgandByteView address, uint32_t *out)
{
    if (!argand_link_valid(address)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const uint32_t hash = hash_of(address);
    for (uint32_t at = table->count ? *bucket_of(table, hash) : 0; at; at = table->entries[at - 1].next) {
        const ArgandLinkEntry *entry = &table->entries[at - 1];
        if (entry->hash == hash && entry->bytes == address.count && !memcmp(entry->address, address.data, address.count)) {
            *out = entry->number;
            return ARGAND_RESULT_OK;
        }
    }
    if (table->last == UINT32_MAX) return ARGAND_RESULT_OUT_OF_RANGE;
    char *copy = argand_allocate(&table->allocator, address.count, 1);
    if (!copy) return ARGAND_RESULT_ALLOCATION_FAILED;
    memcpy(copy, address.data, address.count);
    if (table->count == table->capacity) {
        const ArgandResult result = grow(table);
        if (result != ARGAND_RESULT_OK) {
            argand_release(&table->allocator, copy, address.count, 1);
            return result;
        }
    }
    uint32_t *bucket = bucket_of(table, hash);
    table->entries[table->count] = (ArgandLinkEntry){.address = copy, .bytes = address.count, .hash = hash,
                                                     .number = ++table->last, .next = *bucket};
    *bucket = (uint32_t)++table->count;
    *out = table->last;
    return ARGAND_RESULT_OK;
}

const ArgandLinkEntry *argand_links_find(const ArgandLinkTable *table, uint32_t number)
{
    size_t low = 0, high = table->count;
    if (!number) return NULL;
    while (low < high) {
        const size_t middle = low + (high - low) / 2;
        if (table->entries[middle].number < number) low = middle + 1;
        else high = middle;
    }
    return low < table->count && table->entries[low].number == number ? &table->entries[low] : NULL;
}

void argand_links_keep(ArgandLinkTable *table, uint32_t number)
{
    const ArgandLinkEntry *entry = argand_links_find(table, number);
    if (entry) table->entries[entry - table->entries].kept = true;
}

void argand_links_sweep(ArgandLinkTable *table)
{
    size_t kept = 0;
    for (size_t i = 0; i < table->count; ++i) {
        ArgandLinkEntry entry = table->entries[i];
        if (!entry.kept) {
            argand_release(&table->allocator, entry.address, entry.bytes, 1);
            continue;
        }
        entry.kept = false;
        table->entries[kept++] = entry;
    }
    table->count = kept;
    if (table->capacity) fill_buckets(table);
    table->sweep_at = kept > SWEEP_LEAST / 2 ? kept * 2 : SWEEP_LEAST;
}
