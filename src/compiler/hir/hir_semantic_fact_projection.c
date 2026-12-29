#include "hir_intent_using.h"
#include "../hir.h"
#include "hir_collection_owned_local_transition_adapter.h"
#include "hir_nominal_layer_capacity.h"
#include "hir_domain_runtime_fact_projection.h"

#include "../../common/string_compat.h"
#include "../../semantic/semantic.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool
hir_append_match_binding_type_fact(HIRRoutine *routine,
                                   const PgyMatchBindingTypeFact *fact,
                                   char **error_message)
{
    size_t next_capacity;
    HIRMatchBindingTypeFact *grown;
    HIRMatchBindingTypeFact *copy;

    if (routine == NULL || fact == NULL
        || fact->function_syntax_id != routine->source_syntax_id
        || fact->match_case_syntax_id == 0 || fact->binding_syntax_id == 0
        || fact->binding_count == 0
        || fact->binding_index >= fact->binding_count
        || fact->binding_type_name == NULL
        || fact->binding_type_name[0] == '\0')
        return false;
    for (size_t i = 0; i < routine->match_binding_type_fact_count; i++) {
        const HIRMatchBindingTypeFact *existing =
            &routine->match_binding_type_facts[i];
        if ((existing->match_case_syntax_id == fact->match_case_syntax_id
                && existing->binding_index == fact->binding_index)
            || existing->binding_syntax_id == fact->binding_syntax_id) {
            if (error_message != NULL)
                *error_message = pergyra_strdup(
                    "duplicate HIR match binding type fact identity");
            return false;
        }
    }
    if (routine->match_binding_type_fact_count
        == routine->match_binding_type_fact_capacity) {
        next_capacity = routine->match_binding_type_fact_capacity == 0
            ? 8
            : routine->match_binding_type_fact_capacity * 2;
        if (next_capacity < routine->match_binding_type_fact_capacity
            || next_capacity > SIZE_MAX / sizeof(*grown))
            return false;
        grown = realloc(routine->match_binding_type_facts,
                        next_capacity * sizeof(*grown));
        if (grown == NULL)
            return false;
        routine->match_binding_type_facts = grown;
        routine->match_binding_type_fact_capacity = next_capacity;
    }
    copy = &routine->match_binding_type_facts[
        routine->match_binding_type_fact_count];
    *copy = *fact;
    copy->binding_type_name = pergyra_strdup(fact->binding_type_name);
    if (copy->binding_type_name == NULL)
        return false;
    routine->match_binding_type_fact_count++;
    return true;
}

bool
hir_attach_match_binding_type_facts(HIRProgram *hir,
                                    const PgyMatchBindingTypeFact *facts,
                                    size_t fact_count,
                                    char **error_message)
{
    if (error_message != NULL)
        *error_message = NULL;
    if (hir == NULL || (facts == NULL && fact_count != 0))
        return false;
    for (size_t i = 0; i < fact_count; i++) {
        HIRRoutine *routine = NULL;
        for (size_t r = 0; r < hir->routine_count; r++) {
            if (hir->routines[r].source_syntax_id
                == facts[i].function_syntax_id) {
                routine = &hir->routines[r];
                break;
            }
        }
        if (routine == NULL) {
            if (error_message != NULL)
                *error_message = pergyra_strdup(
                    "Match binding type fact references an unknown HIR routine");
            return false;
        }
        if (!hir_append_match_binding_type_fact(
                routine, &facts[i], error_message)) {
            if (error_message != NULL && *error_message == NULL)
                *error_message = pergyra_strdup(
                    "Invalid or unallocatable HIR match binding type fact");
            return false;
        }
    }
    hir->has_match_binding_type_facts = fact_count != 0;
    return true;
}

