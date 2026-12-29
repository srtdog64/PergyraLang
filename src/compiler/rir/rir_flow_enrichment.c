#include "rir_flow_shared.h"
#include "../../semantic/semantic.h"

static bool
rir_attach_function_param_flow_summaries(RIRScope *scope,
                                         const HIRRoutine *hir_routine,
                                         char **error_message)
{
    size_t count;

    if (scope == NULL || hir_routine == NULL)
        return false;
    count = hir_routine->function_param_flow_summary_count;
    if (count == 0)
        return true;
    if ((scope->kind != RIR_SCOPE_FUNCTION
         && scope->kind != RIR_SCOPE_METHOD)
        || scope->parameter_count != hir_routine->parameter_count
        || count > scope->parameter_count) {
        if (error_message != NULL)
            *error_message = pergyra_strdup(
                "RIR function parameter flow summary has invalid scope or parameter count");
        return false;
    }
    free(scope->function_param_flow_summaries);
    scope->function_param_flow_summaries = calloc(
        count, sizeof(*scope->function_param_flow_summaries));
    if (scope->function_param_flow_summaries == NULL)
        return false;
    scope->function_param_flow_summary_count = 0;
    scope->function_param_flow_summary_capacity = count;
    for (size_t i = 0; i < count; i++) {
        const HIRFunctionParamFlowSummary *summary =
            &hir_routine->function_param_flow_summaries[i];
        if (summary->parameter_index >= scope->parameter_count) {
            if (error_message != NULL)
                *error_message = pergyra_strdup(
                    "RIR function parameter flow summary has out-of-range parameter index");
            free(scope->function_param_flow_summaries);
            scope->function_param_flow_summaries = NULL;
            scope->function_param_flow_summary_capacity = 0;
            return false;
        }
        for (size_t j = 0; j < scope->function_param_flow_summary_count; j++) {
            if (scope->function_param_flow_summaries[j].parameter_index
                == summary->parameter_index) {
                if (error_message != NULL)
                    *error_message = pergyra_strdup(
                        "RIR function parameter flow summaries share parameter identity");
                free(scope->function_param_flow_summaries);
                scope->function_param_flow_summaries = NULL;
                scope->function_param_flow_summary_capacity = 0;
                scope->function_param_flow_summary_count = 0;
                return false;
            }
        }
        scope->function_param_flow_summaries[
            scope->function_param_flow_summary_count].parameter_index =
            summary->parameter_index;
        scope->function_param_flow_summaries[
            scope->function_param_flow_summary_count].mask = summary->mask;
        scope->function_param_flow_summary_count++;
    }
    return true;
}

static bool
rir_collect_block_ops(const HIRBasicBlock *block, RIROp **ops_out, size_t *op_count_out)
{
    RIRScope temp_scope;
    if (ops_out == NULL || op_count_out == NULL)
        return false;
    *ops_out = NULL;
    *op_count_out = 0;
    if (block == NULL)
        return true;
    memset(&temp_scope, 0, sizeof(temp_scope));
    for (size_t i = 0; i < block->statement_count; i++) {
        if (!rir_walk_block_node(&temp_scope, block->statements[i])) {
            rir_scope_discard_storage(&temp_scope);
            return false;
        }
    }
    if (!rir_walk_block_node(&temp_scope, block->terminator_condition)
        || !rir_walk_block_node(&temp_scope, block->terminator_value)) {
        rir_scope_discard_storage(&temp_scope);
        return false;
    }
    rir_scope_take_ops_and_discard(&temp_scope, ops_out, op_count_out);
    return true;
}

