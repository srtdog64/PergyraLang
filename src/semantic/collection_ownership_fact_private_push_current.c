#include "collection_ownership_fact_member_transfer_shared.h"

bool semantic_indexed_string_prepare_private_push(SemanticContext *ctx, const ASTNode *call)
{
    if (ctx == NULL || ctx->has_error || !semantic_param_publication_ready(ctx)) return false;
    PublishedNode *row = publication_result_current(ctx, call);
    PendingPrivateStringPush *r = row == NULL ? NULL : row->private_string_push;
    if (r == NULL || r->call != call || r->call_id != ast_node_stable_id(call)) return false;
    if (r->prepared) return true;
    if (r->named && (r->dependency == NULL ||
        r->dependency_id != ast_node_stable_id(r->dependency) ||
        (!r->landed_value_copy &&
            (r->dependency->type != AST_CALL ||
             !semantic_param_publication_checked_call(ctx, r->dependency)))))
        return false;
    /* A program whose routines take no Array reaches this proof first. */
    FunctionParamFlowSummaryStore *flow = function_param_flow_store_get(
        &(SlotFunctionLookup){ctx, ctx->program_root});
    if (flow == NULL) return false;
    uint32_t prepared_source = UINT32_MAX;
    /* Only this unprepared receipt may materialize; its answer grants nothing here. */
    if (r->named && !r->landed_value_copy &&
        !function_param_flow_string_result_source_prepare(
            ctx, r->dependency, &prepared_source) && flow->failed) return false;
    if (r->named && !r->landed_value_copy &&
        function_param_flow_declared_result_frame_current(
            flow, (ASTNode *)r->dependency, NULL) == NULL) return false;
    FunctionParamFlowProgramPointIndex *caller_index = NULL;
    if (!function_param_flow_program_point_index_build(flow,
            (ASTNode *)r->caller, &caller_index) || caller_index == NULL) return false;
    uint32_t kind = 0, receiver = 0, source = 0;
    if (!ast_call_semantic_collection_effect(call, &kind, &receiver, &source) ||
        kind != PGY_COLLECTION_EFFECT_SHALLOW_MUTATION ||
        receiver != r->receiver_binding_id || source != 0) return false;
    /* Capture the post-effect cleanup state, not the empty initializer's state. */
    const PgyCollectionOwnershipFact *receiver_fact = semantic_collection_ownership_fact_find(
        ctx, r->caller_id, r->receiver_binding_id);
    if (receiver_fact == NULL || receiver_fact->function_syntax_id != r->caller_id ||
        receiver_fact->binding_syntax_id != r->receiver_binding_id ||
        receiver_fact->return_elements_owned ||
        receiver_fact->return_elements_source != NULL ||
        receiver_fact->return_elements_source_id != 0) return false;
    if (r->landed_value_copy) {
        const ASTNode *dependency = NULL;
        uint32_t source_id = UINT32_MAX;
        r->independent = private_push_landed_value_copy(
                ctx, call, r->source, &dependency)
            && dependency == r->dependency
            && semantic_indexed_string_independent_result(r->source, ctx)
            && semantic_indexed_string_borrow_source_current(
                (ASTNode *)r->source, ctx, &source_id)
            && source_id == 0;
    } else {
        r->independent = r->named &&
            function_param_flow_string_result_independent_current(
                ctx, r->dependency);
    }
    if (r->landed_value_copy && !r->independent) return false;
    if (r->independent_candidate && !r->independent) return false;
    if (!r->independent) {
        if (!(r->named ? function_param_flow_string_result_nonlocal_current(ctx,
                r->dependency, (ASTNode *)r->caller, r->caller_formal) :
                function_param_flow_nonlocal_input_current(ctx,
                    (ASTNode *)r->caller, r->caller_formal))) return false;
    }
    r->effect_kind = kind;
    r->effect_receiver_id = receiver;
    r->effect_source_id = source;
    r->prepared = true;
    return true;
}

