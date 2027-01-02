#include "default_aggregate_move_owner_shared.h"

void state_free(MoveState *state)
{
    if (!state->arena_paths) {
        for (size_t i = 0; i < state->count; i++) {
            free(state->rows[i].fields);
            free(state->rows[i].carrier_fields);
        }
    }
    free(state->rows);
    *state = (MoveState){0};
}

/* A bare `Dot` is bound to the enum that declares it. It names no storage, so
 * a call moves nothing and a copy shares nothing. */
static bool names_variant(MoveWalk *walk, uint32_t binding)
{
    if (!walk->enums_read) {
        size_t count = 0;
        for (const ASTNode *at = NULL;
             (at = semantic_host_index_find_next_decl_of_type(walk->ctx, AST_ENUM_DECL, at)) != NULL;) count++;
        walk->enums = count == 0 ? NULL : pgy_arena_alloc(&walk->path_arena, count * sizeof(*walk->enums));
        if (count != 0 && walk->enums == NULL) { walk->failed = true; return false; }
        for (const ASTNode *at = NULL; walk->enum_count < count &&
             (at = semantic_host_index_find_next_decl_of_type(walk->ctx, AST_ENUM_DECL, at)) != NULL;)
            walk->enums[walk->enum_count++] = ast_node_stable_id(at);
        walk->enums_read = true;
    }
    for (size_t i = 0; binding != 0 && i < walk->enum_count; i++)
        if (walk->enums[i] == binding) return true;
    return false;
}

bool move_walk_state_add(MoveWalk *walk, MoveState *state, uint32_t binding, const char *fields,
    const char *callee, ASTNode *callee_decl, const char *param,
    ASTNode *lending_call, uint32_t carrier, const char *carrier_fields,
    ASTNode *argument, bool copy_on_reuse, bool outward_borrow_escape)
{
    if (names_variant(walk, binding) || names_variant(walk, carrier)) return true;
    /* Each loan of a path is a row of its own, so a later use needs every
     * one admitted. A move on any path is a move, whatever lent it, and
     * names the call that moved it; moves by different arguments, as in two
     * branches, stay apart so that each one's copy is selected. Copy rows
     * are kept apart. */
    bool moved = false;
    for (size_t i = 0; i < state->count; i++) {
        MovedPath *row = &state->rows[i];
        if (row->binding != binding || strcmp(row->fields, fields) != 0 || (row->carrier != 0) != (carrier != 0)) continue;
        if (carrier != 0) {
            if (row->carrier == carrier && row->lending_call == lending_call &&
                strcmp(row->carrier_fields, carrier_fields) == 0) return true;
            continue;
        }
        if (lending_call == NULL) {
            if (row->lending_call == NULL && row->argument != argument) continue;
            bool can_copy = row->copy_on_reuse && copy_on_reuse;
            bool borrow_escape = row->outward_borrow_escape
                || outward_borrow_escape;
            *row = (MovedPath){binding, row->fields, callee, callee_decl,
                param, NULL, 0,
                NULL, argument, can_copy, borrow_escape, false};
            moved = true;
        }
        else if (row->lending_call == NULL || row->lending_call == lending_call) return true;
    }
    if (moved) return true;
    if (state->count == state->capacity) {
        size_t capacity = state->capacity == 0 ? 8 : state->capacity * 2;
        MovedPath *grown = realloc(state->rows, capacity * sizeof(*grown));
        if (grown == NULL) { walk->failed = true; return false; }
        state->rows = grown; state->capacity = capacity;
    }
    char *copy = state->arena_paths
        ? pgy_arena_strdup(&walk->path_arena, fields)
        : pergyra_strdup(fields);
    char *held = carrier == 0 ? NULL : state->arena_paths
        ? pgy_arena_strdup(&walk->path_arena, carrier_fields)
        : pergyra_strdup(carrier_fields);
    if (copy == NULL || (carrier != 0 && held == NULL)) {
        if (!state->arena_paths) {
            free(copy);
            free(held);
        }
        walk->failed = true;
        return false;
    }
    state->rows[state->count++] = (MovedPath){binding, copy, callee,
        callee_decl, param, lending_call, carrier, held, argument,
        copy_on_reuse, outward_borrow_escape, false};
    return true;
}

