#include <stdlib.h>

#include "../diag_codes.h"
#include "type_checker_flow_loops.h"
#include "type_checker_flow_effects.h"
#include "type_checker_flow_loop_summary.h"
#include "../default_aggregate_move_rule.h"
#include "../function_param_flow/function_param_publication_owner.h"
#include "../indexed_string_borrow_owner.h"
#include "type_checker_assignment.h"

static size_t
for_loop_known_iteration_cap(const ASTNode *node, bool *known)
{
    if (known != NULL)
        *known = false;
    ASTNode *range_start = ast_for_range_start(node);
    ASTNode *range_end = ast_for_range_end(node);
    if (node == NULL
        || range_start == NULL
        || range_end == NULL) {
        return 0;
    }
    if (range_start->type != AST_NUMBER
        || range_end->type != AST_NUMBER) {
        return 0;
    }

    double start = ast_number_value(range_start);
    double end = ast_number_value(range_end);
    if (known != NULL)
        *known = true;
    if (end <= start)
        return 0;
    if ((end - start) <= 1.0)
        return 1;
    return 2;
}

static void
destroy_loop_flow_state(LoopFlowState *loop_flow)
{
    if (loop_flow == NULL)
        return;
    destroy_resource_snapshot(&loop_flow->break_states);
    destroy_resource_snapshot(&loop_flow->continue_states);
    loop_flow->has_break_states = false;
    loop_flow->has_continue_states = false;
    free(loop_flow->call_release_continues);
    loop_flow->call_release_continues = NULL;
    loop_flow->call_release_continue_count = 0;
    loop_flow->call_release_continue_capacity = 0;
}

/* A zero-trip loop still has typed source. Preserve diagnostics while none of
 * its resource transitions, exits or effects reach the enclosing flow. */
static void
type_check_unreachable_loop_body(ASTNode *body, SemanticContext *ctx)
{
    ResourceConsumeSnapshot before = snapshot_resource_states(ctx);
    uint32_t effects = ctx->current_function_effects;
    if (!before.valid || !resource_snapshot_capture_deferred_strings(&before, ctx)) {
        semantic_error(ctx, body, "Unreachable loop resource snapshot failed");
        destroy_resource_snapshot(&before);
        return;
    }
    LoopFlowState loop_flow = {0};
    loop_flow.loop_scope = ctx->scope;
    ctx->future_lifecycle_unreachable_depth++;
    scope_enter(&ctx->scope, SCOPE_BLOCK);
    (void)type_check_block_flow(body, ctx, &loop_flow);
    scope_exit(&ctx->scope);
    ctx->future_lifecycle_unreachable_depth--;
    restore_resource_states_for_context(&before, ctx);
    ctx->current_function_effects = effects;
    destroy_loop_flow_state(&loop_flow);
    destroy_resource_snapshot(&before);
}

