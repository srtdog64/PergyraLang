#include "indexed_string_borrow_owner_shared.h"

bool
symbol_is_string_array(const Symbol *symbol)
{
    Type *element;
    if (symbol == NULL ||
        !type_is_constructed_named(symbol->type, "Array") ||
        type_constructed_arg_count(symbol->type) != 1)
        return false;
    element = type_constructed_arg(symbol->type, 0);
    return element != NULL && type_equals(element, TYPE_STRING);
}

/* A List<String> owns its String elements: ListSet frees the one it
 * replaces and ListRemove the one it removes. Its loans carry the unknown
 * source (decision 2026-11-20_list_string_release_retires_unknown_loans). */
bool
symbol_is_string_list(const Symbol *symbol)
{
    Type *element;
    if (symbol == NULL ||
        !type_is_constructed_named(symbol->type, "List") ||
        type_constructed_arg_count(symbol->type) != 1)
        return false;
    element = type_constructed_arg(symbol->type, 0);
    return element != NULL && type_equals(element, TYPE_STRING);
}

uint32_t
collection_storage_source_id(const Symbol *symbol)
{
    if (symbol == NULL)
        return 0;
    if (symbol->collection_storage_source_syntax_id != 0)
        return symbol->collection_storage_source_syntax_id;
    return symbol->decl_syntax_id;
}

Symbol *
identifier_symbol(ASTNode *node, SemanticContext *ctx)
{
    if (node == NULL || ctx == NULL || node->type != AST_IDENTIFIER)
        return NULL;
    /* This query also runs inside value publication. The expression lookup
     * re-enters that issuer; read the already-typed binding without publishing. */
    Symbol *binding = scope_lookup(ctx->scope, ast_identifier_name(node));
    return binding != NULL && binding->decl_syntax_id != 0
        && binding->decl_syntax_id == ast_identifier_binding_syntax_id(node)
        ? binding : NULL;
}

bool
indexed_string_path_rooted_in_caller_parameter(ASTNode *expression,
    SemanticContext *ctx)
{
    if (expression == NULL
        || (expression->type != AST_MEMBER_ACCESS
            && expression->type != AST_ARRAY_ACCESS))
        return false;
    ASTNode *root = expression;
    while (root != NULL
        && (root->type == AST_MEMBER_ACCESS
            || root->type == AST_ARRAY_ACCESS))
        root = root->type == AST_MEMBER_ACCESS
            ? ast_member_object(root) : ast_array_access_array(root);
    Symbol *binding = identifier_symbol(root, ctx);
    ASTNode *routine = ctx != NULL ? ctx->current_function_decl : NULL;
    if (binding == NULL || !binding->is_parameter
        || routine == NULL || routine->type != AST_FUNC_DECL)
        return false;
    for (size_t p = 0; p < ast_func_param_count(routine); p++) {
        FuncParam *param = ast_func_param(routine, p);
        if (param != NULL
            && ast_func_param_stable_id(param) == binding->decl_syntax_id
            && (param->mode == PARAM_MODE_DEFAULT
                || param->mode == PARAM_MODE_REF))
            return true;
    }
    return false;
}

bool semantic_indexed_string_borrow_array_binding_source(const Symbol *binding,
    uint32_t *source_id)
{
    if (source_id == NULL || !symbol_is_string_array(binding)) return false;
    *source_id = collection_storage_source_id(binding);
    return *source_id != 0;
}

bool semantic_indexed_string_borrow_array_receiver_source(ASTNode *receiver,
    SemanticContext *ctx, bool *tracked, uint32_t *source_id)
{
    if (tracked == NULL || source_id == NULL) return false;
    *tracked = false; *source_id = 0;
    if (receiver == NULL || receiver->type != AST_IDENTIFIER) return true;
    Symbol *binding = identifier_symbol(receiver, ctx);
    if (binding == NULL) return false;
    *tracked = symbol_is_string_array(binding);
    return !*tracked || semantic_indexed_string_borrow_array_binding_source(binding, source_id);
}

