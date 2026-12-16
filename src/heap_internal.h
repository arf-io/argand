#ifndef ARGAND_INTERNAL_HEAP_H
#define ARGAND_INTERNAL_HEAP_H

#include "allocator.h"
#include <string.h>

/* Size-prefixed blocks for modules that grow and free many small buffers
 * through a caller allocator that needs exact release sizes. */
enum { ARGAND_HEAP_HEADER = 16 };

static inline void *argand_heap_alloc(const ArgandAllocator *allocator, size_t bytes)
{
    if (bytes > SIZE_MAX - ARGAND_HEAP_HEADER) return NULL;
    const size_t total = bytes + ARGAND_HEAP_HEADER;
    char *block = (char *)argand_allocate(allocator, total, ARGAND_HEAP_HEADER);
    if (!block) return NULL;
    memcpy(block, &total, sizeof total);
    return block + ARGAND_HEAP_HEADER;
}

static inline void *argand_heap_zalloc(const ArgandAllocator *allocator, size_t bytes)
{
    void *p = argand_heap_alloc(allocator, bytes);
    if (p) memset(p, 0, bytes);
    return p;
}

static inline size_t argand_heap_size(const void *address)
{
    size_t total;
    memcpy(&total, (const char *)address - ARGAND_HEAP_HEADER, sizeof total);
    return total - ARGAND_HEAP_HEADER;
}

static inline void argand_heap_free(const ArgandAllocator *allocator, void *address)
{
    if (!address) return;
    char *block = (char *)address - ARGAND_HEAP_HEADER;
    size_t total;
    memcpy(&total, block, sizeof total);
    argand_release(allocator, block, total, ARGAND_HEAP_HEADER);
}

/* A stored allocator passed back to a public constructor. */
static inline const ArgandAllocator *argand_allocator_arg(const ArgandAllocator *allocator)
{
    return allocator->allocate ? allocator : NULL;
}

/* Grow or shrink, keeping the common prefix. NULL on failure leaves the old block. */
static inline void *argand_heap_resize(const ArgandAllocator *allocator, void *address, size_t bytes)
{
    void *next = argand_heap_alloc(allocator, bytes);
    if (!next) return NULL;
    if (address) {
        const size_t old = argand_heap_size(address);
        memcpy(next, address, old < bytes ? old : bytes);
        argand_heap_free(allocator, address);
    }
    return next;
}

static inline char *argand_heap_strndup(const ArgandAllocator *allocator, const char *text, size_t length)
{
    char *copy = (char *)argand_heap_alloc(allocator, length + 1);
    if (!copy) return NULL;
    if (length) memcpy(copy, text, length);
    copy[length] = 0;
    return copy;
}

#endif