static bool private_push_current_body(SemanticContext *ctx,
    const ASTNode *call)
{
    if (ctx == NULL || ctx->has_error || call == NULL ||
        !semantic_param_publication_ready(ctx)) return false;
    FunctionParamPublicationStore *store = ctx->function_param_publications;
    PublishedNode *row = publication_node(store, call, false);
    const PendingPrivateStringPush *r = row == NULL ? NULL : row->private_string_push;
    bool direct_literal_private = r != NULL
        && semantic_param_publication_private_array_push(
            ctx, call, r->caller);
    /* The publication owner recognizes a receiver whose own declaration is
     * the Array literal.  A moved receiver instead carries the same private
     * storage through the collection fact's exact retired-source anchor,
     * which is replayed below.  Do not require the obsolete direct-literal
     * projection in addition to that stronger move receipt. */
    bool moved_literal_private = r != NULL
        && r->receiver_origin == PGY_COLLECTION_ORIGIN_BINDING;
    if (r == NULL || !r->prepared || row->node != call || r->call != call ||
        r->call_id == 0 || r->call_id != ast_node_stable_id(call) ||
        r->caller == NULL || row->caller != r->caller ||
        r->caller_id == 0 || r->caller_id != ast_node_stable_id(r->caller) ||
        r->source == NULL || r->source_id == 0 ||
        r->source_id != ast_node_stable_id(r->source) ||
        r->source_shape != r->source->type ||
        r->receiver == NULL || r->receiver_id == 0 ||
        r->receiver_id != ast_node_stable_id(r->receiver) ||
        ast_call_arg_count(call) != 2 ||
        ast_call_argument(call, 0) != r->receiver ||
        ast_call_argument(call, 1) != r->source ||
        r->receiver_binding_id == 0 ||
        ast_identifier_binding_syntax_id(r->receiver) != r->receiver_binding_id ||
        r->receiver_let == NULL || r->receiver_let_id == 0 ||
        ast_node_stable_id(r->receiver_let) != r->receiver_let_id ||
        r->receiver_let->type != AST_LET_DECL ||
        ast_let_is_alias(r->receiver_let) ||
        r->receiver_init == NULL || r->receiver_init_id == 0 ||
        r->receiver_init_id != ast_node_stable_id(r->receiver_init) ||
        r->receiver_init->type != AST_ARRAY_LITERAL ||
        ast_let_initializer(r->receiver_let) != r->receiver_init ||
        r->risk_binding_id == 0 ||
        !semantic_param_publication_checked_call(ctx, call) ||
        !semantic_param_publication_checked_argument(ctx, call, 0) ||
        !semantic_param_publication_checked_argument(ctx, call, 1) ||
        (!direct_literal_private && !moved_literal_private) ||
        !function_param_flow_typed_expression_children_current(ctx,
            (ASTNode *)r->caller, call) ||
        !semantic_param_publication_routine_inputs_current(ctx, (ASTNode *)r->caller, true))
        return false;
    if (r->landed_value_copy) {
        const ASTNode *dependency = NULL;
        if (!r->named || !r->independent || r->dependency == NULL ||
            r->dependency_id == 0 || r->callee_id != 0 ||
            !private_push_landed_value_copy(ctx, call, r->source,
                &dependency) || dependency != r->dependency ||
            r->dependency_id != ast_node_stable_id(dependency) ||
            !semantic_indexed_string_independent_result(r->source, ctx) ||
            r->formal_root != NULL || r->actual != NULL ||
            r->formal_root_id != 0 || r->formal_binding_id != 0 ||
            r->caller_formal_id != 0 || r->actual_id != 0 ||
            r->dependency_formal_id != 0 ||
            r->projected_receiver_id != 0 || r->projected_index_id != 0 ||
            r->projected_field_id != 0 || r->projected_decl_id != 0 ||
            r->risk_binding_id != r->receiver_binding_id)
            return false;
    } else if (r->independent_candidate) {
        if (!r->named || !r->independent || r->formal_root != NULL ||
            r->actual != NULL || r->formal_root_id != 0 ||
            r->formal_binding_id != 0 || r->caller_formal_id != 0 ||
            r->actual_id != 0 || r->dependency_formal_id != 0 ||
            r->projected_receiver_id != 0 || r->projected_index_id != 0 ||
            r->projected_field_id != 0 || r->projected_decl_id != 0 ||
            r->risk_binding_id != r->receiver_binding_id)
            return false;
    } else if (r->formal_root == NULL || r->formal_root_id == 0 ||
        r->formal_root_id != ast_node_stable_id(r->formal_root) ||
        r->formal_binding_id != ast_identifier_binding_syntax_id(r->formal_root) ||
        r->caller_formal >= ast_func_param_count(r->caller) ||
        r->caller_formal_id == 0 ||
        r->caller_formal_id != ast_func_param_stable_id(
            ast_func_param(r->caller, r->caller_formal)) ||
        r->caller_formal_id != r->formal_binding_id) return false;
    const PgyCollectionOwnershipFact *risk = semantic_collection_ownership_fact_find(
        ctx, r->caller_id, r->risk_binding_id);
    if (risk == NULL || risk->function_syntax_id != r->caller_id ||
        risk->binding_syntax_id != r->risk_binding_id ||
        risk->disposition != PGY_COLLECTION_DISPOSITION_LIVE ||
        (risk->element_ownership == PGY_STRING_ARRAY_BORROWED_ELEMENTS &&
            ((!r->independent_candidate && !r->landed_value_copy) ||
             r->risk_binding_id != r->receiver_binding_id)) ||
        risk->origin != r->risk_origin ||
        risk->origin_syntax_id != r->risk_origin_id ||
        risk->source_binding_syntax_id != r->risk_source_binding_id)
        return false;
    const PgyCollectionOwnershipFact *receiver_fact = semantic_collection_ownership_fact_find(
        ctx, r->caller_id, r->receiver_binding_id);
    const ASTNode *current_receiver_let = NULL;
    const ASTNode *current_receiver_init = NULL;
    bool receiver_anchor_current = private_push_receiver_literal_anchor(
        ctx, r->caller_id, r->receiver_binding_id, receiver_fact,
        &current_receiver_let, &current_receiver_init);
    if (receiver_fact == NULL || receiver_fact->function_syntax_id != r->caller_id ||
        receiver_fact->binding_syntax_id != r->receiver_binding_id ||
        receiver_fact->origin != r->receiver_origin ||
        receiver_fact->element_ownership != r->receiver_elements ||
        receiver_fact->disposition != r->receiver_disposition ||
        receiver_fact->origin_syntax_id != r->receiver_origin_id ||
        receiver_fact->source_binding_syntax_id != r->receiver_source_binding_id ||
        receiver_fact->return_elements_owned ||
        receiver_fact->return_elements_source != NULL ||
        receiver_fact->return_elements_source_id != 0 ||
        !receiver_anchor_current
        || current_receiver_let != r->receiver_let
        || current_receiver_init != r->receiver_init
        || (r->receiver_origin != PGY_COLLECTION_ORIGIN_BINDING
            && r->receiver_origin_id != r->receiver_init_id)
        || (r->receiver_origin == PGY_COLLECTION_ORIGIN_BINDING
            && r->receiver_source_binding_id != r->receiver_let_id) ||
        (r->receiver_origin == PGY_COLLECTION_ORIGIN_EMPTY_LITERAL &&
            (r->receiver_binding_id != r->risk_binding_id ||
             ast_array_literal_count(r->receiver_init) != 0)) ||
        ((r->receiver_origin == PGY_COLLECTION_ORIGIN_BORROWED_LITERAL
            || r->receiver_origin == PGY_COLLECTION_ORIGIN_BINDING) &&
            ((!r->independent_candidate && !r->landed_value_copy &&
              r->receiver_binding_id == r->risk_binding_id) ||
             ast_array_literal_count(r->receiver_init) == 0)) ||
        (r->receiver_origin != PGY_COLLECTION_ORIGIN_EMPTY_LITERAL &&
         r->receiver_origin != PGY_COLLECTION_ORIGIN_BORROWED_LITERAL &&
         r->receiver_origin != PGY_COLLECTION_ORIGIN_BINDING)) return false;
    uint32_t kind = 0, receiver = 0, source = 0;
    if (r->effect_kind != PGY_COLLECTION_EFFECT_SHALLOW_MUTATION ||
        r->effect_receiver_id != r->receiver_binding_id || r->effect_source_id != 0 ||
        !ast_call_semantic_collection_effect(call, &kind, &receiver, &source) ||
        kind != r->effect_kind || receiver != r->effect_receiver_id ||
        source != r->effect_source_id) return false;
    if (!r->independent) {
        if ((r->receiver_origin == PGY_COLLECTION_ORIGIN_EMPTY_LITERAL &&
             !function_param_flow_private_string_receiver_current(ctx,
                 (ASTNode *)r->caller, r->receiver_binding_id)) ||
            !function_param_flow_no_store_graph(ctx->function_param_flow_summaries,
                (ASTNode *)r->caller)) return false;
    }
    if ((r->receiver_pending &&
            (r->receiver_mutation_sequence == SIZE_MAX ||
             !semantic_array_storage_pending_preserved(ctx,
                r->receiver_binding_id, r->receiver_mutation_sequence) ||
             !semantic_array_storage_pending_owned_elements(ctx,
                r->receiver_binding_id, r->receiver_mutation_sequence))) ||
        (!r->receiver_pending &&
            r->receiver_mutation_sequence != SIZE_MAX))
        return false;
    SemanticPublishedValue typed = semantic_param_publication_value(ctx, r->source);
    if (!typed.ok || typed.meta || typed.type != TYPE_STRING) return false;
    PublishedNode *source_row = publication_current_value(ctx, r->source);
    if (source_row == NULL || !source_row->indexed_string_source_present ||
        (r->independent
            ? source_row->indexed_string_source_id != 0
            : source_row->indexed_string_source_id != UINT32_MAX))
        return false;
    if (!r->independent_candidate && !r->landed_value_copy) {
        PublishedNode *projected = publication_current_value(ctx,
            r->named ? r->actual : r->source);
        if (projected == NULL || !projected->projection.present ||
            projected->projection.receiver_id != r->projected_receiver_id ||
            projected->projection.index_id != r->projected_index_id ||
            projected->projection.field_id != r->projected_field_id ||
            projected->projection.declaration_id != r->projected_decl_id)
            return false;
    }
    ASTNode *actual_caller = NULL, *actual_root = NULL;
    if (!r->named) {
        if (r->source->type != AST_MEMBER_ACCESS &&
            r->source->type != AST_ARRAY_ACCESS) return false;
        return semantic_param_publication_projection_root_current(ctx,
            r->source, &actual_caller, &actual_root) &&
            actual_caller == r->caller && actual_root == r->formal_root &&
            function_param_flow_nonlocal_input_current(ctx,
                (ASTNode *)r->caller, r->caller_formal);
    }
    const ASTNode *dependency = private_push_independent_dependency(
        ctx, call, r->source);
    if (r->landed_value_copy) {
        uint32_t source_id = UINT32_MAX;
        return dependency == r->dependency && dependency != NULL &&
            r->dependency_id == ast_node_stable_id(dependency) &&
            semantic_indexed_string_independent_result(r->source, ctx) &&
            semantic_indexed_string_borrow_source_current(
                (ASTNode *)r->source, ctx, &source_id) && source_id == 0;
    }
    if (dependency == r->source && r->source->type == AST_IDENTIFIER &&
        !semantic_indexed_string_borrow_result_dependency_current(
            ctx, (ASTNode *)r->source, &dependency)) return false;
    if (dependency != r->dependency || dependency == NULL ||
        dependency->type != AST_CALL || r->dependency_id == 0 ||
        r->dependency_id != ast_node_stable_id(dependency) ||
        r->callee_id == 0 ||
        ast_call_semantic_callee_decl_id(dependency) != r->callee_id ||
        !semantic_param_publication_checked_call(ctx, dependency)) return false;
    PublishedNode *dep_row = publication_result_current(ctx, dependency);
    if (dep_row == NULL || dep_row->selected_callable == NULL ||
        dep_row->selected_callable_id != r->callee_id) return false;
    if (r->independent_candidate) {
        uint32_t independent_source = UINT32_MAX;
        return r->independent &&
            function_param_flow_string_result_independent_current(ctx, dependency) &&
            semantic_indexed_string_borrow_source_current(
                (ASTNode *)r->source, ctx, &independent_source) &&
            independent_source == 0;
    }
    if (r->dependency_actual >= ast_call_arg_count(dependency) ||
        ast_call_argument(dependency, r->dependency_actual) != r->actual ||
        r->actual_id == 0 || r->actual_id != ast_node_stable_id(r->actual) ||
        !semantic_param_publication_checked_argument(ctx, dependency,
            r->dependency_actual)) return false;
    size_t selected = SIZE_MAX;
    if (r->dependency_actual >= dep_row->argument_count ||
        dep_row->arguments[r->dependency_actual].node != r->actual ||
        dep_row->arguments[r->dependency_actual].id != r->actual_id ||
        dep_row->arguments[r->dependency_actual].formal_ordinal != r->dependency_formal ||
        dep_row->arguments[r->dependency_actual].formal_id != r->dependency_formal_id ||
        !semantic_param_publication_formal_for_actual(ctx, dependency,
            r->dependency_actual, &selected) || selected != r->dependency_formal ||
        selected >= ast_func_param_count(dep_row->selected_callable) ||
        r->dependency_formal_id != ast_func_param_stable_id(
            ast_func_param(dep_row->selected_callable, selected)) ||
        !semantic_param_publication_projection_root_current(ctx, r->actual,
            &actual_caller, &actual_root) ||
        actual_caller != r->caller || actual_root != r->formal_root)
        return false;
    /* The one-time preparation already produced the frame. A current query
     * must not rebuild a withdrawn epoch or reinterpret UNKNOWN as zero. */
    if (r->independent) {
        uint32_t source = UINT32_MAX;
        return function_param_flow_string_result_independent_current(ctx, dependency) &&
            semantic_indexed_string_borrow_source_current(
                (ASTNode *)r->source, ctx, &source) && source == 0;
    }
    return function_param_flow_string_result_nonlocal_current(ctx,
        dependency, (ASTNode *)r->caller, r->caller_formal);
}

bool semantic_indexed_string_private_push_current(SemanticContext *ctx,
    const ASTNode *call)
{
    bool previous = false;
    if (!function_param_flow_current_begin(ctx, &previous)) return false;
    bool current = private_push_current_body(ctx, call);
    function_param_flow_current_end(ctx, previous);
    return current;
}