static bool
rir_prepare_flow_blocks(RIRScope *scope, const HIRRoutine *hir_routine)
{
    size_t summary_count;

    if (scope == NULL || hir_routine == NULL || !hir_routine->has_cfg)
        return true;
    summary_count = rir_scope_state_summary_count(scope);
    rir_free_flow_blocks(scope);
    scope->flow_blocks = calloc(hir_routine->cfg.block_count, sizeof(RIRFlowBlock));
    if (scope->flow_blocks == NULL)
        return false;
    scope->flow_block_count = hir_routine->cfg.block_count;
    for (size_t i = 0; i < hir_routine->cfg.block_count; i++) {
        RIRFlowBlock *flow = &scope->flow_blocks[i];
        const HIRBasicBlock *hir_block = &hir_routine->cfg.blocks[i];
        flow->block_id = i;
        flow->is_reachable = hir_block->is_reachable;
        flow->is_join = hir_block->predecessor_count > 1;
        flow->entry_semantics = RIR_FLOW_NONE;
        flow->exit_semantics = RIR_FLOW_NONE;
        flow->fact_count = summary_count;
        if (flow->fact_count == 0)
            continue;
        flow->facts = calloc(flow->fact_count, sizeof(RIRFlowFact));
        if (flow->facts == NULL)
            return false;
        for (size_t j = 0; j < flow->fact_count; j++) {
            const RIRStateSummary *summary =
                rir_scope_state_summary_at(scope, j);
            if (summary == NULL)
                return false;
            flow->facts[j].name = summary->name;
            flow->facts[j].slot_anchor = summary->slot_anchor;
            flow->facts[j].has_flow_identity = summary->has_flow_identity;
            flow->facts[j].stable_index = summary->stable_index;
            flow->facts[j].declaration_syntax_id =
                summary->declaration_syntax_id;
            flow->facts[j].is_parameter = summary->is_parameter;
            flow->facts[j].parameter_index = summary->parameter_index;
            flow->facts[j].entry_state = RIR_STATE_UNINIT;
            flow->facts[j].exit_state = RIR_STATE_UNINIT;
            flow->facts[j].merged_from_join = false;
            flow->facts[j].widened_by_loop = false;
            flow->facts[j].entry_conflict = false;
            flow->facts[j].has_merge_conflict = false;
        }
    }
    return true;
}

