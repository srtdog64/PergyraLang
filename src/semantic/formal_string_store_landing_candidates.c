#include "formal_string_store_landing_owner_shared.h"

bool semantic_formal_string_store_landing(ASTNode *call, size_t receiver_ordinal,
    size_t value_ordinal, SemanticContext *ctx)
{
    size_t count = 0;
    ASTNode **args = call == NULL || ctx == NULL ? NULL : ast_call_arguments(call, &count);
    if (args == NULL || receiver_ordinal >= count || value_ordinal >= count) return true;
    /* Owned operations are receiver-lifecycle plans. If their typed replay
     * failed, never reinterpret the same identity as a value-only Clone. */
    if (store_landing_planned_kind(call, ctx,
            PGY_STRING_STORE_LANDING_OWNED_PUSH)
        || store_landing_planned_kind(call, ctx,
            PGY_STRING_STORE_LANDING_OWNED_SET))
        return false;
    ASTNode *value = args[value_ordinal];
    FuncParam *receiver = store_landing_root_formal(args[receiver_ordinal], ctx);
    /* Into an `inout` output a formal's String always leaves, and so does a
     * literal stored as an Array<String> element: the caller's Array would
     * hold static text it cannot own. Into anything else only an earlier
     * analysis's flow facts can say a value leaves, and they plan only
     * values Clone copies whole. */
    bool output = receiver != NULL && receiver->mode == PARAM_MODE_MUT_REF;
    bool literal = output && value != NULL && value->type == AST_STRING &&
        type_equals(store_landing_receiver_element(args[receiver_ordinal], ctx), TYPE_STRING);
    bool planned = store_landing_planned(call, ctx);
    if (!planned && !literal &&
        !(output && store_landing_value_landable(value, ctx)))
        return true;
    /* A named value stored into an `inout` Array<String> can be used again
     * elsewhere in the routine.  Do not choose its copy site while this call
     * is first being checked: the sealed whole-routine analysis owns whether
     * one producer copy can satisfy every use or this exact store must become
     * an owned push.  A selected VALUE_COPY plan re-enters below and literals
     * remain an exact local decision. */
    if (!planned && output && !literal
        && value != NULL && value->type == AST_IDENTIFIER
        && args[receiver_ordinal]->type == AST_IDENTIFIER)
        return true;

    /* A recheck consumes the already-built copy. This only recognizes our
     * rewrite; the ordinary Clone type/ownership checks still admit it. A
     * source call merely named Clone does not carry this marker. */
    ASTNode *existing_callee = ast_call_callee(value);
    if (ast_call_compiler_builtin(value) && ast_call_arg_count(value) == 1 &&
        existing_callee != NULL && existing_callee->type == AST_IDENTIFIER &&
        ast_identifier_name(existing_callee) != NULL &&
        strcmp(ast_identifier_name(existing_callee), "Clone") == 0)
        return true;

    uint32_t next_id = ctx->synthetic_stable_id_next != 0
        ? ctx->synthetic_stable_id_next : ast_stable_id_ceiling(ctx->program_root);
    if (next_id == 0 || next_id > UINT32_MAX - 2) return false;
    ASTNode *callee = ast_create_identifier("Clone");
    ASTNode *clone = callee == NULL ? NULL : ast_create_call(callee);
    if (clone == NULL) {
        ast_destroy(callee);
        return false;
    }
    /* Reserve everything while value still belongs solely to the original
     * call. Failure must not adopt or destroy that value, or consume IDs. */
    ast_add_argument(clone, NULL);
    clone->origin_path = value->origin_path != NULL
        ? pergyra_strdup(value->origin_path) : NULL;
    if (ast_identifier_name(callee) == NULL || ast_call_arg_count(clone) != 1 ||
        !ast_call_set_compiler_builtin(clone) ||
        (value->origin_path != NULL && clone->origin_path == NULL)) {
        ast_destroy(clone);
        return false;
    }
    callee->line = clone->line = value->line;
    callee->column = clone->column = value->column;
    callee->stable_id = next_id++;
    clone->stable_id = next_id++;
    clone->data.call.arguments[0] = value;
    args[value_ordinal] = clone;
    ctx->synthetic_stable_id_next = next_id;
    return true;
}

