#ifndef PGY_RUNTIME_STRING_SORT_CORE_H
#define PGY_RUNTIME_STRING_SORT_CORE_H

#include <stddef.h>

/* Sorts arr[lo..hi] in lexicographic byte order: strcmp() compares bytes as
 * unsigned char and a shorter prefix sorts first.
 *
 * 3-way radix quicksort with common-prefix skipping. It reads one byte per
 * element per partition instead of re-scanning a shared prefix through
 * strcmp() on every comparison, so an adversarial input with long common
 * prefixes cannot force quadratic prefix work (the slow-sort problem).
 * A range's common prefix is skipped in a loop; the recursion runs only
 * into the two smaller of the three partitions (each at most half the
 * range), so the recursion depth is O(log n) and independent of the string
 * length. No allocation and no C library sort are used. */
static void pgy_string_sort_range(
    const char **arr, size_t lo, size_t hi, size_t depth
) {
    while (lo < hi) {
        size_t i;
        for (;;) {
            unsigned char first = (unsigned char)arr[lo][depth];
            i = lo + 1;
            while (i <= hi && (unsigned char)arr[i][depth] == first) i++;
            if (i <= hi) break;
            if (first == 0) return;
            depth++;
        }
        unsigned char a = (unsigned char)arr[lo][depth];
        unsigned char b = (unsigned char)arr[(lo + hi) / 2][depth];
        unsigned char c = (unsigned char)arr[hi][depth];
        unsigned char pivot;
        if (a < b) {
            pivot = (b < c) ? b : ((a < c) ? c : a);
        } else {
            pivot = (a < c) ? a : ((b < c) ? c : b);
        }
        size_t lt = lo;
        size_t gt = hi + 1;
        i = lo;
        while (i < gt) {
            unsigned char ch = (unsigned char)arr[i][depth];
            if (ch < pivot) {
                const char *tmp = arr[lt];
                arr[lt] = arr[i];
                arr[i] = tmp;
                lt++;
                i++;
            } else if (ch > pivot) {
                const char *tmp;
                gt--;
                tmp = arr[i];
                arr[i] = arr[gt];
                arr[gt] = tmp;
            } else {
                i++;
            }
        }
        size_t less = lt - lo;
        size_t equal = gt - lt;
        size_t greater = hi + 1 - gt;
        if (equal >= less && equal >= greater) {
            if (less > 1) pgy_string_sort_range(arr, lo, lt - 1, depth);
            if (greater > 1) pgy_string_sort_range(arr, gt, hi, depth);
            lo = lt;
            hi = gt - 1;
            depth++;
        } else if (less >= greater) {
            if (equal > 1) pgy_string_sort_range(arr, lt, gt - 1, depth + 1);
            if (greater > 1) pgy_string_sort_range(arr, gt, hi, depth);
            hi = lt - 1;
        } else {
            if (less > 1) pgy_string_sort_range(arr, lo, lt - 1, depth);
            if (equal > 1) pgy_string_sort_range(arr, lt, gt - 1, depth + 1);
            lo = gt;
        }
    }
}

#endif /* PGY_RUNTIME_STRING_SORT_CORE_H */
