#include "type_checker_host_index_shared.h"

bool
semantic_build_host_decl_index(SemanticContext *ctx, ASTNode *program)
{
    if (ctx == NULL || program == NULL || program->type != AST_PROGRAM)
        return false;

    ctx->host_decl_index.count = 0;
    ctx->host_decl_index.nested_count = 0;
    ctx->host_decl_index.role_count = 0;
    ctx->host_decl_index.roles_by_type_ready = false;
    for (size_t i = 0; i < ast_program_statement_count(program); i++) {
        ASTNode *decl = ast_program_statement(program, i);
        ASTNode **nested = NULL;
        size_t count = 0;
        ASTNode *alias_owner = NULL;
        if (!host_decl_index_append(ctx, decl))
            return false;
        if (!host_role_for_type_append(ctx, decl, i))
            return false;
        if (decl == NULL) continue;
        if (decl->type == AST_EXTERN_BLOCK) {
            nested = ast_extern_block_declarations(decl, &count);
            alias_owner = decl;
        } else if (decl->type != AST_ROLE_DECL) {
            nested = semantic_host_decl_methods(decl, &count);
            alias_owner = decl;
        }
        if (count != 0 && nested == NULL) return false;
        for (size_t j = 0; j < count; j++)
            if (!host_decl_index_append_nested_callable(ctx,
                    nested[j], alias_owner)) return false;
        if (decl->type == AST_ROLE_DECL) {
            for (size_t j = 0; j < ast_role_impl_count(decl); j++) {
                ASTNode *impl = ast_role_impl(decl, j);
                if (impl == NULL) return false;
                if (impl->type == AST_OVERRIDE_FUNC) {
                    if (!host_decl_index_append_nested_callable(ctx,
                            ast_override_func_decl(impl), decl)) return false;
                } else if (impl->type == AST_IMPL_ABILITY) {
                    for (size_t k = 0; k < ast_impl_ability_method_count(impl); k++)
                        if (!host_decl_index_append_nested_callable(ctx,
                                ast_impl_ability_method(impl, k), decl)) return false;
                }
            }
        }
    }
    if (ctx->host_decl_index.nested_count > 1)
        qsort(ctx->host_decl_index.nested_callables,
              ctx->host_decl_index.nested_count,
              sizeof(*ctx->host_decl_index.nested_callables),
              host_nested_callable_compare);
    for (size_t i = 1; i < ctx->host_decl_index.nested_count; i++)
        if (ctx->host_decl_index.nested_callables[i - 1].id ==
            ctx->host_decl_index.nested_callables[i].id) return false;
    if (ctx->host_decl_index.role_count > 1)
        qsort(ctx->host_decl_index.roles_by_type,
              ctx->host_decl_index.role_count,
              sizeof(*ctx->host_decl_index.roles_by_type),
              host_role_for_type_compare);
    ctx->host_decl_index.roles_by_type_ready = true;
    host_decl_index_build_hash(ctx);
    return true;
}

ASTNode *semantic_param_publication_direct_callee(const SemanticContext *ctx, const ASTNode *call)
{
    if (!semantic_param_publication_checked_call(ctx, call)) return NULL;
    PublishedNode *node = publication_node(ctx->function_param_publications, call, false);
    if (node == NULL || node->declaration == 0 || node->value_binding != 0 ||
        node->selected_callable == NULL || node->selected_callable_id != node->declaration) return NULL;
    PendingRoutine *row = publication_routine(ctx->function_param_publications, node->declaration);
    PublishedNode *receiver = publication_current_value(ctx, node->call_receiver);
    const Type *receiver_type = receiver != NULL && !receiver->meta
        ? receiver->value_type : node->selected_receiver_type;
    size_t last = 0;
    if (row == NULL || row->decl != node->selected_callable ||
        !semantic_host_index_selected_call_formal((SemanticContext *)ctx, call, row->decl,
            receiver_type, node->caller, node->argument_count, &last) ||
        last != row->count ||
        !semantic_param_publication_routine_inputs_current(ctx, row->decl, true)) return NULL;
    return row->decl;
}
/* The receiver of a checked `xs.Slice(start, len)` on an Array or Slice:
 * the result is a view of the receiver's storage. NULL for any other call. */
