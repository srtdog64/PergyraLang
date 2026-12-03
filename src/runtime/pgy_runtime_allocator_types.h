#ifndef PGY_RUNTIME_ALLOCATOR_TYPES_H
#define PGY_RUNTIME_ALLOCATOR_TYPES_H

#include <stdbool.h>
#include <stddef.h>

typedef enum {
    PGY_ALLOC_SYSTEM,
    PGY_ALLOC_TRACING,
    PGY_ALLOC_DEBUG,
    PGY_ALLOC_POOL,
    PGY_ALLOC_SCRATCH,
    PGY_ALLOC_RESULT,
    PGY_ALLOC_PERSISTENT,
    PGY_ALLOC_STRING_ARRAY_PAYLOADS
} PgyAllocatorKind;

typedef struct {
    char   *buffer;
    size_t  capacity;
    size_t  offset;
} PgyPoolAllocatorState;

typedef struct {
    PgyAllocatorKind kind;
    bool             trace_enabled;
    bool             debug_enabled;
    size_t           allocations;
    size_t           deallocations;
    size_t           bytes_in_use;
    size_t           peak_bytes;
    PgyPoolAllocatorState *pool;
} PgyAllocator;

#endif
