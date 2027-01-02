#include "default_aggregate_move_owner_shared.h"

static bool walk_node(MoveWalk *walk, MoveState *state, ASTNode *node, bool *terminated);

static void reinitialize(MoveWalk *walk, MoveState *state, ASTNode *target)
{
    char fields[512];
    uint32_t binding = 0;
    if (!move_walk_access_path(target, &binding, fields, sizeof(fields))) return;
    for (size_t i = 0; i < state->count;) {
        MovedPath *moved = &state->rows[i];
        /* Writing a part of a moved value writes into freed storage. */
        if (moved->carrier == 0 && moved->binding == binding && move_walk_path_contains(moved->fields, fields) &&
            strcmp(moved->fields, fields) != 0) {
            if (refuse_use(walk, target, moved)) {
                state_remove_at(state, i);
                continue;
            }
            return;
        }
        i++;
    }
    if (fields[0] == '\0') {
        move_walk_copy_rebound(walk, state, binding);
        return;
    }
    move_walk_copy_join_past(walk, state, binding, fields);
    size_t kept = 0;
    for (size_t i = 0; i < state->count; i++) {
        MovedPath *moved = &state->rows[i];
        if (moved->binding == binding && move_walk_path_contains(fields, moved->fields)) {
            if (!state->arena_paths) {
                free(moved->fields);
                free(moved->carrier_fields);
            }
            continue;
        }
        state->rows[kept++] = *moved;
    }
    state->count = kept;
}

/* Uses inside a nested expression, then the index expressions of a path. */
static bool walk_expression(MoveWalk *walk, MoveState *state, ASTNode *node)
{
    if (node == NULL || walk->failed) return !walk->failed;
    char fields[512];
    uint32_t binding = 0;
    if (move_walk_access_path(node, &binding, fields, sizeof(fields))) {
        check_use(walk, state, node);
        for (ASTNode *at = node; at != NULL && at->type != AST_IDENTIFIER;
             at = at->type == AST_MEMBER_ACCESS ? ast_member_object(at) : ast_array_access_array(at))
            if (at->type == AST_ARRAY_ACCESS && !walk_expression(walk, state, ast_array_access_index(at))) return false;
        return !walk->failed;
    }
    bool terminated = false;
    return walk_node(walk, state, node, &terminated);
}

static bool walk_children(MoveWalk *walk, MoveState *state, ASTNode *node, bool *terminated)
{
    bool supported = false;
    size_t count = function_param_flow_claim_child_count(node, &supported);
    if (!supported || count == SIZE_MAX) {
        /* A construct whose children this owner cannot enumerate may use a
         * moved value; refuse while any move is live rather than skip it. */
        for (size_t i = 0; i < state->count;)
            if (state->rows[i].carrier == 0
                && refuse_use(walk, node, &state->rows[i]))
                state_remove_at(state, i);
            else
                i++;
        return !walk->failed;
    }
    for (size_t c = 0; c < count && !*terminated; c++) {
        ASTNode *child = function_param_flow_claim_child(node, c);
        if (child != NULL && !walk_node(walk, state, child, terminated)) return false;
    }
    return !walk->failed;
}

/* A nested body that may run later or elsewhere sees the current moves; its
 * own moves do not flow back. Its exits are not the routine's. */
static bool walk_detached(MoveWalk *walk, const MoveState *state, ASTNode *node)
{
    MoveState copy;
    if (!state_copy(walk, &copy, state)) return false;
    MoveDeferred *deferred = walk->deferred, *loop_deferred = walk->loop_deferred;
    walk->deferred = walk->loop_deferred = NULL;
    bool terminated = false;
    bool ok = walk_children(walk, &copy, node, &terminated);
    walk->deferred = deferred;
    walk->loop_deferred = loop_deferred;
    state_free(&copy);
    return ok;
}

/* A deferred body runs where control leaves its block, the last one
 * registered first, and reads what the block left behind. */
