#include "collection_ownership_fact_member_transfer_shared.h"

void semantic_indexed_string_private_push_destroy(void *receipt)
{
    free(receipt);
}

bool collection_private_push_recorded(SemanticContext *ctx,
    const ASTNode *call, const ASTNode *receiver, uint32_t binding_id)
{
    PublishedNode *row = ctx == NULL || ctx->function_param_publications == NULL ||
        call == NULL ? NULL :
        publication_node(ctx->function_param_publications, call, false);
    const PendingPrivateStringPush *r = row == NULL ? NULL : row->private_string_push;
    return r != NULL && row->node == call && row->id == ast_node_stable_id(call) &&
        r->call == call && r->call_id == row->id && ast_call_arg_count(call) == 2 &&
        ast_call_argument(call, 0) == receiver &&
        ast_call_argument(call, 1) == r->source && r->receiver == receiver &&
        r->receiver_id == ast_node_stable_id(receiver) &&
        r->receiver_binding_id == binding_id && binding_id != 0;
}

static bool private_push_same(const PendingPrivateStringPush *a,
    const PendingPrivateStringPush *b)
{
    return a->call == b->call && a->source == b->source &&
        a->receiver == b->receiver && a->caller == b->caller &&
        a->receiver_let == b->receiver_let && a->receiver_init == b->receiver_init &&
        a->dependency == b->dependency && a->actual == b->actual &&
        a->formal_root == b->formal_root && a->call_id == b->call_id &&
        a->source_id == b->source_id && a->receiver_id == b->receiver_id &&
        a->caller_id == b->caller_id && a->receiver_let_id == b->receiver_let_id &&
        a->receiver_init_id == b->receiver_init_id &&
        a->risk_binding_id == b->risk_binding_id &&
        a->receiver_binding_id == b->receiver_binding_id &&
        a->dependency_id == b->dependency_id && a->callee_id == b->callee_id &&
        a->actual_id == b->actual_id && a->formal_root_id == b->formal_root_id &&
        a->formal_binding_id == b->formal_binding_id &&
        a->caller_formal_id == b->caller_formal_id &&
        a->dependency_formal_id == b->dependency_formal_id &&
        a->projected_receiver_id == b->projected_receiver_id &&
        a->projected_index_id == b->projected_index_id &&
        a->projected_field_id == b->projected_field_id &&
        a->projected_decl_id == b->projected_decl_id &&
        a->risk_origin_id == b->risk_origin_id &&
        a->risk_source_binding_id == b->risk_source_binding_id &&
        a->risk_origin == b->risk_origin &&
        a->receiver_origin_id == b->receiver_origin_id &&
        a->receiver_source_binding_id == b->receiver_source_binding_id &&
        a->receiver_origin == b->receiver_origin &&
        a->receiver_elements == b->receiver_elements &&
        a->receiver_disposition == b->receiver_disposition &&
        a->caller_formal == b->caller_formal &&
        a->dependency_actual == b->dependency_actual &&
        a->dependency_formal == b->dependency_formal &&
        a->receiver_mutation_sequence == b->receiver_mutation_sequence &&
        a->source_shape == b->source_shape && a->named == b->named &&
        a->independent_candidate == b->independent_candidate &&
        a->landed_value_copy == b->landed_value_copy &&
        a->receiver_pending == b->receiver_pending;
}

bool
private_push_landed_value_copy(SemanticContext *ctx,
    const ASTNode *call, const ASTNode *source,
    const ASTNode **dependency_out)
{
    uint32_t builtin = 0;
    if (dependency_out != NULL) *dependency_out = NULL;
    bool planned = semantic_formal_string_store_landing_value_copy(
        (ASTNode *)call, ctx);
    bool source_call = source != NULL && source->type == AST_CALL;
    bool one_argument = source_call && ast_call_arg_count(source) == 1;
    bool compiler_builtin = source_call && ast_call_compiler_builtin(source);
    bool builtin_current = source_call
        && ast_call_semantic_callee_builtin_kind(source, &builtin);
    bool builtin_clone = builtin_current && builtin == BUILTIN_CLONE;
    bool stdlib = source_call && ast_call_semantic_callee_is_stdlib(source);
    bool declaration_free = source_call
        && ast_call_semantic_callee_decl_id(source) == 0;
    bool binding_free = source_call
        && ast_call_semantic_callee_value_binding_id(source) == 0;
    bool landed_value_copy = planned && source_call && one_argument
        && compiler_builtin && builtin_clone && stdlib
        && declaration_free && binding_free;
    if (landed_value_copy && dependency_out != NULL)
        *dependency_out = ast_call_argument(source, 0);
    return landed_value_copy;
}