static bool
hir_append_collection_ownership_fact(
    HIRRoutine *routine,
    const PgyCollectionOwnershipFact *fact,
    char **error_message)
{
    size_t next_capacity;
    HIRCollectionOwnershipFact *grown;
    const HIRCollectionOwnershipFact *source_fact = NULL;

    if (routine != NULL && fact != NULL
        && fact->source_binding_syntax_id != 0) {
        for (size_t i = 0; i < routine->collection_ownership_fact_count; i++) {
            if (routine->collection_ownership_facts[i].binding_syntax_id
                == fact->source_binding_syntax_id) {
                source_fact = &routine->collection_ownership_facts[i];
                break;
            }
        }
    }

    if (routine == NULL || fact == NULL
        || fact->function_syntax_id != routine->source_syntax_id
        || fact->binding_syntax_id == 0
        || fact->origin_syntax_id == 0
        || (unsigned)fact->element_ownership
            > (unsigned)PGY_STRING_ARRAY_MAP_KEYS_SNAPSHOT
        || (fact->disposition != PGY_COLLECTION_DISPOSITION_LIVE
            && fact->disposition != PGY_COLLECTION_DISPOSITION_RETIRED
            && fact->disposition != PGY_COLLECTION_DISPOSITION_HANDED_OFF)
        /* A member move returns its storage to the aggregate; it is never
         * handed off. */
        || (fact->disposition == PGY_COLLECTION_DISPOSITION_HANDED_OFF
            && fact->origin == PGY_COLLECTION_ORIGIN_MEMBER_MOVE)
        || (unsigned)fact->origin
            > (unsigned)PGY_COLLECTION_ORIGIN_OWNED_LITERAL
        || (fact->origin == PGY_COLLECTION_ORIGIN_MAP_KEYS
            && fact->element_ownership
                != PGY_STRING_ARRAY_MAP_KEYS_SNAPSHOT)
        || (fact->origin == PGY_COLLECTION_ORIGIN_BORROWED_LITERAL
            && fact->element_ownership
                != PGY_STRING_ARRAY_BORROWED_ELEMENTS)
        || (fact->origin == PGY_COLLECTION_ORIGIN_UNKNOWN
            && fact->element_ownership
                != PGY_STRING_ARRAY_OWNERSHIP_UNKNOWN)
        || (fact->origin == PGY_COLLECTION_ORIGIN_EMPTY_LITERAL
            && fact->element_ownership
                != PGY_STRING_ARRAY_OWNERSHIP_UNKNOWN)
        || (fact->origin == PGY_COLLECTION_ORIGIN_MEMBER_MOVE
            && (fact->element_ownership
                    != PGY_STRING_ARRAY_OWNERSHIP_UNKNOWN
                || fact->source_binding_syntax_id == 0
                || fact->source_binding_syntax_id == fact->binding_syntax_id))
        || (fact->origin == PGY_COLLECTION_ORIGIN_CLONE
            && fact->element_ownership
                != PGY_STRING_ARRAY_OWNED_ELEMENTS)
        || (fact->origin == PGY_COLLECTION_ORIGIN_CALL_RESULT
            && fact->element_ownership
                != PGY_STRING_ARRAY_OWNED_ELEMENTS)
        || (fact->origin == PGY_COLLECTION_ORIGIN_OWNED_LITERAL
            && fact->element_ownership
                != PGY_STRING_ARRAY_OWNED_ELEMENTS)
        || (fact->origin == PGY_COLLECTION_ORIGIN_BINDING
            && fact->source_binding_syntax_id == 0)
        || (fact->origin == PGY_COLLECTION_ORIGIN_BINDING
            && (fact->source_binding_syntax_id == fact->binding_syntax_id
                || source_fact == NULL
                || source_fact->element_ownership
                    != fact->element_ownership
                || source_fact->disposition
                    != PGY_COLLECTION_DISPOSITION_RETIRED))
        || (fact->origin != PGY_COLLECTION_ORIGIN_BINDING
            && fact->origin != PGY_COLLECTION_ORIGIN_MEMBER_MOVE
            && fact->source_binding_syntax_id != 0)) {
        if (error_message != NULL) {
            char detail[320];
            snprintf(detail, sizeof(detail),
                     "invalid HIR collection ownership fact "
                     "(function=%u binding=%u origin=%u source=%u "
                     "ownership=%u disposition=%u kind=%u)",
                     fact != NULL ? fact->function_syntax_id : 0,
                     fact != NULL ? fact->binding_syntax_id : 0,
                     fact != NULL ? fact->origin_syntax_id : 0,
                     fact != NULL ? fact->source_binding_syntax_id : 0,
                     fact != NULL ? (unsigned)fact->element_ownership : 0,
                     fact != NULL ? (unsigned)fact->disposition : 0,
                     fact != NULL ? (unsigned)fact->origin : 0);
            *error_message = pergyra_strdup(detail);
        }
        return false;
    }
    for (size_t i = 0; i < routine->collection_ownership_fact_count; i++) {
        if (routine->collection_ownership_facts[i].binding_syntax_id
            == fact->binding_syntax_id) {
            if (error_message != NULL)
                *error_message = pergyra_strdup(
                    "duplicate HIR collection ownership fact identity");
            return false;
        }
    }
    if (routine->collection_ownership_fact_count
        == routine->collection_ownership_fact_capacity) {
        next_capacity = routine->collection_ownership_fact_capacity == 0
            ? 8 : routine->collection_ownership_fact_capacity * 2;
        if (next_capacity < routine->collection_ownership_fact_capacity
            || next_capacity > SIZE_MAX / sizeof(*grown))
            return false;
        grown = realloc(routine->collection_ownership_facts,
                        next_capacity * sizeof(*grown));
        if (grown == NULL)
            return false;
        routine->collection_ownership_facts = grown;
        routine->collection_ownership_fact_capacity = next_capacity;
    }
    HIRCollectionOwnershipFact projected = *fact;
    /* Native RETURN premises borrow AST identity only during semantic
     * admission; they are not a wire fact or an IR ownership grant. */
    projected.return_elements_owned = false;
    projected.return_elements_source = NULL;
    projected.return_elements_source_id = 0;
    routine->collection_ownership_facts[
        routine->collection_ownership_fact_count++] = projected;
    return true;
}

