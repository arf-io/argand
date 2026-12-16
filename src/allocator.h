#ifndef ARGAND_INTERNAL_ALLOCATOR_H
#define ARGAND_INTERNAL_ALLOCATOR_H

#include <argand/base.h>
#include <stdlib.h>

#define ARGAND_DECLARE_ALIGNMENT(type) \
    typedef struct ArgandAligned##type { char padding; type value; } ArgandAligned##type
#define ARGAND_ALIGNMENT(type) offsetof(ArgandAligned##type, value)

static inline bool argand_allocator_get(const ArgandAllocator *provided, ArgandAllocator *out)
{
    if (provided && (!provided->allocate || !provided->release)) return false;
    *out = provided ? *provided : (ArgandAllocator){0};
    return true;
}

static inline void *argand_allocate(const ArgandAllocator *allocator, size_t bytes, size_t alignment)
{
    return allocator->allocate ? allocator->allocate(allocator->context, bytes, alignment)
                               : malloc(bytes);
}

static inline void argand_release(const ArgandAllocator *allocator, void *address,
                                  size_t bytes, size_t alignment)
{
    if (!address) return;
    if (allocator->release)
        allocator->release(allocator->context, address, bytes, alignment);
    else
        free(address);
}

#endif