static bool walk_deferred(MoveWalk *walk, MoveState *state, MoveDeferred *until)
{
    MoveDeferred *innermost = walk->deferred;
    bool ok = true;
    for (MoveDeferred *at = innermost; ok && at != until; at = at->outer) {
        bool terminated = false;
        walk->deferred = at->outer;
        ok = walk_node(walk, state, at->body, &terminated);
    }
    walk->deferred = innermost;
    return ok;
}

static bool walk_branches(MoveWalk *walk, MoveState *state, ASTNode **arms, size_t count,
    bool fallthrough, bool *terminated)
{
    MoveState merged = {0};
    bool any_live = false;
    if (fallthrough) { if (!state_copy(walk, &merged, state)) return false; any_live = true; }
    for (size_t a = 0; a < count; a++) {
        MoveState arm;
        if (!state_copy(walk, &arm, state)) { state_free(&merged); return false; }
        bool arm_terminated = false;
        if (arms[a] != NULL && !walk_node(walk, &arm, arms[a], &arm_terminated)) {
            state_free(&arm); state_free(&merged); return false;
        }
        if (!arm_terminated) { any_live = true; if (!state_union(walk, &merged, &arm)) { state_free(&arm); state_free(&merged); return false; } }
        state_free(&arm);
    }
    state_free(state);
    *state = merged;
    *terminated = !any_live;
    return !walk->failed;
}

/* A loop variable and a name a match case binds are values of their own
 * (2026-12-29_open_loop_variable_value_or_name), as `let u = rows[i]` is:
 * each binding shares the storage of the part it was taken from, and a copy
 * landing copies the part there. */
static void bind_part(MoveWalk *walk, MoveState *state, ASTNode *whole, ASTNode *part)
{
    SemanticPublishedValue value = semantic_param_publication_value(walk->ctx, part);
    uint32_t binding = ast_node_stable_id(part);
    move_walk_copy_rebound(walk, state, binding);
    if (value.ok && !value.meta && semantic_default_aggregate_value(walk->ctx, value.type))
        move_walk_copy_record_at(walk, state, whole, part, binding);
}

static bool walk_loop(MoveWalk *walk, MoveState *state, ASTNode *loop, ASTNode *condition, ASTNode *body)
{
    MoveState entry;
    if (!state_copy(walk, &entry, state)) return false;
    MoveState exits = {0};
    MoveState *prior = walk->loop_exits;
    MoveDeferred *prior_deferred = walk->loop_deferred;
    walk->loop_exits = &exits;
    walk->loop_deferred = walk->deferred;
    bool ok = true;
    for (int pass = 0; pass < 2 && ok; pass++) {
        if (pass > 0) move_walk_keys_end_with_pass(state, &entry);
        ok = walk_expression(walk, state, condition);
        bool terminated = false;
        if (ok && loop != NULL) bind_part(walk, state, ast_for_iterable(loop), loop);
        if (ok && body != NULL) ok = walk_node(walk, state, body, &terminated);
        /* A continue reaches the next pass and a break the loop exit, with
         * the moves made on its path. */
        if (ok) ok = state_union(walk, state, &exits);
    }
    walk->loop_exits = prior;
    walk->loop_deferred = prior_deferred;
    if (ok) ok = state_union(walk, state, &entry);
    state_free(&exits);
    state_free(&entry);
    return ok;
}

