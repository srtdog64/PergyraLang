#ifndef PGY_INTENT_OBSERVABILITY_ENABLED
#define PGY_INTENT_OBSERVABILITY_ENABLED 1
#endif

#ifndef PGY_RUNTIME_MAX_FILE_BYTES
#define PGY_RUNTIME_MAX_FILE_BYTES (64u * 1024u * 1024u)
#endif

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <ctype.h>
#include <limits.h>
#include <time.h>
#include <stdatomic.h>
#include <pthread.h>
#ifndef _WIN32
#include <unistd.h>
#include <sys/stat.h>
#ifndef PATH_MAX
#define PATH_MAX 4096
#endif
extern int lstat(const char *path, struct stat *buf);
#ifndef CLOCK_REALTIME
#define CLOCK_REALTIME 0
extern int clock_gettime(int clk_id, struct timespec *tp);
extern int nanosleep(const struct timespec *req, struct timespec *rem);
#endif
extern char *realpath(const char *path, char *resolved_path);
#endif
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#endif
/* The spawn primitives in pgy_parallel.h charge the resource budget (SPAWN_COUNT).
 * Pull the budget vocabulary in first (for PgyBudgetKind), and declare the extern
 * budget twin -- defined further down in this same TU -- so the charge resolves
 * in the .bc/runtime object. LLVM-chain only: this is the extern-twin TU, so the
 * declaration matches the (non-static) definitions below, with no static-inline
 * conflict (the C side uses the inline twin via platform_io_core.h instead). */
#include "runtime/pgy_runtime_budget.h"
extern int pgy_budget_is_imposed_export(void);
extern void pgy_budget_charge_export(int kind, uint64_t amount, const char *op);
#include "runtime/pgy_parallel.h"
#include "runtime/pgy_runtime_authority_contract.h"
#include "runtime/pgy_runtime_panic_contract.h"
#include "runtime/pgy_runtime_capability.h"
#include "runtime/pgy_runtime_budget.h"
#include "runtime/pgy_runtime_context.h"
#include "runtime/pgy_runtime_security_log.h"
#include "runtime/pgy_runtime_region_inline.h"

static char *pgy_runtime_lib_strdup(const char *src);
static pthread_mutex_t pgy_runtime_lib_rng_mutex = PTHREAD_MUTEX_INITIALIZER;

_Thread_local bool pgy_zone_authority_last_ok = true;
_Thread_local char pgy_zone_authority_last_zone[128] = "";
_Thread_local char pgy_zone_authority_last_participant[128] = "";
_Thread_local char pgy_zone_authority_last_code[64] =
    PGY_ZONE_AUTHORITY_CODE_OK;
_Thread_local char pgy_zone_authority_last_reason[192] = "";

static void
pgy_runtime_record_zone_authority_last(bool ok,
                                       const char *zone_name,
                                       const char *participant_name,
                                       const char *code,
                                       const char *reason)
{
    const char *resolved_zone = zone_name != NULL ? zone_name : "<zone>";
    const char *resolved_participant =
        participant_name != NULL ? participant_name : "<participant>";

    pgy_zone_authority_last_ok = ok;
    snprintf(pgy_zone_authority_last_zone, sizeof(pgy_zone_authority_last_zone),
             "%s", resolved_zone);
    snprintf(pgy_zone_authority_last_participant,
             sizeof(pgy_zone_authority_last_participant),
             "%s", resolved_participant);
    snprintf(pgy_zone_authority_last_code, sizeof(pgy_zone_authority_last_code),
             "%s", code != NULL ? code
                                 : (ok ? PGY_ZONE_AUTHORITY_CODE_OK
                                       : PGY_ZONE_AUTHORITY_CODE_UNKNOWN));
    snprintf(pgy_zone_authority_last_reason, sizeof(pgy_zone_authority_last_reason),
             "%s", reason != NULL ? reason : "");
}

