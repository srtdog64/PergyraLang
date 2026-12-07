#include "type_checker_ownership_param_summary_shared.h"

void
semantic_check_param_summary_escapes(ASTNode *node,
                                     size_t param_count,
                                     Type **param_types,
                                     Type *function_type,
                                     SemanticContext *ctx,
                                     bool normal_exit_closed)
{
    if (node == NULL || ctx == NULL || (param_count != 0 && param_types == NULL)) {
        return;
    }
    if (semantic_param_publication_pending(ctx)) {
        if (!semantic_param_publication_record_routine(ctx, node, param_count,
                param_types, function_type, normal_exit_closed))
            semantic_error(ctx, node, "Pending parameter summary identity/allocation failed");
        return;
    }
    if (ast_func_body(node) == NULL) return;
    if (!semantic_param_publication_inputs_ready(ctx)) {
        semantic_error(ctx, node, "Parameter summary requires sealed typed inputs");
        return;
    }

    for (size_t i = 0; i < param_count; i++) {
        FuncParam *param = ast_func_param(node, i);
        unsigned summary_mask;
        OwnershipTypeClass ownership_class;

        /* A method's `self` has no annotation; its resolved type is still
         * the routine's, and its escapes are checked like any parameter's. */
        bool self_param = param != NULL && param->type == NULL && param->name != NULL &&
            strcmp(param->name, "self") == 0 && param_types[i] != NULL && param_types[i] != TYPE_UNKNOWN;
        if (param == NULL || param->name == NULL || (param->type == NULL && !self_param))
            continue;
        if (publication_array_result_borrowed_formal(function_type,
                param_types[i], param->mode, ctx)) {
            summary_mask = semantic_callable_param_escape_summary(node, i, ctx);
            if (semantic_param_summary_has_return_escape(summary_mask)) {
                bool landing_selected = false;
                bool return_copy_selected = false;
                bool transfer_current = param->mode == PARAM_MODE_DEFAULT
                    && semantic_array_storage_default_formal_result_current(
                        ctx, node, ast_func_param_stable_id(param));
                /* A default formal of a struct, tuple, collection or type
                 * parameter returned as the one element of a fresh Array
                 * literal (`return [value]`) moves at each call
                 * (2026-10-18_default_aggregate_move): the caller's move
                 * owner copies or refuses a later use of the argument. A
                 * returned field or alias of the formal is the result's
                 * own backing and stays refused. An Array formal keeps its
                 * descriptor-transfer proof and a String formal its store
                 * landing; a receiver is no call argument, so no move owner
                 * carries it. A formal the callee also keeps, sends or
                 * releases has no such move. */
                unsigned moved_outward = SLOT_PARAM_SUMMARY_NONE;
                bool moved_into_result = param->mode == PARAM_MODE_DEFAULT
                    && !self_param
                    && !type_is_constructed_named(param_types[i], "Array")
                    && (param_types[i]->kind == TYPE_KIND_GENERIC
                        || semantic_default_aggregate_value(ctx, param_types[i]))
                    && (summary_mask & SLOT_PARAM_SUMMARY_RELEASE) == 0
                    && semantic_default_aggregate_formal_moves(ctx, node, i)
                    && function_param_flow_formal_outward_effects_current(
                        ctx->function_param_flow_summaries, node, i,
                        &moved_outward)
                    && moved_outward == SLOT_PARAM_SUMMARY_RETURN_ESCAPE
                    && semantic_array_storage_default_formal_element_result_current(
                        ctx, node, ast_func_param_stable_id(param));
                bool landing_current = transfer_current || moved_into_result
                    || (param->mode == PARAM_MODE_DEFAULT
                        && semantic_array_storage_select_default_formal_return_copies(
                            ctx, node, ast_func_param_stable_id(param),
                            &return_copy_selected)
                        && return_copy_selected)
                    || (param->mode == PARAM_MODE_DEFAULT
                        && semantic_formal_string_store_landing_select_return_dependency(
                            ctx, node, ast_func_param_stable_id(param),
                            &landing_selected)
                        && landing_selected);
                if (!landing_current)
                    semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE,
                        PGY_CAUSE_BORROW_ESCAPE, PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
                        node, "Array return still carries backing or element lifetime from non-own parameter '%s'; inferred transfer proof is unavailable",
                        param->name);
            }
            continue;
        }
        if (param->mode != PARAM_MODE_REF)
            continue;

        ownership_class = semantic_classify_ownership_type(param_types[i], ctx);
        bool string_ref = type_equals(param_types[i], TYPE_STRING);
        bool view_ref = type_is_read_view(param_types[i]);
        if (ownership_class == OWNERSHIP_TYPE_COPY_ONLY && !string_ref && !view_ref)
            continue;

        /* The ordinary flow mask records internal call edges as well as real
         * outward effects.  A ref boundary escapes only when the sealed
         * backing-frame facet says its storage reaches a return, retaining
         * call, or channel.  Reading the coarse CALL bit here would reject a
         * fully local chain merely because it passed through a helper. */
        if (string_ref ||
            (ownership_class == OWNERSHIP_TYPE_BORROW_TRACKED && !view_ref)) {
            if (!formal_escape_effects_fail_closed(
                    ctx->function_param_flow_summaries, node, i,
                    &summary_mask)) {
                semantic_error(ctx, node,
                    "Ref parameter escape check requires current outward flow facts");
                summary_mask = SLOT_PARAM_SUMMARY_ALL;
            }
        } else {
            summary_mask = semantic_callable_param_escape_summary(node, i, ctx);
        }
        type_function_set_param_escape_summary(function_type, i, summary_mask);

        if (string_ref
                ? semantic_param_summary_has_call_escape(summary_mask)
                    || semantic_param_summary_has_channel_escape(summary_mask)
                : semantic_param_summary_has_any_escape(summary_mask)) {
            semantic_record_body_summary(ctx, BODY_SUMMARY_MAY_ESCAPE_REF);
        }
        if (view_ref) {
            if (semantic_param_summary_has_return_escape(summary_mask))
                semantic_validate_ref_view_payload_escape(node, node, ctx, node, i, param->name,
                    OWNERSHIP_CONSUMER_RETURN, NULL, NULL);
            if (semantic_param_summary_has_channel_escape(summary_mask))
                semantic_validate_ref_view_payload_escape(node, node, ctx, node, i, param->name,
                    OWNERSHIP_CONSUMER_CHANNEL_SEND, NULL, NULL);
            if (semantic_param_summary_has_call_escape(summary_mask))
                semantic_validate_ref_view_payload_escape(node, node, ctx, node, i, param->name,
                    OWNERSHIP_CONSUMER_HELPER_CALL, ast_declaration_name(node), NULL);
            continue;
        }
        /* A returned borrowed `ref` input is a loan its callers prove,
         * whatever the result type (2026-10-19_results_lend_ref_inputs). A
         * handle or subject is not lent, and a receiver is not a call row,
         * so no caller proves a loan of `self`. */
        if ((self_param || (!string_ref && ownership_class != OWNERSHIP_TYPE_BORROW_TRACKED)) &&
            semantic_param_summary_has_return_escape(summary_mask)) {
            semantic_validate_borrowed_escape(
                node, node, ctx, param_types[i], param->name,
                OWNERSHIP_CONSUMER_RETURN, NULL, NULL, NULL,
                false, NULL, NULL);
        }
        if (!string_ref && semantic_param_summary_has_channel_escape(summary_mask)) {
            semantic_validate_borrowed_escape(
                node, node, ctx, param_types[i], param->name,
                OWNERSHIP_CONSUMER_CHANNEL_SEND, NULL, NULL, NULL,
                false, NULL, NULL);
        }
        if (!string_ref && semantic_param_summary_has_call_escape(summary_mask)) {
            semantic_validate_borrowed_escape(
                node, node, ctx, param_types[i], param->name,
                OWNERSHIP_CONSUMER_HELPER_CALL, NULL,
                ast_declaration_name(node) != NULL
                    ? ast_declaration_name(node) : "<anonymous>",
                NULL, true, NULL,
                ownership_class == OWNERSHIP_TYPE_MOVE_ONLY ? "slot handle (movable)"
                    : (ownership_class == OWNERSHIP_TYPE_SUBJECT_IDENTITY ? "subject"
                       : (ownership_class == OWNERSHIP_TYPE_ANCHORED_HANDLE
                          ? "slot handle (anchored)"
                          : "value")));
        }
    }

    type_function_finish_param_escape_summaries(function_type);
}