static bool walk_node(MoveWalk *walk, MoveState *state, ASTNode *node, bool *terminated)
{
    if (node == NULL || walk->failed) return !walk->failed;
    switch (node->type) {
    case AST_BLOCK: {
        MoveDeferred *outer = walk->deferred;
        bool ok = true;
        for (size_t s = 0; ok && s < ast_block_statement_count(node) && !*terminated; s++)
            ok = walk_node(walk, state, ast_block_statement(node, s), terminated);
        if (ok && !*terminated) ok = walk_deferred(walk, state, outer);
        walk->deferred = outer;
        return ok;
    }
    case AST_DEFER_STMT: {
        MoveDeferred *registered = pgy_arena_calloc(&walk->path_arena, sizeof(*registered));
        if (registered == NULL) { walk->failed = true; return false; }
        *registered = (MoveDeferred){ast_defer_body(node), walk->deferred};
        walk->deferred = registered;
        return true;
    }
    case AST_IDENTIFIER: case AST_MEMBER_ACCESS: case AST_ARRAY_ACCESS: {
        char fields[512];
        uint32_t binding = 0;
        if (move_walk_access_path(node, &binding, fields, sizeof(fields))) return walk_expression(walk, state, node);
        /* Not a binding path (a callable name, a call result's field): only
         * its operand expressions can use a moved value. */
        if (node->type == AST_MEMBER_ACCESS) return walk_expression(walk, state, ast_member_object(node));
        if (node->type == AST_ARRAY_ACCESS)
            return walk_expression(walk, state, ast_array_access_array(node)) &&
                walk_expression(walk, state, ast_array_access_index(node));
        return true;
    }
    case AST_CALL: {
        ASTNode *callee = ast_call_callee(node);
        if (!move_walk_note_copied_argument(walk, node)) return false;
        if (callee != NULL && callee->type == AST_MEMBER_ACCESS && !walk_expression(walk, state, ast_member_object(callee)))
            return false;
        walk->part_depth++;
        for (size_t p = 0; p < ast_call_arg_count(node); p++) {
            size_t moves_before = state->count;
            const ASTNode *outer_store = walk->put_back_store;
            walk->argument_call = node;
            walk->argument_ordinal = p;
            walk->put_back_store = p == 0 && !walk->landing_only ? node : NULL;
            bool walked = walk_expression(walk, state, ast_call_argument(node, p));
            walk->put_back_store = outer_store;
            walk->argument_call = NULL;
            if (!walked) return false;
            if (!walk->landing_only && p > 0
                && !move_walk_reject_argument_moved_by_later(walk, state, node, p, moves_before))
                return false;
            move_walk_part_read(walk, state, node, p);
        }
        move_walk_parts_read_end(walk, state);
        walk->part_depth--;
        if (!walk->landing_only) {
            move_walk_check_assignment_loan_call(walk, state, node);
            if (walk->failed
                || !move_walk_reject_overlapping_moving_arguments(
                    walk, node))
                return false;
            move_walk_copy_parts_distinct(walk, state, node);
            if (walk->failed) return false;
        }
        move_walk_apply_call_moves(walk, state, node);
        walk->changing_call = NULL;
        move_walk_call_changes_keys(walk, state, node);
        move_walk_apply_constructor_moves(walk, state, node);
        /* An Array push, set, sort or reverse, an owned String push, a slot
         * write and a HashMap, Set, List or Queue set, removal or push change
         * their receiver in place; a push or set copies its value into it. */
        size_t stored = 0;
        uint32_t kind = 0, holder = 0;
        char fields[512];
        ASTNode *receiver = ast_call_arg_count(node) > 0 ? ast_call_argument(node, 0) : NULL;
        bool slots = receiver != NULL &&
            semantic_param_publication_checked_collection_change(walk->ctx, node, &stored);
        bool store = slots || (receiver != NULL &&
            semantic_param_publication_checked_array_store(walk->ctx, node, &stored));
        if (!walk->landing_only) {
            bool stores = store && stored != 0
                && move_walk_access_path(receiver, &holder, fields, sizeof(fields));
            if (stores)
                move_walk_copy_element(walk, state, node,
                    ast_call_argument(node, stored), holder, fields);
            if (slots) move_walk_copy_slots_changed(walk, state, receiver);
            else if (store || (receiver != NULL
                    && (semantic_param_publication_checked_slot_write(
                            walk->ctx, node)
                        || semantic_param_publication_checked_array_permutation(
                            walk->ctx, node)
                        || (ast_call_semantic_callee_builtin_kind(node, &kind)
                            && kind == (uint32_t)
                                BUILTIN_ARRAY_PUSH_OWNED_STRING))))
                move_walk_copy_changed(walk, state, receiver, false);
            if (stores) move_walk_copy_hold(walk, state, holder, fields);
        }
        /* A call that never returns ends this path, as a return does: what
         * it moved is never used after it. */
        SemanticPublishedValue result = semantic_param_publication_value(walk->ctx, node);
        if (result.ok && type_equals(result.type, TYPE_NEVER)) *terminated = true;
        return !walk->failed;
    }
    case AST_ASSIGNMENT: {
        bool element = false;
        MoveAssignmentBackingLoan loan = {.assignment = node};
        bool loan_started = false;
        ASTNode *target = ast_assignment_target(node);
        /* Evaluate a place exactly as the backends do: receiver first, then
         * each index from inner to outer, then the RHS. The first indexed
         * receiver lends its backing until the final store. */
        ASTNode *stack[128];
        size_t depth = 0;
        for (ASTNode *at = target; at != NULL &&
             (at->type == AST_MEMBER_ACCESS || at->type == AST_ARRAY_ACCESS);) {
            if (depth == sizeof(stack) / sizeof(stack[0])) {
                if (!walk->landing_only && !walk->planning_only)
                    semantic_error(walk->ctx, at,
                        "Indexed assignment target is too deeply nested");
                break;
            }
            stack[depth++] = at;
            at = at->type == AST_MEMBER_ACCESS ? ast_member_object(at) : ast_array_access_array(at);
            if (at != NULL && at->type != AST_MEMBER_ACCESS && at->type != AST_ARRAY_ACCESS &&
                at->type != AST_IDENTIFIER && !walk_expression(walk, state, at)) return false;
        }
        for (size_t i = depth; i > 0; i--) {
            ASTNode *part = stack[i - 1];
            if (part->type != AST_ARRAY_ACCESS) continue;
            ASTNode *receiver = ast_array_access_array(part);
            const ASTNode *outer_store = walk->put_back_store;
            walk->put_back_store = walk->landing_only ? NULL : node;
            check_use(walk, state, receiver);
            walk->put_back_store = outer_store;
            if (!loan_started) {
                if (move_walk_access_path(receiver, &loan.binding, loan.fields, sizeof(loan.fields))) {
                    loan.receiver = receiver;
                    loan.previous = walk->assignment_loan;
                    walk->assignment_loan = &loan;
                    loan_started = true;
                } else if (!walk->landing_only && !walk->planning_only
                    && move_walk_reported_once(walk, part)) {
                    semantic_error_with_hints(walk->ctx, PGY_CODE_SEM_BORROW_ESCAPE,
                        PGY_CAUSE_BORROW_ESCAPE, PGY_FIX_BIND_TO_NAMED_VARIABLE_BEFORE_MOVE, part,
                        "Indexed assignment requires a stable named backing path.\n"
                        "Reason:\n"
                        "- the target address must remain valid through index and value evaluation\n"
                        "- this receiver has no current ownership path the final move owner can track\n"
                        "Fix:\n"
                        "- bind the collection to a named owner before assigning through its element");
                }
            }
            element = true;
            if (!walk_expression(walk, state, ast_array_access_index(part))) {
                if (loan_started) walk->assignment_loan = loan.previous;
                return false;
            }
        }
        const ASTNode *previous_copy_source = walk->outward_copy_source;
        walk->outward_copy_source = ast_assignment_value(node);
        if (!walk_expression(walk, state, ast_assignment_value(node))) {
            walk->outward_copy_source = previous_copy_source;
            if (loan_started) walk->assignment_loan = loan.previous;
            return false;
        }
        walk->outward_copy_source = previous_copy_source;
        MoveAssignmentBackingLoan *prior = loan_started
            ? loan.previous : walk->assignment_loan;
        MoveAssignmentBackingLoan *conflict = walk->landing_only
            ? NULL : move_walk_assignment_loan_for_path(
                walk, state, target, prior);
        if (conflict != NULL)
            move_walk_refuse_assignment_loan_change(
                walk, conflict, target);
        if (loan_started) walk->assignment_loan = loan.previous;
        if (walk->failed) return false;
        char fields[512];
        uint32_t holder = 0;
        bool held = move_walk_access_path(target, &holder, fields, sizeof(fields));
        /* An element store writes the storage its Array shares. */
        if (element && !walk->landing_only) {
            if (held)
                move_walk_copy_element(walk, state, node, ast_assignment_value(node), holder, fields);
            move_walk_copy_changed(walk, state, target, false);
        }
        if (held && target->type == AST_IDENTIFIER) move_walk_key_changed(state, holder);
        if (held && element && !walk->landing_only) {
            move_walk_copy_hold(walk, state, holder, fields);
            return !walk->failed;
        }
        if (held) move_walk_copy_record(walk, state, ast_assignment_value(node), MOVE_NEW_VALUE_HOLDER, "");
        reinitialize(walk, state, target);
        if (held) move_walk_copy_hold(walk, state, holder, fields);
        return !walk->failed;
    }
    case AST_LET_DECL: {
        const ASTNode *previous_copy_source = walk->outward_copy_source;
        walk->outward_copy_source = ast_let_initializer(node);
        if (!walk_expression(walk, state, ast_let_initializer(node))) {
            walk->outward_copy_source = previous_copy_source;
            return false;
        }
        walk->outward_copy_source = previous_copy_source;
        /* Each run of a let binds a fresh value. */
        move_walk_copy_rebound(walk, state, ast_node_stable_id(node));
        move_walk_copy_record(walk, state, ast_let_initializer(node), ast_node_stable_id(node), "");
        return !walk->failed;
    }
    case AST_RETURN:
        if (!walk_expression(walk, state, ast_return_value(node)) ||
            !walk_deferred(walk, state, NULL)) return false;
        if (!walk->landing_only) {
            move_walk_copy_inout_at_exit(walk, state, node);
            move_walk_copy_places_distinct_at_exit(walk, state, node, ast_return_value(node));
        }
        *terminated = true;
        return true;
    case AST_BREAK: case AST_CONTINUE: case AST_FAIL_STMT:
        if (node->type == AST_FAIL_STMT && !walk_children(walk, state, node, terminated)) return false;
        if (!walk_deferred(walk, state, node->type == AST_FAIL_STMT ? NULL : walk->loop_deferred)) return false;
        if (node->type != AST_FAIL_STMT && walk->loop_exits != NULL
            && !state_union(walk, walk->loop_exits, state)) return false;
        *terminated = true;
        return true;
    case AST_IF_STMT: {
        if (!walk_expression(walk, state, ast_if_condition(node))) return false;
        ASTNode *arms[2] = {ast_if_then_branch(node), ast_if_else_branch(node)};
        return walk_branches(walk, state, arms, arms[1] != NULL ? 2 : 1, arms[1] == NULL, terminated);
    }
    case AST_WHILE_LOOP:
        return walk_loop(walk, state, NULL, ast_while_condition(node), ast_while_body(node));
    case AST_FOR_LOOP:
        if (!walk_expression(walk, state, ast_for_range_start(node)) ||
            !walk_expression(walk, state, ast_for_range_end(node)) ||
            !walk_expression(walk, state, ast_for_iterable(node))) return false;
        return walk_loop(walk, state, ast_for_iterable(node) != NULL ? node : NULL, NULL, ast_for_body(node));
    case AST_MATCH_STMT: {
        if (!walk_expression(walk, state, ast_match_subject(node))) return false;
        ASTNode *previous_subject = walk->match_subject;
        walk->match_subject = ast_match_subject(node);
        size_t count = ast_match_case_count(node);
        ASTNode **arms = calloc(count + 1, sizeof(*arms));
        if (arms == NULL) { walk->failed = true; return false; }
        for (size_t c = 0; c < count; c++) arms[c] = ast_match_case_at(node, c);
        arms[count] = ast_match_default_body(node);
        bool ok = walk_branches(walk, state, arms, count + 1, false, terminated);
        walk->match_subject = previous_subject;
        free(arms);
        return ok;
    }
    case AST_MATCH_CASE:
        for (size_t p = 0; p < ast_match_case_pattern_count(node); p++) {
            ASTNode *pattern = ast_match_case_pattern_at(node, p);
            for (size_t i = 0; pattern != NULL && pattern->type == AST_CALL && i < ast_call_arg_count(pattern); i++)
                if (ast_call_argument(pattern, i)->type == AST_IDENTIFIER)
                    bind_part(walk, state, walk->match_subject, ast_call_argument(pattern, i));
        }
        if (!walk_expression(walk, state, ast_match_case_guard(node))) return false;
        return walk_node(walk, state, ast_match_case_body(node), terminated);
    case AST_LAMBDA_EXPR: case AST_ASYNC_BLOCK: case AST_PARALLEL_BLOCK:
        return walk_detached(walk, state, node);
    case AST_FUNC_DECL: case AST_CLASS_DECL: case AST_ENUM_DECL: case AST_TYPE:
        return true;
    case AST_ARRAY_LITERAL: case AST_TUPLE_LITERAL:
        walk->part_depth++;
        for (size_t i = 0; i < (node->type == AST_ARRAY_LITERAL ? ast_array_literal_count(node)
                 : ast_tuple_literal_count(node)); i++) {
            if (!walk_node(walk, state, node->type == AST_ARRAY_LITERAL ? ast_array_literal_element(node, i)
                    : ast_tuple_literal_element(node, i), terminated)) return false;
            move_walk_part_read(walk, state, node, i);
        }
        move_walk_parts_read_end(walk, state);
        walk->part_depth--;
        if (!walk->landing_only)
            move_walk_copy_parts_distinct(walk, state, node);
        return !walk->failed;
    default:
        return walk_children(walk, state, node, terminated);
    }
}