FlowFlags
type_check_for_loop_flow(ASTNode *node, SemanticContext *ctx)
{
    size_t diagnostic_base = ctx->diagnostic_count;
    uint32_t effect_base = ctx->current_function_effects;
    uint32_t merged_effect_delta = EFFECT_NONE;
    uint32_t previous_iter_delta = EFFECT_NONE;
    bool have_previous_iter_delta = false;
    ASTNode *iterable = ast_for_iterable(node);
    ASTNode *range_start = ast_for_range_start(node);
    ASTNode *range_end = ast_for_range_end(node);
    ASTNode *body = ast_for_body(node);
    size_t header_diagnostic_base = ctx->diagnostic_count;
    Type *iterable_type_fact = TYPE_INT;
    bool iteration_fact_valid = true;
    bool has_iteration_owner =
        semantic_current_routine_syntax_id(ctx) != 0;
    scope_enter(&ctx->scope, SCOPE_BLOCK);
    if (ctx->loop_depth < SEMANTIC_MAX_LOOP_DEPTH)
        ctx->loop_labels[ctx->loop_depth] = ast_for_label(node);
    ctx->loop_depth++;

    Type *var_type = TYPE_INT;
    if (iterable != NULL) {
        Type *coll_type = flow_normalize_type(
            type_check_expression(iterable, ctx));
        iterable_type_fact = coll_type;
        if (type_is_constructed_named(coll_type, "Array")
            || type_is_constructed_named(coll_type, "Slice")
            || type_is_constructed_named(coll_type, "List")) {
            var_type = flow_normalize_type(type_get_constructed_arg(coll_type, 0));
        } else if (coll_type != TYPE_UNKNOWN) {
            semantic_error_with_hints(ctx, PGY_CODE_SEM_TYPE_MISMATCH,
                PGY_CAUSE_FOR_IN_NON_ITERABLE, PGY_FIX_USE_ARRAY_SLICE_OR_LIST,
                iterable,
                "for-in requires Array<T>, Slice<T>, or List<T>, got '%s'",
                type_name_or_unknown(coll_type));
            iteration_fact_valid = false;
        } else {
            iteration_fact_valid = false;
        }
    }

    semantic_local_name_rule_check(ctx, node, ast_for_variable(node));
    Symbol *loop_var = symbol_create_variable(
        ast_for_variable(node), var_type, node->line, node->column);
    symbol_mark_declaration(loop_var, ast_node_stable_id(node), false);
    if (iterable != NULL) {
        semantic_mark_storage_alias_binding(loop_var, iterable, ctx);
        semantic_indexed_string_borrow_bind_iteration(loop_var, iterable, ctx);
    }
    scope_declare(ctx->scope, loop_var);

    if (range_start != NULL) {
        Type *t = flow_normalize_type(
            type_check_expression(range_start, ctx));
        require_assignable(t, TYPE_INT, range_start, ctx);
    }
    if (range_end != NULL) {
        Type *t = flow_normalize_type(
            type_check_expression(range_end, ctx));
        require_assignable(t, TYPE_INT, range_end, ctx);
    }

    if (iteration_fact_valid && has_iteration_owner
        && ctx->diagnostic_count == header_diagnostic_base
        && !semantic_iteration_type_fact_record(
                ctx, node, var_type, iterable_type_fact,
                iterable != NULL && iterable->type != AST_IDENTIFIER)) {
        semantic_error(ctx, node,
            "Iteration type fact allocation or identity binding failed");
    }

    if (iterable != NULL && semantic_param_publication_pending(ctx) && !ctx->has_error &&
        semantic_default_aggregate_value(ctx, var_type) &&
        !semantic_param_publication_record_value(ctx, node, var_type, false))
        semantic_error(ctx, node, "Loop variable publication failed");

    ResourceConsumeSnapshot base = snapshot_resource_states(ctx);
    bool known_iterations = false;
    size_t known_cap = for_loop_known_iteration_cap(node, &known_iterations);
    if (known_iterations && known_cap == 0 && body != NULL &&
        semantic_param_publication_pending(ctx) &&
        !semantic_param_publication_record_execution(ctx, body, false))
        semantic_error(ctx, node, "Unreachable for-loop body publication failed");
    bool merged_initialized = !known_iterations || known_cap == 0;
    ResourceConsumeSnapshot merged = merged_initialized
        ? copy_resource_snapshot(&base)
        : (ResourceConsumeSnapshot){0};
    ResourceConsumeSnapshot entry = copy_resource_snapshot(&base);
    bool has_break_exit = false;
    bool body_terminates = false;
    FlowFlags terminating = FLOW_NONE;
    bool dynamic_defer_rejected = false;
    /* A pass that retires an outer String loan earns one more pass, at most
     * once per visible loan; a loop known to run at most once has no next
     * iteration to read it. */
    size_t loan_passes = 0;
    (void)semantic_indexed_string_borrow_retired_loans(ctx->scope->parent,
                                                       &loan_passes);
    if (known_iterations && known_cap <= 1)
        loan_passes = 0;
    size_t max_iterations = known_iterations && known_cap == 0
        ? 0
        : (known_iterations && known_cap == 1 ? 1
            : (base.count + base.slice_permission_count + 1));
    if (!known_iterations && max_iterations == 0)
        max_iterations = 1;

    if (!base.valid
        || (merged_initialized && !merged.valid)
        || !entry.valid) {
        semantic_error(ctx, node,
            "Resource snapshot allocation failed before for-loop analysis");
        ctx->loop_depth--;
        if (ctx->loop_depth >= 0 && ctx->loop_depth < SEMANTIC_MAX_LOOP_DEPTH)
            ctx->loop_labels[ctx->loop_depth] = NULL;
        scope_exit(&ctx->scope);
        ctx->current_function_effects = effect_base;
        destroy_resource_snapshot(&base);
        destroy_resource_snapshot(&merged);
        destroy_resource_snapshot(&entry);
        return FLOW_FALLTHROUGH;
    }

    if (known_iterations && known_cap == 0)
        type_check_unreachable_loop_body(body, ctx);
    FlowFlags cached_flags = FLOW_NONE;
    if (loop_flow_summary_try_apply(ctx, node, &base, effect_base,
                                    &cached_flags)) {
        ctx->loop_depth--;
        if (ctx->loop_depth >= 0 && ctx->loop_depth < SEMANTIC_MAX_LOOP_DEPTH)
            ctx->loop_labels[ctx->loop_depth] = NULL;
        scope_exit(&ctx->scope);
        destroy_resource_snapshot(&base);
        destroy_resource_snapshot(&merged);
        destroy_resource_snapshot(&entry);
        return cached_flags;
    }

    /* String loans read in the body meet calls later in it next time. */
    size_t call_release_reads = semantic_indexed_string_borrow_call_release_loop_begin(ctx);
    for (size_t iter = 0; iter < max_iterations; iter++) {
        LoopFlowState loop_flow = {0};
        ResourceConsumeSnapshot backedge = {0};
        bool has_backedge = false;
        size_t map_view_invalidations = ctx->map_payload_view_invalidation_count;
        size_t owned_string_releases = ctx->owned_string_release_count;
        /* Loans declared outside the loop; the binding is rebound below. */
        size_t retired_loans =
            semantic_indexed_string_borrow_retired_loans(ctx->scope->parent, NULL);
        FlowFlags body_flags = FLOW_NONE;
        uint32_t iter_effect_delta = EFFECT_NONE;

        loop_flow.loop_scope = ctx->scope;
        restore_resource_states(&entry);
        ctx->current_function_effects = effect_base;
        /* Each iteration binds the next element afresh. */
        if (iterable != NULL)
            semantic_indexed_string_borrow_bind_iteration(loop_var, iterable, ctx);
        scope_enter(&ctx->scope, SCOPE_BLOCK);
        loop_flow_summary_note_body_check(ctx, node, "for");
        body_flags = type_check_block_flow(body, ctx, &loop_flow);
        terminating |= body_flags & (FLOW_RETURN | FLOW_TXN_FAIL);
        semantic_future_require_scope_retired(
            ctx->scope, body != NULL ? body : node,
            ctx, "for body exit");
        scope_exit(&ctx->scope);
        /* A loop known to run at most once has no next iteration. */
        if (!known_iterations || known_cap > 1)
            semantic_indexed_string_borrow_call_release_back_edge(ctx, ctx->scope->parent,
                call_release_reads, loop_flow.call_release_continues,
                loop_flow.call_release_continue_count);
        if (!dynamic_defer_rejected
            && (body_flags & FLOW_HAS_DEFER) != 0
            && (!known_iterations || known_cap > 1)) {
            flow_reject_dynamic_defer_control(ctx, node, "for");
            dynamic_defer_rejected = true;
        }
        iter_effect_delta =
            effect_delta_from_baseline(effect_base, ctx->current_function_effects);
        flow_merge_effect_delta(ctx, node,
            &merged_effect_delta, &previous_iter_delta,
            &have_previous_iter_delta,
            iter_effect_delta);
        if (body_flags & FLOW_FALLTHROUGH) {
            ResourceConsumeSnapshot body_snap = snapshot_resource_states(ctx);
            if (!body_snap.valid) {
                semantic_error(ctx, body != NULL ? body : node,
                    "Resource snapshot allocation failed while checking for-loop body");
                destroy_resource_snapshot(&body_snap);
                destroy_loop_flow_state(&loop_flow);
                break;
            }
            merge_resource_snapshots_or(&merged, &merged_initialized,
                                        &body_snap);
            merge_resource_snapshots_or(&backedge, &has_backedge, &body_snap);
            destroy_resource_snapshot(&body_snap);
        }

        if (loop_flow.has_continue_states) {
            merge_resource_snapshots_or(&backedge, &has_backedge,
                                        &loop_flow.continue_states);
            merge_resource_snapshots_or(&merged, &merged_initialized,
                                        &loop_flow.continue_states);
        }
        if (loop_flow.has_break_states)
            merge_resource_snapshots_or(&merged, &merged_initialized,
                                        &loop_flow.break_states);
        if (loop_flow.has_break_states)
            has_break_exit = true;
        if (!has_backedge && !loop_flow.has_break_states)
            body_terminates = true;

        destroy_loop_flow_state(&loop_flow);

        if ((has_backedge && !backedge.valid)
            || (merged_initialized && !merged.valid)) {
            semantic_error(ctx, node,
                "Resource snapshot merge failed while checking for-loop flow");
            destroy_resource_snapshot(&backedge);
            break;
        }

        if (!has_backedge) {
            destroy_resource_snapshot(&backedge);
            break;
        }

        bool loans_retired = semantic_indexed_string_borrow_retired_loans(
            ctx->scope->parent, NULL) != retired_loans;
        if (resource_snapshot_availability_equal(&entry, &backedge)
            && ctx->map_payload_view_invalidation_count == map_view_invalidations
            && ctx->owned_string_release_count == owned_string_releases
            && !loans_retired) {
            destroy_resource_snapshot(&entry);
            entry = backedge;
            break;
        }
        if (loans_retired && iter + 1 == max_iterations && loan_passes > 0) {
            loan_passes--;
            max_iterations++;
        }

        destroy_resource_snapshot(&entry);
        entry = backedge;
    }

    FlowFlags result_flags = FLOW_FALLTHROUGH;
    if (known_iterations && known_cap > 0 && !has_break_exit && body_terminates)
        result_flags = FLOW_NONE;
    result_flags |= terminating;
    if (!merged_initialized) {
        destroy_resource_snapshot(&merged);
        merged = copy_resource_snapshot(&base);
    }
    if (ctx->diagnostic_count == diagnostic_base) {
        loop_flow_summary_record(ctx, node, &base, &merged,
                                 effect_base, merged_effect_delta,
                                 result_flags);
    }

    ctx->loop_depth--;
    if (ctx->loop_depth >= 0 && ctx->loop_depth < SEMANTIC_MAX_LOOP_DEPTH)
        ctx->loop_labels[ctx->loop_depth] = NULL;
    restore_resource_states(&merged);
    scope_exit(&ctx->scope);
    ctx->current_function_effects =
        type_effect_mask_join(effect_base, merged_effect_delta);

    destroy_resource_snapshot(&base);
    destroy_resource_snapshot(&merged);
    destroy_resource_snapshot(&entry);
    return result_flags;
}