static bool
rir_enrich_scope_with_hir_flow(RIRScope *scope, const HIRRoutine *hir_routine)
{
    RIROp **block_ops = NULL;
    size_t *block_op_counts = NULL;
    bool changed;
    size_t limit;
    size_t summary_count;
    unsigned int baseline_semantics;

    if (scope == NULL || hir_routine == NULL || !hir_routine->has_cfg)
        return true;
    if (!rir_prepare_flow_blocks(scope, hir_routine))
        return false;
    summary_count = rir_scope_state_summary_count(scope);
    baseline_semantics = rir_refine_flow_semantics(scope->conservative_semantics);

    block_ops = calloc(hir_routine->cfg.block_count, sizeof(RIROp *));
    block_op_counts = calloc(hir_routine->cfg.block_count, sizeof(size_t));
    if (block_ops == NULL || block_op_counts == NULL)
        goto oom;

    for (size_t i = 0; i < hir_routine->cfg.block_count; i++) {
        if (!rir_collect_block_ops(&hir_routine->cfg.blocks[i], &block_ops[i], &block_op_counts[i]))
            goto oom;
    }

    limit = hir_routine->cfg.block_count * 4 + 1;
    do {
        changed = false;
        for (size_t order = 0; order < hir_routine->cfg.block_count; order++) {
            const HIRBasicBlock *hir_block = NULL;
            RIRFlowBlock *flow = NULL;
            size_t block_id = SIZE_MAX;
            unsigned int merged_semantics = baseline_semantics;
            unsigned int exit_semantics = baseline_semantics;

            for (size_t i = 0; i < hir_routine->cfg.block_count; i++) {
                if (hir_routine->cfg.blocks[i].rpo_index == order) {
                    block_id = i;
                    break;
                }
            }
            if (block_id == SIZE_MAX)
                continue;
            hir_block = &hir_routine->cfg.blocks[block_id];
            flow = &scope->flow_blocks[block_id];
            if (!hir_block->is_reachable)
                continue;

            if (block_id != hir_routine->cfg.entry_block) {
                for (size_t p = 0; p < hir_block->predecessor_count; p++) {
                    size_t pred = hir_block->predecessors[p];
                    if (pred >= scope->flow_block_count || !scope->flow_blocks[pred].is_reachable)
                        continue;
                    merged_semantics |= scope->flow_blocks[pred].exit_semantics;
                }
            }

            for (size_t op_i = 0; op_i < block_op_counts[block_id]; op_i++)
                exit_semantics |= rir_flow_semantics_for_op(scope, &block_ops[block_id][op_i]);

            merged_semantics = rir_refine_flow_semantics(merged_semantics);
            exit_semantics = rir_refine_flow_semantics(exit_semantics);

            if (flow->entry_semantics != merged_semantics || flow->exit_semantics != exit_semantics)
                changed = true;
            flow->entry_semantics = merged_semantics;
            flow->exit_semantics = exit_semantics;

            if (hir_block->predecessor_count > 1 && exit_semantics != RIR_FLOW_NONE)
                scope->has_flow_sensitive_merge = true;

            if (flow->facts == NULL)
                continue;

            for (size_t fact_i = 0; fact_i < summary_count; fact_i++) {
                const RIRStateSummary *summary =
                    rir_scope_state_summary_at(scope, fact_i);
                RIRResourceState merged = RIR_STATE_UNINIT;
                bool merge_conflict = false;
                bool reachable_pred = false;

                if (summary == NULL)
                    goto oom;
                if (block_id == hir_routine->cfg.entry_block) {
                    merged = summary->initial_state;
                } else {
                    for (size_t p = 0; p < hir_block->predecessor_count; p++) {
                        size_t pred = hir_block->predecessors[p];
                        if (pred >= scope->flow_block_count || !scope->flow_blocks[pred].is_reachable)
                            continue;
                        merged = rir_merge_states_for_kind(summary->resource_kind,
                                                           merged,
                                                           scope->flow_blocks[pred].facts[fact_i].exit_state,
                                                           &merge_conflict);
                        reachable_pred = true;
                    }
                    if (!reachable_pred)
                        merged = summary->initial_state;
                }

                if (flow->facts[fact_i].entry_state != merged
                    || flow->facts[fact_i].entry_conflict != merge_conflict
                    || flow->facts[fact_i].widened_by_loop != (hir_block->is_loop_header
                                                               && hir_block->predecessor_count > 1)
                    || flow->facts[fact_i].merged_from_join != (hir_block->predecessor_count > 1)) {
                    changed = true;
                }
                flow->facts[fact_i].entry_state = merged;
                flow->facts[fact_i].merged_from_join = hir_block->predecessor_count > 1;
                flow->facts[fact_i].widened_by_loop = hir_block->is_loop_header
                                                      && hir_block->predecessor_count > 1;
                flow->facts[fact_i].entry_conflict = merge_conflict;
                if (flow->facts[fact_i].merged_from_join)
                    scope->has_flow_sensitive_merge = true;
                if (merge_conflict)
                    scope->has_state_errors = true;

                {
                    RIRResourceState exit_state = merged;
                    bool had_error = merge_conflict;
                    for (size_t op_i = 0; op_i < block_op_counts[block_id]; op_i++) {
                        const RIROp *op = &block_ops[block_id][op_i];
                        if (op->subject == NULL
                            || summary->name == NULL
                            || strcmp(op->subject, summary->name) != 0)
                            continue;
                        rir_apply_op_to_state(summary->resource_kind,
                                              &exit_state,
                                              &had_error,
                                              op->kind);
                    }
                    if (flow->facts[fact_i].exit_state != exit_state
                        || flow->facts[fact_i].has_merge_conflict != had_error) {
                        changed = true;
                    }
                    flow->facts[fact_i].exit_state = exit_state;
                    flow->facts[fact_i].has_merge_conflict = had_error;
                }
            }
        }
    } while (changed && --limit > 0);

    if (limit == 0)
        scope->has_state_errors = true;

    for (size_t i = 0; i < hir_routine->cfg.block_count; i++)
        free(block_ops[i]);
    free(block_ops);
    free(block_op_counts);
    return true;

oom:
    if (block_ops != NULL) {
        for (size_t i = 0; i < hir_routine->cfg.block_count; i++)
            free(block_ops[i]);
    }
    free(block_ops);
    free(block_op_counts);
    rir_free_flow_blocks(scope);
    return false;
}