ASTNode *semantic_param_publication_slice_view_receiver(const SemanticContext *ctx, const ASTNode *call)
{
    if (!semantic_param_publication_checked_call(ctx, call)) return NULL;
    PublishedNode *node = publication_node(ctx->function_param_publications, call, false);
    if (node == NULL || node->target == NULL || node->target_shape != AST_MEMBER_ACCESS ||
        node->target_name == NULL || strcmp(node->target_name, "Slice") != 0 ||
        node->declaration != 0 || node->value_binding != 0 || node->selected_callable != NULL ||
        node->argument_count != 2 || node->call_receiver == NULL ||
        node->call_receiver != ast_member_object(node->target) ||
        !type_is_constructed_named(node->value_type, "Slice")) return NULL;
    PublishedNode *receiver = publication_current_value(ctx, node->call_receiver);
    if (receiver == NULL || receiver->meta ||
        (!type_is_constructed_named(receiver->value_type, "Array") &&
         !type_is_constructed_named(receiver->value_type, "Slice"))) return NULL;
    for (size_t a = 0; a < node->argument_count; a++) {
        PublishedNode *arg = publication_current_value(ctx, node->arguments[a].node);
        if (arg == NULL || arg->meta || !type_equals(arg->value_type, TYPE_INT)) return NULL;
    }
    return (ASTNode *)node->call_receiver;
}
/* The intent a checked call selects; NULL for every other call. */
ASTNode *semantic_param_publication_intent_callee(const SemanticContext *ctx, const ASTNode *call)
{
    if (!semantic_param_publication_checked_call(ctx, call)) return NULL;
    PublishedNode *node = publication_node(ctx->function_param_publications, call, false);
    if (node == NULL || !node->declared_callable || node->declaration == 0 || node->value_binding != 0 ||
        node->selected_callable != NULL || node->call_receiver != NULL || node->target_name == NULL) return NULL;
    ASTNode *decl = semantic_host_index_find_selected_callable((SemanticContext *)ctx, SYMBOL_INTENT,
        node->declaration, node->target_name);
    return decl != NULL && decl->type == AST_INTENT_DECL ? decl : NULL;
}
bool semantic_param_publication_bodyless_selected_call_current(
    const SemanticContext *ctx, const ASTNode *call)
{
    PublishedNode *node = publication_result_current(ctx, call);
    if (node == NULL || !node->declared_callable || node->value_binding != 0 ||
        node->selected_callable == NULL || node->selected_callable_id != node->declaration) return false;
    PendingRoutine *row = publication_routine(ctx->function_param_publications, node->declaration);
    if (row == NULL || row->decl != node->selected_callable || row->id != node->declaration ||
        row->function_type == NULL || (row->count != 0 && (row->types == NULL || row->formals == NULL)) ||
        !semantic_param_publication_routine_inputs_current(ctx, row->decl, false) ||
        row->body != NULL || row->body_id != 0 || ast_func_body(row->decl) != NULL ||
        row->normal_exit_closed || row->async != row->decl->is_async_decl ||
        row->return_type == NULL || row->return_type == TYPE_UNKNOWN ||
        row->return_type != type_function_return_type(row->function_type) ||
        row->return_node != ast_func_return_type(row->decl) ||
        row->return_node_id != ast_node_stable_id(row->return_node)) return false;
    PublishedNode *receiver = publication_current_value(ctx, node->call_receiver);
    const Type *receiver_type = receiver != NULL && !receiver->meta
        ? receiver->value_type : node->selected_receiver_type;
    size_t last = 0;
    if (!semantic_host_index_selected_call_formal((SemanticContext *)ctx, call, row->decl,
        receiver_type, node->caller, node->argument_count, &last) || last != row->count) return false;
    for (size_t p = 0; p < row->count; p++)
        if (row->types[p] == NULL || row->types[p] == TYPE_UNKNOWN ||
            row->formals[p].kind != row->types[p]->kind ||
            row->formals[p].anchored != type_is_anchored_resource_handle(row->types[p])) return false;
    size_t offset = last - node->argument_count;
    for (size_t a = 0; a < node->argument_count; a++) {
        size_t formal = a + offset;
        if (formal >= row->count || node->arguments[a].formal_ordinal != formal ||
            node->arguments[a].formal_id != row->formals[formal].id) return false;
    }
    return true;
}
bool semantic_param_publication_instance_receiver(const SemanticContext *ctx,
    const ASTNode *call, ASTNode **receiver_out)
{
    if (receiver_out == NULL) return false;
    *receiver_out = NULL;
    ASTNode *decl = semantic_param_publication_direct_callee(ctx, call);
    if (decl == NULL) return false;
    PublishedNode *row = publication_node(ctx->function_param_publications, call, false);
    if (row == NULL || row->target == NULL) return false;
    PublishedNode *value = publication_current_value(ctx, row->call_receiver);
    const Type *receiver_type = value != NULL && !value->meta
        ? value->value_type : row->selected_receiver_type;
    size_t first = 0;
    if (!semantic_host_index_selected_call_formal((SemanticContext *)ctx, call, decl,
            receiver_type, row->caller, 0, &first)) return false;
    if (first == 0) return true; /* Static/namespace qualifier is not evaluated as a value. */
    if (first != 1 || row->target_shape != AST_MEMBER_ACCESS || value == NULL ||
        row->call_receiver != ast_member_object(row->target) || row->call_receiver_id == 0 ||
        row->call_receiver_id != ast_node_stable_id(row->call_receiver)) return false;
    *receiver_out = row->call_receiver;
    return true;
}
bool semantic_param_publication_formal_for_actual(const SemanticContext *ctx,
    const ASTNode *call, size_t actual, size_t *formal)
{
    if (formal == NULL || !semantic_param_publication_checked_argument(ctx, call, actual)) return false;
    PublishedNode *row = publication_node(ctx->function_param_publications, call, false);
    ASTNode *decl = row->selected_callable;
    FunctionParamPublicationStore *store = ctx->function_param_publications;
    if (store->inputs_ready && !store->verify_currency_memo) {
        const PublishedCallArgument *argument = &row->arguments[actual];
        const PendingRoutine *routine = publication_routine(store,
            row->selected_callable_id);
        size_t index = argument->formal_ordinal;
        if (decl == NULL || row->selected_callable_id == 0 ||
            row->selected_callable_id != row->declaration || routine == NULL ||
            routine->decl != decl || index >= routine->count ||
            !semantic_param_publication_routine_inputs_current(ctx, decl, false) ||
            argument->formal_id == 0 ||
            argument->formal_id != routine->formals[index].id)
            return false;
        *formal = index;
        return true;
    }
    if (decl == NULL || (!semantic_param_publication_bodyless_selected_call_current(ctx, call) && semantic_param_publication_direct_callee(ctx, call) != decl)) return false;
    PublishedNode *receiver = publication_current_value(ctx, row->call_receiver);
    const Type *type = receiver != NULL && !receiver->meta
        ? receiver->value_type : row->selected_receiver_type;
    size_t index = 0;
    if (!semantic_host_index_selected_call_formal((SemanticContext *)ctx, call, decl,
            type, row->caller, actual, &index) ||
        row->arguments[actual].formal_ordinal != index ||
        row->arguments[actual].formal_id != ast_func_param_stable_id(
            ast_func_param(decl, index))) return false;
    *formal = index;
    return true;
}