bool state_copy(MoveWalk *walk, MoveState *out, const MoveState *in)
{
    *out = (MoveState){.arena_paths = in->arena_paths};
    return state_union(walk, out, in);
}

bool state_union(MoveWalk *walk, MoveState *into, const MoveState *from)
{
    for (size_t i = 0; i < from->count; i++)
        if (!move_walk_state_add(walk, into, from->rows[i].binding, from->rows[i].fields,
                from->rows[i].callee, from->rows[i].callee_decl,
                from->rows[i].param, from->rows[i].lending_call, from->rows[i].carrier,
                from->rows[i].carrier_fields, from->rows[i].argument,
                from->rows[i].copy_on_reuse,
                from->rows[i].outward_borrow_escape)) return false;
        else if (from->rows[i].key_changed)
            for (size_t k = 0; k < into->count; k++) {
                MovedPath *row = &into->rows[k];
                if (row->binding == from->rows[i].binding && row->carrier == from->rows[i].carrier &&
                    row->lending_call == from->rows[i].lending_call) row->key_changed = true;
            }
    return true;
}

void state_remove_at(MoveState *state, size_t at)
{
    if (state == NULL || at >= state->count) return;
    if (!state->arena_paths) {
        free(state->rows[at].fields);
        free(state->rows[at].carrier_fields);
    }
    if (at + 1 < state->count)
        memmove(&state->rows[at], &state->rows[at + 1],
            (state->count - at - 1) * sizeof(*state->rows));
    state->count--;
}

bool move_walk_path_contains(const char *prefix, const char *fields)
{
    size_t n = strlen(prefix);
    return strncmp(prefix, fields, n) == 0 && (fields[n] == '\0' || fields[n] == '.');
}

bool move_walk_access_path(const ASTNode *node, uint32_t *binding, char *buf, size_t size)
{
    if (node == NULL) return false;
    if (node->type == AST_IDENTIFIER) {
        *binding = ast_identifier_binding_syntax_id(node);
        if (size == 0) return false;
        buf[0] = '\0';
        return *binding != 0;
    }
    if (node->type == AST_ARRAY_ACCESS) return move_walk_access_path(ast_array_access_array(node), binding, buf, size);
    if (node->type != AST_MEMBER_ACCESS || ast_member_name(node) == NULL) return false;
    if (!move_walk_access_path(ast_member_object(node), binding, buf, size)) return false;
    size_t used = strlen(buf), name = strlen(ast_member_name(node));
    if (used + name + 2 > size) return false;
    buf[used] = '.';
    memcpy(buf + used + 1, ast_member_name(node), name + 1);
    return true;
}

bool move_walk_reported(const MoveWalk *walk, const ASTNode *node)
{
    for (size_t i = 0; i < walk->reported_count; i++) if (walk->reported[i] == node) return true;
    return false;
}

bool move_walk_reported_once(MoveWalk *walk, const ASTNode *node)
{
    if (move_walk_reported(walk, node)) return false;
    if (walk->reported_count == walk->reported_capacity) {
        size_t capacity = walk->reported_capacity == 0 ? 8 : walk->reported_capacity * 2;
        const ASTNode **grown = realloc(walk->reported, capacity * sizeof(*grown));
        if (grown == NULL) { walk->failed = true; return false; }
        walk->reported = grown; walk->reported_capacity = capacity;
    }
    walk->reported[walk->reported_count++] = node;
    return true;
}

