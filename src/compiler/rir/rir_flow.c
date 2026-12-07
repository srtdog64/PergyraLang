#include "rir_flow_shared.h"

static RIRResourceKind
rir_scope_resource_kind(const RIRScope *scope, const char *name)
{
    if (scope == NULL || name == NULL)
        return RIR_RESOURCE_UNKNOWN;

    for (size_t i = 0; i < rir_scope_state_summary_count(scope); i++) {
        const RIRStateSummary *summary = rir_scope_state_summary_at(scope, i);
        if (summary != NULL
            && summary->name != NULL
            && strcmp(summary->name, name) == 0) {
            return summary->resource_kind;
        }
    }

    for (size_t i = 0; i < rir_scope_fact_count(scope); i++) {
        const RIRFact *fact = rir_scope_fact_at(scope, i);
        if (fact != NULL
            && fact->name != NULL
            && strcmp(fact->name, name) == 0) {
            return fact->resource_kind;
        }
    }

    return RIR_RESOURCE_UNKNOWN;
}

unsigned int
rir_refine_flow_semantics(unsigned int flags)
{
    if ((flags & RIR_FLOW_AUTHORITY) != 0
        && ((flags & RIR_FLOW_INVALIDATION) != 0
            || (flags & RIR_FLOW_WORLD_HANDOFF) != 0)) {
        flags |= RIR_FLOW_AUTHORITY_LOSS;
    }
    if ((flags & RIR_FLOW_PROJECTION) != 0
        && (flags & RIR_FLOW_INVALIDATION) != 0) {
        flags |= RIR_FLOW_PROJECTION_INVALIDATION;
    }
    return flags;
}

static unsigned int
rir_flow_semantics_for_scope(const RIRScope *scope)
{
    unsigned int flags = RIR_FLOW_NONE;

    if (scope == NULL)
        return flags;

    for (size_t i = 0; i < rir_scope_fact_count(scope); i++) {
        const RIRFact *fact = rir_scope_fact_at(scope, i);
        if (fact != NULL
            && (fact->kind == RIR_FACT_AUTHORITY
                || fact->kind == RIR_FACT_CAPABILITY)) {
            flags |= RIR_FLOW_AUTHORITY;
        }
    }

    for (size_t i = 0; i < rir_scope_op_count(scope); i++) {
        const RIROp *op = rir_scope_op_at(scope, i);
        if (op == NULL)
            continue;
        switch (op->kind) {
            case RIR_OP_AUTHORIZE:
                flags |= RIR_FLOW_AUTHORITY;
                break;
            case RIR_OP_PROJECT_REFRESH:
            case RIR_OP_PROJECT_PUBLISH:
                flags |= RIR_FLOW_PROJECTION;
                break;
            case RIR_OP_RELEASE:
            case RIR_OP_DETACH_EFFECT:
            case RIR_OP_UNLINK_RELATION:
            case RIR_OP_ABORT_INTENT:
            case RIR_OP_COMPENSATE_INTENT_STEP:
                flags |= RIR_FLOW_INVALIDATION;
                break;
            case RIR_OP_MOVE:
            case RIR_OP_CLAIM: {
                RIRResourceKind subject_kind = rir_scope_resource_kind(scope, op->subject);
                RIRResourceKind arg0_kind = rir_scope_resource_kind(scope, op->arg0);
                if (subject_kind == RIR_RESOURCE_ZONE_HANDLE
                    || subject_kind == RIR_RESOURCE_WORLD_HANDLE
                    || arg0_kind == RIR_RESOURCE_ZONE_HANDLE
                    || arg0_kind == RIR_RESOURCE_WORLD_HANDLE) {
                    flags |= RIR_FLOW_WORLD_HANDOFF;
                }
                if (subject_kind == RIR_RESOURCE_PROJECTION_OBJECT
                    || subject_kind == RIR_RESOURCE_PROJECTION_TOBJECT
                    || subject_kind == RIR_RESOURCE_ZONE_HANDLE
                    || subject_kind == RIR_RESOURCE_WORLD_HANDLE) {
                    flags |= RIR_FLOW_INVALIDATION;
                }
                break;
            }
            default:
                break;
        }
    }

    return rir_refine_flow_semantics(flags);
}

