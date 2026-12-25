/* Faults in the native C Option registry cannot commit a row without its
 * declaration, lose older rows, or publish when diagnostic allocation fails.
 * Only this unit substitutes the two native objects; no production switch. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "codegen/c/transpiler_context.h"

static bool realloc_armed, malloc_armed, realloc_hit, malloc_hit, realloc_block_all;
static void *realloc_target;
static size_t realloc_calls, last_realloc_size;
static uintptr_t tracked_vector, tracked_fallback;
static unsigned vector_frees, fallback_frees, failures, checks;

void *pgy_option_test_realloc(void *old, size_t size)
{
    realloc_calls++;
    last_realloc_size = size;
    if (realloc_block_all || (realloc_armed && old == realloc_target)) {
        realloc_armed = false;
        realloc_hit = true;
        return NULL;
    }
    return realloc(old, size);
}

void *pgy_option_test_malloc(size_t size)
{
    if (malloc_armed) {
        malloc_armed = false;
        malloc_hit = true;
        return NULL;
    }
    return malloc(size);
}

void pgy_option_test_free(void *ptr)
{
    if (ptr != NULL && (uintptr_t)ptr == tracked_fallback) {
        fallback_frees++;
        return; /* Do not issue an invalid interior free even on failure. */
    }
    if (ptr != NULL && (uintptr_t)ptr == tracked_vector) {
        vector_frees++;
        if (vector_frees > 1) return;
    }
    free(ptr);
}

/* Include the exact implementation only in this test TU to exercise its
 * static checked reserve function as well as the public registration call. */
#define realloc pgy_option_test_realloc
#include "codegen/c/transpiler_specialization_registry.c"
#undef realloc

#define CHECK(condition) do { checks++; if (!(condition)) { failures++; \
    fprintf(stderr, "Option allocation fault line %d: %s\n", __LINE__, #condition); \
} } while (0)

static void arm_realloc(void *target, bool lose_diagnostic)
{
    realloc_target = target;
    realloc_armed = true;
    malloc_armed = lose_diagnostic;
    realloc_hit = false;
    malloc_hit = false;
}

static void disarm(void)
{
    realloc_armed = false;
    malloc_armed = false;
}

static void destroy_checked(TranspilerCtx *ctx)
{
    tracked_vector = (uintptr_t)ctx->option_specs;
    tracked_fallback = (uintptr_t)ctx->backend_error_fallback;
    vector_frees = 0;
    fallback_frees = 0;
    bool has_vector = tracked_vector != 0;
    transpiler_ctx_destroy(ctx);
    CHECK(vector_frees == (has_vector ? 1u : 0u));
    CHECK(fallback_frees == 0);
    tracked_vector = 0;
    tracked_fallback = 0;
}

static void initial_failure(bool lose_diagnostic)
{
    TranspilerCtx *ctx = transpiler_ctx_create();
    CHECK(ctx != NULL);
    if (ctx == NULL) return;
    size_t prior_len = ctx->out->len;
    arm_realloc(NULL, lose_diagnostic);
    ensure_option_specialization_to(ctx, ctx->out, "FaultInitial");
    disarm();
    CHECK(realloc_hit);
    CHECK(malloc_hit == lose_diagnostic);
    CHECK(ctx->option_specs == NULL && ctx->option_spec_count == 0 &&
        ctx->option_spec_capacity == 0 && ctx->out->len == prior_len);
    CHECK(ctx->backend_error != NULL);
    if (ctx->backend_error != NULL) {
        if (lose_diagnostic) {
            CHECK(ctx->backend_error == ctx->backend_error_fallback);
        } else {
            CHECK(strstr(ctx->backend_error, "cannot allocate Option<T> specialization registry") != NULL);
        }
    }
    /* Existing first-error state stays sticky; no second emission. */
    ensure_option_specialization_to(ctx, ctx->out, "FaultRetry");
    CHECK(ctx->option_spec_count == 0 && ctx->out->len == prior_len);
    destroy_checked(ctx);
}

static void fill(TranspilerCtx *ctx, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        char type[32];
        snprintf(type, sizeof(type), "FaultPayload%zu", i);
        ensure_option_specialization_to(ctx, ctx->out, type);
    }
}

static void growth_failure(size_t n, bool lose_diagnostic)
{
    TranspilerCtx *ctx = transpiler_ctx_create();
    CHECK(ctx != NULL);
    if (ctx == NULL) return;
    fill(ctx, n);
    CHECK(ctx->backend_error == NULL && ctx->option_spec_count == n &&
        ctx->option_spec_capacity == n);
    if (ctx->backend_error != NULL || ctx->option_spec_count != n ||
        ctx->option_spec_capacity != n) {
        destroy_checked(ctx);
        return;
    }
    OptionSpecEntry *prior = ctx->option_specs;
    uintptr_t prior_address = (uintptr_t)prior;
    size_t bytes = n * sizeof(*prior);
    OptionSpecEntry *snapshot = malloc(bytes);
    char *emitted = malloc(ctx->out->len + 1);
    CHECK(snapshot != NULL && emitted != NULL);
    if (snapshot == NULL || emitted == NULL) {
        free(snapshot); free(emitted); destroy_checked(ctx); return;
    }
    memcpy(snapshot, prior, bytes);
    size_t prior_len = ctx->out->len;
    memcpy(emitted, ctx->out->data, prior_len + 1);
    arm_realloc(prior, lose_diagnostic);
    ensure_option_specialization_to(ctx, ctx->out, "FaultGrowth");
    disarm();
    CHECK(realloc_hit && malloc_hit == lose_diagnostic);
    CHECK((uintptr_t)ctx->option_specs == prior_address && ctx->option_spec_count == n &&
        ctx->option_spec_capacity == n);
    CHECK(ctx->backend_error != NULL);
    if (lose_diagnostic) CHECK(ctx->backend_error == ctx->backend_error_fallback);
    CHECK((uintptr_t)ctx->option_specs == prior_address &&
        memcmp(ctx->option_specs, snapshot, bytes) == 0);
    CHECK(ctx->out->len == prior_len &&
        memcmp(ctx->out->data, emitted, prior_len + 1) == 0);
    free(snapshot); free(emitted);
    destroy_checked(ctx);
}