bool move_walk_note_copy_restored_argument(
    MoveWalk *walk, const ASTNode *argument)
{
    if (walk == NULL || argument == NULL) return false;
    for (size_t i = 0; i < walk->copy_restored_argument_count; i++)
        if (walk->copy_restored_arguments[i] == argument) return true;
    if (walk->copy_restored_argument_count ==
        walk->copy_restored_argument_capacity) {
        size_t capacity = walk->copy_restored_argument_capacity == 0
            ? 8 : walk->copy_restored_argument_capacity * 2;
        const ASTNode **grown = realloc(
            walk->copy_restored_arguments,
            capacity * sizeof(*grown));
        if (grown == NULL) { walk->failed = true; return false; }
        walk->copy_restored_arguments = grown;
        walk->copy_restored_argument_capacity = capacity;
    }
    walk->copy_restored_arguments[
        walk->copy_restored_argument_count++] = argument;
    return true;
}

bool move_walk_copy_restored_argument(
    const MoveWalk *walk, const ASTNode *argument)
{
    if (walk == NULL || argument == NULL) return false;
    for (size_t i = 0; i < walk->copy_restored_argument_count; i++)
        if (walk->copy_restored_arguments[i] == argument) return true;
    return false;
}

/* A path a read-and-return call lent may be used again when that loan stays
 * in the routine, or leaves it only as the formal's own return, and nothing
 * changes its owner. */
static bool lent_use_admitted(MoveWalk *walk, const MovedPath *moved)
{
    if (moved->lending_call == NULL || moved->callee == NULL) return false;
    for (size_t i = 0; i < walk->lent_count; i++)
        if (walk->lent[i].call == moved->lending_call &&
            walk->lent[i].owner == moved->binding &&
            walk->lent[i].argument == moved->argument)
            return walk->lent[i].admitted;
    FunctionParamFlowLoanFailure failure = {0};
    bool admitted = function_param_flow_lent_argument_admitted(walk->ctx, walk->routine,
        moved->lending_call, moved->argument, moved->binding, &failure);
    if (walk->lent_count == walk->lent_capacity) {
        size_t capacity = walk->lent_capacity == 0 ? 8 : walk->lent_capacity * 2;
        void *grown = realloc(walk->lent, capacity * sizeof(*walk->lent));
        if (grown == NULL) { walk->failed = true; return false; }
        walk->lent = grown; walk->lent_capacity = capacity;
    }
    walk->lent[walk->lent_count].call = moved->lending_call;
    walk->lent[walk->lent_count].owner = moved->binding;
    walk->lent[walk->lent_count].argument = moved->argument;
    walk->lent[walk->lent_count].failure = failure;
    walk->lent[walk->lent_count++].admitted = admitted;
    return admitted;
}