const ASTNode *
private_push_independent_dependency(SemanticContext *ctx,
    const ASTNode *call, const ASTNode *source)
{
    const ASTNode *dependency = NULL;
    return private_push_landed_value_copy(ctx, call, source, &dependency)
        ? dependency : source;
}

/* A moved local Array keeps the source literal as its storage provenance.
 * The live destination fact owns the move, while the retired source fact and
 * publication rows keep the exact literal identity. */
bool
private_push_receiver_literal_anchor(
    SemanticContext *ctx, uint32_t caller_id, uint32_t receiver_binding_id,
    const PgyCollectionOwnershipFact *receiver_fact,
    const ASTNode **declaration_out, const ASTNode **literal_out)
{
    if (declaration_out != NULL) *declaration_out = NULL;
    if (literal_out != NULL) *literal_out = NULL;
    FunctionParamPublicationStore *store = ctx != NULL
        ? ctx->function_param_publications : NULL;
    PublishedNode *receiver_row = store != NULL && receiver_binding_id != 0
        ? publication_node_by_id(store, receiver_binding_id) : NULL;
    const ASTNode *receiver_decl = receiver_row != NULL
        ? receiver_row->node : NULL;
    if (receiver_fact == NULL || caller_id == 0
        || receiver_binding_id == 0
        || receiver_fact->function_syntax_id != caller_id
        || receiver_fact->binding_syntax_id != receiver_binding_id
        || receiver_fact->disposition != PGY_COLLECTION_DISPOSITION_LIVE
        || receiver_decl == NULL || receiver_decl->type != AST_LET_DECL
        || ast_node_stable_id(receiver_decl) != receiver_binding_id
        || ast_let_is_alias(receiver_decl))
        return false;

    uint32_t anchor_binding_id = receiver_binding_id;
    const PgyCollectionOwnershipFact *anchor_fact = receiver_fact;
    if (receiver_fact->origin == PGY_COLLECTION_ORIGIN_BINDING) {
        const ASTNode *move = ast_let_initializer(receiver_decl);
        anchor_binding_id = receiver_fact->source_binding_syntax_id;
        anchor_fact = semantic_collection_ownership_fact_find(
            ctx, caller_id, anchor_binding_id);
        if (move == NULL || move->type != AST_IDENTIFIER
            || ast_node_stable_id(move) == 0
            || receiver_fact->origin_syntax_id != ast_node_stable_id(move)
            || anchor_binding_id == 0
            || ast_identifier_binding_syntax_id(move) != anchor_binding_id
            || anchor_fact == NULL
            || anchor_fact->function_syntax_id != caller_id
            || anchor_fact->binding_syntax_id != anchor_binding_id
            || anchor_fact->disposition != PGY_COLLECTION_DISPOSITION_RETIRED
            || anchor_fact->origin != PGY_COLLECTION_ORIGIN_BORROWED_LITERAL
            || anchor_fact->element_ownership
                != receiver_fact->element_ownership
            || anchor_fact->source_binding_syntax_id != 0)
            return false;
    } else if (receiver_fact->source_binding_syntax_id != 0
        || (receiver_fact->origin != PGY_COLLECTION_ORIGIN_EMPTY_LITERAL
            && receiver_fact->origin != PGY_COLLECTION_ORIGIN_BORROWED_LITERAL)) {
        return false;
    }

    PublishedNode *anchor_row = publication_node_by_id(
        store, anchor_binding_id);
    const ASTNode *declaration = anchor_row != NULL
        ? anchor_row->node : NULL;
    const ASTNode *literal = declaration != NULL
        && declaration->type == AST_LET_DECL
        ? ast_let_initializer(declaration) : NULL;
    if (declaration == NULL || ast_let_is_alias(declaration)
        || ast_node_stable_id(declaration) != anchor_binding_id
        || literal == NULL || literal->type != AST_ARRAY_LITERAL
        || ast_node_stable_id(literal) == 0
        || anchor_fact->origin_syntax_id != ast_node_stable_id(literal))
        return false;
    if (declaration_out != NULL) *declaration_out = declaration;
    if (literal_out != NULL) *literal_out = literal;
    return true;
}