bool
rir_enrich_with_hir_flow(RIRProgram *rir, const HIRProgram *hir, char **error_message)
{
    if (error_message != NULL)
        *error_message = NULL;
    if (rir == NULL || hir == NULL)
        return true;
    if ((rir->program_root != NULL
         || hir->source_program_syntax_id != 0
         || hir->execution_census != NULL)
        && (rir->program_root == NULL
            || !hir_cfg_program_execution_current(hir, rir->program_root))) {
        if (error_message != NULL)
            *error_message = pergyra_strdup(
                "RIR and HIR have no current source-program identity");
        return false;
    }

    HIRRoutineInventory hir_inventory;
    hir_routine_inventory_from_program(hir, &hir_inventory);
    for (size_t i = 0; i < hir_inventory.count; i++) {
        const HIRRoutine *hir_routine =
            hir_routine_inventory_get(&hir_inventory, i);
        RIRScope *scope;
        if (hir_routine == NULL) {
            if (error_message != NULL)
                *error_message =
                    pergyra_strdup("invalid HIR routine inventory");
            return false;
        }
        scope = (RIRScope *)rir_scope_for_hir_routine(rir, hir_routine);
        if (scope == NULL) {
            if (hir_routine->source_syntax_id != 0
                || rir->program_root != NULL) {
                if (error_message != NULL)
                    *error_message = pergyra_strdup(
                        "RIR has no source-identity scope for HIR routine");
                return false;
            }
            continue;
        }
        if (hir->has_resource_flow_facts) {
            if (!rir_copy_resource_flow_symbols(scope, hir_routine,
                                                error_message))
                return false;
            /* ResourceFlowUniverse is currently a function-local semantic
             * owner. Intent participants remain RIR domain facts until an
             * intent producer emits HIR rows; do not falsely certify an empty
             * intent projection. Functions and methods still fail closed when
             * a RIR resource has no matching semantic identity. */
            if (hir_routine->kind != HIR_TOPLEVEL_INTENT
                || hir_routine->resource_flow_symbol_count != 0) {
                if (!rir_attach_resource_flow_identity(scope, error_message))
                    return false;
            }
        }
        if (hir->has_function_param_flow_facts
            && !rir_attach_function_param_flow_summaries(
                scope, hir_routine, error_message))
            return false;
        if (!rir_enrich_scope_with_hir_flow(scope, hir_routine)) {
            if (error_message != NULL)
                *error_message = pergyra_strdup("out of memory");
            return false;
        }
    }

    return true;
}

/* All three rows describe one semantic universe occurrence. Select by
 * source routine and publication ordinal; names are consistency only. */
static bool
rir_resource_flow_tuple_current(const PgyResourceFlowFact *source,
                                const HIRResourceFlowSymbol *hir,
                                const RIRResourceFlowSymbol *rir)
{
    return source->stable_index == hir->stable_index
        && hir->stable_index == rir->stable_index
        && source->declaration_syntax_id == hir->declaration_syntax_id
        && hir->declaration_syntax_id == rir->declaration_syntax_id
        && source->line == hir->line && hir->line == rir->line
        && source->column == hir->column && hir->column == rir->column
        && source->symbol_kind == hir->symbol_kind
        && hir->symbol_kind == rir->symbol_kind
        && source->is_parameter == hir->is_parameter
        && hir->is_parameter == rir->is_parameter
        && source->parameter_index == hir->parameter_index
        && hir->parameter_index == rir->parameter_index
        && source->name != NULL && hir->name != NULL && rir->name != NULL
        && strcmp(source->name, hir->name) == 0
        && strcmp(hir->name, rir->name) == 0;
}