bool formal_escape_effects_fail_closed(
    FunctionParamFlowSummaryStore *store, ASTNode *decl, size_t formal,
    unsigned *effects)
{
    if (effects != NULL) *effects = SLOT_PARAM_SUMMARY_NONE;
    if (decl == NULL || decl->type != AST_FUNC_DECL ||
        formal >= ast_func_param_count(decl) || effects == NULL)
        return false;
    if (store != NULL && function_param_flow_formal_outward_effects_current(store, decl,
            formal, effects)) return true;
    /* An unsupported or not-yet-sealed exact facet is not evidence of no
     * escape.  Keep the ordinary borrow diagnostic fail closed without
     * reviving the coarse internal-CALL mask as a second authority. */
    *effects = SLOT_PARAM_SUMMARY_ALL;
    return true;
}

static ASTNode *returned_loan_nominal_field_source(
    FunctionParamFlowSummaryStore *store,
    FunctionParamFlowProgramPointIndex *index, ASTNode *caller,
    ASTNode *member, const FunctionParamFlowLoanSpan *span)
{
    if (store == NULL || index == NULL || caller == NULL ||
        member == NULL || member->type != AST_MEMBER_ACCESS ||
        ast_member_name(member) == NULL)
        return NULL;
    ASTNode *object = ast_member_object(member);
    if (object == NULL || object->type != AST_IDENTIFIER)
        return NULL;
    uint32_t binding = semantic_param_publication_binding(store->ctx, object);
    ASTNode *definition = NULL;
    for (size_t i = 0; i < index->local_count; i++) {
        if (binding == 0 || binding != index->local_ids[i])
            continue;
        if (definition != NULL || index->local_definitions[i] == NULL ||
            index->local_definitions[i]->type != AST_LET_DECL ||
            ast_let_is_alias(index->local_definitions[i]))
            return NULL;
        definition = index->local_definitions[i];
    }
    ASTNode *constructor = definition != NULL
        ? ast_let_initializer(definition) : NULL;
    PublishedNode *published = constructor != NULL &&
        constructor->type == AST_CALL
        ? publication_result_current(store->ctx, constructor) : NULL;
    const SemanticNominalResultSnapshot *snapshot = published != NULL
        ? published->nominal_result : NULL;
    if (snapshot == NULL ||
        !semantic_nominal_result_snapshot_current(store->ctx, constructor,
            snapshot) ||
        snapshot->field_count != ast_call_arg_count(constructor) ||
        !function_param_flow_loan_owner_unchanged(store, index->claims,
            caller, binding, NULL, NULL, false, false, false, span))
        return NULL;
    for (size_t i = 0; i < snapshot->field_count; i++)
        if (snapshot->fields[i].field_name != NULL &&
            strcmp(snapshot->fields[i].field_name,
                ast_member_name(member)) == 0)
            return ast_call_argument(constructor, i);
    return NULL;
}

