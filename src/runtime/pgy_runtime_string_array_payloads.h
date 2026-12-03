#ifndef PGY_RUNTIME_STRING_ARRAY_PAYLOADS_H
#define PGY_RUNTIME_STRING_ARRAY_PAYLOADS_H

#include "pgy_runtime_allocator_types.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* New copies attach to the backing's owner and travel with its descriptor.
 * Inherited element authority still comes from the chosen cleanup recipe.
 * Order and length changes do not change which allocations the backing owns. */
typedef struct {
    PgyAllocator allocator;
    const char **copies;
    size_t count;
    size_t capacity;
} PgyStringArrayPayloads;

static inline PgyStringArrayPayloads *
pgy_string_array_payloads(void *allocator)
{
    PgyAllocator *base = allocator;
    if (base == NULL || base->kind != PGY_ALLOC_STRING_ARRAY_PAYLOADS)
        return NULL;
    return allocator;
}

static inline char *
pgy_string_array_record_copy(void **allocator, const char *element)
{
    PgyStringArrayPayloads *payloads = pgy_string_array_payloads(*allocator);
    if (payloads == NULL) {
        /* Direct MIR's growable String arrays use system backing storage. */
        if (*allocator != NULL)
            abort();
        payloads = calloc(1, sizeof(*payloads));
        if (payloads == NULL)
            abort();
        payloads->allocator.kind = PGY_ALLOC_STRING_ARRAY_PAYLOADS;
        *allocator = payloads;
    }
    if (payloads->count == payloads->capacity) {
        if (payloads->capacity > SIZE_MAX / sizeof(*payloads->copies) / 2)
            abort();
        size_t capacity = payloads->capacity == 0 ? 4 : 2 * payloads->capacity;
        const char **copies = realloc(payloads->copies, capacity * sizeof(*copies));
        if (copies == NULL)
            abort();
        payloads->copies = copies;
        payloads->capacity = capacity;
    }
    const char *source = element == NULL ? "" : element;
    size_t size = strlen(source) + 1;
    char *copy = malloc(size);
    if (copy == NULL)
        abort();
    memcpy(copy, source, size);
    payloads->copies[payloads->count++] = copy;
    return copy;
}

static inline void
pgy_string_array_retire_element(void *allocator, const char *element)
{
    PgyStringArrayPayloads *payloads = pgy_string_array_payloads(allocator);
    if (payloads != NULL) {
        for (size_t i = 0; i < payloads->count; ++i) {
            if (payloads->copies[i] == element) {
                payloads->copies[i] = payloads->copies[--payloads->count];
                break;
            }
        }
    }
    free((void *)element);
}

static inline int
pgy_string_array_compare_allocations(const void *left, const void *right)
{
    uintptr_t a = (uintptr_t)*(const char *const *)left;
    uintptr_t b = (uintptr_t)*(const char *const *)right;
    return (a > b) - (a < b);
}

static inline void
pgy_string_array_retire_payloads(void **allocator, const char *const *data,
                                 size_t length, bool retire_inherited)
{
    PgyStringArrayPayloads *payloads = pgy_string_array_payloads(*allocator);
    if (retire_inherited) {
        if (payloads != NULL && payloads->count > 1)
            qsort(payloads->copies, payloads->count, sizeof(*payloads->copies),
                  pgy_string_array_compare_allocations);
        for (size_t i = 0; i < length; ++i) {
            if (payloads == NULL || payloads->count == 0 ||
                bsearch(&data[i], payloads->copies, payloads->count,
                        sizeof(*payloads->copies),
                        pgy_string_array_compare_allocations) == NULL)
                free((void *)data[i]);
        }
    }
    if (payloads != NULL) {
        for (size_t i = 0; i < payloads->count; ++i)
            free((void *)payloads->copies[i]);
        free(payloads->copies);
        free(payloads);
        *allocator = NULL;
    }
}

#endif