static bool
rir_scope_resource_projection_current(const RIRScope *scope,
                                      const HIRRoutine *routine,
                                      const SemanticResult *semantic,
                                      size_t *covered)
{
    size_t count = routine->resource_flow_symbol_count;
    if (count != scope->resource_flow_symbol_count
        || count > routine->resource_flow_symbol_capacity
        || count > scope->resource_flow_symbol_capacity
        || (count != 0 && (routine->resource_flow_symbols == NULL
                           || scope->resource_flow_symbols == NULL))
        || (count == 0 && (routine->resource_flow_symbols != NULL
                           || routine->resource_flow_symbol_capacity != 0
                           || scope->resource_flow_symbols != NULL
                           || scope->resource_flow_symbol_capacity != 0)))
        return false;
    size_t ordinal = 0;
    for (size_t i = 0; i < semantic->resource_flow_fact_count; i++) {
        const PgyResourceFlowFact *source = &semantic->resource_flow_facts[i];
        if (source->function_syntax_id != routine->source_syntax_id)
            continue;
        if (source->function_syntax_id == 0 || ordinal >= count
            || source->stable_index != ordinal
            || !rir_resource_flow_tuple_current(
                source, &routine->resource_flow_symbols[ordinal],
                &scope->resource_flow_symbols[ordinal]))
            return false;
        ordinal++;
    }
    if (ordinal != count || *covered > semantic->resource_flow_fact_count
        || count > semantic->resource_flow_fact_count - *covered)
        return false;
    *covered += count;
    return true;
}

/* Every RIR scope contributes to the semantic inventory bound, including
 * scopes that do not project a HIR routine. An empty table has no storage. */
static bool
rir_resource_flow_inventory_current(const RIRProgram *rir, size_t expected,
                                    size_t *verified_scopes)
{
    size_t total = 0;
    *verified_scopes = 0;
    for (size_t i = 0; i < rir->scope_count; i++) {
        const RIRScope *scope = &rir->scopes[i];
        size_t count = scope->resource_flow_symbol_count;
        if (count > scope->resource_flow_symbol_capacity
            || (count != 0 && scope->resource_flow_symbols == NULL)
            || (count == 0 && (scope->resource_flow_symbols != NULL
                               || scope->resource_flow_symbol_capacity != 0))
            || count > expected - total)
            return false;
        total += count;
        if (scope->resource_identity_verified)
            (*verified_scopes)++;
    }
    return total == expected;
}

/* A copied block table cannot certify its own completeness.  Compare its
 * topology with the checked, source-bound HIR routine inventory. */
