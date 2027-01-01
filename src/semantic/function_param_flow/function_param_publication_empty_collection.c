/* The empty collection binding: an annotated let whose initializer is the
 * stdlib constructor of its declared collection type (MapNew, ListNew,
 * SetNew or QueueNew) with no arguments. The publication proves that the
 * value retains no input and owns its backing. It confers no copy, cleanup
 * or Finish lifetime right. */
#include "function_param_publication_internal.h"
#include "../type_checker/type_checker_internal.h"
#include "../type_checker/type_checker_resolution_metadata_internal.h"
#include "function_param_flow_summary_internal.h"
#include "../../common/string_compat.h"
#include <stdlib.h>
#include <string.h>
/* The stdlib constructor of a fresh empty collection type and its type
 * argument count; NULL for any other type. */
static const char *publication_empty_collection_constructor(const Type *type, size_t *arity)
{
    *arity = type_constructed_constructor(type) == TYPE_HASHMAP ? 2 : 1;
    return semantic_empty_collection_constructor_name(type);
}
/* The same constructor where it is not a binding's initializer: an argument,
 * a field, a result or an assigned value took its type from its place. A
 * binding's initializer is proven through its declaration only. */
bool publication_empty_collection_value(const PublishedNode *row)
{
    size_t arity = 0;
    const char *constructor = publication_empty_collection_constructor(row->value_type, &arity);
    return constructor != NULL && !row->empty_collection_bound && row->stdlib && row->builtin == BUILTIN_NOT_BUILTIN &&
        row->argument_count == 0 && row->target_name != NULL &&
        strcmp(row->target_name, constructor) == 0;
}
static bool publication_empty_collection_shape(const PublishedNode *row)
{
    size_t arity = 0;
    const char *constructor = row == NULL ? NULL : publication_empty_collection_constructor(row->value_type, &arity);
    if (constructor == NULL || !row->empty_collection_binding || row->node == NULL || row->node->type != AST_LET_DECL ||
        row->id == 0 || row->id != ast_node_stable_id(row->node) || ast_let_is_alias(row->node) ||
        row->target_name == NULL || ast_let_name(row->node) == NULL || strcmp(row->target_name, ast_let_name(row->node)) != 0 ||
        row->collection_type_node == NULL || row->collection_type_node != ast_let_type(row->node) || row->collection_type_id == 0 ||
        row->collection_type_id != ast_node_stable_id(row->collection_type_node) || row->collection_type_node->type != row->value_shape ||
        type_constructed_arg_count(row->value_type) != arity ||
        row->value_type_name == NULL || row->value_type->name == NULL || strcmp(row->value_type_name, row->value_type->name) != 0 ||
        row->target == NULL || row->target != ast_let_initializer(row->node) || row->target->type != AST_CALL ||
        row->target_id == 0 || row->target_id != ast_node_stable_id(row->target) || ast_call_arg_count(row->target) != 0 ||
        row->call_receiver == NULL || row->call_receiver != ast_call_callee(row->target) || row->call_receiver->type != AST_IDENTIFIER ||
        row->call_receiver_id == 0 || row->call_receiver_id != ast_node_stable_id(row->call_receiver) ||
        ast_identifier_name(row->call_receiver) == NULL || strcmp(ast_identifier_name(row->call_receiver), constructor) != 0 ||
        ast_call_semantic_callee_decl_id(row->target) != 0 || ast_call_semantic_callee_value_binding_id(row->target) != 0 ||
        !ast_call_semantic_callee_is_stdlib(row->target)) return false;
    for (size_t a = 0; a < arity; a++)
        if (row->collection_args[a] == NULL || row->collection_args[a] == TYPE_UNKNOWN ||
            type_constructed_arg(row->value_type, a) != row->collection_args[a]) return false;
    uint32_t kind;
    return ast_call_semantic_callee_builtin_kind(row->target, &kind) && kind == BUILTIN_NOT_BUILTIN;
}
bool semantic_param_publication_record_empty_collection_binding(SemanticContext *ctx,
    ASTNode *declaration, const Type *collection_type)
{
    size_t arity = 0;
    if (!semantic_param_publication_pending(ctx) || ctx->has_error || declaration == NULL ||
        declaration->type != AST_LET_DECL || ast_let_type(declaration) == NULL || collection_type == NULL ||
        collection_type->name == NULL || publication_empty_collection_constructor(collection_type, &arity) == NULL ||
        type_constructed_arg_count(collection_type) != arity) return false;
    ASTNode *init = ast_let_initializer(declaration);
    if (init == NULL || init->type != AST_CALL || ast_call_arg_count(init) != 0 ||
        !semantic_param_publication_record_value(ctx, init, collection_type, false) ||
        !semantic_param_publication_record_checked_call(ctx, init)) return false;
    PublishedNode *row = publication_node(ctx->function_param_publications, declaration, true);
    if (row == NULL) return false;
    row->empty_collection_binding = false;
    free(row->target_name); free(row->value_type_name);
    row->target_name = pergyra_strdup(ast_let_name(declaration)); row->value_type_name = pergyra_strdup(collection_type->name);
    row->value_type = collection_type; row->value_shape = ast_let_type(declaration)->type;
    row->collection_type_node = ast_let_type(declaration); row->collection_type_id = ast_node_stable_id(row->collection_type_node);
    for (size_t a = 0; a < 2; a++) row->collection_args[a] = a < arity ? type_constructed_arg(collection_type, a) : NULL;
    row->target = init; row->target_id = ast_node_stable_id(init);
    row->call_receiver = ast_call_callee(init); row->call_receiver_id = ast_node_stable_id(row->call_receiver);
    row->empty_collection_binding = true;
    if (!publication_empty_collection_shape(row)) { row->empty_collection_binding = false; return false; }
    FunctionParamFlowIndexClaims *syntax = NULL;
    if (!function_param_flow_syntax_claims_snapshot(ctx, &syntax, declaration)) {
        function_param_flow_claims_destroy(syntax); return false;
    }
    row = publication_node(ctx->function_param_publications, declaration, false);
    if (row == NULL) { function_param_flow_claims_destroy(syntax); return false; }
    function_param_flow_claims_destroy(row->deferred_syntax); row->deferred_syntax = syntax;
    PublishedNode *initializer = publication_node(ctx->function_param_publications, init, false);
    if (initializer == NULL) return false;
    initializer->empty_collection_bound = true;
    initializer->empty_collection_declaration = declaration;
    initializer->empty_collection_declaration_id = ast_node_stable_id(declaration);
    return true;
}
bool semantic_param_publication_empty_collection_binding(const SemanticContext *ctx, const ASTNode *declaration)
{
    if (!semantic_param_publication_inputs_ready(ctx)) return false;
    PublishedNode *row = publication_node(ctx->function_param_publications, declaration, false);
    if (!publication_empty_collection_shape(row) || row->deferred_syntax == NULL ||
        !function_param_flow_syntax_claims_current(ctx, row->deferred_syntax) ||
        semantic_type_resolution_lookup_resolved_type((SemanticContext *)ctx, (ASTNode *)row->collection_type_node) != row->value_type) return false;
    PublishedNode *init = publication_node(ctx->function_param_publications, row->target, false);
    return init != NULL && init->value_present && init->value_shape == AST_CALL && publication_call_ready(ctx, init) &&
        init->value_type == row->value_type && init->empty_collection_declaration == declaration &&
        init->empty_collection_declaration_id == row->id;
}