static bool
hir_collection_retired_sources_have_destinations(const HIRRoutine *routine)
{
    if (routine == NULL)
        return false;
    for (size_t i = 0; i < routine->collection_ownership_fact_count; i++) {
        const HIRCollectionOwnershipFact *source =
            &routine->collection_ownership_facts[i];
        size_t matched = 0;

        if (source->disposition != PGY_COLLECTION_DISPOSITION_RETIRED
            || source->origin == PGY_COLLECTION_ORIGIN_MEMBER_MOVE
            || source->element_ownership == PGY_STRING_ARRAY_OWNED_ELEMENTS
            || source->element_ownership
                == PGY_STRING_ARRAY_MAP_KEYS_SNAPSHOT) {
            continue;
        }
        for (size_t j = 0; j < routine->collection_ownership_fact_count; j++) {
            const HIRCollectionOwnershipFact *destination =
                &routine->collection_ownership_facts[j];
            if (destination->origin == PGY_COLLECTION_ORIGIN_BINDING
                && destination->source_binding_syntax_id
                    == source->binding_syntax_id
                && destination->element_ownership
                    == source->element_ownership) {
                matched++;
            }
        }
        if (matched != 1)
            return false;
    }
    return true;
}

bool
hir_attach_collection_ownership_facts(
    HIRProgram *hir,
    const PgyCollectionOwnershipFact *facts,
    size_t fact_count,
    char **error_message)
{
    if (error_message != NULL)
        *error_message = NULL;
    if (hir == NULL || (facts == NULL && fact_count != 0))
        return false;
    for (size_t i = 0; i < fact_count; i++) {
        HIRRoutine *routine = NULL;
        for (size_t r = 0; r < hir->routine_count; r++) {
            if (hir->routines[r].source_syntax_id
                == facts[i].function_syntax_id) {
                routine = &hir->routines[r];
                break;
            }
        }
        if (routine == NULL) {
            if (error_message != NULL)
                *error_message = pergyra_strdup(
                    "Collection ownership fact references an unknown HIR routine");
            return false;
        }
        if (!hir_append_collection_ownership_fact(
                routine, &facts[i], error_message)) {
            if (error_message != NULL && *error_message == NULL)
                *error_message = pergyra_strdup(
                    "Invalid or unallocatable HIR collection ownership fact");
            return false;
        }
    }
    for (size_t r = 0; r < hir->routine_count; r++) {
        if (!hir_collection_retired_sources_have_destinations(
                &hir->routines[r])) {
            if (error_message != NULL)
                *error_message = pergyra_strdup(
                    "Retired HIR collection ownership source lacks one move destination");
            return false;
        }
        if (!hir_collection_owned_local_transitions_validate(&hir->routines[r], error_message))
            return false;
    }
    hir->has_collection_ownership_facts = fact_count != 0;
    return true;
}