bool store_landing_record_for_routine_kind(SemanticContext *ctx,
    const ASTNode *node, const ASTNode *routine, uint32_t formal_id,
    PgyStringStoreLandingKind kind)
{
    uint32_t id = ast_node_stable_id(node);
    if (ctx == NULL || node == NULL || id == 0) return false;
    for (size_t i = 0; i < ctx->string_store_landing_selected_count; i++)
        if (ctx->string_store_landing_selected[i] == id) {
            if (ctx->string_store_landing_selected_nodes[i] != node)
                return false;
            PgyStringStoreLandingKind selected_kind =
                ctx->string_store_landing_selected_kinds[i];
            bool refine_value_copy =
                selected_kind == PGY_STRING_STORE_LANDING_VALUE_COPY
                && (kind == PGY_STRING_STORE_LANDING_OWNED_PUSH
                    || kind == PGY_STRING_STORE_LANDING_OWNED_SET
                    || kind == PGY_STRING_STORE_LANDING_MEMBER_VALUE_COPY);
            bool prefer_formal_owned_push =
                (selected_kind == PGY_STRING_STORE_LANDING_MEMBER_VALUE_COPY
                    && kind == PGY_STRING_STORE_LANDING_OWNED_PUSH)
                || (selected_kind == PGY_STRING_STORE_LANDING_OWNED_PUSH
                    && kind == PGY_STRING_STORE_LANDING_MEMBER_VALUE_COPY);
            if (refine_value_copy
                || (selected_kind == PGY_STRING_STORE_LANDING_MEMBER_VALUE_COPY
                    && kind == PGY_STRING_STORE_LANDING_OWNED_PUSH))
                ctx->string_store_landing_selected_kinds[i] = kind;
            else if (selected_kind != kind && !prefer_formal_owned_push)
                return false;
            uint32_t routine_id = routine != NULL
                && routine->type == AST_FUNC_DECL
                ? ast_node_stable_id(routine) : 0;
            if (ctx->string_store_landing_selected_routines[i] == 0)
                ctx->string_store_landing_selected_routines[i] = routine_id;
            if (ctx->string_store_landing_selected_formals[i] == 0)
                ctx->string_store_landing_selected_formals[i] = formal_id;
            return true;
        }
    for (size_t i = 0; i < ctx->string_store_landing_plan_count; i++)
        if (ctx->string_store_landing_plan[i] == id) {
            PgyStringStoreLandingKind planned_kind =
                ctx->string_store_landing_plan_kinds == NULL
                ? PGY_STRING_STORE_LANDING_VALUE_COPY
                : ctx->string_store_landing_plan_kinds[i];
            if (planned_kind == kind)
                return true;
            /* The receiver lifecycle can become known one analysis after the
             * borrowed value selected a copy. Both owned store operations
             * include that copy and therefore soundly refine VALUE_COPY for
             * this exact call identity. */
            if (planned_kind == PGY_STRING_STORE_LANDING_VALUE_COPY &&
                (kind == PGY_STRING_STORE_LANDING_OWNED_PUSH ||
                 kind == PGY_STRING_STORE_LANDING_OWNED_SET ||
                 kind == PGY_STRING_STORE_LANDING_MEMBER_VALUE_COPY))
                break;
            /* A sealed aggregate-member fallback may later discover the
             * existing formal owned-push proof.  The formal proof is the
             * stronger authority.  Conversely, a later fallback observation
             * cannot demote an already planned formal owned push. */
            if (planned_kind == PGY_STRING_STORE_LANDING_MEMBER_VALUE_COPY
                && kind == PGY_STRING_STORE_LANDING_OWNED_PUSH)
                break;
            if (planned_kind == PGY_STRING_STORE_LANDING_OWNED_PUSH
                && kind == PGY_STRING_STORE_LANDING_MEMBER_VALUE_COPY)
                return true;
            return false;
        }
    if (ctx->string_store_landing_selected_count == ctx->string_store_landing_selected_capacity) {
        size_t capacity = ctx->string_store_landing_selected_capacity == 0 ? 16
            : ctx->string_store_landing_selected_capacity * 2;
        if (capacity > SIZE_MAX / sizeof(uint32_t)) return false;
        uint32_t *ids = malloc(capacity * sizeof(*ids));
        PgyStringStoreLandingKind *kinds =
            malloc(capacity * sizeof(*kinds));
        const ASTNode **nodes = malloc(capacity * sizeof(*nodes));
        uint32_t *routines = malloc(capacity * sizeof(*routines));
        uint32_t *formals = malloc(capacity * sizeof(*formals));
        if (ids == NULL || kinds == NULL || nodes == NULL ||
            routines == NULL || formals == NULL) {
            free(ids);
            free(kinds);
            free(nodes);
            free(routines);
            free(formals);
            return false;
        }
        if (ctx->string_store_landing_selected_count != 0) {
            memcpy(ids, ctx->string_store_landing_selected,
                ctx->string_store_landing_selected_count * sizeof(*ids));
            memcpy(kinds, ctx->string_store_landing_selected_kinds,
                ctx->string_store_landing_selected_count * sizeof(*kinds));
            memcpy(nodes, ctx->string_store_landing_selected_nodes,
                ctx->string_store_landing_selected_count * sizeof(*nodes));
            memcpy(routines, ctx->string_store_landing_selected_routines,
                ctx->string_store_landing_selected_count * sizeof(*routines));
            memcpy(formals, ctx->string_store_landing_selected_formals,
                ctx->string_store_landing_selected_count * sizeof(*formals));
        }
        free(ctx->string_store_landing_selected);
        free(ctx->string_store_landing_selected_kinds);
        free(ctx->string_store_landing_selected_nodes);
        free(ctx->string_store_landing_selected_routines);
        free(ctx->string_store_landing_selected_formals);
        ctx->string_store_landing_selected = ids;
        ctx->string_store_landing_selected_kinds = kinds;
        ctx->string_store_landing_selected_nodes = nodes;
        ctx->string_store_landing_selected_routines = routines;
        ctx->string_store_landing_selected_formals = formals;
        ctx->string_store_landing_selected_capacity = capacity;
    }
    size_t at = ctx->string_store_landing_selected_count++;
    ctx->string_store_landing_selected[at] = id;
    ctx->string_store_landing_selected_kinds[at] = kind;
    ctx->string_store_landing_selected_nodes[at] = node;
    ctx->string_store_landing_selected_routines[at] = routine != NULL
        && routine->type == AST_FUNC_DECL ? ast_node_stable_id(routine) : 0;
    ctx->string_store_landing_selected_formals[at] = formal_id;
    if (getenv("PGY_DEBUG_LANDING_STORES") != NULL ||
        getenv("PGY_DEBUG_PIPELINE_STAGE") != NULL) {
        const char *routine_name = routine != NULL
            ? ast_declaration_name(routine) : NULL;
        fprintf(stderr,
            "[semantic store landing select] node=%u kind=%u path=%s line=%d col=%d routine=%s routine_id=%u formal_id=%u\n",
            id, (unsigned)kind,
            node->origin_path != NULL ? node->origin_path : "<none>",
            node->line, node->column,
            routine_name != NULL ? routine_name : "<none>",
            ctx->string_store_landing_selected_routines[at], formal_id);
    }
    return true;
}