static void write_failure(bool lose_diagnostic)
{
    TranspilerCtx *ctx = transpiler_ctx_create();
    CHECK(ctx != NULL);
    if (ctx == NULL) return;
    /* Force CodeBuf reserve for the single Option declaration write without
     * shrinking the true backing allocation or writing out of bounds. */
    ctx->out->cap = ctx->out->len + 1;
    char *prior = ctx->out->data;
    uintptr_t prior_address = (uintptr_t)prior;
    size_t prior_len = ctx->out->len;
    arm_realloc(prior, lose_diagnostic);
    ensure_option_specialization_to(ctx, ctx->out, "FaultWrite");
    disarm();
    CHECK(realloc_hit && malloc_hit == lose_diagnostic);
    CHECK(ctx->option_specs != NULL && ctx->option_spec_capacity >= 1 &&
        ctx->option_spec_count == 0);
    CHECK((uintptr_t)ctx->out->data == prior_address && ctx->out->len == prior_len &&
        ctx->out->data[prior_len] == '\0');
    CHECK(ctx->backend_error != NULL);
    if (ctx->backend_error != NULL) {
        if (lose_diagnostic) {
            CHECK(ctx->backend_error == ctx->backend_error_fallback);
        } else {
            CHECK(strstr(ctx->backend_error, "cannot emit Option<T> specialization") != NULL);
        }
    }
    destroy_checked(ctx);
}

static void overflow_refusal(void)
{
    const size_t row_size = sizeof(OptionSpecEntry);
    const size_t limit = SIZE_MAX / row_size;
    size_t cap = limit;
    size_t before = realloc_calls;
    /* All calls in this synthetic extent test are physically blocked,
     * including an unexpected pointer or size from a broken helper. */
    realloc_block_all = true;
    CHECK(transpiler_specialization_reserve_one(NULL, limit, &cap, row_size) == NULL);
    CHECK(cap == limit && realloc_calls == before);
    cap = limit + 1;
    CHECK(transpiler_specialization_reserve_one(NULL, 0, &cap, row_size) == NULL);
    CHECK(cap == limit + 1 && realloc_calls == before);
    cap = 1;
    CHECK(transpiler_specialization_reserve_one(NULL, 2, &cap, row_size) == NULL);
    CHECK(cap == 1 && realloc_calls == before);
    CHECK(transpiler_specialization_reserve_one(NULL, 0, &cap, 0) == NULL);
    CHECK(transpiler_specialization_reserve_one(NULL, 0, NULL, row_size) == NULL);
    CHECK(realloc_calls == before);
    /* Near the maximal representable capacity, doubling must saturate at
     * the checked limit. Intercept that exact allocation, never allocate it. */
    void *tiny = malloc(1);
    CHECK(tiny != NULL);
    if (tiny == NULL) { realloc_block_all = false; return; }
    cap = limit / 2 + 1;
    size_t old_cap = cap;
    arm_realloc(tiny, false);
    CHECK(transpiler_specialization_reserve_one(tiny, cap, &cap, row_size) == NULL);
    disarm();
    CHECK(realloc_hit && cap == old_cap && last_realloc_size == limit * row_size);
    realloc_block_all = false;
    free(tiny);
}

static void success_and_collision(void)
{
    TranspilerCtx *ctx = transpiler_ctx_create();
    CHECK(ctx != NULL);
    if (ctx == NULL) return;
    fill(ctx, 65);
    CHECK(ctx->backend_error == NULL && ctx->option_spec_count == 65 &&
        ctx->option_spec_capacity >= 65);
    size_t prior_len = ctx->out->len;
    ensure_option_specialization_to(ctx, ctx->out, "FaultPayload0");
    ensure_option_specialization_to(ctx, ctx->out, "Int");
    CHECK(ctx->backend_error == NULL && ctx->option_spec_count == 65 &&
        ctx->out->len == prior_len);
    ensure_option_specialization_to(ctx, ctx->out, "FaultCollision_Name");
    prior_len = ctx->out->len;
    ensure_option_specialization_to(ctx, ctx->out, "FaultCollision__Name");
    CHECK(ctx->option_spec_count == 66 && ctx->out->len == prior_len &&
        ctx->backend_error != NULL &&
        strstr(ctx->backend_error, "specialization suffix collision") != NULL);
    destroy_checked(ctx);
}

int main(void)
{
    for (unsigned lose = 0; lose < 2; lose++) {
        initial_failure(lose != 0);
        growth_failure(8, lose != 0);
        growth_failure(32, lose != 0);
        write_failure(lose != 0);
    }
    overflow_refusal();
    success_and_collision();
    printf("NATIVE OPTION REGISTRY ALLOCATION: %u checks, %u failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