ASTNode *semantic_param_publication_callee(const SemanticContext *ctx,
    const ASTNode *call, size_t ordinal)
{
    size_t formal = 0;
    if (!semantic_param_publication_formal_for_actual(ctx, call, ordinal, &formal)) return NULL;
    ASTNode *decl = semantic_param_publication_direct_callee(ctx, call);
    return decl != NULL && formal < ast_func_param_count(decl) ? decl : NULL;
}

ASTNode *
semantic_host_index_find_decl_by_name(SemanticContext *ctx,
                                      ASTNodeType decl_type,
                                      const char *name)
{
    if (ctx == NULL || name == NULL || ctx->host_decl_index.count == 0)
        return NULL;

    if (ctx->host_decl_index.hash != NULL
        && ctx->host_decl_index.hash_capacity > 0) {
        size_t mask = ctx->host_decl_index.hash_capacity - 1;
        size_t slot = host_decl_key_hash(decl_type, name) & mask;

        for (size_t probe = 0; probe < ctx->host_decl_index.hash_capacity;
             probe++) {
            size_t entry = ctx->host_decl_index.hash[slot];
            size_t idx;

            if (entry == 0)
                return NULL;  /* empty slot: key absent */
            idx = entry - 1;
            if (ctx->host_decl_index.types[idx] == decl_type
                && ctx->host_decl_index.names[idx] != NULL
                && strcmp(ctx->host_decl_index.names[idx], name) == 0) {
                return ctx->host_decl_index.decls[idx];
            }
            slot = (slot + 1) & mask;
        }
        return NULL;
    }

    /* Hash not built (OOM or empty): linear fallback. */
    for (size_t i = 0; i < ctx->host_decl_index.count; i++) {
        if (ctx->host_decl_index.types[i] == decl_type
            && ctx->host_decl_index.names[i] != NULL
            && strcmp(ctx->host_decl_index.names[i], name) == 0) {
            return ctx->host_decl_index.decls[i];
        }
    }
    return NULL;
}

