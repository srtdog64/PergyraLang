#include "indexed_string_borrow_owner_shared.h"

/* Whether a String whose source no owner names may be an element of `array`,
 * or, without one, an element a Slice lends. A view does not say whose its
 * elements are: the owner may be a formal beside it or a local of a caller.
 * A field, an Option payload and a collection element hold a copy already,
 * a declared callee's result is judged at its own call, and a String formal
 * is its caller's text. What is left passes a value on unchanged:
 * ToString(String), the default of `??` or of an unwrap, and a local bound
 * to one of these. */
bool
indexed_string_may_name_element(ASTNode *expression, const Symbol *array,
    SemanticContext *ctx, size_t depth)
{
    if (expression == NULL) return false;
    if (depth == 0) return true;
    uint32_t storage = collection_storage_source_id(array);
    if (expression->type == AST_ARRAY_ACCESS) {
        PublishedNode *lender = publication_node(ctx->function_param_publications,
            ast_array_access_array(expression), false);
        if (lender != NULL && lender->value_present && type_is_constructed_named(lender->value_type, "Slice"))
            return true;
        if (array == NULL) return false;
        Symbol *base = identifier_symbol(ast_array_access_array(expression), ctx);
        return symbol_is_string_array(base) && collection_storage_source_id(base) == storage;
    }
    if (expression->type == AST_BINARY)
        return ast_binary_operator(expression).type == TOKEN_COALESCE
            && indexed_string_may_name_element(ast_binary_right(expression), array, ctx, depth - 1);
    if (expression->type == AST_CALL) {
        if (ast_call_semantic_callee_declared_callable(expression)
            || semantic_indexed_string_independent_result(expression, ctx)) return false;
        for (size_t i = 0; i < ast_call_arg_count(expression); i++) {
            ASTNode *argument = ast_call_argument(expression, i);
            PublishedNode *row = publication_node(ctx->function_param_publications, argument, false);
            if (row != NULL && row->string_value
                && indexed_string_may_name_element(argument, array, ctx, depth - 1)) return true;
        }
        return false;
    }
    if (expression->type != AST_IDENTIFIER) return false;
    Symbol *text = identifier_symbol(expression, ctx);
    if (text != NULL && text->indexed_string_view_element) return true;
    if (text == NULL || array == NULL || text->indexed_string_borrow_source_syntax_id == 0) return false;
    if (text->indexed_string_borrow_source_syntax_id != INDEXED_STRING_BORROW_UNKNOWN_SOURCE)
        return text->indexed_string_borrow_source_syntax_id == storage;
    PublishedNode *let = publication_node_by_id(ctx->function_param_publications, text->decl_syntax_id);
    if (let == NULL || let->node == NULL || let->node->type != AST_LET_DECL) return false;
    return ast_let_is_mutable(let->node)
        || indexed_string_may_name_element(ast_let_initializer(let->node), array, ctx, depth - 1);
}

