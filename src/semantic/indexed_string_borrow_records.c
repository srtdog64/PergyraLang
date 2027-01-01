#include "indexed_string_borrow_owner_shared.h"

void
semantic_indexed_string_borrow_call_argument(ASTNode *expression,
    ASTNode *call, ASTNode *callee, size_t ordinal, bool constructor,
    SemanticContext *ctx)
{
    indexed_string_borrow_argument(expression, call, callee, ordinal, constructor, ctx, NULL);
}

void
semantic_indexed_string_borrow_return_value(ASTNode *expression,
    ASTNode *return_stmt, SemanticContext *ctx)
{
    uint32_t source_id = INDEXED_STRING_BORROW_UNKNOWN_SOURCE;
    bool current = semantic_indexed_string_borrow_source_current(
        expression, ctx, &source_id);
    if (current && source_id == 0)
        return;
    /* An exact nonzero source is still governed by the existing Array-owner
     * transfer/copy rule. The definition recipe exists only for the UNKNOWN
     * join produced by several local replacements; intercepting an exact loan
     * here would duplicate the established last-use transfer decision. */
    if (current && source_id != INDEXED_STRING_BORROW_UNKNOWN_SOURCE) {
        indexed_string_borrow_argument(
            expression, NULL, NULL, 0, false, ctx, NULL);
        return;
    }
    IndexedStringDefinitionRecord definition_use =
        semantic_indexed_string_definition_record_return(
            ctx, expression, return_stmt);
    if (definition_use == INDEXED_STRING_DEFINITION_FAILED) {
        semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE,
            PGY_CAUSE_BORROW_ESCAPE, PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
            expression,
            "A returned String has no exact current definition receipt");
        return;
    }
    if (definition_use == INDEXED_STRING_DEFINITION_RECORDED
        && semantic_param_publication_pending(ctx)) {
        FunctionParamPublicationStore *store =
            ctx->function_param_publications;
        PublishedNode *row = publication_node(store, expression, false);
        if (row == NULL || row->node != expression ||
            row->id != ast_node_stable_id(expression) ||
            !row->value_present || row->meta || !row->string_value ||
            !type_equals(row->value_type, TYPE_STRING) ||
            !row->indexed_string_source_present ||
            store->indexed_string_shallow_retention_count == SIZE_MAX) {
            semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE,
                PGY_CAUSE_BORROW_ESCAPE,
                PGY_FIX_USE_MOVE_OR_RETAIN_BINDING, expression,
                "A returned String has no current definition candidate");
            return;
        }
        if (!row->indexed_string_shallow_retention) {
            row->indexed_string_shallow_retention = true;
            store->indexed_string_shallow_retention_count++;
        }
        return;
    }
    indexed_string_borrow_argument(
        expression, NULL, NULL, 0, false, ctx, NULL);
}

void
semantic_indexed_string_borrow_push_argument(ASTNode *expression,
    ASTNode *call, SemanticContext *ctx, bool *copy_landing)
{
    IndexedStringStoreCopy copy = {.refuse = false};
    indexed_string_borrow_argument(expression, call, NULL, 1, false, ctx, &copy);
    if (copy_landing != NULL) *copy_landing = copy.wanted;
}

void
semantic_indexed_string_borrow_set_argument(ASTNode *expression,
    ASTNode *call, SemanticContext *ctx, bool *copy_wanted)
{
    IndexedStringStoreCopy copy = {.refuse = true};
    indexed_string_borrow_argument(expression, call, NULL, 2, false, ctx, &copy);
    if (copy_wanted != NULL) *copy_wanted = copy.wanted;
}