uint32_t
borrow_source_for_expression(ASTNode *expression, SemanticContext *ctx)
{
    Symbol *source;
    ASTNode *base;
    if (expression == NULL)
        return INDEXED_STRING_BORROW_UNKNOWN_SOURCE;
    if (semantic_indexed_string_independent_result(expression, ctx))
        return 0;
    uint32_t producer = 0;
    if (expression->type == AST_CALL
        && semantic_collection_owned_string_call_result(expression, ctx, &producer))
        return 0;
    if (expression->type == AST_IDENTIFIER) {
        source = identifier_symbol(expression, ctx);
        if (source != NULL && type_equals(source->type, TYPE_STRING))
            return source->indexed_string_borrow_source_syntax_id;
        return INDEXED_STRING_BORROW_UNKNOWN_SOURCE;
    }
    if (expression->type != AST_ARRAY_ACCESS)
        return INDEXED_STRING_BORROW_UNKNOWN_SOURCE;
    base = ast_array_access_array(expression);
    source = identifier_symbol(base, ctx);
    if (!symbol_is_string_array(source))
        return INDEXED_STRING_BORROW_UNKNOWN_SOURCE;
    return collection_storage_source_id(source);
}

uint32_t
borrow_source_join(uint32_t current, uint32_t incoming)
{
    if (current == 0)
        return incoming;
    if (incoming == 0 || current == incoming)
        return current;
    return INDEXED_STRING_BORROW_UNKNOWN_SOURCE;
}

bool
semantic_indexed_string_borrow_publish_source(ASTNode *expression,
    SemanticContext *ctx)
{
    PublishedNode *row = ctx != NULL && ctx->function_param_publications != NULL
        ? publication_node(ctx->function_param_publications, expression, false) : NULL;
    if (row == NULL || !row->value_present) return false;
    if (row->string_value && expression->type == AST_CALL && !publication_call_ready(ctx, row))
        return !row->indexed_string_source_present;
    Symbol *array = identifier_symbol(expression, ctx);
    row->indexed_array_source_present = symbol_is_string_array(array);
    row->indexed_array_source_id = row->indexed_array_source_present
        ? collection_storage_source_id(array) : 0;
    row->indexed_string_source_present = row->string_value;
    row->indexed_string_source_id = row->string_value
        ? borrow_source_for_expression(expression, ctx) : 0;
    if (row->string_value && expression->type == AST_IDENTIFIER
        && row->indexed_string_source_id == INDEXED_STRING_BORROW_UNKNOWN_SOURCE) {
        Symbol *binding = identifier_symbol(expression, ctx);
        PublishedNode *let = binding == NULL ? NULL : publication_node_by_id(
            ctx->function_param_publications, binding->decl_syntax_id);
        if (let != NULL && let->node != NULL && let->node->type == AST_LET_DECL
            && let->indexed_string_let.present)
            row->indexed_string_let = let->indexed_string_let;
    }
    if (row->string_value) {
        bool array_receiver = expression->type == AST_ARRAY_ACCESS;
        Symbol *binding = identifier_symbol(array_receiver ? ast_array_access_array(expression) : expression, ctx);
        if (!semantic_array_storage_record_deferred_string_read(expression, row->indexed_string_source_id,
                binding, array_receiver, false, ctx)) return false;
    }
    return true;
}