bool returned_loan_sources_admitted(FunctionParamFlowSummaryStore *store,
    FunctionParamFlowProgramPointIndex *index, const SemanticParamPublicationView *view,
    const PendingRefCall *loan, unsigned outward_effects,
    bool *independent_source)
{
    if (independent_source == NULL) return false;
    *independent_source = true;
    /* A prior landing can replace the exact lent argument with an independent
     * Clone. Its checked result relation is the source-lifetime proof; walking
     * through that Clone to the retired borrowed argument would select a
     * redundant Clone of the callee result in the next round. */
    if (semantic_loan_copy_landing_satisfied(store->ctx, loan->site))
        return true;
    ASTNode **queue = malloc(sizeof(*queue));
    if (queue == NULL) return false;
    queue[0] = loan->site;
    size_t count = 1;
    ASTNode **locals = index->local_definitions;
    uint32_t *local_ids = index->local_ids;
    size_t local_count = index->local_count;
    FunctionParamFlowIndexClaims *claims = index->claims;
    FunctionParamFlowLoanSpan span = function_param_flow_loan_span(
        store->ctx, claims, loan->call, NULL, 0,
        ast_func_body(loan->caller));
    /* This source walk has not yet collected the locals that receive the
     * loan, so it may use only the span's proved-before-call ordering.  A
     * scope or after-last-use answer with an empty carrier set would hide a
     * real mutation after the returned loan (the consumer walk owns that
     * stronger lifetime proof). */
    span.scope = SIZE_MAX;
    span.uses_listed = false;
    bool admitted = true;
    bool local_owned_source = false;
    for (size_t at = 0; at < count && admitted; at++) {
        ASTNode *value = queue[at];
        SemanticPublishedValue published = semantic_param_publication_value(
            store->ctx, value);
        if (!published.ok) { admitted = false; break; }
        /* A local can acquire a ref formal's backing after its declaration.
         * Following only the declaration initializer loses that established
         * relation (for example, a projection filled on one branch).  The
         * backing-frame owner already proves both the current local identity
         * and that it carries exactly one formal, so continue from that
         * formal instead of reconstructing reaching definitions here. */
        size_t backing_formal = SIZE_MAX;
        if (function_param_flow_value_backing_formal_current(store->ctx,
                loan->caller, value, &backing_formal)) {
            *independent_source = false;
            FuncParam *param = backing_formal < ast_func_param_count(loan->caller)
                ? ast_func_param(loan->caller, backing_formal) : NULL;
            unsigned source_effects = SLOT_PARAM_SUMMARY_NONE;
            bool source_ready = param != NULL &&
                function_param_flow_formal_outward_effects_current(store,
                    loan->caller, backing_formal, &source_effects);
            if (param == NULL || param->mode != PARAM_MODE_REF ||
                !source_ready ||
                (source_effects & outward_effects) != outward_effects)
                admitted = false;
            continue;
        }
        if (value->type == AST_IDENTIFIER) {
            const ASTNode *root = NULL;
            if (!function_param_flow_loan_storage_root(store, claims, loan->caller, value, &root) || root == NULL) { admitted = false; break; }
            value = (ASTNode *)root;
        }
        if (semantic_param_publication_value_has_static_string_backing(store->ctx, value)) continue;
        if (semantic_loan_copy_landing_satisfied(store->ctx, value)) continue;
        ASTNode *dependency = NULL;
        if (value->type == AST_MEMBER_ACCESS) {
            dependency = returned_loan_nominal_field_source(store, index,
                loan->caller, value, &span);
            if (dependency == NULL)
                dependency = ast_member_object(value);
        }
        else if (value->type == AST_ARRAY_ACCESS) dependency = ast_array_access_array(value);
        else if (value->type == AST_IDENTIFIER) {
            uint32_t binding = semantic_param_publication_binding(store->ctx, value);
            bool formal = false, by_value_formal = false;
            for (size_t p = 0; p < ast_func_param_count(loan->caller); p++) {
                FuncParam *param = ast_func_param(loan->caller, p);
                if (param == NULL || binding == 0 || binding != ast_func_param_stable_id(param)) continue;
                unsigned source_effects = SLOT_PARAM_SUMMARY_NONE;
                bool source_ready =
                    function_param_flow_formal_outward_effects_current(store,
                        loan->caller, p, &source_effects);
                formal = true;
                /* A loan that stays here may borrow a by-value input this
                 * routine leaves unchanged, checked below as a local is. */
                if (param->mode == PARAM_MODE_DEFAULT && outward_effects == 0 &&
                    source_ready) by_value_formal = true;
                else if (param->mode != PARAM_MODE_REF || !source_ready ||
                    (source_effects & outward_effects) != outward_effects)
                    admitted = false;
            }
            if (formal && !by_value_formal) {
                *independent_source = false;
                continue;
            }
            for (size_t i = 0; !formal && i < local_count; i++) {
                if (binding != 0 && binding == local_ids[i]) dependency = ast_let_initializer(locals[i]);
            }
            if ((dependency != NULL || by_value_formal) &&
                !function_param_flow_loan_owner_unchanged(store, claims,
                    loan->caller, binding, NULL, NULL, by_value_formal, false,
                    false, &span)) admitted = false;
            if (dependency == NULL && !by_value_formal) admitted = false;
            if (by_value_formal) *independent_source = false;
            /* A loan that stays here needs only an owner no write reaches. */
            if (outward_effects == 0) continue;
        } else if (value->type == AST_CALL) {
            if (semantic_indexed_string_independent_result(value,
                    store->ctx)) {
                local_owned_source = true;
                continue;
            }
            bool found = false;
            for (size_t c = 0; c < view->call_count; c++) {
                const PendingRefCall *nested = &view->calls[c];
                if (nested->call != value) continue;
                if (!semantic_param_publication_ref_call_current(store->ctx, nested) || nested->caller != loan->caller) { admitted = false; break; }
                size_t formal = 0;
                if (!semantic_param_publication_formal_for_actual(store->ctx,
                        nested->call, nested->ordinal, &formal)) { admitted = false; break; }
                SlotFunctionLookup lookup = {store->ctx, store->program_root};
                unsigned nested_effects = SLOT_PARAM_SUMMARY_NONE;
                if (!function_param_flow_callee_outward_effects_current(
                        &lookup, nested->call, nested->ordinal,
                        &nested_effects)) {
                    admitted = false;
                    break;
                }
                if ((nested_effects & SLOT_PARAM_SUMMARY_RETURN_ESCAPE) == 0)
                    continue;
                found = true;
                bool seen = false;
                for (size_t q = 0; q < count; q++) if (queue[q] == nested->site) seen = true;
                if (seen) { admitted = false; break; }
                if (count >= store->work_budget || count == SIZE_MAX / sizeof(*queue)) { admitted = false; break; }
                ASTNode **grown = realloc(queue, (count + 1) * sizeof(*queue));
                if (grown == NULL) { admitted = false; break; }
                queue = grown; queue[count++] = nested->site;
            }
            if (!found) admitted = false;
            continue;
        } else { admitted = false; break; }
        if (dependency != NULL && admitted) {
            bool seen = false;
            for (size_t q = 0; q < count; q++) if (queue[q] == dependency) seen = true;
            if (seen || count >= store->work_budget || count == SIZE_MAX / sizeof(*queue)) { admitted = false; break; }
            ASTNode **grown = realloc(queue, (count + 1) * sizeof(*queue));
            if (grown == NULL) { admitted = false; break; }
            queue = grown; queue[count++] = dependency;
        }
    }
    if (admitted && local_owned_source) {
        FunctionParamFlowBackingFact *result =
            function_param_flow_declared_result_frame_current(store,
                loan->call, NULL);
        if (result == NULL) {
            admitted = false;
        } else {
            /* A direct ref-return can transfer this caller-owned source at
             * its final destination.  Once the callee's declared result is
             * itself carried through another call, the outer boundary no
             * longer owns that move; keep the existing copy cut.  The
             * declared-result frame owns this dependency identity. */
            for (size_t i = 0; admitted && i < result->node_count; i++)
                if (result->nodes[i].result_callee_id != 0)
                    admitted = false;
        }
    }
    function_param_flow_loan_span_release(&span);
    free(queue);
    return admitted && !store->failed;
}
