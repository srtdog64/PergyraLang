#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "runtime/pgy_runtime.h"

static uint32_t rng_state = 0x9E3779B9u;

static uint32_t rng_next(void)
{
    rng_state = rng_state * 1664525u + 1013904223u;
    return rng_state;
}

static int ref_cmp(const void *a, const void *b)
{
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

static int check_order(char **arr, size_t n)
{
    for (size_t i = 1; i < n; i++) {
        if (strcmp(arr[i - 1], arr[i]) > 0) {
            fprintf(stderr, "string sort order broken at %zu\n", i);
            return 0;
        }
    }
    return 1;
}

static int check_random_equivalence(void)
{
    for (int round = 0; round < 200; round++) {
        size_t n = 1 + (rng_next() % 300);
        size_t max_len = rng_next() % 20;
        char **pool = malloc(n * sizeof(char *));
        char **mine = malloc(n * sizeof(char *));
        char **ref = malloc(n * sizeof(char *));
        if (!pool || !mine || !ref) abort();
        for (size_t i = 0; i < n; i++) {
            size_t len = rng_next() % (max_len + 1);
            char *s = malloc(len + 1);
            if (!s) abort();
            for (size_t j = 0; j < len; j++) {
                /* 1..255: includes bytes above ASCII, no embedded NUL. */
                s[j] = (char)(1u + (rng_next() % 255u));
            }
            s[len] = 0;
            pool[i] = s;
            mine[i] = s;
            ref[i] = s;
        }
        pgy_array_sort_String(mine, n);
        qsort(ref, n, sizeof(char *), ref_cmp);
        for (size_t i = 0; i < n; i++) {
            if (strcmp(mine[i], ref[i]) != 0) {
                fprintf(stderr, "random round %d index %zu differs from strcmp order\n",
                        round, i);
                return 0;
            }
        }
        for (size_t i = 0; i < n; i++) free(pool[i]);
        free(pool);
        free(mine);
        free(ref);
    }
    return 1;
}

static int check_fixed_edges(void)
{
    const char *fixed[] = {
        "", "a", "aa", "aaa", "ab", "b", "a", "", "ba", "z", "aaa", "ab",
        "\x80", "\x7f", "\xff", "\x7f\x80", "\x80\x7f"
    };
    size_t n = sizeof(fixed) / sizeof(fixed[0]);
    char **mine = malloc(n * sizeof(char *));
    char **ref = malloc(n * sizeof(char *));
    if (!mine || !ref) abort();
    for (size_t i = 0; i < n; i++) {
        mine[i] = (char *)fixed[i];
        ref[i] = (char *)fixed[i];
    }
    pgy_array_sort_String(mine, n);
    qsort(ref, n, sizeof(char *), ref_cmp);
    for (size_t i = 0; i < n; i++) {
        if (strcmp(mine[i], ref[i]) != 0) {
            fprintf(stderr, "fixed edge index %zu differs from strcmp order\n", i);
            return 0;
        }
    }
    free(mine);
    free(ref);
    return 1;
}

/* Adversarial shapes from the slow-sort inputs: a bulk of one-byte strings
 * beside two identical long strings, and many strings with a long shared
 * prefix.  The sort must finish in the CPU budget and stay ordered. */
static int check_adversarial(void)
{
    size_t bulk = 20000;
    size_t long_len = 1000000;
    size_t n = bulk + 2;
    char **arr = malloc(n * sizeof(char *));
    char *long_a = malloc(long_len + 1);
    char *long_b = malloc(long_len + 1);
    if (!arr || !long_a || !long_b) abort();
    memset(long_a, 'a', long_len);
    memset(long_b, 'a', long_len);
    long_a[long_len] = 0;
    long_b[long_len] = 0;
    for (size_t i = 0; i < bulk; i++) arr[i] = "b";
    arr[bulk] = long_a;
    arr[bulk + 1] = long_b;

    clock_t t0 = clock();
    pgy_array_sort_String(arr, n);
    clock_t t1 = clock();
    double seconds = (double)(t1 - t0) / (double)CLOCKS_PER_SEC;
    if (!check_order(arr, n) || arr[0][0] != 'a' || arr[n - 1][0] != 'b' ||
        seconds > 5.0) {
        fprintf(stderr, "long-pair adversarial input failed: %.3fs\n", seconds);
        free(long_a);
        free(long_b);
        free(arr);
        return 0;
    }
    free(long_a);
    free(long_b);
    free(arr);

    size_t count = 5000;
    size_t prefix_len = 1024;
    char **prefixed = malloc(count * sizeof(char *));
    if (!prefixed) abort();
    for (size_t i = 0; i < count; i++) {
        char *s = malloc(prefix_len + 5);
        if (!s) abort();
        memset(s, 'k', prefix_len);
        s[prefix_len] = (char)('a' + (int)(i % 26));
        s[prefix_len + 1] = (char)('a' + (int)((i / 26) % 26));
        s[prefix_len + 2] = (char)('a' + (int)((i / 676) % 26));
        s[prefix_len + 3] = 0;
        prefixed[i] = s;
    }
    t0 = clock();
    pgy_array_sort_String(prefixed, count);
    t1 = clock();
    seconds = (double)(t1 - t0) / (double)CLOCKS_PER_SEC;
    if (!check_order(prefixed, count) || seconds > 5.0) {
        fprintf(stderr, "shared-prefix adversarial input failed: %.3fs\n", seconds);
        for (size_t i = 0; i < count; i++) free(prefixed[i]);
        free(prefixed);
        return 0;
    }
    for (size_t i = 0; i < count; i++) free(prefixed[i]);
    free(prefixed);
    return 1;
}

int main(void)
{
    if (!check_random_equivalence() || !check_fixed_edges() ||
        !check_adversarial()) {
        return 1;
    }
    puts("string sort runtime: ok");
    return 0;
}