static bool
rir_validate_hir_flow_coverage_impl(const RIRProgram *rir, const HIRProgram *hir,
                                    const SemanticResult *semantic,
                                    char **error_message)
{
    HIRRoutineInventory inventory;
    size_t covered = 0, verified_scopes = 0, matched_verified = 0;

    if (error_message != NULL)
        *error_message = NULL;
    if (rir == NULL || hir == NULL || rir->program_root == NULL
        || !hir_cfg_program_execution_current(hir, rir->program_root)) {
        if (error_message != NULL)
            *error_message = pergyra_strdup(
                "RIR and HIR have no current source-program identity");
        return false;
    }
    if (rir->scope_count > rir->scope_capacity
        || (rir->scope_count != 0 && rir->scopes == NULL)) {
        if (error_message != NULL)
            *error_message = pergyra_strdup("invalid RIR scope inventory");
        return false;
    }
    if (semantic != NULL
        && (!semantic->success || semantic->annotated_ast != rir->program_root
            || (semantic->resource_flow_fact_count != 0
                && semantic->resource_flow_facts == NULL)
            || hir->has_resource_flow_facts
                != (semantic->resource_flow_facts != NULL
                    || semantic->resource_flow_fact_count != 0))) {
        if (error_message != NULL)
            *error_message = pergyra_strdup("RIR has no current semantic ResourceFlow source");
        return false;
    }
    if (semantic != NULL
        && !rir_resource_flow_inventory_current(
            rir, semantic->resource_flow_fact_count, &verified_scopes)) {
        if (error_message != NULL)
            *error_message = pergyra_strdup("RIR ResourceFlowUniverse inventory differs from semantic count");
        return false;
    }
    hir_routine_inventory_from_program(hir, &inventory);
    for (size_t i = 0; i < inventory.count; i++) {
        const HIRRoutine *routine = hir_routine_inventory_get(&inventory, i);
        const RIRScope *scope = rir_scope_for_hir_routine(rir, routine);
        size_t count;
        if (routine == NULL || scope == NULL) {
            if (error_message != NULL)
                *error_message = pergyra_strdup(
                    "RIR has no source-identity scope for HIR routine");
            return false;
        }
        if (semantic != NULL
            && (scope->resource_identity_verified
                != (hir->has_resource_flow_facts
                    && (routine->kind != HIR_TOPLEVEL_INTENT
                        || routine->resource_flow_symbol_count != 0))
                || !rir_scope_resource_projection_current(scope, routine, semantic, &covered))) {
            if (error_message != NULL)
                *error_message = pergyra_strdup("RIR ResourceFlowUniverse differs from current semantic projection");
            return false;
        }
        if (semantic != NULL && scope->resource_identity_verified) {
            if (matched_verified == verified_scopes) {
                if (error_message != NULL)
                    *error_message = pergyra_strdup("RIR ResourceFlow verified scope inventory differs");
                return false;
            }
            matched_verified++;
        }
        count = routine->has_cfg ? routine->cfg.block_count : 0;
        if (scope->flow_block_count != count
            || (count != 0
                && (scope->flow_blocks == NULL || routine->cfg.blocks == NULL))
            || (!routine->has_cfg && scope->flow_blocks != NULL)) {
            if (error_message != NULL)
                *error_message = pergyra_strdup(
                    "RIR flow block coverage differs from checked HIR CFG");
            return false;
        }
        for (size_t j = 0; j < count; j++) {
            const HIRBasicBlock *block = &routine->cfg.blocks[j];
            const RIRFlowBlock *flow = &scope->flow_blocks[j];
            if (flow->block_id != j
                || flow->is_reachable != block->is_reachable
                || flow->is_join != (block->predecessor_count > 1)) {
                if (error_message != NULL)
                    *error_message = pergyra_strdup(
                        "RIR flow block topology differs from checked HIR CFG");
                return false;
            }
        }
    }
    if (semantic != NULL && matched_verified != verified_scopes) {
        if (error_message != NULL)
            *error_message = pergyra_strdup("RIR ResourceFlow verified scope inventory differs");
        return false;
    }
    if (semantic != NULL && covered != semantic->resource_flow_fact_count) {
        if (error_message != NULL)
            *error_message = pergyra_strdup("RIR ResourceFlowUniverse has uncovered semantic rows");
        return false;
    }
    return true;
}

/* Legacy topology-only callers do not claim a semantic ResourceFlow proof. */
bool
rir_validate_hir_flow_coverage(const RIRProgram *rir, const HIRProgram *hir,
                               char **error_message)
{
    return rir_validate_hir_flow_coverage_impl(rir, hir, NULL, error_message);
}

bool
rir_validate_semantic_hir_flow_coverage(const RIRProgram *rir,
                                       const HIRProgram *hir,
                                       const SemanticResult *semantic,
                                       char **error_message)
{
    if (semantic == NULL) {
        if (error_message != NULL)
            *error_message = pergyra_strdup("RIR semantic ResourceFlow source is missing");
        return false;
    }
    if (!rir_intent_inputs_current(rir, hir, semantic)) {
        if (error_message) *error_message = pergyra_strdup("RIR intent event mismatch");
        return false;
    }
    return rir_validate_hir_flow_coverage_impl(rir, hir, semantic, error_message);
}