ASTNode *
semantic_host_index_find_top_level_decl_by_label(SemanticContext *ctx,
                                                 const char *label,
                                                 TypeResolutionNodeKind kind)
{
    if (ctx == NULL || label == NULL || ctx->host_decl_index.count == 0)
        return NULL;

    for (size_t i = 0; i < ctx->host_decl_index.count; i++) {
        TypeResolutionNodeKind entry_kind =
            ctx->host_decl_index.types[i] == AST_TYPE_ALIAS
                ? TYPE_RES_NODE_ALIAS
                : TYPE_RES_NODE_DECL;
        if (entry_kind == kind
            && ctx->host_decl_index.names[i] != NULL
            && strcmp(ctx->host_decl_index.names[i], label) == 0) {
            return ctx->host_decl_index.decls[i];
        }
    }
    return NULL;
}

ASTNode *
semantic_host_index_find_next_decl_of_type(SemanticContext *ctx,
                                           ASTNodeType decl_type,
                                           const ASTNode *after)
{
    bool past_after = after == NULL;

    if (ctx == NULL || ctx->host_decl_index.count == 0)
        return NULL;

    for (size_t i = 0; i < ctx->host_decl_index.count; i++) {
        ASTNode *decl = ctx->host_decl_index.decls[i];
        if (ctx->host_decl_index.types[i] != decl_type)
            continue;
        if (!past_after) {
            if (decl == after)
                past_after = true;
            continue;
        }
        return decl;
    }
    return NULL;
}

ASTNode *
semantic_host_index_find_next_role_for_type(SemanticContext *ctx,
                                            const char *type_name,
                                            const ASTNode *after)
{
    size_t low = 0;
    size_t high;

    if (ctx == NULL || type_name == NULL ||
        !ctx->host_decl_index.roles_by_type_ready)
        return NULL;
    high = ctx->host_decl_index.role_count;
    while (low < high) {
        size_t mid = low + (high - low) / 2;
        int order = strcmp(ctx->host_decl_index.roles_by_type[mid].type_name,
                           type_name);
        if (order < 0)
            low = mid + 1;
        else
            high = mid;
    }
    if (low >= ctx->host_decl_index.role_count ||
        strcmp(ctx->host_decl_index.roles_by_type[low].type_name,
               type_name) != 0)
        return NULL;
    if (after == NULL)
        return ctx->host_decl_index.roles_by_type[low].decl;
    for (size_t i = low;
         i < ctx->host_decl_index.role_count &&
         strcmp(ctx->host_decl_index.roles_by_type[i].type_name,
                type_name) == 0;
         i++) {
        if (ctx->host_decl_index.roles_by_type[i].decl != after)
            continue;
        i++;
        return i < ctx->host_decl_index.role_count &&
            strcmp(ctx->host_decl_index.roles_by_type[i].type_name,
                   type_name) == 0
            ? ctx->host_decl_index.roles_by_type[i].decl : NULL;
    }
    return NULL;
}