unsigned int
rir_flow_semantics_for_op(const RIRScope *scope, const RIROp *op)
{
    RIRResourceKind subject_kind;
    RIRResourceKind arg0_kind;

    if (scope == NULL || op == NULL)
        return RIR_FLOW_NONE;

    switch (op->kind) {
        case RIR_OP_AUTHORIZE:
            return rir_refine_flow_semantics(RIR_FLOW_AUTHORITY);
        case RIR_OP_PROJECT_REFRESH:
        case RIR_OP_PROJECT_PUBLISH:
            return rir_refine_flow_semantics(RIR_FLOW_PROJECTION);
        case RIR_OP_RELEASE:
        case RIR_OP_DETACH_EFFECT:
        case RIR_OP_UNLINK_RELATION:
        case RIR_OP_ABORT_INTENT:
        case RIR_OP_COMPENSATE_INTENT_STEP:
            return rir_refine_flow_semantics(RIR_FLOW_INVALIDATION);
        case RIR_OP_MOVE:
        case RIR_OP_CLAIM:
            subject_kind = rir_scope_resource_kind(scope, op->subject);
            arg0_kind = rir_scope_resource_kind(scope, op->arg0);
            if (subject_kind == RIR_RESOURCE_ZONE_HANDLE
                || subject_kind == RIR_RESOURCE_WORLD_HANDLE
                || arg0_kind == RIR_RESOURCE_ZONE_HANDLE
                || arg0_kind == RIR_RESOURCE_WORLD_HANDLE) {
                return rir_refine_flow_semantics(RIR_FLOW_WORLD_HANDOFF | RIR_FLOW_INVALIDATION);
            }
            if (subject_kind == RIR_RESOURCE_PROJECTION_OBJECT
                || subject_kind == RIR_RESOURCE_PROJECTION_TOBJECT) {
                return rir_refine_flow_semantics(RIR_FLOW_INVALIDATION);
            }
            return RIR_FLOW_NONE;
        default:
            return RIR_FLOW_NONE;
    }
}

static bool
rir_normalize_scope(RIRScope *scope)
{
    if (scope == NULL)
        return true;

    free(scope->state_summaries);
    scope->state_summaries = NULL;
    scope->state_summary_count = 0;
    scope->has_state_errors = false;
    scope->conservative_semantics = RIR_FLOW_NONE;

    for (size_t i = 0; i < rir_scope_fact_count(scope); i++) {
        const RIRFact *fact = rir_scope_fact_at(scope, i);
        if (fact == NULL || !scope_ensure_state_summary(scope, fact))
            return false;
    }

    for (size_t i = 0; i < rir_scope_op_count(scope); i++) {
        const RIROp *op = rir_scope_op_at(scope, i);
        if (op == NULL)
            continue;
        RIRStateSummary *summary = scope_find_state_summary(scope, op->subject);
        if (summary == NULL)
            continue;
        rir_apply_op_to_summary(scope, summary, op);
    }

    scope->conservative_semantics = rir_flow_semantics_for_scope(scope);

    return true;
}

bool
rir_normalize_scope_shared(RIRScope *scope)
{
    return rir_normalize_scope(scope);
}

static RIRScopeKind
rir_scope_kind_from_hir(const HIRRoutine *routine, bool source_backed)
{
    if (routine == NULL)
        return RIR_SCOPE_FUNCTION;
    if (routine->kind == HIR_TOPLEVEL_INTENT)
        return RIR_SCOPE_INTENT;
    if ((source_backed ? routine->owner_name != NULL : routine->is_hosted)
        || routine->is_action_like)
        return RIR_SCOPE_METHOD;
    return RIR_SCOPE_FUNCTION;
}

