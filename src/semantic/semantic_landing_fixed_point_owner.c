#include "semantic_landing_fixed_point_owner.h"

#include "../common/string_compat.h"
#include "../parser/ast_api.h"
#include "../parser/ast_try_let_lowering.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    uint32_t *ids;
    size_t count;
} SemanticLandingPlan;

typedef struct {
    uint32_t *ids;
    PgyStringStoreLandingKind *kinds;
    size_t count;
} SemanticStoreLandingPlan;

/* What the rounds have selected so far, by the identities of the program
 * they analyze. */
typedef struct {
    SemanticStoreLandingPlan stores;
    SemanticLandingPlan copies;
} SemanticLandingPlans;

/* The program as each round reads it: its source, with the `?` of `try_rows`
 * lowered. `written_ids` gives the identity in the source as written of each
 * node of the lowered program, or 0 for one the lowering made. */
typedef struct {
    SemanticLandingReload reload;
    void *context;
    AstTryRow *try_rows;
    size_t try_row_count;
    uint32_t *written_ids;
    size_t written_count;
} SemanticLandingSource;

static void
semantic_landing_error(char **error_message, const char *message)
{
    if (error_message != NULL && *error_message == NULL)
        *error_message = pergyra_strdup(message);
}

/* Landing identities come only from the unchanged source namespace.  Set
 * growth is therefore the fixed point's termination measure. */
static bool
semantic_landing_plan_merge(SemanticLandingPlan *plan,
                            const uint32_t *ids,
                            size_t count,
                            uint32_t stable_id_ceiling,
                            bool *grew)
{
    if (plan == NULL || grew == NULL || (count != 0 && ids == NULL))
        return false;
    for (size_t i = 0; i < count; i++) {
        if (ids[i] == 0 || ids[i] >= stable_id_ceiling)
            return false;
        bool known = false;
        for (size_t j = 0; j < plan->count && !known; j++)
            known = plan->ids[j] == ids[i];
        if (known)
            continue;
        if (plan->count == SIZE_MAX ||
            plan->count + 1 > SIZE_MAX / sizeof(*plan->ids))
            return false;
        uint32_t *grown = realloc(
            plan->ids, (plan->count + 1) * sizeof(*plan->ids));
        if (grown == NULL)
            return false;
        plan->ids = grown;
        plan->ids[plan->count++] = ids[i];
        *grew = true;
    }
    return true;
}

static bool
semantic_store_landing_plan_merge(SemanticStoreLandingPlan *plan,
                                  const uint32_t *ids,
                                  const PgyStringStoreLandingKind *kinds,
                                  size_t count,
                                  uint32_t stable_id_ceiling,
                                  bool *grew)
{
    if (plan == NULL || grew == NULL ||
        (count != 0 && (ids == NULL || kinds == NULL)))
        return false;
    for (size_t i = 0; i < count; i++) {
        if (ids[i] == 0 || ids[i] >= stable_id_ceiling ||
            (kinds[i] != PGY_STRING_STORE_LANDING_VALUE_COPY &&
             kinds[i] != PGY_STRING_STORE_LANDING_OWNED_PUSH &&
             kinds[i] != PGY_STRING_STORE_LANDING_OWNED_SET &&
             kinds[i] != PGY_STRING_STORE_LANDING_MEMBER_VALUE_COPY))
            return false;
        bool known = false;
        for (size_t j = 0; j < plan->count; j++) {
            if (plan->ids[j] != ids[i])
                continue;
            /* Store plans refine monotonically. An owned replacement copies
             * the new String before freeing the old element, so it includes
             * the earlier value-only copy obligation. The member-copy kind is
             * a fallback proof for that same transition; a later formal
             * owned-push proof supersedes it, never the reverse. */
            if (plan->kinds[j] == PGY_STRING_STORE_LANDING_VALUE_COPY &&
                (kinds[i] == PGY_STRING_STORE_LANDING_OWNED_PUSH ||
                 kinds[i] == PGY_STRING_STORE_LANDING_OWNED_SET ||
                 kinds[i] == PGY_STRING_STORE_LANDING_MEMBER_VALUE_COPY)) {
                plan->kinds[j] = kinds[i];
                *grew = true;
                known = true;
                break;
            }
            if (plan->kinds[j]
                    == PGY_STRING_STORE_LANDING_MEMBER_VALUE_COPY
                && kinds[i] == PGY_STRING_STORE_LANDING_OWNED_PUSH) {
                plan->kinds[j] = kinds[i];
                *grew = true;
                known = true;
                break;
            }
            if (plan->kinds[j] == PGY_STRING_STORE_LANDING_OWNED_PUSH
                && kinds[i]
                    == PGY_STRING_STORE_LANDING_MEMBER_VALUE_COPY) {
                known = true;
                break;
            }
            if (plan->kinds[j] != kinds[i])
                return false;
            known = true;
            break;
        }
        if (known)
            continue;
        if (plan->count == SIZE_MAX ||
            plan->count + 1 > SIZE_MAX / sizeof(*plan->ids) ||
            plan->count + 1 > SIZE_MAX / sizeof(*plan->kinds))
            return false;
        uint32_t *grown_ids = malloc(
            (plan->count + 1) * sizeof(*grown_ids));
        PgyStringStoreLandingKind *grown_kinds = malloc(
            (plan->count + 1) * sizeof(*grown_kinds));
        if (grown_ids == NULL || grown_kinds == NULL) {
            free(grown_ids);
            free(grown_kinds);
            return false;
        }
        if (plan->count != 0) {
            memcpy(grown_ids, plan->ids,
                plan->count * sizeof(*grown_ids));
            memcpy(grown_kinds, plan->kinds,
                plan->count * sizeof(*grown_kinds));
        }
        free(plan->ids);
        free(plan->kinds);
        plan->ids = grown_ids;
        plan->kinds = grown_kinds;
        plan->ids[plan->count] = ids[i];
        plan->kinds[plan->count] = kinds[i];
        plan->count++;
        *grew = true;
    }
    return true;
}

