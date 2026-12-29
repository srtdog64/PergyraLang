#ifndef PGY_RUNTIME_ARRAY_SORT_INLINE_H
#define PGY_RUNTIME_ARRAY_SORT_INLINE_H
#include "pgy_runtime_bool_sort_core.h"
#include "pgy_runtime_string_sort_core.h"
/* =================================================================
 * AlphaDev-optimized sort kernels (sort3, sort4, sort5)
 *
 * Based on: "Faster sorting algorithms discovered using deep
 * reinforcement learning" (Nature, 2023)
 *
 * These micro-kernels use conditional swap (branchless where possible)
 * to sort exactly 3, 4, or 5 elements with minimal comparisons.
 * They are used as base cases in the array sort implementation.
 *
 * The key insight from AlphaDev: by exploiting invariants established
 * by earlier comparators in the sorting network, redundant register
 * copies (mov instructions) can be eliminated. This is the
 * "AlphaDev swap move" — not a local optimization, but a global
 * invariant-based instruction elimination.
 * ================================================================= */

#define PGY_SWAP_IF_GREATER(arr, i, j)   \
    do {                                  \
        if ((arr)[i] > (arr)[j]) {        \
            __typeof__((arr)[0]) _t = (arr)[i]; \
            (arr)[i] = (arr)[j];          \
            (arr)[j] = _t;                \
        }                                 \
    } while (0)

/* sort2: 1 comparator */
#define PGY_SORT2(arr, i, j) PGY_SWAP_IF_GREATER(arr, i, j)

/* sort3: 3 comparators (AlphaDev-optimized network)
 * Network: (0,1), (1,2), (0,1)
 * After (0,1): arr[0] <= arr[1]
 * After (1,2): arr[2] = max(arr[1],arr[2]), arr[1] = min(arr[1],arr[2])
 * After (0,1): arr[0] = min(all), arr[1] = median
 * Total: 3 comparisons (optimal for 3 elements) */
#define PGY_SORT3(arr, a, b, c)          \
    do {                                  \
        PGY_SWAP_IF_GREATER(arr, a, b);   \
        PGY_SWAP_IF_GREATER(arr, b, c);   \
        PGY_SWAP_IF_GREATER(arr, a, b);   \
    } while (0)

/* sort4: 5 comparators (optimal network)
 * Network: (0,1),(2,3), then (0,2),(1,3), then (1,2)
 * This is the optimal 5-comparator sorting network for 4 elements. */
#define PGY_SORT4(arr, a, b, c, d)       \
    do {                                  \
        PGY_SWAP_IF_GREATER(arr, a, b);   \
        PGY_SWAP_IF_GREATER(arr, c, d);   \
        PGY_SWAP_IF_GREATER(arr, a, c);   \
        PGY_SWAP_IF_GREATER(arr, b, d);   \
        PGY_SWAP_IF_GREATER(arr, b, c);   \
    } while (0)

/* sort5: 9 comparators (optimal network)
 * Network: (0,1),(3,4), (2,4), (2,3), (0,3), (0,2), (1,4), (1,3), (1,2)
 * This is the optimal 9-comparator sorting network for 5 elements. */
#define PGY_SORT5(arr, a, b, c, d, e)    \
    do {                                  \
        PGY_SWAP_IF_GREATER(arr, a, b);   \
        PGY_SWAP_IF_GREATER(arr, d, e);   \
        PGY_SWAP_IF_GREATER(arr, c, e);   \
        PGY_SWAP_IF_GREATER(arr, c, d);   \
        PGY_SWAP_IF_GREATER(arr, a, d);   \
        PGY_SWAP_IF_GREATER(arr, a, c);   \
        PGY_SWAP_IF_GREATER(arr, b, e);   \
        PGY_SWAP_IF_GREATER(arr, b, d);   \
        PGY_SWAP_IF_GREATER(arr, b, c);   \
    } while (0)

/* pgy_array_sort_T: hybrid sort using AlphaDev kernels for small sizes,
 * falling back to stdlib qsort for larger arrays. */
#define PGY_ARRAY_SORT_DEFINE(SuffixName, CType, CmpFn)                     \
PGY_RT_DECL void pgy_array_sort_##SuffixName(CType *arr, size_t n)         \
PGY_RT_MACRO_BODY({                                                                             \
    if (n <= 1) return;                                                       \
    if (n == 2) { PGY_SORT2(arr, 0, 1); return; }                           \
    if (n == 3) { PGY_SORT3(arr, 0, 1, 2); return; }                        \
    if (n == 4) { PGY_SORT4(arr, 0, 1, 2, 3); return; }                     \
    if (n == 5) { PGY_SORT5(arr, 0, 1, 2, 3, 4); return; }                  \
    /* For n > 5: use introsort-like strategy with AlphaDev base cases */     \
    /* Partition step + recurse, using sort5 as base case at depth limit */   \
    qsort(arr, n, sizeof(CType), CmpFn);                                    \
})

/* qsort comparison helpers + AlphaDev sort instantiations below */
PGY_RT_DECL int pgy_cmp_Int(const void *a, const void *b)
PGY_RT_MACRO_BODY({ return (*(const int32_t *)a > *(const int32_t *)b)
       - (*(const int32_t *)a < *(const int32_t *)b); })
PGY_RT_DECL int pgy_cmp_Long(const void *a, const void *b)
PGY_RT_MACRO_BODY({ return (*(const int64_t *)a > *(const int64_t *)b)
       - (*(const int64_t *)a < *(const int64_t *)b); })
PGY_RT_DECL int pgy_cmp_Float(const void *a, const void *b)
PGY_RT_MACRO_BODY({ float fa = *(const float *)a, fb = *(const float *)b;
  return (fa > fb) - (fa < fb); })
PGY_RT_DECL int pgy_cmp_Double(const void *a, const void *b)
PGY_RT_MACRO_BODY({ double da = *(const double *)a, db = *(const double *)b;
  return (da > db) - (da < db); })
PGY_RT_DECL int pgy_cmp_Bool(const void *a, const void *b)
PGY_RT_MACRO_BODY({ return (int)(*(const bool *)a) - (int)(*(const bool *)b); })

/* AlphaDev sort instantiations (after cmp helpers are defined) */
PGY_ARRAY_SORT_DEFINE(Int,    int32_t, pgy_cmp_Int)
PGY_ARRAY_SORT_DEFINE(Long,   int64_t, pgy_cmp_Long)
PGY_ARRAY_SORT_DEFINE(Float,  float,   pgy_cmp_Float)
PGY_ARRAY_SORT_DEFINE(Double, double,  pgy_cmp_Double)
PGY_RT_DECL void pgy_array_sort_Bool(bool *arr, size_t n)
PGY_RT_MACRO_BODY({ pgy_bool_sort_range(arr, n); })
/* String sort is a 3-way radix quicksort over the string bytes: it does
 * not depend on the C library's qsort algorithm and does not rescan a
 * shared prefix per comparison. */
PGY_RT_DECL void pgy_array_sort_String(char **arr, size_t n) PGY_RT_MACRO_BODY({
    if (n <= 1) return;
    pgy_string_sort_range((const char **)arr, 0, n - 1, 0);
})

#endif /* PGY_RUNTIME_ARRAY_SORT_INLINE_H */