bool store_landing_record_for_routine(SemanticContext *ctx,
    const ASTNode *node, const ASTNode *routine, uint32_t formal_id)
{
    return store_landing_record_for_routine_kind(ctx, node, routine,
        formal_id, store_landing_kind_for_call(node, ctx));
}

static bool store_landing_candidate_append(SemanticContext *ctx,
    OwnedStringArrayPushCandidateKind kind, const ASTNode *call,
    const ASTNode *routine, const ASTNode *receiver,
    uint32_t receiver_binding_id, const ASTNode *initializer)
{
    uint32_t call_id = call != NULL ? ast_node_stable_id(call) : 0;
    uint32_t routine_id = routine != NULL
        ? ast_node_stable_id(routine) : 0;
    uint32_t receiver_id = receiver != NULL
        ? ast_node_stable_id(receiver) : 0;
    if (ctx == NULL || call == NULL || call_id == 0
        || routine == NULL || routine->type != AST_FUNC_DECL
        || routine_id == 0 || receiver == NULL || receiver_id == 0)
        return false;
    for (size_t i = 0;
         i < ctx->owned_string_array_push_candidate_count; i++) {
        const OwnedStringArrayPushCandidate *candidate =
            &ctx->owned_string_array_push_candidates[i];
        if (candidate->call_id != call_id) continue;
        return candidate->kind == kind && candidate->call == call
            && candidate->routine == routine
            && candidate->routine_id == routine_id
            && candidate->receiver == receiver
            && candidate->receiver_id == receiver_id;
    }
    if (ctx->owned_string_array_push_candidate_count
        == ctx->owned_string_array_push_candidate_capacity) {
        size_t capacity =
            ctx->owned_string_array_push_candidate_capacity == 0 ? 8
            : ctx->owned_string_array_push_candidate_capacity * 2;
        if (capacity < ctx->owned_string_array_push_candidate_count
            || capacity > SIZE_MAX / sizeof(OwnedStringArrayPushCandidate))
            return false;
        OwnedStringArrayPushCandidate *grown = realloc(
            ctx->owned_string_array_push_candidates,
            capacity * sizeof(*grown));
        if (grown == NULL) return false;
        ctx->owned_string_array_push_candidates = grown;
        ctx->owned_string_array_push_candidate_capacity = capacity;
    }
    ctx->owned_string_array_push_candidates[
        ctx->owned_string_array_push_candidate_count++] =
        (OwnedStringArrayPushCandidate){
            .kind = kind,
            .call = call,
            .call_id = call_id,
            .routine = routine,
            .routine_id = routine_id,
            .receiver = receiver,
            .receiver_id = receiver_id,
            .receiver_binding_id = receiver_binding_id,
            .initializer = initializer,
            .initializer_id = initializer != NULL
                ? ast_node_stable_id(initializer) : 0,
        };
    return true;
}

