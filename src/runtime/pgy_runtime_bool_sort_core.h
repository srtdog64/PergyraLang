#ifndef PGY_RUNTIME_BOOL_SORT_CORE_H
#define PGY_RUNTIME_BOOL_SORT_CORE_H

#include <stdbool.h>
#include <stddef.h>

/* [0, lo) is false and [hi, n) is true. Each probe consumes one
 * previously unclassified element. Only misplaced pairs need writes. */
static inline void pgy_bool_sort_range(bool *arr, size_t n)
{
    if (n <= 1) return;
    size_t lo = 0, hi = n;
    while (lo < hi) {
        while (lo < hi && !arr[lo]) ++lo;
        if (lo == hi) break;
        --hi;
        while (lo < hi && arr[hi]) --hi;
        if (lo < hi) {
            arr[lo++] = false;
            arr[hi] = true;
        }
    }
}

#endif /* PGY_RUNTIME_BOOL_SORT_CORE_H */