static bool semantic_default_aggregate_move_run(
    SemanticContext *ctx, bool landing_only, bool planning_only)
{
    SemanticParamPublicationView view;
    if (ctx == NULL) return false;
    if (!semantic_param_publication_admitted_view(ctx, &view)) {
        if (!ctx->has_error)
            semantic_error(ctx, ctx->program_root,
                "Default aggregate move check requires the admitted parameter view");
        return false;
    }
    ASTNode *previous_decl = ctx->current_function_decl;
    const char *previous_module = ctx->current_module_path;
    MoveWalk walk = {
        .ctx = ctx,
        .landing_only = landing_only,
        .planning_only = planning_only,
    };
    for (size_t r = 0; r < view.routine_count && !walk.failed; r++) {
        const PendingRoutine *row = &view.routines[r];
        if (row->decl == NULL || ast_func_body(row->decl) == NULL) continue;
        ctx->current_function_decl = row->decl;
        ctx->current_module_path = row->module;
        walk.routine = row->decl;
        pgy_arena_init_named(&walk.path_arena, 0,
            "default-aggregate-move-paths");
        pgy_arena_set_last_consumer(&walk.path_arena,
            "default aggregate move branch join");
        pgy_arena_set_release_point(&walk.path_arena,
            "end of routine move walk");
        MoveState state = {.arena_paths = true};
        bool terminated = false;
        (void)walk_node(&walk, &state, ast_func_body(row->decl), &terminated);
        if (!landing_only && !terminated) {
            move_walk_copy_inout_at_exit(&walk, &state, row->decl);
            move_walk_copy_places_distinct_at_exit(&walk, &state, row->decl, NULL);
        }
        state_free(&state);
        pgy_arena_destroy(&walk.path_arena);
    }
    free(walk.enums);
    free(walk.reported);
    free(walk.lent);
    free(walk.copied);
    free(walk.copy_restored_arguments);
    ctx->current_function_decl = previous_decl;
    ctx->current_module_path = previous_module;
    if (walk.failed && !ctx->has_error)
        semantic_error(ctx, ctx->program_root,
            "Default aggregate move check allocation failed");
    return !walk.failed && (landing_only || planning_only
        || !ctx->has_error);
}

bool semantic_default_aggregate_landing_prepare(SemanticContext *ctx)
{
    return semantic_default_aggregate_move_run(ctx, true, false);
}

bool semantic_default_aggregate_landing_discover_finalized(
    SemanticContext *ctx)
{
    return semantic_default_aggregate_move_run(ctx, false, true);
}

bool semantic_default_aggregate_move_finalize(SemanticContext *ctx)
{
    if (ctx == NULL || ctx->has_error)
        return ctx != NULL && !ctx->has_error;
    return semantic_default_aggregate_move_run(ctx, false, false);
}