bool refuse_use(MoveWalk *walk, const ASTNode *node, const MovedPath *moved)
{
    /* A non-copyable move remains the complete move consumer's decision.
     * Copyable moved-then-used arguments must be selected here: downstream
     * array-storage finalization consumes this landing plan before the
     * complete move checker runs. */
    if (walk->landing_only && moved->lending_call == NULL
        && !moved->copy_on_reuse) {
        semantic_formal_string_store_landing_block_member_value_copy_candidates(
            walk->ctx, moved->callee_decl);
        return false;
    }
    if ((walk->landing_only || walk->planning_only)
        && moved->outward_borrow_escape)
        return false;
    if (!moved->outward_borrow_escape
        && lent_use_admitted(walk, moved)) return false;
    bool argument_copy_planned = false;
    /* The refusal stands in this analysis; a next one copies each refused
     * loan as the lent proof's verdict says: at every place it leaves in
     * turn, when the last walk found it staying with those copies or the
     * walks ran out of count; otherwise once where it is made, of the
     * getter's result or, where no copy can stand there, of the lent
     * argument where the call takes it, as of a moved one. Only where neither
     * can stand and the owner changed are the places it leaves copied. */
    for (size_t i = 0; !moved->outward_borrow_escape
            && moved->lending_call != NULL && i < walk->lent_count; i++) {
        const FunctionParamFlowLoanFailure *failure = &walk->lent[i].failure;
        if (walk->lent[i].call != moved->lending_call ||
            walk->lent[i].owner != moved->binding ||
            walk->lent[i].argument != moved->argument) continue;
        bool chain = failure->stop == FUNCTION_PARAM_FLOW_LOAN_STAYS_ONCE_COPIED ||
            failure->stop == FUNCTION_PARAM_FLOW_LOAN_CHAIN_CAPPED;
        bool made = !chain && semantic_loan_copy_landing_call_copies(walk->ctx, moved->lending_call);
        const ASTNode *copy = !chain && !made && moved->argument != NULL &&
            semantic_loan_copy_landing_carrier_copies(walk->ctx, moved->argument) ? moved->argument : NULL;
        chain |= !made && copy == NULL && failure->stop == FUNCTION_PARAM_FLOW_LOAN_OWNER_CHANGED;
        for (size_t c = 0; chain && c < failure->escapes.count; c++)
            if (!semantic_loan_copy_landing_select_carrier(walk->ctx, failure->escapes.at[c])) walk->failed = true;
        if (made && !semantic_loan_copy_landing_select(walk->ctx, moved->lending_call)) walk->failed = true;
        if (copy != NULL && !semantic_loan_copy_landing_select_carrier(walk->ctx, copy)) walk->failed = true;
        /* A copied lent argument ends the loan, as a moved one's copy ends
         * the move. */
        argument_copy_planned |= copy != NULL && !walk->failed &&
            semantic_loan_copy_landing_selected(walk->ctx, copy);
    }
    /* A copy whose other side changed is copied where it was made. A moved
     * argument used again is copied where the call takes it
     * (2026-10-22_moved_argument_used_again_is_copied). */
    if (moved->callee == NULL) {
        if (!semantic_loan_copy_landing_select_carrier(
                walk->ctx, moved->lending_call))
            walk->failed = true;
        argument_copy_planned = !walk->failed
            && semantic_loan_copy_landing_selected(
                walk->ctx, moved->lending_call);
    }
    if (moved->lending_call == NULL && moved->argument != NULL
        && moved->copy_on_reuse && !moved->outward_borrow_escape) {
        if (!semantic_loan_copy_landing_select_carrier(
                walk->ctx, moved->argument))
            walk->failed = true;
        argument_copy_planned = !walk->failed
            && semantic_loan_copy_landing_selected(
                walk->ctx, moved->argument);
    }
    if (walk->landing_only || walk->planning_only) {
        if (!argument_copy_planned)
            semantic_formal_string_store_landing_block_member_value_copy_candidates(
                walk->ctx, moved->callee_decl);
        return argument_copy_planned;
    }
    if (!move_walk_reported_once(walk, node)) return argument_copy_planned;
    const ASTNode *root = node;
    while (root != NULL && (root->type == AST_MEMBER_ACCESS || root->type == AST_ARRAY_ACCESS))
        root = root->type == AST_MEMBER_ACCESS ? ast_member_object(root) : ast_array_access_array(root);
    char display[512];
    const char *name = root != NULL && root->type == AST_IDENTIFIER ? ast_identifier_name(root) : NULL;
    if (name != NULL && (size_t)snprintf(display, sizeof(display), "%s%s", name,
                                         moved->fields) < sizeof(display))
        name = display;
    if (moved->outward_borrow_escape) {
        semantic_error_with_hints(walk->ctx,
            PGY_CODE_SEM_BORROW_ESCAPE,
            PGY_CAUSE_BORROW_ESCAPE,
            PGY_FIX_CHANGE_REF_TO_OWN_OR_STOP_ESCAPE, (ASTNode *)node,
            "'%s' cannot be used after '%s' let its storage escape.\n"
            "Reason:\n"
            "- parameter '%s' of '%s' forwards or publishes the storage it receives\n"
            "- copying the shallow descriptor cannot recover cleanup authority\n"
            "Fix:\n"
            "- stop the callee from retaining or forwarding this storage\n"
            "- or transfer a fresh independently owned value",
            name != NULL ? name : "value", moved->callee,
            moved->param, moved->callee);
        return false;
    }
    if (moved->callee == NULL) {
        if (argument_copy_planned) {
            semantic_loan_copy_landing_error_with_hints(walk->ctx,
                PGY_CODE_SEM_MOVE_FROM_RELEASED,
                PGY_CAUSE_MOVE_FROM_RELEASED,
                PGY_FIX_RECLAIM_OR_TRACE_EARLIER_MOVE, (ASTNode *)node,
                "'%s' shares its storage with the copy made on line %u, and one of them changed it.\n"
                "Reason:\n"
                "- a copy of a struct or collection value shares the storage it holds\n"
                "- after one side grows or changes that storage, the other may read freed storage\n"
                "Fix:\n"
                "- change only one of the two while the other is still used\n"
                "- or build the copy from fresh values",
                name != NULL ? name : "value", moved->lending_call->line);
            semantic_loan_copy_landing_refusal_tail_seal(walk->ctx);
        } else {
            semantic_error_with_hints(walk->ctx,
                PGY_CODE_SEM_MOVE_FROM_RELEASED,
                PGY_CAUSE_MOVE_FROM_RELEASED,
                PGY_FIX_RECLAIM_OR_TRACE_EARLIER_MOVE, (ASTNode *)node,
                "'%s' shares its storage with the copy made on line %u, and one of them changed it.\n"
                "Reason:\n"
                "- a copy of a struct or collection value shares the storage it holds\n"
                "- after one side grows or changes that storage, the other may read freed storage\n"
                "Fix:\n"
                "- change only one of the two while the other is still used\n"
                "- or build the copy from fresh values",
                name != NULL ? name : "value", moved->lending_call->line);
        }
        return argument_copy_planned;
    }
    if (argument_copy_planned) {
        semantic_loan_copy_landing_error_with_hints(walk->ctx,
            PGY_CODE_SEM_MOVE_FROM_RELEASED,
            PGY_CAUSE_MOVE_FROM_RELEASED,
            PGY_FIX_RECLAIM_OR_TRACE_EARLIER_MOVE, (ASTNode *)node,
            "'%s' was moved into '%s' and cannot be used again.\n"
            "Reason:\n"
            "- parameter '%s' of '%s' changes or returns the storage it receives\n"
            "- the caller's copy shares that storage, so it may already be freed or changed\n"
            "Fix:\n"
            "- reassign the value from the call result, as in x = %s(x)\n"
            "- or pass a fresh value to the call",
            name != NULL ? name : "value", moved->callee, moved->param,
            moved->callee, moved->callee);
        semantic_loan_copy_landing_refusal_tail_seal(walk->ctx);
    } else {
        semantic_error_with_hints(walk->ctx,
            PGY_CODE_SEM_MOVE_FROM_RELEASED,
            PGY_CAUSE_MOVE_FROM_RELEASED,
            PGY_FIX_RECLAIM_OR_TRACE_EARLIER_MOVE, (ASTNode *)node,
            "'%s' was moved into '%s' and cannot be used again.\n"
            "Reason:\n"
            "- parameter '%s' of '%s' changes or returns the storage it receives\n"
            "- the caller's copy shares that storage, so it may already be freed or changed\n"
            "Fix:\n"
            "- reassign the value from the call result, as in x = %s(x)\n"
            "- or pass a fresh value to the call",
            name != NULL ? name : "value", moved->callee, moved->param,
            moved->callee, moved->callee);
    }
    return argument_copy_planned;
}