bool
type_check_for_loop(ASTNode *node, SemanticContext *ctx)
{
    (void)type_check_for_loop_flow(node, ctx);
    return !ctx->has_error;
}

FlowFlags
type_check_while_loop_flow(ASTNode *node, SemanticContext *ctx)
{
    size_t diagnostic_base = ctx->diagnostic_count;
    uint32_t effect_base = ctx->current_function_effects;
    uint32_t merged_effect_delta = EFFECT_NONE;
    uint32_t previous_iter_delta = EFFECT_NONE;
    bool have_previous_iter_delta = false;
    bool condition_static_value = false;
    bool condition_is_static_bool =
        flow_static_bool_value(ast_while_condition(node),
                               &condition_static_value);
    bool condition_static_true =
        condition_is_static_bool && condition_static_value;
    bool condition_static_false =
        condition_is_static_bool && !condition_static_value;
    bool has_break_exit = false;
    FlowFlags terminating = FLOW_NONE;
    scope_enter(&ctx->scope, SCOPE_BLOCK);
    if (ctx->loop_depth < SEMANTIC_MAX_LOOP_DEPTH)
        ctx->loop_labels[ctx->loop_depth] = ast_while_label(node);
    ctx->loop_depth++;

    if (condition_static_false) {
        if (ast_while_body(node) != NULL && semantic_param_publication_pending(ctx) &&
            !semantic_param_publication_record_execution(ctx, ast_while_body(node), false))
            semantic_error(ctx, node, "Unreachable loop body publication failed");
        size_t cond_diagnostic_base = ctx->diagnostic_count;
        Type *cond = flow_normalize_type(
            type_check_expression(ast_while_condition(node), ctx));
        if (!type_equals(cond, TYPE_BOOL) &&
            ctx->diagnostic_count == cond_diagnostic_base) {
            semantic_error_with_hints(ctx,
                PGY_CODE_SEM_TYPE_MISMATCH,
                PGY_CAUSE_CONDITION_NON_BOOL,
                PGY_FIX_CONVERT_CONDITION_TO_BOOL,
                node,
                "While condition must be Bool, got '%s'",
                type_name_or_unknown(cond));
        }
        type_check_unreachable_loop_body(ast_while_body(node), ctx);
        ctx->loop_depth--;
        if (ctx->loop_depth >= 0 && ctx->loop_depth < SEMANTIC_MAX_LOOP_DEPTH)
            ctx->loop_labels[ctx->loop_depth] = NULL;
        scope_exit(&ctx->scope);
        ctx->current_function_effects = effect_base;
        return FLOW_FALLTHROUGH;
    }

    ResourceConsumeSnapshot base = snapshot_resource_states(ctx);
    bool merged_initialized = !condition_static_true;
    ResourceConsumeSnapshot merged = merged_initialized
        ? copy_resource_snapshot(&base)
        : (ResourceConsumeSnapshot){0};
    ResourceConsumeSnapshot entry = copy_resource_snapshot(&base);
    bool dynamic_defer_rejected = false;
    /* A pass that retires an outer String loan earns one more pass, at most
     * once per visible loan. */
    size_t loan_passes = 0;
    (void)semantic_indexed_string_borrow_retired_loans(ctx->scope->parent,
                                                       &loan_passes);
    size_t max_iterations = base.count + base.slice_permission_count + 1;
    if (max_iterations == 0)
        max_iterations = 1;

    if (!base.valid
        || (merged_initialized && !merged.valid)
        || !entry.valid) {
        semantic_error(ctx, node,
            "Resource snapshot allocation failed before while-loop analysis");
        ctx->loop_depth--;
        if (ctx->loop_depth >= 0 && ctx->loop_depth < SEMANTIC_MAX_LOOP_DEPTH)
            ctx->loop_labels[ctx->loop_depth] = NULL;
        scope_exit(&ctx->scope);
        ctx->current_function_effects = effect_base;
        destroy_resource_snapshot(&base);
        destroy_resource_snapshot(&merged);
        destroy_resource_snapshot(&entry);
        return FLOW_FALLTHROUGH;
    }

    FlowFlags cached_flags = FLOW_NONE;
    if (loop_flow_summary_try_apply(ctx, node, &base, effect_base,
                                    &cached_flags)) {
        ctx->loop_depth--;
        if (ctx->loop_depth >= 0 && ctx->loop_depth < SEMANTIC_MAX_LOOP_DEPTH)
            ctx->loop_labels[ctx->loop_depth] = NULL;
        scope_exit(&ctx->scope);
        destroy_resource_snapshot(&base);
        destroy_resource_snapshot(&merged);
        destroy_resource_snapshot(&entry);
        return cached_flags;
    }

    /* String loans read in the body meet calls later in it next time. */
    size_t call_release_reads = semantic_indexed_string_borrow_call_release_loop_begin(ctx);
    for (size_t iter = 0; iter < max_iterations; iter++) {
        LoopFlowState loop_flow = {0};
        ResourceConsumeSnapshot backedge = {0};
        bool has_backedge = false;
        size_t map_view_invalidations = ctx->map_payload_view_invalidation_count;
        size_t owned_string_releases = ctx->owned_string_release_count;
        size_t retired_loans =
            semantic_indexed_string_borrow_retired_loans(ctx->scope->parent, NULL);
        FlowFlags body_flags = FLOW_NONE;
        uint32_t iter_effect_delta = EFFECT_NONE;

        loop_flow.loop_scope = ctx->scope;
        restore_resource_states(&entry);
        ctx->current_function_effects = effect_base;
        size_t cond_diagnostic_base = ctx->diagnostic_count;
        Type *cond = flow_normalize_type(
            type_check_expression(ast_while_condition(node), ctx));
        if (!type_equals(cond, TYPE_BOOL) &&
            ctx->diagnostic_count == cond_diagnostic_base) {
            semantic_error_with_hints(ctx,
                PGY_CODE_SEM_TYPE_MISMATCH,
                PGY_CAUSE_CONDITION_NON_BOOL,
                PGY_FIX_CONVERT_CONDITION_TO_BOOL,
                node,
                "While condition must be Bool, got '%s'",
                type_name_or_unknown(cond));
        }

        scope_enter(&ctx->scope, SCOPE_BLOCK);
        loop_flow_summary_note_body_check(ctx, node, "while");
        body_flags = type_check_block_flow(ast_while_body(node), ctx, &loop_flow);
        terminating |= body_flags & (FLOW_RETURN | FLOW_TXN_FAIL);
        semantic_future_require_scope_retired(
            ctx->scope,
            ast_while_body(node) != NULL ? ast_while_body(node) : node,
            ctx, "while body exit");
        scope_exit(&ctx->scope);
        semantic_indexed_string_borrow_call_release_back_edge(ctx, ctx->scope->parent,
            call_release_reads, loop_flow.call_release_continues,
            loop_flow.call_release_continue_count);
        if (!dynamic_defer_rejected
            && (body_flags & FLOW_HAS_DEFER) != 0
            && !flow_condition_is_static_bool(ast_while_condition(node))) {
            flow_reject_dynamic_defer_control(ctx, node, "while");
            dynamic_defer_rejected = true;
        }
        iter_effect_delta =
            effect_delta_from_baseline(effect_base, ctx->current_function_effects);
        flow_merge_effect_delta(ctx, node,
            &merged_effect_delta, &previous_iter_delta,
            &have_previous_iter_delta,
            iter_effect_delta);
        if (body_flags & FLOW_FALLTHROUGH) {
            ResourceConsumeSnapshot body_snap = snapshot_resource_states(ctx);
            if (!body_snap.valid) {
                semantic_error(ctx, ast_while_body(node) != NULL
                    ? ast_while_body(node)
                    : node,
                    "Resource snapshot allocation failed while checking while-loop body");
                destroy_resource_snapshot(&body_snap);
                destroy_loop_flow_state(&loop_flow);
                break;
            }
            if (!condition_static_true) {
                merge_resource_snapshots_or(&merged, &merged_initialized,
                                            &body_snap);
            }
            merge_resource_snapshots_or(&backedge, &has_backedge, &body_snap);
            destroy_resource_snapshot(&body_snap);
        }

        if (loop_flow.has_continue_states) {
            merge_resource_snapshots_or(&backedge, &has_backedge,
                                        &loop_flow.continue_states);
            if (!condition_static_true)
                merge_resource_snapshots_or(&merged, &merged_initialized,
                                            &loop_flow.continue_states);
        }
        if (loop_flow.has_break_states)
            merge_resource_snapshots_or(&merged, &merged_initialized,
                                        &loop_flow.break_states);
        if (loop_flow.has_break_states)
            has_break_exit = true;

        destroy_loop_flow_state(&loop_flow);

        if ((has_backedge && !backedge.valid)
            || (merged_initialized && !merged.valid)) {
            semantic_error(ctx, node,
                "Resource snapshot merge failed while checking while-loop flow");
            destroy_resource_snapshot(&backedge);
            break;
        }

        if (!has_backedge) {
            destroy_resource_snapshot(&backedge);
            break;
        }

        bool loans_retired = semantic_indexed_string_borrow_retired_loans(
            ctx->scope->parent, NULL) != retired_loans;
        if (resource_snapshot_availability_equal(&entry, &backedge)
            && ctx->map_payload_view_invalidation_count == map_view_invalidations
            && ctx->owned_string_release_count == owned_string_releases
            && !loans_retired) {
            destroy_resource_snapshot(&entry);
            entry = backedge;
            break;
        }
        if (loans_retired && iter + 1 == max_iterations && loan_passes > 0) {
            loan_passes--;
            max_iterations++;
        }

        destroy_resource_snapshot(&entry);
        entry = backedge;
    }

    FlowFlags result_flags = FLOW_FALLTHROUGH;
    if (condition_static_true && !has_break_exit)
        result_flags = FLOW_NONE;
    result_flags |= terminating;
    if (!merged_initialized) {
        destroy_resource_snapshot(&merged);
        merged = copy_resource_snapshot(&base);
    }
    if (ctx->diagnostic_count == diagnostic_base) {
        loop_flow_summary_record(ctx, node, &base, &merged,
                                 effect_base, merged_effect_delta,
                                 result_flags);
    }

    ctx->loop_depth--;
    if (ctx->loop_depth >= 0 && ctx->loop_depth < SEMANTIC_MAX_LOOP_DEPTH)
        ctx->loop_labels[ctx->loop_depth] = NULL;
    restore_resource_states(&merged);
    scope_exit(&ctx->scope);
    ctx->current_function_effects =
        type_effect_mask_join(effect_base, merged_effect_delta);
    destroy_resource_snapshot(&base);
    destroy_resource_snapshot(&merged);
    destroy_resource_snapshot(&entry);
    return result_flags;
}

bool
type_check_while_loop(ASTNode *node, SemanticContext *ctx)
{
    (void)type_check_while_loop_flow(node, ctx);
    return !ctx->has_error;
}