/* Names the nodes of both plans by another numbering of the program: `to[id]`
 * is the new identity of the node `id`, or 0 when it is gone. */
static void
semantic_landing_rename(SemanticLandingPlans *plans, const uint32_t *to,
                        size_t count)
{
    size_t kept = 0;

    for (size_t i = 0; i < plans->stores.count; i++) {
        uint32_t id = plans->stores.ids[i];
        if (id >= count || to[id] == 0)
            continue;
        plans->stores.ids[kept] = to[id];
        plans->stores.kinds[kept++] = plans->stores.kinds[i];
    }
    plans->stores.count = kept;
    kept = 0;
    for (size_t i = 0; i < plans->copies.count; i++) {
        uint32_t id = plans->copies.ids[i];
        if (id < count && to[id] != 0)
            plans->copies.ids[kept++] = to[id];
    }
    plans->copies.count = kept;
}

/* Lowers the `?` of a fresh copy of the source, and numbers it the way its
 * analysis will. `plans`, when given, still name the source as written. */
static bool
semantic_landing_lower(ASTNode *ast, SemanticLandingSource *source,
                       SemanticLandingPlans *plans)
{
    /* An analysis numbers its program in walk order before it reads it, and
     * the rows name their `?` by those numbers. */
    if (!ast_assign_stable_ids(ast))
        return false;
    uint32_t ceiling = ast_stable_id_ceiling(ast);
    if (!ast_lower_try_lets(ast, source->try_rows, source->try_row_count))
        return false;
    if (plans == NULL)
        return ast_assign_stable_ids(ast);
    free(source->written_ids);
    source->written_ids = NULL;
    if (!ast_renumber_stable_ids(ast, &source->written_ids,
            &source->written_count))
        return false;
    uint32_t *lowered_ids = calloc((size_t)ceiling + 1, sizeof(*lowered_ids));
    if (lowered_ids == NULL)
        return false;
    for (size_t i = 0; i < source->written_count; i++)
        if (source->written_ids[i] < ceiling)
            lowered_ids[source->written_ids[i]] = (uint32_t)i;
    semantic_landing_rename(plans, lowered_ids, ceiling);
    free(lowered_ids);
    return true;
}

/* Replaces *ast by a fresh copy of the source. `plans` are given when the
 * copy is the first one with its `?` lowered. */