void
indexed_string_borrow_argument(ASTNode *expression,
    ASTNode *call, ASTNode *callee, size_t ordinal, bool constructor,
    SemanticContext *ctx, IndexedStringStoreCopy *copy)
{
    uint32_t source_id = INDEXED_STRING_BORROW_UNKNOWN_SOURCE;
    if (ctx == NULL || ctx->current_function_decl == NULL) return;
    bool refusal_tail_current =
        semantic_loan_copy_landing_refusal_tail_current(ctx);
    /* A first exact store refusal owns the diagnostic. After its tail moves
     * to another routine, only that routine's first proven store becomes a
     * seed. The program-point owner later expands the seed across its bounded
     * contiguous store run; checking every later store here would cross an
     * intervening-statement ownership boundary. Non-store callers retain the
     * old fail-fast boundary. */
    if (!refusal_tail_current && (copy == NULL
            || semantic_formal_string_store_landing_current_routine_seeded(ctx)))
        return;
    bool current = semantic_indexed_string_borrow_source_current(expression, ctx, &source_id);
    IndexedStringDefinitionRecord definition_use =
        semantic_indexed_string_definition_record_use(ctx, expression, call, ordinal);
    if (definition_use == INDEXED_STRING_DEFINITION_FAILED) {
        semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE,
            PGY_CAUSE_BORROW_ESCAPE, PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
            expression, "A String use has no exact current definition receipt");
        return;
    }
    /* A current aggregate-member carrier may deep-release all of its String
     * elements. Before its first ordinary store withdraws that premise,
     * record the exact call as a copy candidate. Selection is deliberately
     * deferred until the aggregate requirement and all caller moves are
     * sealed: an irreparably reused caller value must not trigger speculative
     * landing rounds inside its callee. `source_id == 0` is not enough to
     * grant transfer because it also describes scalar default parameters. */
    if (copy != NULL && call != NULL && callee == NULL && !constructor
        && ordinal == 1) {
        ASTNode *receiver = ast_call_argument(call, 0);
        uint32_t owned_producer = 0;
        bool owned_call_result =
            semantic_collection_owned_string_call_result(
                expression, ctx, &owned_producer)
            && owned_producer != 0;
        bool independent_result =
            semantic_indexed_string_independent_result(expression, ctx);
        if (receiver != NULL && receiver->type == AST_IDENTIFIER
            && !owned_call_result && !independent_result
            && !indexed_string_path_rooted_in_caller_parameter(
                expression, ctx)
            && semantic_collection_owned_element_member_push_provisional(
                receiver, ctx)
            && !semantic_formal_string_store_landing_value_copy(
                call, ctx)) {
            if (!semantic_formal_string_store_landing_record_member_value_copy_candidate(
                    ctx, call)) {
                semantic_error(ctx, expression,
                    "Aggregate member String copy candidate recording failed");
            }
            return;
        }
    }
    uint32_t independent_producer = 0;
    bool independent_push = source_id == 0 && copy != NULL && call != NULL
        && expression != NULL && callee == NULL && !constructor && ordinal == 1
        && semantic_collection_owned_string_call_result(
            expression, ctx, &independent_producer)
        && independent_producer != 0;
    if (independent_push) {
        /* Returned Arrays have an additional provisional all-elements-owned
         * plan.  Record it when applicable, but the independently produced
         * String itself already has the typed source receipt needed by the
         * general ArrayPush route.  A borrowed-element receiver cannot adopt
         * that owned result.  Select one value-copy landing unless this is
         * already the compiler-inserted independent Clone from that landing;
         * otherwise the call would pass without either an owned or a shallow
         * effect receipt. */
        (void)semantic_formal_string_store_landing_record_owned_array_candidate(
            ctx, call);
        bool value_copy_landed =
            semantic_formal_string_store_landing_value_copy(call, ctx);
        ASTNode *receiver = ast_call_argument(call, 0);
        bool parameter_receiver = false;
        bool parameter_landing = value_copy_landed
            && semantic_collection_owned_string_parameter_push_admit(
                call, receiver, ctx,
                &parameter_receiver);
        bool member_landing = value_copy_landed
            && (semantic_collection_owned_element_member_push_provisional(
                    receiver, ctx)
                || semantic_formal_string_store_landing_member_value_copy_selected(
                    call, ctx));
        bool landed_copy_current = value_copy_landed
            && ast_call_compiler_builtin(expression)
            && ast_call_arg_count(expression) == 1
            && ast_call_argument(expression, 0) != NULL
            && ast_call_argument(expression, 0)->type == AST_IDENTIFIER
            && receiver != NULL && receiver->type == AST_IDENTIFIER
            && semantic_collection_owned_string_push_admissible(
                receiver, ctx);
        /* The compiler-inserted Clone is already the exact independent
         * producer consumed by the general ArrayPush effect receipt.  A
         * private-push receipt would duplicate that authority and, because
         * it validates only the pre-copy shallow effect, would spuriously
         * refine the same call into a second store contract on replay. */
        if (value_copy_landed && !landed_copy_current
            && !parameter_landing && !member_landing) {
            if (parameter_receiver)
                return;
            uint32_t receiver_binding_id = receiver != NULL
                && receiver->type == AST_IDENTIFIER
                ? ast_identifier_binding_syntax_id(receiver) : 0;
            IndexedStringPushRecord recorded =
                semantic_indexed_string_record_private_push(ctx, call,
                    expression, receiver, receiver_binding_id);
            if (recorded != INDEXED_STRING_PUSH_RECORDED) {
                semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE,
                    PGY_CAUSE_BORROW_ESCAPE,
                    PGY_FIX_USE_MOVE_OR_RETAIN_BINDING, expression,
                    "A landed String copy has no exact private-push receipt");
                return;
            }
        }
        if (!semantic_collection_owned_string_push_admissible(
                ast_call_argument(call, 0), ctx)
            && !landed_copy_current) {
            copy->wanted = true;
        }
        return;
    }
    if (source_id == 0) return;
    /* A shallow store has no callee that can prove non-retention, so a next
     * analysis copies the String; this also covers a borrowed formal whose
     * payload owner is in the caller's frame. */
    if (call == NULL && callee == NULL
        && source_id != INDEXED_STRING_BORROW_UNKNOWN_SOURCE) {
        bool selected = semantic_loan_copy_landing_select_string(ctx, expression);
        if (!selected)
            semantic_error(ctx, expression, "String copy landing selection failed");
        if (selected)
            semantic_loan_copy_landing_error_with_hints(ctx,
                PGY_CODE_SEM_BORROW_ESCAPE, PGY_CAUSE_BORROW_ESCAPE,
                PGY_FIX_USE_MOVE_OR_RETAIN_BINDING, expression,
                "A borrowed String element cannot be retained beyond its Array owner without a copy");
        if (selected) semantic_loan_copy_landing_refusal_tail_seal(ctx);
        return;
    }
    /* What keeps a text it read through a view keeps a copy of it. */
    if ((constructor || (call == NULL && callee == NULL))
        && indexed_string_may_name_element(expression, NULL, ctx, 8)) {
        (void)indexed_string_store_unproven(expression, call, callee, ordinal, constructor, false,
            refusal_tail_current, NULL, ctx, NULL);
        return;
    }
    bool named = !constructor && callee != NULL && callee->type == AST_FUNC_DECL
        && ast_func_body(callee) != NULL && !callee->is_async_decl
        && ast_call_semantic_callee_declared_callable(call)
        && ast_call_semantic_callee_decl_id(call) == ast_node_stable_id(callee)
        && ast_call_semantic_callee_value_binding_id(call) == 0;
    /* A field or element path rooted at a default or ref parameter is caller
     * storage: no local owner holds it and this call cannot release it, as
     * with a String parameter. A declared callee's own checks govern what it
     * retains. Builtin stores still prove their element source below. */
    if (named && source_id == INDEXED_STRING_BORROW_UNKNOWN_SOURCE &&
        (expression->type == AST_MEMBER_ACCESS || expression->type == AST_ARRAY_ACCESS)) {
        if (indexed_string_path_rooted_in_caller_parameter(expression, ctx))
            return;
    }
    for (Scope *scope = ctx->scope; scope != NULL; scope = scope->kind == SCOPE_FUNCTION ? NULL : scope->parent) {
        for (size_t i = 0; i < scope->symbol_count; i++) {
            Symbol *owner = scope->symbols[i];
            /* A String of unknown source may be an element of any List<String>
             * in scope, which ListSet or ListRemove frees. */
            if (source_id == INDEXED_STRING_BORROW_UNKNOWN_SOURCE
                && symbol_is_string_list(owner)) {
                if (!indexed_string_store_unproven(expression, call, callee,
                        ordinal, constructor, named, refusal_tail_current,
                        NULL, ctx, copy))
                    return;
                continue;
            }
            if (!symbol_is_string_array(owner)
                || (source_id != INDEXED_STRING_BORROW_UNKNOWN_SOURCE
                    && collection_storage_source_id(owner) != source_id)) continue;
            PgyCollectionOwnershipFact *fact = (PgyCollectionOwnershipFact *)
                semantic_collection_ownership_fact_find(ctx,
                    ast_node_stable_id(ctx->current_function_decl), owner->decl_syntax_id);
            if (owner->is_consumed || (fact != NULL &&
                fact->disposition != PGY_COLLECTION_DISPOSITION_LIVE)) {
                bool reserved = false;
                if (!semantic_indexed_string_borrow_deferred_release_current(ctx,
                        owner->decl_syntax_id, collection_storage_source_id(owner), &reserved)) {
                    semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE,
                        PGY_CAUSE_BORROW_ESCAPE, PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
                        expression, "A deferred Array release has no current String element source");
                    return;
                }
                if (!reserved) continue;
            }
            /* An inout Array<String> formal has no local ownership fact, and
             * its caller's Array may own the elements: an owned ArraySet or
             * ArrayPop on the formal frees one, as the loan release in
             * indexed_string_borrow_records.c already assumes. An element read
             * from it that crosses into storage is copied there, as for a
             * List<String>. One handed to a declared callee is lent, when the
             * callee's summary and the loan proof admit it, or copied. */
            if (fact == NULL && owner->is_parameter
                && owner->param_mode == PARAM_MODE_MUT_REF
                && (source_id != INDEXED_STRING_BORROW_UNKNOWN_SOURCE
                    || indexed_string_may_name_element(expression, owner, ctx, 8))) {
                if (named && semantic_param_publication_pending(ctx)
                    && semantic_indexed_string_named_call_record_lent(ctx,
                        expression, call, callee, ordinal, owner->decl_syntax_id))
                    continue;
                if (!indexed_string_store_unproven(expression, call, callee,
                        ordinal, constructor, named, refusal_tail_current,
                        NULL, ctx, copy))
                    return;
                continue;
            }
            if (fact == NULL || fact->element_ownership ==
                    PGY_STRING_ARRAY_BORROWED_ELEMENTS) continue;
            if (source_id == INDEXED_STRING_BORROW_UNKNOWN_SOURCE
                && semantic_param_publication_pending(ctx) && call != NULL
                && expression != NULL && expression->type == AST_MEMBER_ACCESS
                && semantic_indexed_string_field_record(ctx, expression, call, ordinal)) return;
            if (source_id == INDEXED_STRING_BORROW_UNKNOWN_SOURCE
                && semantic_param_publication_pending(ctx) && expression != NULL
                && call != NULL && callee == NULL && !constructor && ordinal == 1) {
                ASTNode *receiver = ast_call_argument(call, 0);
                IndexedStringPushRecord decision = semantic_indexed_string_record_private_push(
                    ctx, call, expression, receiver, owner->decl_syntax_id);
                if (decision == INDEXED_STRING_PUSH_RECORDED) return;
                if (decision == INDEXED_STRING_PUSH_FAILED) {
                    semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE,
                        PGY_CAUSE_BORROW_ESCAPE, PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
                        expression, "A private String push lacks an exact current source receipt");
                    return;
                }
                /* A control-dependent named String with no private source
                 * receipt is copied at this exact store.  The definition
                 * recipe establishes the candidate identity; the owned push
                 * keeps the copy decision at the collection boundary instead
                 * of cloning every reaching definition. */
                if (definition_use == INDEXED_STRING_DEFINITION_RECORDED &&
                    semantic_indexed_string_definition_assignment_use_candidate(
                        ctx, expression, call, ordinal)) {
                    /* The definition recipe is only a candidate until the
                     * publication/flow owners have finished.  Keep the
                     * source AST unchanged in this round and let the landing
                     * plan replay this exact store as an owned push. */
                    if (!semantic_formal_string_store_landing_select_owned(
                            ctx, call)) {
                        semantic_error(ctx, expression,
                            "Owned String push landing selection failed");
                        return;
                    }
                    semantic_loan_copy_landing_error_with_hints(ctx,
                        PGY_CODE_SEM_BORROW_ESCAPE,
                        PGY_CAUSE_BORROW_ESCAPE,
                        PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
                        expression,
                        "A control-dependent String store is replayed as an owned copy");
                    return;
                }
            }
            if (source_id == INDEXED_STRING_BORROW_UNKNOWN_SOURCE
                && semantic_param_publication_pending(ctx) && expression != NULL) {
                FunctionParamPublicationStore *store = ctx->function_param_publications;
                PublishedNode *row = publication_node(store, expression, false);
                PublishedNode *let = expression->type == AST_IDENTIFIER
                    ? publication_node_by_id(store, ast_identifier_binding_syntax_id(expression)) : NULL;
                bool provisional = (expression->type == AST_CALL
                    && ast_call_semantic_callee_declared_callable(expression)
                    && ast_call_semantic_callee_decl_id(expression) != 0)
                    || (let != NULL && let->indexed_string_let.present);
                if (provisional && current && row != NULL &&
                    row->value_type == TYPE_STRING && row->id != 0 &&
                    row->id == ast_node_stable_id(expression) &&
                    row->indexed_string_source_id == INDEXED_STRING_BORROW_UNKNOWN_SOURCE &&
                    (let == NULL || !let->indexed_string_let.present ||
                        (let->indexed_string_let.available && row->indexed_string_let.present))) {
                    (void)semantic_indexed_string_definition_protect_use(ctx,
                        expression, call, ordinal, false);
                    if (store->indexed_string_shallow_retention_count == SIZE_MAX) {
                        semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE,
                            PGY_CAUSE_BORROW_ESCAPE, PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
                            expression, "A shallow String store has no current typed source receipt");
                        return;
                    }
                    if (!row->indexed_string_shallow_retention) {
                        row->indexed_string_shallow_retention = true;
                        store->indexed_string_shallow_retention_count++;
                    }
                    return;
                }
                /* Only a withdrawn initializer with a typed replacement enters
                 * the definition proof ahead of the old nonowner exclusion. */
                if (let != NULL && let->indexed_string_let.present &&
                    !let->indexed_string_let.available &&
                    definition_use == INDEXED_STRING_DEFINITION_RECORDED &&
                    semantic_indexed_string_definition_protect_use(ctx, expression,
                        call, ordinal, true)) {
                    if (row == NULL || row->node != expression ||
                        row->id != ast_node_stable_id(expression) || !row->value_present ||
                        !row->string_value || !type_equals(row->value_type, TYPE_STRING) ||
                        !row->indexed_string_source_present ||
                        row->indexed_string_source_id != INDEXED_STRING_BORROW_UNKNOWN_SOURCE ||
                        store->indexed_string_shallow_retention_count == SIZE_MAX) {
                        semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE,
                            PGY_CAUSE_BORROW_ESCAPE, PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
                            expression, "A shallow String store has no current definition candidate");
                        return;
                    }
                    if (!row->indexed_string_shallow_retention) {
                        row->indexed_string_shallow_retention = true;
                        store->indexed_string_shallow_retention_count++;
                    }
                    return;
                }
                if (current && call != NULL &&
                    semantic_indexed_string_nonowner_record(ctx, owner, expression, call, ordinal)) continue;
                if (current && call != NULL &&
                    definition_use == INDEXED_STRING_DEFINITION_RECORDED &&
                    row != NULL && row->node == expression &&
                    row->id == ast_node_stable_id(expression) && row->value_present &&
                    row->string_value && type_equals(row->value_type, TYPE_STRING) &&
                    row->indexed_string_source_present &&
                    row->indexed_string_source_id == INDEXED_STRING_BORROW_UNKNOWN_SOURCE &&
                    semantic_indexed_string_definition_protect_option_use(ctx,
                        expression, call, ordinal)) {
                    if (store->indexed_string_shallow_retention_count == SIZE_MAX) {
                        semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE,
                            PGY_CAUSE_BORROW_ESCAPE, PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
                            expression, "A shallow String store has no current Option source receipt");
                        return;
                    }
                    if (!row->indexed_string_shallow_retention) {
                        row->indexed_string_shallow_retention = true;
                        store->indexed_string_shallow_retention_count++;
                    }
                    return;
                }
                if (provisional) {
                    /* A call result whose source receipt is still unknown at
                     * a concrete Array<String> store needs one exact value
                     * copy, not every carrier through which the surrounding
                     * aggregate later flows. The next fixed-point round wraps
                     * this expression in Clone and rechecks the ordinary
                     * owned-element transition. */
                    bool selected = copy != NULL && call != NULL
                        && callee == NULL && !constructor
                        && !semantic_loan_copy_landing_satisfied(
                            ctx, expression)
                        && semantic_loan_copy_landing_select_string(
                            ctx, expression);
                    if (selected) {
                        semantic_loan_copy_landing_error_with_hints(ctx,
                            PGY_CODE_SEM_BORROW_ESCAPE,
                            PGY_CAUSE_BORROW_ESCAPE,
                            PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
                            expression,
                            "A provisional String store result is replayed as one exact owned copy");
                        semantic_loan_copy_landing_refusal_tail_seal(ctx);
                        return;
                    }
                    semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE,
                        PGY_CAUSE_BORROW_ESCAPE, PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
                        expression, "A shallow String store has no current typed source receipt");
                    return;
                }
            }
            if (named && source_id != INDEXED_STRING_BORROW_UNKNOWN_SOURCE) {
                if (!semantic_array_storage_record_pending_payload(ctx, owner, call, callee, ordinal) ||
                    !semantic_array_storage_record_pending_call_consumer(ctx, owner, call, ordinal)) {
                    semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE,
                        PGY_CAUSE_BORROW_ESCAPE, PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
                        expression, "String element handoff has no current source-lifetime receipt");
                    fact->return_elements_owned = false;
                    fact->member_move_elements_current = false;
                }
            } else if (!indexed_string_store_unproven(expression, call, callee,
                    ordinal, constructor, named, refusal_tail_current, fact,
                    ctx, copy))
                return;
        }
    }
}