bool semantic_formal_string_store_landing_record_owned_array_candidate(
    SemanticContext *ctx, const ASTNode *call)
{
    if (ctx == NULL || !semantic_param_publication_pending(ctx)
        || call == NULL || call->type != AST_CALL
        || ast_call_arg_count(call) != 2
        || !collection_call_is_unshadowed_builtin(call, "ArrayPush")
        || ast_call_semantic_callee_decl_id(call) != 0
        || ast_call_semantic_callee_value_binding_id(call) != 0)
        return false;
    const ASTNode *receiver = ast_call_argument(call, 0);
    ASTNode *source = ast_call_argument(call, 1);
    ASTNode *caller = ctx->current_function_decl;
    uint32_t caller_id = caller != NULL && caller->type == AST_FUNC_DECL
        ? ast_node_stable_id(caller) : 0;
    uint32_t binding_id = receiver != NULL && receiver->type == AST_IDENTIFIER
        ? ast_identifier_binding_syntax_id(receiver) : 0;
    uint32_t source_id = UINT32_MAX;
    const PgyCollectionOwnershipFact *fact =
        semantic_collection_ownership_fact_find(ctx, caller_id, binding_id);
    PublishedNode *binding_row = publication_node_by_id(
        ctx->function_param_publications, binding_id);
    const ASTNode *binding_decl = binding_row == NULL ? NULL : binding_row->node;
    const ASTNode *initializer = binding_decl != NULL
        && binding_decl->type == AST_LET_DECL
        ? ast_let_initializer(binding_decl) : NULL;
    Symbol *binding = receiver != NULL && receiver->type == AST_IDENTIFIER
        ? scope_lookup(ctx->scope, ast_identifier_name(receiver)) : NULL;
    if (caller_id == 0 || binding_id == 0 || source == NULL
        || source->type != AST_CALL
        || ast_call_semantic_callee_decl_id(source) == 0
        || !semantic_indexed_string_borrow_source_current(
            source, ctx, &source_id) || source_id != 0
        || fact == NULL
        || fact->function_syntax_id != caller_id
        || fact->binding_syntax_id != binding_id
        || fact->disposition != PGY_COLLECTION_DISPOSITION_LIVE
        || fact->origin != PGY_COLLECTION_ORIGIN_UNKNOWN
        || fact->element_ownership != PGY_STRING_ARRAY_OWNERSHIP_UNKNOWN
        || initializer == NULL
        || (initializer->type != AST_CALL
            && initializer->type != AST_ARRAY_LITERAL)
        || (initializer->type != AST_ARRAY_LITERAL
            && (fact->return_elements_source == NULL
                || fact->return_elements_source != initializer
                || fact->return_elements_source_id == 0
                || fact->return_elements_source_id
                    != ast_node_stable_id(initializer)))
        || (initializer->type == AST_ARRAY_LITERAL
            && (binding == NULL || binding->decl_syntax_id != binding_id
                || binding->is_parameter || binding->is_host_field
                || binding->is_consumed
                || !binding->has_exclusive_array_storage
                || binding->has_escaped_array_storage
                || binding->has_pending_inout_preservation
                || binding->has_pending_array_result))
        || ast_let_is_alias(binding_decl))
        return false;
    uint32_t call_id = ast_node_stable_id(call);
    if (call_id == 0) return false;
    bool follows_same_returned_array = false;
    for (size_t i = 0;
         i < ctx->owned_string_array_push_candidate_count; i++) {
        const OwnedStringArrayPushCandidate *candidate =
            &ctx->owned_string_array_push_candidates[i];
        if (candidate->kind !=
                OWNED_STRING_ARRAY_PUSH_CANDIDATE_RETURNED_ARRAY)
            continue;
        if (candidate->call_id == call_id)
            return candidate->call == call;
        if (candidate->routine_id == caller_id
            && candidate->receiver_binding_id == binding_id
            && candidate->initializer == initializer
            && candidate->initializer_id == ast_node_stable_id(initializer))
            follows_same_returned_array = true;
    }
    /* The first plain push consumes the provisional all-elements-owned bit.
     * Later independent pushes into the same returned Array are still exact
     * candidates: each is validated after sealing and each becomes its own
     * owned store. A local Array literal is also recorded when its preliminary
     * bit is false so the sealed initializer proof can issue the fail-closed
     * diagnostic; recording a candidate grants no ownership permission. This
     * does not restore whole-array ownership after a shallow store. */
    if (!fact->return_elements_owned && !follows_same_returned_array
        && initializer->type != AST_ARRAY_LITERAL)
        return false;
    return store_landing_candidate_append(ctx,
        OWNED_STRING_ARRAY_PUSH_CANDIDATE_RETURNED_ARRAY, call, caller,
        receiver, binding_id, initializer);
}