static bool
semantic_landing_source_load(SemanticLandingSource *source,
                             SemanticLandingPlans *plans,
                             ASTNode **ast, char **error_message)
{
    ast_destroy(*ast);
    *ast = source->reload(source->context, error_message);
    if (*ast == NULL)
        return false;
    if (source->try_row_count == 0
        || semantic_landing_lower(*ast, source, plans))
        return true;
    semantic_landing_error(error_message,
        "semantic landing could not lower a '?' into its exit");
    return false;
}

static SemanticResult *
semantic_landing_analyze(ASTNode *ast, const SemanticLandingPlans *plans)
{
    return semantic_analyze_with_landings(ast,
        plans->stores.ids, plans->stores.kinds, plans->stores.count,
        plans->copies.ids, plans->copies.count);
}

/* Adds what `semantic`, the analysis of round `round`, selected. */
static bool
semantic_landing_merge(SemanticLandingPlans *plans,
                       const SemanticResult *semantic,
                       uint32_t stable_id_ceiling, size_t round, bool *grew,
                       char **error_message)
{
    bool round_trace = getenv("PGY_DEBUG_LANDING_ROUNDS") != NULL;
    size_t stores_before = plans->stores.count;

    *grew = false;
    if (round_trace || getenv("PGY_DEBUG_PIPELINE_STAGE") != NULL)
        fprintf(stderr,
            "[semantic landing] round=%zu selected_stores=%zu selected_copies=%zu cumulative_stores=%zu cumulative_copies=%zu\n",
            round, semantic->string_store_landing_count,
            semantic->loan_copy_landing_count,
            plans->stores.count, plans->copies.count);
    /* Every copy any store plan selected is kept. A copy lands as an
     * explicit Clone of the unchanged source node, which stays valid
     * when a later store makes it unnecessary: its cost is one extra
     * copy. Dropping the copy plan on each store growth made the next
     * analyses select the same copies again, one whole-program analysis
     * per round (docs/truth/evidence/2026-11-13_identity_probe_landing_rounds.md).
     * Both plans only grow, so the fixed point still terminates. */
    if (!semantic_store_landing_plan_merge(&plans->stores,
            semantic->string_store_landings,
            semantic->string_store_landing_kinds,
            semantic->string_store_landing_count,
            stable_id_ceiling, grew)
        || !semantic_landing_plan_merge(&plans->copies,
            semantic->loan_copy_landings,
            semantic->loan_copy_landing_count,
            stable_id_ceiling, grew)) {
        semantic_landing_error(error_message,
            "semantic landing selected an identity it cannot land");
        return false;
    }
    if (round_trace)
        fprintf(stderr,
            "[semantic landing result] round=%zu new_stores=%zu selected_copies=%zu cumulative_stores=%zu cumulative_copies=%zu reset_copies=%zu grew=%d\n",
            round, plans->stores.count - stores_before,
            semantic->loan_copy_landing_count,
            plans->stores.count, plans->copies.count,
            (size_t)0, *grew ? 1 : 0);
    return true;
}

/* `semantic` is the analysis of *ast under `plans`, and is consumed. The
 * ceiling is the one *ast had before that analysis landed its copies. */
static SemanticResult *
semantic_landing_rounds(ASTNode **ast, SemanticLandingSource *source,
                        SemanticLandingPlans *plans,
                        uint32_t stable_id_ceiling, SemanticResult *semantic,
                        char **error_message)
{
    size_t round = 0;

    if (stable_id_ceiling == 0) {
        semantic_landing_error(error_message,
            "semantic landing source identity namespace is invalid");
        semantic_result_destroy(semantic);
        return NULL;
    }
    while (semantic != NULL) {
        bool grew = false;
        bool merged = semantic_landing_merge(plans, semantic,
            stable_id_ceiling, round, &grew, error_message);
        if (merged && !grew)
            break;

        round++;
        semantic_result_destroy(semantic);
        semantic = NULL;
        if (!merged
            || !semantic_landing_source_load(source, NULL, ast, error_message))
            break;
        if (ast_stable_id_ceiling(*ast) != stable_id_ceiling) {
            semantic_landing_error(error_message,
                "semantic landing source identity changed after reload");
            break;
        }
        semantic = semantic_landing_analyze(*ast, plans);
    }
    return semantic;
}

/* The rounds of the program `source` now gives, from the landings `plans`
 * has. `lowering` tells that its `?` are lowered for the first time. */
