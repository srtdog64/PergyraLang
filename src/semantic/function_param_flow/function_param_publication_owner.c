#include "function_param_publication_owner_shared.h"
bool publication_physical_scalar(const Type *type)
{
    return type != NULL && type->kind == TYPE_KIND_PRIMITIVE &&
        (type == TYPE_INT || type == TYPE_LONG || type == TYPE_FLOAT ||
         type == TYPE_DOUBLE || type == TYPE_BOOL || type == TYPE_DURATION);
}

bool semantic_param_publication_local_fact_after_borrow_refusals(
    const SemanticContext *ctx, size_t diagnostic_start)
{
    if (ctx == NULL || diagnostic_start > ctx->diagnostic_count) return false;
    if (!ctx->has_error) return true;
    bool prior_borrow_error = false;
    for (size_t i = 0; i < diagnostic_start; i++) {
        Diagnostic *diagnostic = ctx->diagnostics[i];
        if (diagnostic == NULL || diagnostic->level != DIAG_ERROR) continue;
        if (diagnostic->code == NULL ||
            strcmp(diagnostic->code, PGY_CODE_SEM_BORROW_ESCAPE) != 0)
            return false;
        prior_borrow_error = true;
    }
    if (!prior_borrow_error) return false;
    for (size_t i = diagnostic_start; i < ctx->diagnostic_count; i++) {
        Diagnostic *diagnostic = ctx->diagnostics[i];
        if (diagnostic != NULL && diagnostic->level == DIAG_ERROR) return false;
    }
    return true;
}
bool semantic_param_publication_begin(SemanticContext *ctx)
{
    if (ctx == NULL || ctx->program_root == NULL || ctx->program_root->type != AST_PROGRAM ||
        ast_node_stable_id(ctx->program_root) == 0 || ctx->function_param_publications != NULL ||
        ctx->function_param_flow_summaries != NULL) return false;
    uint32_t ceiling = ast_stable_id_ceiling(ctx->program_root);
    if (ceiling == 0) return false;
    ctx->function_param_publications = calloc(1, sizeof(*ctx->function_param_publications));
    if (ctx->function_param_publications == NULL) return false;
    ctx->function_param_publications->nodes =
        calloc((size_t)ceiling, sizeof(*ctx->function_param_publications->nodes));
    if (ctx->function_param_publications->nodes == NULL) {
        free(ctx->function_param_publications);
        ctx->function_param_publications = NULL;
        return false;
    }
    ctx->function_param_publications->node_capacity = (size_t)ceiling;
    ctx->function_param_publications->pending = true;
    ctx->function_param_publications->program = ctx->program_root;
    ctx->function_param_publications->program_id = ast_node_stable_id(ctx->program_root);
    ctx->function_param_publications->statement_count = ast_program_statement_count(ctx->program_root);
    return true;
}
static bool publication_generation_replay(const SemanticContext *ctx)
{
    if (ctx == NULL || ctx->function_param_publications == NULL) return false;
    const FunctionParamPublicationStore *store = ctx->function_param_publications;
    return ctx->program_root == store->program && store->program_id != 0 &&
        ast_node_stable_id(ctx->program_root) == store->program_id &&
        ast_program_statement_count(ctx->program_root) == store->statement_count;
}
bool publication_generation_ready(const SemanticContext *ctx)
{
    if (ctx == NULL || ctx->function_param_publications == NULL) return false;
    const FunctionParamPublicationStore *store = ctx->function_param_publications;
    if (store->inputs_ready) {
        if (!store->program_current_at_seal) return false;
        if (!store->verify_currency_memo) return true;
    }
    return publication_generation_replay(ctx);
}
bool semantic_param_publication_ready(const SemanticContext *ctx)
{ return semantic_param_publication_inputs_ready(ctx) && ctx->function_param_publications->finalized; }
PublishedNode *publication_node(FunctionParamPublicationStore *store,
    const ASTNode *node, bool insert)
{
    uint32_t id = ast_node_stable_id(node);
    if (store == NULL || node == NULL || id == 0) return NULL;
    if ((size_t)id >= store->node_capacity) {
        if (!insert) return NULL;
        size_t capacity = store->node_capacity;
        while (capacity <= (size_t)id) {
            size_t step = capacity / 8;
            if (step < 64) step = 64;
            if (capacity > SIZE_MAX - step) return NULL;
            capacity += step;
        }
        if (capacity > SIZE_MAX / sizeof(*store->nodes)) return NULL;
        PublishedNode *rows = realloc(store->nodes,
            capacity * sizeof(*rows));
        if (rows == NULL) return NULL;
        memset(rows + store->node_capacity, 0,
            (capacity - store->node_capacity) * sizeof(*rows));
        store->nodes = rows;
        store->node_capacity = capacity;
    }
    /* Stable identities are the publication generation's dense address
     * space. The store owns the row at that identity. Compiler-owned landing
     * may append identities to the same pending generation, so the one owner
     * extends this array without introducing another lookup authority. */
    PublishedNode *row = &store->nodes[id];
    if (row->id != 0)
        return row->id == id && row->node == node ? row : NULL;
    if (!insert) return NULL;
    row->id = id; row->node = node; store->node_count++; return row;
}
PublishedNode *publication_node_by_id(FunctionParamPublicationStore *store,
    uint32_t id)
{
    if (store == NULL || id == 0 || (size_t)id >= store->node_capacity)
        return NULL;
    return store->nodes[id].id == id ? &store->nodes[id] : NULL;
}
bool semantic_param_publication_begin_value(SemanticContext *ctx, const ASTNode *value)
{
    if (!semantic_param_publication_pending(ctx)) return false;
    PublishedNode *row = publication_node(ctx->function_param_publications, value, true);
    if (row == NULL) return false;
    semantic_param_publication_retire_value(row);
    return true;
}
bool semantic_param_publication_record_selected_callable(SemanticContext *ctx,
    ASTNode *call, ASTNode *decl, const Type *receiver_type)
{
    if (!semantic_param_publication_pending(ctx) || call == NULL ||
        call->type != AST_CALL || decl == NULL || decl->type != AST_FUNC_DECL ||
        ast_node_stable_id(decl) == 0 ||
        ast_call_semantic_callee_decl_id(call) != ast_node_stable_id(decl) ||
        !ast_call_semantic_callee_declared_callable(call)) return false;
    PublishedNode *row = publication_node(ctx->function_param_publications, call, true);
    if (row == NULL || (row->selected_callable != NULL
        && (row->selected_callable != decl
            || row->selected_receiver_type != receiver_type))) return false;
    row->selected_callable = decl;
    row->selected_callable_id = ast_node_stable_id(decl);
    row->selected_receiver_type = receiver_type;
    return true;
}
bool semantic_param_publication_record_value(SemanticContext *ctx, ASTNode *value,
    const Type *type, bool meta)
{
    if (!semantic_param_publication_pending(ctx) || type == NULL || type == TYPE_UNKNOWN ||
        (type->kind == TYPE_KIND_PRIMITIVE && type->name != NULL &&
         (strcmp(type->name, "Unknown") == 0 || strcmp(type->name, "<unknown>") == 0))) return false;
    PublishedNode *row = publication_node(ctx->function_param_publications, value, true);
    if (row == NULL) return false;
    if (row->value_type_name != NULL || row->nominal_result != NULL) {
        char *name = pergyra_strdup(type->name);
        if (name == NULL) return false;
        free(row->value_type_name); row->value_type_name = name;
    }
    /* Category owns source value semantics. Origin separately owns whether
     * this value can escape without a backing loan or fresh copy landing. */
    row->category = (uint32_t)semantic_classify_ownership_type(type, ctx);
    row->value_shape = value->type;
    row->string_value = type_equals(type, TYPE_STRING);
    row->value_type = type;
    bool copy = publication_physical_scalar(type);
    row->value_present = true; row->copy_escape = copy;
    row->physical_scalar = copy;
    row->string_array_type = type_is_constructed_named(type, "Array") &&
        type_equals(type_get_constructed_arg(type, 0), TYPE_STRING) ? type : NULL;
    row->origin_ready = copy || (row->string_value && row->builtin_string_concat);
    if (row->string_value && value->type == AST_STRING &&
        semantic_indexed_string_independent_result(value, ctx))
        row->origin_ready = row->copy_escape = true;
    row->binding_id = value->type == AST_IDENTIFIER ? ast_identifier_binding_syntax_id(value) : 0;
    if (value->type == AST_IDENTIFIER &&
        type_is_constructed_named(type, "Array") &&
        ast_identifier_name(value) != NULL) {
        Symbol *binding = scope_lookup(ctx->scope, ast_identifier_name(value));
        if (binding != NULL && binding->decl_syntax_id != 0 &&
            binding->decl_syntax_id == row->binding_id &&
            type_equals(binding->type, type)) {
            row->array_binding_present = true;
            row->array_binding_parameter = binding->is_parameter;
            row->array_binding_host = binding->is_host_field;
            row->array_binding_consumed = binding->is_consumed;
            row->array_binding_exclusive =
                binding->has_exclusive_array_storage;
            row->array_binding_escaped = binding->has_escaped_array_storage;
            row->array_binding_pending_inout =
                binding->has_pending_inout_preservation;
            row->array_binding_pending_result =
                binding->has_pending_array_result;
        }
    }
    row->caller = callable_capability_current_declaration(ctx); row->caller_id = ast_node_stable_id(row->caller);
    semantic_param_publication_projection_record_identifier(ctx, value);
    row->meta |= meta; return semantic_indexed_string_borrow_publish_source(value, ctx);
}
bool semantic_param_publication_record_string_concat(SemanticContext *ctx, ASTNode *value)
{
    if (!semantic_param_publication_pending(ctx) || value == NULL || value->type != AST_BINARY ||
        ast_binary_operator(value).type != TOKEN_PLUS) return false;
    PublishedNode *row = publication_node(ctx->function_param_publications, value, true);
    if (row == NULL || row->arguments != NULL) return false;
    PublishedCallArgument operands[2];
    ASTNode *nodes[2] = {ast_binary_left(value), ast_binary_right(value)};
    for (size_t i = 0; i < 2; i++) {
        PublishedNode *operand = publication_node(ctx->function_param_publications, nodes[i], false);
        const Type *type = operand == NULL ? NULL : operand->value_type;
        const Type *effective = type_is_slot_handle(type) ? type_slot_inner_type(type) : type;
        if (operand == NULL || !operand->value_present || operand->value_shape != nodes[i]->type ||
            operand->id == 0 || effective != TYPE_STRING || effective->kind != TYPE_KIND_PRIMITIVE ||
            (nodes[i]->type == AST_IDENTIFIER && operand->binding_id != ast_identifier_binding_syntax_id(nodes[i])) ||
            (nodes[i]->type == AST_CALL && !publication_call_ready(ctx, operand))) return false;
        operands[i] = (PublishedCallArgument){nodes[i], operand->id, nodes[i]->type,
            ast_identifier_binding_syntax_id(nodes[i]), type, 0, 0};
    }
    row->arguments = malloc(sizeof(operands));
    if (row->arguments == NULL) return false;
    memcpy(row->arguments, operands, sizeof(operands));
    row->argument_count = 2;
    row->builtin_string_concat = true;
    return true;
}
bool semantic_param_publication_record_execution(SemanticContext *ctx,
    const ASTNode *statement, bool reachable)
{
    if (!semantic_param_publication_pending(ctx)) return false;
    PublishedNode *row = publication_node(ctx->function_param_publications, statement, true);
    if (row == NULL) return false;
    row->execution_present = true; row->reachable |= reachable; return true;
}
bool semantic_param_publication_record_checked_call(SemanticContext *ctx, ASTNode *call)
{
    if (!semantic_param_publication_pending(ctx) || call == NULL || call->type != AST_CALL) return false;
    const ASTNode *target = ast_call_callee(call);
    uint32_t builtin = 0;
    bool kind_present = ast_call_semantic_callee_builtin_kind(call, &builtin);
    if (target == NULL || ast_node_stable_id(target) == 0) return false;
    PublishedNode *row = publication_node(ctx->function_param_publications, call, true);
    if (row == NULL) return false;
    size_t count = ast_call_arg_count(call);
    if (!row->call_present) {
        if (count > SIZE_MAX / sizeof(*row->arguments)) return false;
        free(row->arguments); free(row->target_name);
        row->arguments = count == 0 ? NULL : calloc(count, sizeof(*row->arguments));
        row->target_name = NULL;
        if (count != 0 && row->arguments == NULL) return false;
        const char *name = target->type == AST_IDENTIFIER ? ast_identifier_name(target) :
            target->type == AST_MEMBER_ACCESS ? ast_member_name(target) : NULL;
        row->target_name = pergyra_strdup(name);
        if (name != NULL && row->target_name == NULL) return false;
    } else if (row->argument_count != count || row->target != target) return false;
    row->target = target; row->target_id = ast_node_stable_id(target); row->builtin = builtin;
    row->target_shape = target->type; row->target_binding = ast_identifier_binding_syntax_id(target);
    row->kind_present = kind_present;
    row->caller = callable_capability_current_declaration(ctx);
    row->caller_id = ast_node_stable_id(row->caller);
    if (row->caller != NULL && row->caller_id == 0) return false;
    row->execution_present = true;
    row->reachable |= ctx->future_lifecycle_unreachable_depth == 0;
    row->declaration = ast_call_semantic_callee_decl_id(call);
    row->value_binding = ast_call_semantic_callee_value_binding_id(call);
    row->stdlib = ast_call_semantic_callee_is_stdlib(call); row->declared_callable = ast_call_semantic_callee_declared_callable(call);
    row->call_receiver = target->type == AST_MEMBER_ACCESS ? ast_member_object(target) : NULL;
    row->call_receiver_id = ast_node_stable_id(row->call_receiver);
    PublishedNode *receiver = publication_node(ctx->function_param_publications, row->call_receiver, false);
    const Type *receiver_type = receiver != NULL && receiver->value_present && !receiver->meta
        ? receiver->value_type : row->selected_receiver_type;
    if (receiver != NULL && receiver->value_present && !receiver->meta
        && row->selected_receiver_type != NULL
        && receiver->value_type != row->selected_receiver_type)
        return false;
    size_t formal_count = 0;
    if (row->selected_callable != NULL &&
        (!row->declared_callable || row->selected_callable_id != row->declaration ||
         !semantic_host_index_selected_call_formal(ctx, call, row->selected_callable,
             receiver_type, row->caller, count, &formal_count))) {
        return false;
    }
    if (row->selected_callable != NULL &&
        formal_count != ast_func_param_count(row->selected_callable)) {
        return false;
    }
    /* A checker-built builtin call names no program constructor; looking
     * its callee up would bind the spelling to a program declaration. */
    if (target->type == AST_IDENTIFIER && !ast_call_compiler_builtin(call) &&
        row->value_present && row->value_type != NULL) {
        Symbol *symbol = lookup_identifier_symbol((ASTNode *)target, ctx);
        ASTNode *decl = symbol != NULL && symbol->kind == SYMBOL_CLASS
            ? semantic_constructor_decl_for_symbol_kind(ctx, symbol->kind, symbol->name) : NULL;
        if (decl != NULL && decl->type == AST_CLASS_DECL && !ast_class_is_struct(decl) &&
            symbol->decl_syntax_id != 0 && symbol->decl_syntax_id == ast_node_stable_id(decl) &&
            symbol->type == row->value_type && row->value_type->kind == TYPE_KIND_CLASS &&
            row->value_type->nominal_flavor == TYPE_NOMINAL_CLASS &&
            row->value_binding == 0 && (row->declaration == 0 || row->declaration == symbol->decl_syntax_id)) {
            row->unmodelled_constructor = decl;
            row->unmodelled_constructor_id = symbol->decl_syntax_id;
            row->unmodelled_constructor_type = row->value_type;
        }
    }
    row->local = kind_present && row->declaration == 0 && row->value_binding == 0 &&
        (builtin != BUILTIN_NOT_BUILTIN || row->stdlib) && builtin != BUILTIN_WRITE && row->target_name != NULL &&
        slot_builtin_call_is_local_non_escape(row->target_name);
    for (size_t i = 0; i < count; i++) {
        const ASTNode *arg = ast_call_argument(call, i);
        if (arg == NULL || ast_node_stable_id(arg) == 0) return false;
        PublishedNode *value = publication_node(ctx->function_param_publications, arg, false);
        size_t formal = i;
        if (row->selected_callable != NULL &&
            !semantic_host_index_selected_call_formal(ctx, call, row->selected_callable,
                receiver_type, row->caller, i, &formal)) {
            return false;
        }
        row->arguments[i] = (PublishedCallArgument){arg, ast_node_stable_id(arg), arg->type,
            ast_identifier_binding_syntax_id(arg), value != NULL && value->value_present ? value->value_type : NULL,
            formal, row->selected_callable == NULL ? 0 :
                ast_func_param_stable_id(ast_func_param(row->selected_callable, formal))};
    }
    row->argument_count = count; row->call_present = true;
    bool checked_finish = publication_checked_intrinsic(ctx, call,
        BUILTIN_TEXT_BUILDER_FINISH, TYPE_STRING, 2) != NULL &&
        row->arguments[0].type == TYPE_TEXT_BUILDER && row->arguments[1].type == TYPE_ALLOCATOR;
    bool checked_destroy = publication_checked_intrinsic(ctx, call,
        BUILTIN_ALLOCATOR_DESTROY, TYPE_VOID, 1) != NULL && row->arguments[0].type == TYPE_ALLOCATOR;
    /* A declared routine that takes the allocator by value or by `ref` can
     * finish text with it but cannot rebind the caller's binding, so the
     * binding stays a result lane. Any other call may replace it. */
    if (!checked_finish && !checked_destroy)
        for (size_t p = 0; p < count; p++) {
            if (row->arguments[p].type != TYPE_ALLOCATOR) continue;
            FuncParam *formal = row->selected_callable != NULL && ast_func_body(row->selected_callable) != NULL
                ? ast_func_param(row->selected_callable, row->arguments[p].formal_ordinal) : NULL;
            if (formal != NULL && (formal->mode == PARAM_MODE_DEFAULT || formal->mode == PARAM_MODE_REF)) continue;
            semantic_param_publication_invalidate_allocator_binding(ctx, row->arguments[p].node);
        }
    if (row->kind_present && row->builtin == BUILTIN_READ && row->value_present && !row->physical_scalar &&
        !publication_record_read_payload_loan(ctx, call)) return false;
    if (row->value_present && row->string_value && semantic_indexed_string_independent_result(call, ctx))
        row->origin_ready = row->copy_escape = true;
    if (row->private_array_store_receiver || row->private_array_push ||
        row->private_physical_mutation) {
        function_param_flow_claims_destroy(row->deferred_syntax);
        row->deferred_syntax = NULL;
    }
    row->private_array_store_receiver = false;
    row->private_array_push = false;
    row->private_physical_mutation = false;
    if (!publication_record_private_array_push(ctx, call, row)) return false;
    row = publication_node(ctx->function_param_publications, call, false);
    if (row == NULL || !publication_record_private_physical_array_mutation(ctx, call, row)) return false;
    row = publication_node(ctx->function_param_publications, call, false);
    return row != NULL && (!row->string_value || semantic_indexed_string_borrow_publish_source(call, ctx));
}