bool semantic_formal_string_store_landing_record_member_value_copy_candidate(
    SemanticContext *ctx, const ASTNode *call)
{
    const ASTNode *routine = ctx != NULL ? ctx->current_function_decl : NULL;
    ASTNode *receiver = call != NULL && ast_call_arg_count(call) == 2
        ? ast_call_argument(call, 0) : NULL;
    ASTNode *value = call != NULL && ast_call_arg_count(call) == 2
        ? ast_call_argument(call, 1) : NULL;
    uint32_t binding_id = receiver != NULL
        && receiver->type == AST_IDENTIFIER
        ? ast_identifier_binding_syntax_id(receiver) : 0;
    bool replay = semantic_formal_string_store_landing_member_value_copy_selected(
        call, ctx);
    if (ctx == NULL || !semantic_param_publication_pending(ctx)
        || call == NULL || call->type != AST_CALL
        || ast_call_arg_count(call) != 2
        || !collection_call_is_unshadowed_builtin(call, "ArrayPush")
        || ast_call_semantic_callee_decl_id(call) != 0
        || ast_call_semantic_callee_value_binding_id(call) != 0
        || routine == NULL || routine->type != AST_FUNC_DECL
        || receiver == NULL || receiver->type != AST_IDENTIFIER
        || value == NULL
        || (!replay
            && !semantic_collection_owned_element_member_push_provisional(
                receiver, ctx))
        || (!replay
            && semantic_formal_string_store_landing_value_copy(call, ctx)))
        return false;
    return store_landing_candidate_append(ctx,
        OWNED_STRING_ARRAY_PUSH_CANDIDATE_MEMBER_VALUE_COPY, call, routine,
        receiver, binding_id, NULL);
}