IndexedStringPushRecord semantic_indexed_string_record_private_push(
    SemanticContext *ctx, ASTNode *call, ASTNode *source,
    ASTNode *receiver, uint32_t risk_binding_id)
{
    if (ctx == NULL ||
        !semantic_param_publication_local_fact_after_borrow_refusals(
            ctx, ctx->diagnostic_count) ||
        !semantic_param_publication_pending(ctx) ||
        call == NULL || call->type != AST_CALL || source == NULL ||
        receiver == NULL || receiver->type != AST_IDENTIFIER ||
        ast_call_arg_count(call) != 2 || ast_call_argument(call, 0) != receiver ||
        ast_call_argument(call, 1) != source ||
        !collection_call_is_unshadowed_builtin(call, "ArrayPush") ||
        ast_call_semantic_callee_decl_id(call) != 0 ||
        ast_call_semantic_callee_value_binding_id(call) != 0)
    {
        return INDEXED_STRING_PUSH_NOT_APPLICABLE;
    }
    uint32_t builtin = 0;
    /* Stdlib dispatch marks the completed call only after checking its
     * arguments. This pending identity gains no permission until replay. */
    if (!ast_call_semantic_callee_builtin_kind(call, &builtin) ||
        builtin != BUILTIN_NOT_BUILTIN) {
        return INDEXED_STRING_PUSH_NOT_APPLICABLE;
    }
    ASTNode *caller = ctx->current_function_decl;
    uint32_t caller_id = caller == NULL ? 0 : ast_node_stable_id(caller);
    const PgyCollectionOwnershipFact *risk = semantic_collection_ownership_fact_find(
        ctx, caller_id, risk_binding_id);
    if (caller == NULL || caller->type != AST_FUNC_DECL || caller_id == 0 ||
        risk_binding_id == 0 || risk == NULL ||
        risk->function_syntax_id != caller_id ||
        risk->binding_syntax_id != risk_binding_id ||
        risk->disposition != PGY_COLLECTION_DISPOSITION_LIVE)
        return INDEXED_STRING_PUSH_FAILED;
    Symbol *receiver_binding = NULL;
    const PgyCollectionOwnershipFact *receiver_fact =
        receiver_collection_fact(receiver, ctx, &receiver_binding);
    uint32_t receiver_id = receiver_binding == NULL ? 0 : receiver_binding->decl_syntax_id;
    FunctionParamPublicationStore *store = ctx->function_param_publications;
    const ASTNode *local = NULL;
    const ASTNode *initial = NULL;
    if (!private_push_receiver_literal_anchor(ctx, caller_id, receiver_id,
            receiver_fact, &local, &initial)) {
        return INDEXED_STRING_PUSH_NOT_APPLICABLE;
    }
    PublishedNode *source_row = publication_node(store, source, false);
    PublishedNode *receiver_row = publication_node(store, receiver, false);
    const ASTNode *landed_dependency = NULL;
    bool landed_value_copy = private_push_landed_value_copy(
        ctx, call, source, &landed_dependency);
    const ASTNode *independent_dependency = landed_value_copy
        ? landed_dependency : source;
    bool independent_candidate = independent_dependency != NULL
        && independent_dependency->type == AST_CALL
        && !landed_value_copy
        && source_row != NULL && source_row->indexed_string_source_present
        && source_row->indexed_string_source_id == 0
        && ast_call_semantic_callee_decl_id(independent_dependency) != 0;
    bool independent_receiver_anchor =
        (independent_candidate || landed_value_copy) && receiver_fact == risk
        && receiver_id != 0 && receiver_id == risk_binding_id;
    if (risk->element_ownership == PGY_STRING_ARRAY_BORROWED_ELEMENTS &&
        !independent_receiver_anchor)
        return INDEXED_STRING_PUSH_NOT_APPLICABLE;
    bool shape = source->type == AST_MEMBER_ACCESS ||
        source->type == AST_ARRAY_ACCESS || source->type == AST_CALL ||
        source->type == AST_IDENTIFIER;
    if (!shape) return INDEXED_STRING_PUSH_NOT_APPLICABLE;
    if (receiver_binding == NULL || receiver_binding->is_parameter ||
        receiver_binding->is_host_field || receiver_binding->is_consumed ||
        !receiver_binding->has_exclusive_array_storage ||
        receiver_binding->has_escaped_array_storage ||
        (semantic_array_storage_has_pending(receiver_binding) &&
            !landed_value_copy && !independent_candidate) ||
        !type_is_constructed_named(receiver_binding->type, "Array") ||
        !type_equals(type_get_constructed_arg(receiver_binding->type, 0), TYPE_STRING) ||
        receiver_id == 0 || receiver_id != ast_identifier_binding_syntax_id(receiver) ||
        local == NULL || local->type != AST_LET_DECL || ast_let_is_alias(local) ||
        initial == NULL || initial->type != AST_ARRAY_LITERAL ||
        receiver_row == NULL || !receiver_row->value_present || receiver_row->meta ||
        receiver_row->id != ast_node_stable_id(receiver) ||
        receiver_row->caller != caller || receiver_row->caller_id != caller_id ||
        receiver_row->value_type != receiver_binding->type ||
        source_row == NULL || !source_row->value_present || source_row->meta ||
        source_row->id != ast_node_stable_id(source) ||
        source_row->caller != caller || source_row->caller_id != caller_id ||
        source_row->value_type != TYPE_STRING ||
        !source_row->indexed_string_source_present ||
        (source_row->indexed_string_source_id != UINT32_MAX
            && !independent_candidate && !landed_value_copy))
    {
        return INDEXED_STRING_PUSH_NOT_APPLICABLE;
    }
    bool borrowed_receiver = receiver_fact != NULL &&
        (receiver_fact->origin == PGY_COLLECTION_ORIGIN_BORROWED_LITERAL
            || receiver_fact->origin == PGY_COLLECTION_ORIGIN_BINDING) &&
        receiver_fact->element_ownership == PGY_STRING_ARRAY_BORROWED_ELEMENTS &&
        (receiver_id != risk_binding_id || independent_receiver_anchor) &&
        ast_array_literal_count(initial) != 0;
    bool empty_receiver = receiver_fact != NULL &&
        receiver_fact->origin == PGY_COLLECTION_ORIGIN_EMPTY_LITERAL &&
        receiver_fact->element_ownership == PGY_STRING_ARRAY_OWNERSHIP_UNKNOWN &&
        receiver_id == risk_binding_id && ast_array_literal_count(initial) == 0;
    if ((!borrowed_receiver && !empty_receiver) ||
        receiver_fact->function_syntax_id != caller_id ||
        receiver_fact->binding_syntax_id != receiver_id ||
        (receiver_fact->origin != PGY_COLLECTION_ORIGIN_BINDING
            && receiver_fact->origin_syntax_id
                != ast_node_stable_id(initial)) ||
        (receiver_fact->origin == PGY_COLLECTION_ORIGIN_BINDING
            ? receiver_fact->source_binding_syntax_id
                != ast_node_stable_id(local)
            : receiver_fact->source_binding_syntax_id != 0) ||
        receiver_fact->disposition != PGY_COLLECTION_DISPOSITION_LIVE)
    {
        return INDEXED_STRING_PUSH_NOT_APPLICABLE;
    }
    PendingPrivateStringPush r = {0};
    r.call = call; r.source = source; r.receiver = receiver; r.caller = caller;
    r.receiver_let = local; r.receiver_init = initial;
    r.call_id = ast_node_stable_id(call); r.source_id = ast_node_stable_id(source);
    r.receiver_id = ast_node_stable_id(receiver); r.caller_id = caller_id;
    r.receiver_let_id = ast_node_stable_id(local);
    r.receiver_init_id = ast_node_stable_id(initial);
    r.risk_binding_id = risk_binding_id; r.receiver_binding_id = receiver_id;
    r.risk_origin_id = risk->origin_syntax_id;
    r.risk_source_binding_id = risk->source_binding_syntax_id;
    r.risk_origin = risk->origin;
    r.receiver_origin_id = receiver_fact->origin_syntax_id;
    r.receiver_source_binding_id = receiver_fact->source_binding_syntax_id;
    r.receiver_origin = receiver_fact->origin;
    r.receiver_elements = receiver_fact->element_ownership;
    r.receiver_disposition = receiver_fact->disposition;
    r.receiver_pending = semantic_array_storage_has_pending(receiver_binding);
    r.receiver_mutation_sequence = SIZE_MAX;
    r.source_shape = source->type;
    if (r.call_id == 0 || r.source_id == 0 || r.receiver_id == 0 ||
        r.receiver_init_id == 0)
        return INDEXED_STRING_PUSH_FAILED;
    if (source->type == AST_MEMBER_ACCESS || source->type == AST_ARRAY_ACCESS) {
        if (!semantic_param_publication_pending_projection_formal_root(
                ctx, caller, source, &r.formal_root, &r.caller_formal))
            return INDEXED_STRING_PUSH_NOT_APPLICABLE;
    } else if (landed_value_copy) {
        if (independent_dependency == NULL ||
            ast_node_stable_id(independent_dependency) == 0 ||
            !semantic_indexed_string_independent_result(source, ctx)) {
            return INDEXED_STRING_PUSH_NOT_APPLICABLE;
        }
        r.named = true;
        r.dependency = independent_dependency;
        r.dependency_id = ast_node_stable_id(independent_dependency);
        r.landed_value_copy = true;
    } else {
        const ASTNode *dependency = independent_dependency;
        if (source->type == AST_IDENTIFIER) {
            PublishedNode *let = publication_node_by_id(store,
                ast_identifier_binding_syntax_id(source));
            const IndexedStringLetLineage *lineage = let == NULL ? NULL : &let->indexed_string_let;
            if (lineage == NULL || !lineage->present || !lineage->available ||
                !lineage->dependent || lineage->declaration != let->node ||
                lineage->initializer == NULL || lineage->initializer->type != AST_CALL ||
                lineage->declaration_id != ast_identifier_binding_syntax_id(source) ||
                lineage->initializer_id != ast_node_stable_id(lineage->initializer) ||
                lineage->caller != caller || lineage->caller_id != caller_id ||
                !source_row->indexed_string_let.present)
                return INDEXED_STRING_PUSH_NOT_APPLICABLE;
            dependency = lineage->initializer;
        }
        PublishedNode *dep_row = publication_node(store, dependency, false);
        if (dependency == NULL || dependency->type != AST_CALL || dep_row == NULL ||
            !dep_row->call_present || !dep_row->declared_callable ||
            dep_row->declaration == 0 || dep_row->selected_callable == NULL ||
            dep_row->selected_callable_id != dep_row->declaration ||
            dep_row->selected_callable_id != ast_node_stable_id(dep_row->selected_callable) ||
            dep_row->arguments == NULL ||
            dep_row->argument_count != ast_call_arg_count(dependency))
            return INDEXED_STRING_PUSH_NOT_APPLICABLE;
        r.named = true; r.dependency = dependency;
        r.dependency_id = ast_node_stable_id(dependency);
        r.callee_id = dep_row->declaration;
        r.independent_candidate = independent_candidate;
        if (!r.independent_candidate) {
            size_t matches = 0;
            for (size_t a = 0; a < dep_row->argument_count; a++) {
                const PublishedCallArgument *arg = &dep_row->arguments[a];
                const ASTNode *root = NULL;
                size_t formal = SIZE_MAX;
                if (!semantic_param_publication_pending_projection_formal_root(
                        ctx, caller, arg->node, &root, &formal)) continue;
                if (arg->node != ast_call_argument(dependency, a) ||
                    arg->id == 0 || arg->id != ast_node_stable_id(arg->node) ||
                    arg->formal_ordinal >= ast_func_param_count(dep_row->selected_callable) ||
                    arg->formal_id == 0 ||
                    arg->formal_id != ast_func_param_stable_id(
                        ast_func_param(dep_row->selected_callable, arg->formal_ordinal)))
                    return INDEXED_STRING_PUSH_FAILED;
                matches++;
                r.actual = arg->node; r.actual_id = arg->id;
                r.dependency_actual = a; r.dependency_formal = arg->formal_ordinal;
                r.dependency_formal_id = arg->formal_id;
                r.formal_root = root; r.caller_formal = formal;
            }
            /* A dependent result has exactly one source formal. An independent
             * candidate deliberately has none: preparation must replay the
             * declared-result owner across every actual before it grants the
             * receipt. */
            if (matches != 1) return INDEXED_STRING_PUSH_NOT_APPLICABLE;
        }
    }
    if (r.landed_value_copy) {
        if (!r.named || r.dependency == NULL || r.dependency_id == 0 ||
            r.callee_id != 0)
            return INDEXED_STRING_PUSH_FAILED;
    } else if (r.independent_candidate) {
        if (!r.named || r.dependency_id == 0 || r.callee_id == 0)
            return INDEXED_STRING_PUSH_FAILED;
    } else {
        PublishedNode *projected = publication_node(store,
            r.named ? r.actual : r.source, false);
        if (projected == NULL || !projected->projection.present)
            return INDEXED_STRING_PUSH_FAILED;
        r.projected_receiver_id = projected->projection.receiver_id;
        r.projected_index_id = projected->projection.index_id;
        r.projected_field_id = projected->projection.field_id;
        r.projected_decl_id = projected->projection.declaration_id;
        r.formal_root_id = ast_node_stable_id(r.formal_root);
        r.formal_binding_id = ast_identifier_binding_syntax_id(r.formal_root);
        r.caller_formal_id = ast_func_param_stable_id(
            ast_func_param(caller, r.caller_formal));
        if (r.formal_root_id == 0 || r.formal_binding_id == 0 ||
            r.caller_formal_id != r.formal_binding_id ||
            (r.named && (r.dependency_id == 0 || r.actual_id == 0)))
            return INDEXED_STRING_PUSH_FAILED;
    }
    PublishedNode *call_row = publication_node(store, call, true);
    if (call_row == NULL) return INDEXED_STRING_PUSH_FAILED;
    if (call_row->private_string_push != NULL) {
        r.receiver_mutation_sequence =
            call_row->private_string_push->receiver_mutation_sequence;
        return private_push_same(call_row->private_string_push, &r)
            ? INDEXED_STRING_PUSH_RECORDED : INDEXED_STRING_PUSH_FAILED;
    }
    if (store->private_string_push_count == SIZE_MAX)
        return INDEXED_STRING_PUSH_FAILED;
    PendingPrivateStringPush *owned = malloc(sizeof(*owned));
    if (owned == NULL) return INDEXED_STRING_PUSH_FAILED;
    if (r.receiver_pending) {
        r.receiver_mutation_sequence =
            semantic_array_storage_pending_sequence(ctx);
        /* A pending inout/result handoff grants no private-storage authority.
         * Register this exact owned-String mutation with the deferral owner;
         * it later proves every earlier handoff before the private receipt can
         * become current.  This is the same ordering contract used by the
         * explicit owned-push path, not a bypass around it. */
        if (r.receiver_mutation_sequence == SIZE_MAX ||
            !semantic_array_storage_record_pending_drop(ctx, receiver,
                receiver_binding, ARRAY_STORAGE_MUTATE_OWNED_STRINGS)) {
            free(owned);
            return INDEXED_STRING_PUSH_FAILED;
        }
    }
    *owned = r;
    call_row->private_string_push = owned;
    store->private_string_push_count++;
    return INDEXED_STRING_PUSH_RECORDED;
}