static bool
pgy_runtime_zone_authority_validate_core(void *zone_ptr, void *participant_ptr,
                                         const char *zone_name,
                                         const char *participant_name,
                                         bool emit_stderr)
{
    const char *resolved_zone = zone_name != NULL ? zone_name : "<zone>";
    const char *resolved_participant =
        participant_name != NULL ? participant_name : "<participant>";

    if (zone_ptr == NULL) {
        pgy_runtime_record_zone_authority_last(false, resolved_zone, resolved_participant,
            PGY_ZONE_AUTHORITY_CODE_MISSING_ZONE,
            PGY_ZONE_AUTHORITY_REASON_MISSING_ZONE);
        if (emit_stderr) {
            pgy_runtime_log_authority_failure(stderr,
                PGY_ZONE_AUTHORITY_CODE_MISSING_ZONE,
                PGY_ZONE_AUTHORITY_REASON_MISSING_ZONE,
                resolved_zone, resolved_participant);
        }
        return false;
    }
    if (participant_ptr == NULL) {
        pgy_runtime_record_zone_authority_last(false, resolved_zone, resolved_participant,
            PGY_ZONE_AUTHORITY_CODE_MISSING_PARTICIPANT,
            PGY_ZONE_AUTHORITY_REASON_MISSING_PARTICIPANT);
        if (emit_stderr) {
            pgy_runtime_log_authority_failure(stderr,
                PGY_ZONE_AUTHORITY_CODE_MISSING_PARTICIPANT,
                PGY_ZONE_AUTHORITY_REASON_MISSING_PARTICIPANT,
                resolved_zone, resolved_participant);
        }
        return false;
    }

    pgy_runtime_record_zone_authority_last(true, resolved_zone, resolved_participant,
        PGY_ZONE_AUTHORITY_CODE_OK, "");
    return true;
}

static bool
pgy_runtime_zone_authority_validate_token_core(void *zone_ptr,
                                               void *participant_ptr,
                                               int64_t expected_token,
                                               int64_t provided_token,
                                               const char *zone_name,
                                               const char *participant_name,
                                               bool emit_stderr)
{
    const char *resolved_zone = zone_name != NULL ? zone_name : "<zone>";
    const char *resolved_participant =
        participant_name != NULL ? participant_name : "<participant>";

    if (!pgy_runtime_zone_authority_validate_core(zone_ptr, participant_ptr,
            resolved_zone, resolved_participant, emit_stderr)) {
        return false;
    }

    if (expected_token <= 0 || provided_token <= 0
        || expected_token != provided_token) {
        pgy_runtime_record_zone_authority_last(false, resolved_zone,
            resolved_participant, PGY_ZONE_AUTHORITY_CODE_TOKEN_MISMATCH,
            PGY_ZONE_AUTHORITY_REASON_TOKEN_MISMATCH);
        if (emit_stderr) {
            pgy_runtime_log_authority_failure(stderr,
                PGY_ZONE_AUTHORITY_CODE_TOKEN_MISMATCH,
                PGY_ZONE_AUTHORITY_REASON_TOKEN_MISMATCH,
                resolved_zone, resolved_participant);
        }
        return false;
    }

    pgy_runtime_record_zone_authority_last(true, resolved_zone,
        resolved_participant, PGY_ZONE_AUTHORITY_CODE_OK, "");
    return true;
}

static void
pgy_runtime_warn_invalid_channel(const char *op, const char *reason)
{
    fprintf(stderr, "[pgy][channel] %s: %s\n",
            op != NULL ? op : "<op>",
            reason != NULL ? reason : "invalid channel operation");
}

static size_t
pgy_runtime_channel_capacity_or_default(const char *op, size_t cap)
{
    if (cap == 0) {
        pgy_runtime_warn_invalid_channel(op, "zero capacity requested; using capacity=1");
        return 1;
    }
    return cap;
}

static void
pgy_runtime_warn_invalid_intent_index(const char *op, int32_t index, int32_t count)
{
    fprintf(stderr, "[pgy][intent] %s: invalid index %d (count=%d)\n",
            op != NULL ? op : "<op>", (int)index, (int)count);
}

static void
pgy_runtime_warn_intent_enter_failure(const char *name, const char *reason,
                                      int32_t priority, bool is_concurrent)
{
    fprintf(stderr, "[pgy][intent] enter %s failed: %s (priority=%d concurrent=%s)\n",
            name != NULL ? name : "<intent>",
            reason != NULL ? reason : "unknown reason",
            (int)priority,
            is_concurrent ? "true" : "false");
}

/* A failed collection operation is a hard failure. Printing a warning and
 * returning dropped the write the program asked for, and the next read failed
 * somewhere else. Each call site picks the class for its own reason. */
static PGY_RUNTIME_NORETURN void
pgy_runtime_panic_collection_oom(const char *op, const char *reason)
{
    fprintf(stderr, "%s collection op=%s reason=%s\n", PGY_RUNTIME_PANIC_PREFIX,
            op != NULL ? op : "<op>", reason != NULL ? reason : "<reason>");
    PGY_RUNTIME_PANIC(PGY_RUNTIME_PANIC_CLASS_OOM,
                      PGY_RUNTIME_PANIC_REASON_ALLOCATION_FAILED);
}

static PGY_RUNTIME_NORETURN void
pgy_runtime_panic_invalid_collection(const char *op, const char *reason)
{
    fprintf(stderr, "%s collection op=%s reason=%s\n", PGY_RUNTIME_PANIC_PREFIX,
            op != NULL ? op : "<op>", reason != NULL ? reason : "<reason>");
    PGY_RUNTIME_PANIC(PGY_RUNTIME_PANIC_CLASS_INTERNAL_INVARIANT,
                      PGY_RUNTIME_PANIC_REASON_INVALID_COLLECTION_OPERATION);
}

