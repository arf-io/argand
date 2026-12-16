#ifndef ARGAND_BENCH_COUNTING_ALLOCATOR_H
#define ARGAND_BENCH_COUNTING_ALLOCATOR_H

#include <argand/base.h>
#include <stdlib.h>

typedef struct CountingHeap { size_t calls, live; } CountingHeap;

static void *count_allocate(void *user, size_t bytes, size_t alignment)
{
    CountingHeap *heap = user;
    void *address = malloc(bytes);
    if (!address) return NULL;
    if ((uintptr_t)address % alignment != 0) {
        free(address);
        return NULL;
    }
    ++heap->calls;
    ++heap->live;
    return address;
}

static void count_release(void *user, void *address, size_t bytes, size_t alignment)
{
    CountingHeap *heap = user;
    (void)bytes;
    (void)alignment;
    --heap->live;
    free(address);
}

static ArgandAllocator counting_allocator(CountingHeap *heap)
{
    return (ArgandAllocator){heap, count_allocate, count_release};
}
#endif