const RIRScope *
rir_scope_for_hir_routine(const RIRProgram *rir,
                          const HIRRoutine *routine)
{
    RIRScopeKind wanted_kind;
    RIRScopeInventory inventory;
    const RIRScope *match = NULL;
    bool source_backed;
    if (rir == NULL || routine == NULL || routine->name == NULL)
        return NULL;
    source_backed = rir->program_root != NULL
        || routine->source_syntax_id != 0;
    wanted_kind = rir_scope_kind_from_hir(routine, source_backed);
    if (source_backed
        && (rir->program_root == NULL || routine->ast == NULL
            || routine->source_syntax_id == 0
            || ast_node_stable_id(routine->ast) != routine->source_syntax_id
            || rir->scope_count > rir->scope_capacity
            || !hir_cfg_execution_owner_current(routine)))
        return NULL;
    if (rir->scope_count != 0 && rir->scopes == NULL)
        return NULL;
    rir_scope_inventory_from_program(rir, &inventory);
    if (source_backed) {
        for (size_t i = 0; i < inventory.count; i++) {
            const RIRScope *scope = rir_scope_inventory_get(&inventory, i);
            if (scope == NULL)
                return NULL;
            if (scope->ast != routine->ast
                && scope->source_syntax_id != routine->source_syntax_id)
                continue;
            if (scope->ast != routine->ast
                || scope->source_syntax_id != routine->source_syntax_id
                || scope->program_root != rir->program_root
                || scope->kind != wanted_kind
                || scope->name == NULL
                || strcmp(scope->name, routine->name) != 0
                || (scope->owner_name == NULL)
                    != (routine->owner_name == NULL)
                || (scope->owner_name != NULL
                    && strcmp(scope->owner_name, routine->owner_name) != 0)
                || scope->parameter_count != routine->parameter_count
                || match != NULL)
                return NULL;
            match = scope;
        }
        return match;
    }
    for (size_t i = 0; i < inventory.count; i++) {
        const RIRScope *scope = rir_scope_inventory_get(&inventory, i);
        if (scope == NULL)
            continue;
        if (scope->kind == wanted_kind
            && scope->name != NULL
            && strcmp(scope->name, routine->name) == 0) {
            return scope;
        }
    }
    return NULL;
}

bool
rir_attach_resource_flow_identity(RIRScope *scope,
                                  char **error_message)
{
    if (scope == NULL)
        return false;

    for (size_t i = 0; i < rir_scope_fact_count(scope); i++) {
        RIRFact *fact = (RIRFact *)rir_scope_fact_at(scope, i);
        const RIRResourceFlowSymbol *match = NULL;

        if (fact == NULL || fact->kind != RIR_FACT_RESOURCE
            || !rir_resource_kind_has_semantic_flow_identity(
                fact->resource_kind))
            continue;
        for (size_t j = 0;
             j < scope->resource_flow_symbol_count;
             j++) {
            const RIRResourceFlowSymbol *symbol =
                &scope->resource_flow_symbols[j];
            if (symbol == NULL)
                continue;
            if (fact->is_parameter) {
                if (!symbol->is_parameter
                    || symbol->parameter_index != fact->parameter_index)
                    continue;
            } else {
                uint32_t declaration_id = fact->declaration_syntax_id;
                if (declaration_id == 0
                    || symbol->is_parameter
                    || symbol->declaration_syntax_id != declaration_id)
                    continue;
            }
            match = symbol;
            break;
        }
        if (match == NULL) {
            if (error_message != NULL)
                *error_message = pergyra_strdup_printf(
                    "RIR resource fact has no matching ResourceFlow stable identity: name=%s declaration_syntax_id=%u is_parameter=%s parameter_index=%zu",
                    fact->name != NULL ? fact->name : "<unnamed>",
                    fact->declaration_syntax_id,
                    fact->is_parameter ? "true" : "false",
                    fact->parameter_index);
            return false;
        }
        fact->has_flow_identity = true;
        fact->stable_index = match->stable_index;
        fact->declaration_syntax_id = match->declaration_syntax_id;
        {
            RIRStateSummary *summary =
                scope_find_state_summary(scope, fact->name);
            if (summary != NULL) {
                summary->has_flow_identity = true;
                summary->stable_index = match->stable_index;
                summary->declaration_syntax_id =
                    match->declaration_syntax_id;
                summary->is_parameter = match->is_parameter;
                summary->parameter_index = match->parameter_index;
            }
        }
    }
    scope->resource_identity_verified = true;
    return true;
}