bool
semantic_indexed_string_borrow_initialize_binding(
    Symbol *binding, ASTNode *declaration, ASTNode *initializer, SemanticContext *ctx)
{
    Symbol *source;
    if (binding == NULL)
        return false;
    if (type_is_constructed_named(binding->type, "Array")) {
        binding->collection_storage_source_syntax_id =
            binding->decl_syntax_id;
        source = identifier_symbol(initializer, ctx);
        if (source != NULL &&
            type_is_constructed_named(source->type, "Array")) {
            uint32_t source_id = collection_storage_source_id(source);
            if (source_id != 0)
                binding->collection_storage_source_syntax_id = source_id;
        }
    }
    if (type_equals(binding->type, TYPE_STRING)) {
        binding->indexed_string_borrow_source_syntax_id =
            borrow_source_for_expression(initializer, ctx);
        binding->indexed_string_view_element =
            indexed_string_may_name_element(initializer, NULL, ctx, 8);
        binding->indexed_string_borrow_invalidated = false;
        binding->indexed_string_call_release_head = 0;
        if (semantic_indexed_string_definition_record_birth(ctx, binding,
                declaration, initializer) == INDEXED_STRING_DEFINITION_FAILED) return false;
        if (semantic_param_publication_pending(ctx)
            && semantic_param_publication_local_fact_after_borrow_refusals(
                ctx, ctx->diagnostic_count)
            && ctx->current_function_decl != NULL
            && binding->indexed_string_borrow_source_syntax_id == INDEXED_STRING_BORROW_UNKNOWN_SOURCE) {
            uint32_t binding_id = binding->decl_syntax_id;
            uint32_t initializer_id = ast_node_stable_id(initializer);
            uint32_t caller_id = ast_node_stable_id(ctx->current_function_decl);
            PublishedNode *value = publication_node(ctx->function_param_publications, initializer, false);
            bool named = initializer != NULL && (
                (initializer->type == AST_CALL
                    && ast_call_semantic_callee_declared_callable(initializer)
                    && ast_call_semantic_callee_decl_id(initializer) != 0)
                || (initializer->type == AST_IDENTIFIER && value != NULL
                    && value->indexed_string_let.present));
            if (!named) return true;
            if (declaration == NULL || declaration->type != AST_LET_DECL
                || ast_let_initializer(declaration) != initializer || binding_id == 0
                || binding_id != ast_node_stable_id(declaration) || initializer_id == 0
                || caller_id == 0 || value == NULL || !value->value_present
                || value->value_shape != initializer->type || value->value_type != TYPE_STRING)
                return false;
            PublishedNode *row = publication_node(ctx->function_param_publications, declaration, true);
            if (row == NULL) return false;
            IndexedStringLetLineage *lineage = &row->indexed_string_let;
            if (lineage->present) return lineage->declaration == declaration
                && lineage->initializer == initializer
                && lineage->caller == ctx->current_function_decl
                && lineage->declaration_id == binding_id
                && lineage->initializer_id == initializer_id
                && lineage->caller_id == caller_id
                && lineage->binding_id == binding_id
                && lineage->source_id == binding->indexed_string_borrow_source_syntax_id
                && lineage->initializer_shape == initializer->type
                && lineage->dependent;
            *lineage = (IndexedStringLetLineage){declaration, initializer,
                ctx->current_function_decl, binding_id, initializer_id, caller_id,
                binding_id, binding->indexed_string_borrow_source_syntax_id,
                initializer->type, true, true, true};
        }
    }
    return true;
}

void
semantic_indexed_string_borrow_record_assignment(
    Symbol *binding, ASTNode *value, ASTNode *assignment,
    SemanticContext *ctx)
{
    Symbol *source;
    if (binding == NULL)
        return;
    if (type_is_constructed_named(binding->type, "Array")) {
        uint32_t source_id = ast_node_stable_id(assignment);
        uint32_t current_id = collection_storage_source_id(binding);
        source = identifier_symbol(value, ctx);
        if (source != NULL &&
            type_is_constructed_named(source->type, "Array"))
            source_id = collection_storage_source_id(source);
        binding->collection_storage_source_syntax_id =
            borrow_source_join(current_id, source_id);
        semantic_array_storage_deferred_string_read_assignment(binding, source_id, true, assignment, value, ctx);
        return;
    }
    if (type_equals(binding->type, TYPE_STRING)) {
        if (semantic_indexed_string_definition_record_assignment(ctx, binding,
                assignment, value) == INDEXED_STRING_DEFINITION_FAILED) {
            semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE,
                PGY_CAUSE_BORROW_ESCAPE, PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
                assignment, "A String replacement has no exact definition receipt");
            return;
        }
        uint32_t incoming = borrow_source_for_expression(value, ctx);
        binding->indexed_string_borrow_source_syntax_id = borrow_source_join(
            binding->indexed_string_borrow_source_syntax_id, incoming);
        binding->indexed_string_view_element |=
            indexed_string_may_name_element(value, NULL, ctx, 8);
        if (semantic_param_publication_pending(ctx)) {
            PublishedNode *let = publication_node_by_id(ctx->function_param_publications,
                binding->decl_syntax_id);
            if (let != NULL && let->indexed_string_let.present)
                let->indexed_string_let.available = false;
        }
        semantic_array_storage_deferred_string_read_assignment(binding, incoming, false, assignment, value, ctx);
    }
}