static SemanticResult *
semantic_landing_resume(ASTNode **ast, SemanticLandingSource *source,
                        SemanticLandingPlans *plans, bool lowering,
                        char **error_message)
{
    if (!semantic_landing_source_load(source, lowering ? plans : NULL, ast,
            error_message))
        return NULL;
    uint32_t stable_id_ceiling = ast_stable_id_ceiling(*ast);
    return semantic_landing_rounds(ast, source, plans, stable_id_ceiling,
        semantic_landing_analyze(*ast, plans), error_message);
}

static void
semantic_landing_source_as_written(SemanticLandingSource *source)
{
    free(source->try_rows);
    free(source->written_ids);
    source->try_rows = NULL;
    source->written_ids = NULL;
    source->try_row_count = source->written_count = 0;
}

/* What the backends read is the program with its `?` exits spelled out, so
 * that is the one the last analysis covers. `first` analyzed the source as
 * written and is consumed: its rows lower the program at the reload its
 * landings need anyway, and the rounds go on from those landings. */
static SemanticResult *
semantic_landing_lowered(ASTNode **ast, SemanticLandingSource *source,
                         SemanticLandingPlans *plans,
                         uint32_t stable_id_ceiling, SemanticResult *first,
                         char **error_message)
{
    bool grew = false;
    bool merged = semantic_landing_merge(plans, first, stable_id_ceiling, 0,
        &grew, error_message);

    semantic_landing_source_as_written(source);
    source->try_rows = first->try_rows;
    source->try_row_count = first->try_row_count;
    first->try_rows = NULL;
    semantic_result_destroy(first);
    return merged
        ? semantic_landing_resume(ast, source, plans, true, error_message)
        : NULL;
}

/* The diagnostics of a refusal name what the author wrote, so a refused
 * program is analyzed as written, from the landings its lowered form
 * reached. */
static SemanticResult *
semantic_landing_refused(ASTNode **ast, SemanticLandingSource *source,
                         SemanticLandingPlans *plans, char **error_message)
{
    semantic_landing_rename(plans, source->written_ids, source->written_count);
    semantic_landing_source_as_written(source);
    return semantic_landing_resume(ast, source, plans, false, error_message);
}

SemanticResult *
semantic_analyze_landing_fixed_point(ASTNode **ast,
                                     SemanticLandingReload reload,
                                     void *reload_context,
                                     char **error_message)
{
    if (ast == NULL || *ast == NULL || reload == NULL) {
        semantic_landing_error(error_message,
            "semantic landing requires one reloadable source program");
        return NULL;
    }
    SemanticLandingSource source = {
        .reload = reload, .context = reload_context,
    };
    SemanticLandingPlans plans = {0};
    uint32_t stable_id_ceiling = ast_stable_id_ceiling(*ast);
    SemanticResult *semantic = semantic_analyze(*ast);

    if (semantic == NULL || semantic->try_row_count == 0
        || (!semantic->success && semantic->string_store_landing_count == 0
            && semantic->loan_copy_landing_count == 0)) {
        semantic = semantic_landing_rounds(ast, &source, &plans,
            stable_id_ceiling, semantic, error_message);
    } else {
        semantic = semantic_landing_lowered(ast, &source, &plans,
            stable_id_ceiling, semantic, error_message);
        /* A first analysis that failed may have decided only some of the
         * `?`. The source as written then decides all of them. */
        if (semantic != NULL
            && (!semantic->success || semantic->try_row_count != 0)) {
            semantic_result_destroy(semantic);
            semantic = semantic_landing_refused(ast, &source, &plans,
                error_message);
            /* The source as written passes: the refusal is of an exit. */
            if (semantic != NULL && semantic->success)
                semantic = semantic_landing_lowered(ast, &source, &plans,
                    stable_id_ceiling, semantic, error_message);
        }
        if (semantic != NULL && semantic->success
            && semantic->try_row_count != 0) {
            semantic_landing_error(error_message,
                "semantic landing accepted a '?' without its exit");
            semantic_result_destroy(semantic);
            semantic = NULL;
        }
    }
    semantic_landing_source_as_written(&source);
    free(plans.stores.ids);
    free(plans.stores.kinds);
    free(plans.copies.ids);
    return semantic;
}