void move_walk_prepare_lent_argument(MoveWalk *walk, uint32_t binding,
    const char *fields, const char *callee, const char *param,
    ASTNode *call, ASTNode *argument)
{
    MovedPath loan = {
        .binding = binding,
        .fields = (char *)fields,
        .callee = callee,
        .param = param,
        .lending_call = call,
        .argument = argument,
        .copy_on_reuse = true,
    };
    (void)refuse_use(walk, argument, &loan);
}

static ParamMode
routine_param_mode(const ASTNode *routine, uint32_t binding, bool *found)
{
    *found = false;
    for (size_t p = 0;
         routine != NULL && p < ast_func_param_count(routine); p++) {
        FuncParam *param = ast_func_param(routine, p);
        if (param != NULL && ast_func_param_stable_id(param) == binding) {
            *found = true;
            return param->mode;
        }
    }
    return PARAM_MODE_DEFAULT;
}

/* A use of `node` conflicts with a moved path when either contains the other. */
void check_use(MoveWalk *walk, MoveState *state, const ASTNode *node)
{
    char fields[512];
    uint32_t binding = 0;
    if (!move_walk_access_path(node, &binding, fields, sizeof(fields))) return;
    for (size_t i = 0; i < state->count;) {
        const MovedPath *moved = &state->rows[i];
        if (moved->carrier == 0 && moved->binding == binding &&
            (move_walk_path_contains(moved->fields, fields) || move_walk_path_contains(fields, moved->fields)) &&
            !move_walk_put_back_ends(walk, walk->put_back_store, moved)) {
            /* A copy changed below an inout formal's value a call takes is
             * used there only if the callee reads that part
             * (function_param_read_path_owner.c). The change reaches the
             * caller through the inout formal as written; under a by-value or
             * ref formal or a local, the copy lands instead, so the change
             * stays the routine's own. */
            size_t length = strlen(fields);
            bool inout = false;
            bool exact_argument = walk->argument_call != NULL
                && node == ast_call_argument(
                    walk->argument_call, walk->argument_ordinal);
            bool moved_descendant = strlen(moved->fields) > length
                && move_walk_path_contains(fields, moved->fields);
            /* Passing a partially moved struct is safe only when the exact
             * callee formal neither observes nor changes that descendant.
             * The read-path and field-preservation owners are independent
             * fail-closed proofs; a missing fact keeps the refusal. */
            bool untouched_descendant = exact_argument && moved_descendant
                && function_param_read_paths_miss(
                    walk->ctx, walk->argument_call,
                    walk->argument_ordinal, moved->fields + length);
            if (untouched_descendant) {
                ASTNode *callee = semantic_param_publication_callee(
                    walk->ctx, walk->argument_call,
                    walk->argument_ordinal);
                size_t formal = 0;
                const char *rest = moved->fields + length;
                const char *end = strchr(rest + 1, '.');
                size_t name_length = end != NULL
                    ? (size_t)(end - (rest + 1)) : strlen(rest + 1);
                char field[256];
                if (callee != NULL && name_length > 0
                    && name_length < sizeof(field)
                    && semantic_param_publication_formal_for_actual(
                        walk->ctx, walk->argument_call,
                        walk->argument_ordinal, &formal)) {
                    memcpy(field, rest + 1, name_length);
                    field[name_length] = '\0';
                    untouched_descendant =
                        function_param_flow_field_preservation_failures(
                            walk->ctx, callee, formal, field) == 0;
                } else {
                    untouched_descendant = false;
                }
            }
            if (untouched_descendant) { i++; continue; }
            if (moved->callee == NULL && exact_argument &&
                routine_param_mode(walk->routine, binding, &inout) == PARAM_MODE_MUT_REF && inout &&
                moved_descendant && function_param_read_paths_miss(
                    walk->ctx, walk->argument_call, walk->argument_ordinal,
                    moved->fields + length)) { i++; continue; }
            if (moved->outward_borrow_escape
                && node == walk->outward_copy_source) {
                i++;
                continue;
            }
            if (refuse_use(walk, node, moved)) {
                /* The current analysis remains deferred, but its exact plan
                 * will wrap this moving argument in Clone before any result
                 * is consumed. Model that promised next analysis now so a
                 * later move of the same place is selected in this batch. */
                if (walk->landing_only && exact_argument
                    && moved->lending_call == NULL
                    && moved->copy_on_reuse
                    && !move_walk_note_copy_restored_argument(
                        walk, node))
                    return;
                state_remove_at(state, i);
                continue;
            }
        }
        i++;
    }
}