bool semantic_formal_string_store_landing_member_value_copy_candidate_recorded(
    const SemanticContext *ctx, const ASTNode *call)
{
    uint32_t call_id = call != NULL ? ast_node_stable_id(call) : 0;
    if (ctx == NULL || call == NULL || call->type != AST_CALL
        || call_id == 0)
        return false;
    for (size_t i = 0;
         i < ctx->owned_string_array_push_candidate_count; i++) {
        const OwnedStringArrayPushCandidate *candidate =
            &ctx->owned_string_array_push_candidates[i];
        if (candidate->kind !=
                OWNED_STRING_ARRAY_PUSH_CANDIDATE_MEMBER_VALUE_COPY
            || candidate->call_id != call_id)
            continue;
        return candidate->call == call;
    }
    return false;
}

void semantic_formal_string_store_landing_block_member_value_copy_candidates(
    SemanticContext *ctx, const ASTNode *routine)
{
    uint32_t routine_id = routine != NULL
        ? ast_node_stable_id(routine) : 0;
    if (ctx == NULL || routine == NULL || routine->type != AST_FUNC_DECL
        || routine_id == 0)
        return;
    for (size_t i = 0;
         i < ctx->owned_string_array_push_candidate_count; i++) {
        OwnedStringArrayPushCandidate *candidate =
            &ctx->owned_string_array_push_candidates[i];
        if (candidate->kind ==
                OWNED_STRING_ARRAY_PUSH_CANDIDATE_MEMBER_VALUE_COPY
            && candidate->routine_id == routine_id)
            candidate->blocked_by_uncopyable_aggregate_reuse = true;
    }
}

bool semantic_formal_string_store_landing_member_value_copy_selected(
    const ASTNode *call, SemanticContext *ctx)
{
    return call != NULL && ctx != NULL && call->type == AST_CALL
        && ast_call_arg_count(call) == 2
        && store_landing_planned_kind(call, ctx,
            PGY_STRING_STORE_LANDING_MEMBER_VALUE_COPY);
}

bool store_landing_owned_array_initializer_current(
    SemanticContext *ctx, const ASTNode *initializer)
{
    if (initializer == NULL) return false;
    if (initializer->type == AST_CALL)
        return semantic_array_storage_owned_string_result_current(ctx, initializer);
    if (initializer->type != AST_ARRAY_LITERAL) return false;
    const ASTNode *dependency = NULL;
    return semantic_array_storage_return_elements_owned(
            (ASTNode *)initializer, ctx, &dependency)
        && dependency == NULL;
}