bool
semantic_indexed_string_borrow_source_current(ASTNode *expression,
    SemanticContext *ctx, uint32_t *source_id)
{
    if (expression == NULL || source_id == NULL || !publication_generation_ready(ctx))
        return false;
    PublishedNode *row = publication_node(ctx->function_param_publications, expression, false);
    if (row == NULL || row->id == 0 || row->id != ast_node_stable_id(expression)
        || !row->value_present || row->meta || row->value_shape != expression->type
        || !row->string_value || !type_equals(row->value_type, TYPE_STRING)
        || !row->indexed_string_source_present
        || (expression->type == AST_IDENTIFIER
            && row->binding_id != ast_identifier_binding_syntax_id(expression))) return false;
    bool concat = row->indexed_string_source_id == 0 && expression->type == AST_BINARY;
    if (concat && !semantic_indexed_string_independent_result(expression, ctx)) return false;
    if (!concat && semantic_param_publication_inputs_ready(ctx)
        && !semantic_param_publication_value(ctx, expression).ok) return false;
    if (row->indexed_string_source_id == 0 && expression->type == AST_CALL) {
        uint32_t producer = 0;
        if (!semantic_indexed_string_independent_result(expression, ctx)
            && !semantic_collection_owned_string_call_result(expression, ctx, &producer)) return false;
    }
    uint32_t current_source = row->indexed_string_source_id;
    if (current_source == INDEXED_STRING_BORROW_UNKNOWN_SOURCE && expression->type == AST_MEMBER_ACCESS &&
        row->indexed_string_field != NULL && semantic_param_publication_inputs_ready(ctx) &&
        !semantic_indexed_string_field_source_current(ctx, expression, &current_source)) return false;
    if (semantic_param_publication_inputs_ready(ctx)
        && expression->type == AST_IDENTIFIER) {
        if (semantic_indexed_string_definition_selected(ctx, expression))
            return semantic_indexed_string_definition_source_current(ctx,
                expression, source_id);
        const ASTNode *dependency = NULL;
        if (!semantic_indexed_string_borrow_result_dependency_current(
                ctx, expression, &dependency)) return false;
        if (dependency != NULL && !function_param_flow_string_result_source_current(
                ctx, dependency, &current_source)) return false;
    } else if (semantic_param_publication_inputs_ready(ctx)
        && expression->type == AST_CALL
        && current_source == INDEXED_STRING_BORROW_UNKNOWN_SOURCE
        && ast_call_semantic_callee_declared_callable(expression)
        && !function_param_flow_string_result_source_current(ctx, expression, &current_source))
        return false;
    *source_id = current_source;
    return true;
}

/* A store of a String that an owner in scope may free and no owner proves
 * alive: `fact` is that owner's ownership fact for an Array<String>, NULL for
 * a List<String>, which always owns its elements. A builtin store lands an
 * owned copy; a declared callee's final summary decides whether it keeps the
 * String; any other store is copied by the next analysis. Returns false
 * where the walk over owners stops. */
bool
indexed_string_store_unproven(ASTNode *expression, ASTNode *call,
    ASTNode *callee, size_t ordinal, bool constructor, bool named,
    bool refusal_tail_current, PgyCollectionOwnershipFact *fact,
    SemanticContext *ctx, IndexedStringStoreCopy *copy)
{
    bool builtin_store = copy != NULL && call != NULL && callee == NULL
        && !constructor;
    if (builtin_store) {
        copy->wanted = true;
        if (!copy->refuse || !refusal_tail_current) return false;
    }
    /* A declared callee's final summary decides whether it keeps the
     * String; that owner refuses it after Pass 2 if not. */
    if (named && semantic_param_publication_pending(ctx)) {
        if (semantic_indexed_string_named_call_record(ctx, expression, call, callee, ordinal))
            return true;
        semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE,
            PGY_CAUSE_BORROW_ESCAPE, PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
            expression, "A String argument has no current named-call receipt");
        return false;
    }
    /* A retained scalar element invalidates the String lifetime, even
     * though the Array descriptor never escaped. A builtin store's caller
     * lands its copy; elsewhere a next analysis copies the String here. */
    if (fact != NULL) {
        fact->return_elements_owned = false;
        fact->member_move_elements_current = false;
    }
    bool selected = false;
    if (!builtin_store) {
        selected = semantic_loan_copy_landing_select_string(ctx, expression);
        if (!selected)
            semantic_error(ctx, expression, "String copy landing selection failed");
    }
    if (selected)
        semantic_loan_copy_landing_error_with_hints(ctx,
            PGY_CODE_SEM_BORROW_ESCAPE, PGY_CAUSE_BORROW_ESCAPE,
            PGY_FIX_USE_MOVE_OR_RETAIN_BINDING, expression,
            "A String element cannot cross an opaque boundary without a current non-retention proof");
    else
        semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE,
            PGY_CAUSE_BORROW_ESCAPE, PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
            expression, "A String element cannot cross an opaque boundary without a current non-retention proof");
    if (selected) semantic_loan_copy_landing_refusal_tail_seal(ctx);
    return true;
}