HIRProgram *
hir_lower_with_semantic_facts(const SemanticResult *semantic,
                              HIRSemanticProjectionFailure *failure,
                              char **error_message)
{
    HIRProgram *hir;

    if (failure != NULL)
        *failure = HIR_SEMANTIC_PROJECTION_NONE;
    if (error_message != NULL)
        *error_message = NULL;
    if (semantic == NULL || semantic->annotated_ast == NULL) {
        if (failure != NULL)
            *failure = HIR_SEMANTIC_PROJECTION_LOWER;
        if (error_message != NULL)
            *error_message = pergyra_strdup(
                "HIR semantic fact projection requires semantic facts");
        return NULL;
    }

    hir = hir_lower_with_resource_and_param_flow_facts(
        semantic->annotated_ast,
        semantic->resource_flow_facts,
        semantic->resource_flow_fact_count,
        semantic->function_param_flow_facts,
        semantic->function_param_flow_fact_count,
        error_message);
    if (hir == NULL) {
        if (failure != NULL)
            *failure = HIR_SEMANTIC_PROJECTION_LOWER;
        return NULL;
    }
    if (!hir_collection_effect_snapshot_current(semantic, hir, error_message)) {
        if (failure != NULL) *failure = HIR_SEMANTIC_PROJECTION_COLLECTION_OWNERSHIP;
        hir_destroy(hir);
        return NULL;
    }
    if (!hir_attach_loop_flow_facts(
            hir,
            semantic->loop_flow_summary_facts,
            semantic->loop_flow_summary_fact_count,
            semantic->loop_flow_state_facts,
            semantic->loop_flow_state_fact_count,
            error_message)) {
        if (failure != NULL)
            *failure = HIR_SEMANTIC_PROJECTION_LOOP_FLOW;
        hir_destroy(hir);
        return NULL;
    }
    if (!hir_attach_iteration_type_facts(
            hir,
            semantic->iteration_type_facts,
            semantic->iteration_type_fact_count,
            error_message)) {
        if (failure != NULL)
            *failure = HIR_SEMANTIC_PROJECTION_ITERATION_TYPE;
        hir_destroy(hir);
        return NULL;
    }
    if (!hir_attach_destructure_type_facts(
            hir,
            semantic->destructure_type_facts,
            semantic->destructure_type_fact_count,
            error_message)) {
        if (failure != NULL)
            *failure = HIR_SEMANTIC_PROJECTION_DESTRUCTURE_TYPE;
        hir_destroy(hir);
        return NULL;
    }
    if (!hir_attach_match_binding_type_facts(
            hir,
            semantic->match_binding_type_facts,
            semantic->match_binding_type_fact_count,
            error_message)) {
        if (failure != NULL)
            *failure = HIR_SEMANTIC_PROJECTION_MATCH_BINDING_TYPE;
        hir_destroy(hir);
        return NULL;
    }
    if (!hir_attach_collection_ownership_facts(
            hir,
            semantic->collection_ownership_facts,
            semantic->collection_ownership_fact_count,
            error_message)) {
        if (failure != NULL)
            *failure = HIR_SEMANTIC_PROJECTION_COLLECTION_OWNERSHIP;
        hir_destroy(hir);
        return NULL;
    }
    if (!hir_attach_region_escape_facts(
            hir,
            semantic->region_escape_facts,
            semantic->region_escape_fact_count,
            error_message)) {
        if (failure != NULL)
            *failure = HIR_SEMANTIC_PROJECTION_REGION_ESCAPE;
        hir_destroy(hir);
        return NULL;
    }
    if (!hir_attach_domain_runtime_facts(
            hir,
            semantic->domain_participant_role_facts,
            semantic->domain_participant_role_fact_count,
            semantic->domain_projection_member_assignment_facts,
            semantic->domain_projection_member_assignment_fact_count,
            error_message)) {
        if (failure != NULL)
            *failure = HIR_SEMANTIC_PROJECTION_DOMAIN_RUNTIME_FACT;
        hir_destroy(hir);
        return NULL;
    }
    if (!hir_nominal_layer_capacity_attach(hir, semantic, error_message)) {
        if (failure != NULL) *failure = HIR_SEMANTIC_PROJECTION_NOMINAL_LAYER_CAPACITY;
        hir_destroy(hir);
        return NULL;
    }
    if (!hir_intent_using_attach(hir, semantic)) {
        if (failure != NULL) *failure = HIR_SEMANTIC_PROJECTION_VALIDATE;
        if (error_message != NULL)
            *error_message = pergyra_strdup("HIR intent using snapshot invalid");
        hir_destroy(hir);
        return NULL;
    }
    if (!hir_validate(hir, error_message)) {
        if (failure != NULL)
            *failure = HIR_SEMANTIC_PROJECTION_VALIDATE;
        hir_destroy(hir);
        return NULL;
    }
    return hir;
}