void
pgy_zone_authority_check_export(void *zone_ptr, void *participant_ptr,
                                const char *zone_name,
                                const char *participant_name)
{
    if (!pgy_runtime_zone_authority_validate_core(zone_ptr, participant_ptr,
            zone_name, participant_name, true)) {
        PGY_RUNTIME_PANIC(PGY_RUNTIME_PANIC_CLASS_AUTHORITY_MISMATCH,
                          PGY_RUNTIME_PANIC_REASON_AUTHORITY_MISMATCH);
    }
}

void
pgy_zone_authority_check_token_export(void *zone_ptr, void *participant_ptr,
                                      int64_t expected_token,
                                      int64_t provided_token,
                                      const char *zone_name,
                                      const char *participant_name)
{
    if (!pgy_runtime_zone_authority_validate_token_core(zone_ptr, participant_ptr,
            expected_token, provided_token, zone_name, participant_name, true)) {
        PGY_RUNTIME_PANIC(PGY_RUNTIME_PANIC_CLASS_AUTHORITY_MISMATCH,
                          PGY_RUNTIME_PANIC_REASON_AUTHORITY_MISMATCH);
    }
}

/* LLVM-leg region ABI.  The C backend consumes the same header-only region
 * body directly; LLVM cannot inline a C static function, so these three
 * wrappers are the single exported runtime owner for the equivalent calls. */
void
pgy_region_create_export(PgyRegion *region, size_t block_size)
{
    if (region == NULL) {
        PGY_RUNTIME_PANIC(PGY_RUNTIME_PANIC_CLASS_INTERNAL_INVARIANT,
                          "region create on null destination");
    }
    *region = pgy_region_create(block_size);
}

void
pgy_region_reset_export(PgyRegion *region)
{
    pgy_region_reset(region);
}

void
pgy_region_destroy_export(PgyRegion *region)
{
    pgy_region_destroy(region);
}

char *
pgy_region_string_concat_export(PgyRegion *region,
                                 const char *a,
                                 const char *b)
{
    return pgy_region_string_concat(region, a, b);
}

void
pgy_runtime_panic_internal_invariant_export(const char *reason)
{
    PGY_RUNTIME_PANIC(PGY_RUNTIME_PANIC_CLASS_INTERNAL_INVARIANT,
                      reason != NULL ? reason : "runtime invariant failed");
}

void
pgy_runtime_panic_out_of_bounds_export(const char *reason)
{
    PGY_RUNTIME_PANIC(PGY_RUNTIME_PANIC_CLASS_OUT_OF_BOUNDS,
                      reason != NULL ? reason
                          : PGY_RUNTIME_PANIC_REASON_ARRAY_INDEX_OUT_OF_BOUNDS);
}

void
pgy_runtime_panic_authority_mismatch_export(const char *reason)
{
    PGY_RUNTIME_PANIC(PGY_RUNTIME_PANIC_CLASS_AUTHORITY_MISMATCH,
                      reason != NULL ? reason
                          : PGY_RUNTIME_PANIC_REASON_AUTHORITY_MISMATCH);
}

#include "pgy_runtime_lib_clock_core.h"

#include "pgy_runtime_lib_checked_arith_core.h"

#include "pgy_runtime_lib_lifecycle_core.h"

/* Content capability gate -- external twins of the inline definitions. The
 * instance context in pgy_runtime_panic_checked_inline.h is the sole owner for
 * both C and LLVM; this file supplies only the LLVM-linked ABI wrappers. */
static PgyCapMasks *
pgy_cap_context_masks(void)
{
    return pgy_cap_masks_slot();
}

/* Effective grant = intersection; the more restrictive of env and manifest
 * wins (fail-closed) for the currently bound content instance. */
static uint32_t
pgy_cap_effective(void)
{
    PgyCapMasks *m = pgy_cap_context_masks();
    return m->env & m->manifest;
}

void
pgy_cap_set_manifest_export(uint32_t mask)
{
    pgy_cap_context_masks()->manifest = mask;
}

void
pgy_cap_grant_all_export(void)
{
    /* Resets only the manifest component; a host env restriction still holds. */
    pgy_cap_context_masks()->manifest = PGY_CAP_ALL;
}

uint32_t
pgy_cap_granted_export(void)
{
    return pgy_cap_effective();
}