bool store_landing_owned_array_literal_normalization_select(
    SemanticContext *ctx, const ASTNode *initializer)
{
    if (ctx == NULL || initializer == NULL
        || initializer->type != AST_ARRAY_LITERAL
        || ast_array_literal_count(initializer) == 0)
        return false;

    size_t static_count = 0;
    for (size_t i = 0; i < ast_array_literal_count(initializer); i++) {
        ASTNode *element = ast_array_literal_element(initializer, i);
        SemanticPublishedValue value = semantic_param_publication_value(
            ctx, element);
        uint32_t producer = 0;
        if (element == NULL || !value.ok || value.meta
            || !type_equals(value.type, TYPE_STRING))
            return false;
        if (element->type == AST_CALL
            && semantic_collection_owned_string_call_result(
                element, ctx, &producer)
            && producer != 0)
            continue;
        /* A source literal has permanent bytes but no cleanup authority.
         * Normalize only that exact, independently copyable node. A named or
         * otherwise borrowed element remains a fail-closed mixed literal. */
        if (element->type != AST_STRING)
            return false;
        static_count++;
    }
    if (static_count == 0)
        return false;
    for (size_t i = 0; i < ast_array_literal_count(initializer); i++) {
        ASTNode *element = ast_array_literal_element(initializer, i);
        if (element->type == AST_STRING
            && !semantic_loan_copy_landing_select_string(ctx, element))
            return false;
    }
    return true;
}

/* A plan id is issued only after the prior sealed analysis observed this
 * exact local literal while its storage was still exclusive at the push.
 * Later code may legitimately move that Array and set the Symbol's aggregate
 * escape bit. Recheck the stable identities and current all-elements-owned
 * premise instead of applying that later state retroactively. */
bool store_landing_owned_array_plan_current(
    SemanticContext *ctx, const ASTNode *call)
{
    if (ctx == NULL || call == NULL || call->type != AST_CALL
        || !store_landing_planned(call, ctx)
        || ast_call_arg_count(call) != 2)
        return false;
    const ASTNode *receiver = ast_call_argument(call, 0);
    const ASTNode *source = ast_call_argument(call, 1);
    uint32_t binding_id = receiver != NULL && receiver->type == AST_IDENTIFIER
        ? ast_identifier_binding_syntax_id(receiver) : 0;
    Symbol *binding = receiver != NULL && receiver->type == AST_IDENTIFIER
        ? scope_lookup(ctx->scope, ast_identifier_name(receiver)) : NULL;
    uint32_t routine_id = ctx->current_function_decl != NULL
        ? ast_node_stable_id(ctx->current_function_decl) : 0;
    const PgyCollectionOwnershipFact *fact =
        semantic_collection_ownership_fact_find(ctx, routine_id, binding_id);
    PublishedNode *binding_row = publication_node_by_id(
        ctx->function_param_publications, binding_id);
    const ASTNode *binding_decl = binding_row == NULL ? NULL : binding_row->node;
    const ASTNode *initializer = binding_decl != NULL
        && binding_decl->type == AST_LET_DECL
        ? ast_let_initializer(binding_decl) : NULL;
    bool current = binding_id != 0 && routine_id != 0
        && binding != NULL && binding->decl_syntax_id == binding_id
        && !binding->is_parameter && !binding->is_host_field
        && !binding->is_consumed
        && binding_decl != NULL && ast_node_stable_id(binding_decl) == binding_id
        && !ast_let_is_alias(binding_decl)
        && initializer != NULL
        && (initializer->type == AST_CALL
            || initializer->type == AST_ARRAY_LITERAL)
        && source != NULL && source->type == AST_CALL
        && fact != NULL && fact->function_syntax_id == routine_id
        && fact->binding_syntax_id == binding_id
        && fact->disposition == PGY_COLLECTION_DISPOSITION_LIVE
        && fact->origin == PGY_COLLECTION_ORIGIN_UNKNOWN
        && fact->element_ownership == PGY_STRING_ARRAY_OWNERSHIP_UNKNOWN
        && fact->return_elements_owned
        && fact->return_elements_source == initializer
        && fact->return_elements_source_id != 0
        && fact->return_elements_source_id == ast_node_stable_id(initializer);
    return current;
}