static void
indexed_string_borrow_invalidate_owner_source(
    ASTNode *receiver, SemanticContext *ctx, bool owner_release)
{
    Symbol *owner = identifier_symbol(receiver, ctx);
    uint32_t source_id;
    /* A List<String> owns its String elements too. Its loans carry no
     * storage source of their own (`ListGet` and a for-in binding over a
     * List lend from the unknown source), so its releases retire the unknown
     * loans; its own source id below matches no loan. */
    if ((!symbol_is_string_array(owner) && !symbol_is_string_list(owner)) || ctx == NULL)
        return;
    source_id = collection_storage_source_id(owner);
    if (source_id == 0)
        return;
    if (ctx->in_defer_cleanup
        && !semantic_array_storage_record_deferred_string_read(
            receiver, source_id, owner, false, owner_release, ctx))
        return;
    for (Scope *scope = ctx->scope; scope != NULL; scope = scope->kind == SCOPE_FUNCTION ? NULL : scope->parent) {
        for (size_t i = 0; i < scope->symbol_count; i++) {
            Symbol *candidate = scope->symbols[i];
            if (candidate != NULL && type_equals(candidate->type, TYPE_STRING) &&
                (source_id == INDEXED_STRING_BORROW_UNKNOWN_SOURCE
                 || candidate->indexed_string_borrow_source_syntax_id ==
                        INDEXED_STRING_BORROW_UNKNOWN_SOURCE
                 || candidate->indexed_string_borrow_source_syntax_id ==
                        source_id)) {
                candidate->indexed_string_borrow_invalidated = true;
            }
        }
    }
}

void
semantic_indexed_string_borrow_invalidate_deep_drop(
    ASTNode *receiver, SemanticContext *ctx)
{
    indexed_string_borrow_invalidate_owner_source(receiver, ctx, true);
}

void
semantic_indexed_string_borrow_invalidate_owned_element(
    ASTNode *receiver, SemanticContext *ctx)
{
    indexed_string_borrow_invalidate_owner_source(receiver, ctx, false);
}

bool
semantic_indexed_string_borrow_validate_use(
    Symbol *binding, ASTNode *use, SemanticContext *ctx)
{
    if (binding != NULL && type_equals(binding->type, TYPE_STRING)
        && !semantic_array_storage_record_deferred_string_read(use, binding->indexed_string_borrow_source_syntax_id,
            binding, false, false, ctx)) return false;
    if (binding != NULL && type_equals(binding->type, TYPE_STRING)
        && !binding->indexed_string_borrow_invalidated
        && !semantic_indexed_string_borrow_record_call_release_read(binding, use, ctx))
        return false;
    if (binding == NULL ||
        binding->indexed_string_borrow_source_syntax_id == 0 ||
        !binding->indexed_string_borrow_invalidated)
        return true;
    bool selected_independent = false;
    if (binding->indexed_string_borrow_source_syntax_id ==
            INDEXED_STRING_BORROW_UNKNOWN_SOURCE)
        selected_independent =
            semantic_indexed_string_definition_select_independent_storage(
                ctx, binding->decl_syntax_id);
    if (selected_independent) {
        semantic_loan_copy_landing_error_with_hints(ctx,
            PGY_CODE_SEM_BORROW_ESCAPE, PGY_CAUSE_BORROW_ESCAPE,
            PGY_FIX_USE_MOVE_OR_RETAIN_BINDING, use,
            "An ambiguous String loan that survives an owned Array replacement is copied at each reaching definition");
        semantic_loan_copy_landing_refusal_tail_seal(ctx);
        return false;
    }
    semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE,
        PGY_CAUSE_BORROW_ESCAPE, PGY_FIX_USE_MOVE_OR_RETAIN_BINDING, use,
        "String '%s' borrows an Array or List element that was replaced or released.\n"
        "Reason:\n"
        "- an owned ArraySet, ArrayPop, ArrayDropOwnedStrings, ListSet or ListRemove freed a String this loan may name\n"
        "- using the alias afterwards would read freed memory\n"
        "Fix:\n"
        "- copy the String with Concat(\"\", value) before the release\n"
        "- or read the alias before the element is replaced or released",
        binding->name != NULL ? binding->name : "<string>");
    return false;
}