void
pgy_cap_require_export(uint32_t cap, const char *op)
{
    uint32_t granted = pgy_cap_effective();

    if ((granted & cap) != cap) {
        fprintf(stderr, "%s capability op=%s required=0x%x granted=0x%x\n",
                PGY_RUNTIME_PANIC_PREFIX, op != NULL ? op : "<op>",
                (unsigned)cap, (unsigned)granted);
        PGY_RUNTIME_PANIC(PGY_RUNTIME_PANIC_CLASS_CAPABILITY_DENIED,
                          PGY_RUNTIME_PANIC_REASON_CAPABILITY_DENIED);
    }
}

/* Resource budget gate -- external twins of the static-inline definitions in
 * pgy_runtime_panic_checked_inline.h. The budget is selected from the same
 * currently bound content context as the capability mask. */
#if defined(__GNUC__) || defined(__clang__)
#  define PGY_BUDGET_NOINLINE __attribute__((noinline))
#else
#  define PGY_BUDGET_NOINLINE
#endif

PGY_BUDGET_NOINLINE void
pgy_budget_reset_export(void)
{
    pgy_budget_state_init(pgy_budget_state_slot());
}

PGY_BUDGET_NOINLINE void
pgy_budget_set_limit_export(int kind, uint64_t limit)
{
    PgyBudgetState *budget = pgy_budget_state_slot();

    if (pgy_budget_kind_valid(kind)) {
        budget->limit[kind] = limit;
        if (limit != PGY_BUDGET_UNLIMITED)
            budget->imposed = 1;
    }
}

PGY_BUDGET_NOINLINE uint64_t
pgy_budget_used_export(int kind)
{
    PgyBudgetState *budget = pgy_budget_state_slot();

    return pgy_budget_kind_valid(kind)
        ? atomic_load_explicit(&budget->used[kind], memory_order_relaxed)
        : 0;
}

PGY_BUDGET_NOINLINE int
pgy_budget_is_imposed_export(void)
{
    return pgy_budget_state_slot()->imposed;
}

PGY_BUDGET_NOINLINE void
pgy_budget_charge_export(int kind, uint64_t amount, const char *op)
{
    PgyBudgetState *budget = pgy_budget_state_slot();
    uint64_t used;

    if (!pgy_budget_kind_valid(kind))
        return;
    used = pgy_budget_charge_into(budget, kind, amount);
    if (used > budget->limit[kind]) {
        fprintf(stderr, "%s budget op=%s kind=%d used=%llu limit=%llu\n",
                PGY_RUNTIME_PANIC_PREFIX, op != NULL ? op : "<op>", kind,
                (unsigned long long)used,
                (unsigned long long)budget->limit[kind]);
        PGY_RUNTIME_PANIC(PGY_RUNTIME_PANIC_CLASS_BUDGET_EXCEEDED,
                          PGY_RUNTIME_PANIC_REASON_BUDGET_EXCEEDED);
    }
}

/* Arm the wall-clock deadline watchdog (see pgy_runtime_budget.h). Emitted once
 * at main entry by the LLVM backend; a no-op unless PGY_BUDGET_WALL_MS is set. */
PGY_BUDGET_NOINLINE void
pgy_budget_wall_arm_export(void)
{
    pgy_budget_wall_arm_impl();
}

bool
pgy_zone_authority_validate_flags_export(bool has_zone, bool has_participant,
                                         char *zone_name,
                                         char *participant_name)
{
    void *zone_ptr = has_zone ? (void *)&pgy_zone_authority_last_ok : NULL;
    void *participant_ptr =
        has_participant ? (void *)pgy_zone_authority_last_zone : NULL;
    return pgy_runtime_zone_authority_validate_core(zone_ptr, participant_ptr,
        zone_name, participant_name, false);
}

bool
pgy_zone_authority_validate_token_flags_export(bool has_zone,
                                               bool has_participant,
                                               int64_t expected_token,
                                               int64_t provided_token,
                                               char *zone_name,
                                               char *participant_name)
{
    void *zone_ptr = has_zone ? (void *)&pgy_zone_authority_last_ok : NULL;
    void *participant_ptr =
        has_participant ? (void *)pgy_zone_authority_last_zone : NULL;
    return pgy_runtime_zone_authority_validate_token_core(zone_ptr,
        participant_ptr, expected_token, provided_token, zone_name,
        participant_name, false);
}

bool
pgy_zone_authority_last_ok_rt_export(void)
{
    return pgy_zone_authority_last_ok;
}

char *
pgy_zone_authority_last_zone_rt_export(void)
{
    return pgy_zone_authority_last_zone;
}

char *
pgy_zone_authority_last_participant_rt_export(void)
{
    return pgy_zone_authority_last_participant;
}

char *
pgy_zone_authority_last_code_rt_export(void)
{
    return pgy_zone_authority_last_code;
}

char *
pgy_zone_authority_last_reason_rt_export(void)
{
    return pgy_zone_authority_last_reason;
}

#include "pgy_runtime_lib_file_path_core.h"
