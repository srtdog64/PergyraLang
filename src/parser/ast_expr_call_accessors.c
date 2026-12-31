/*
 * Copyright (c) 2026 Pergyra Language Project
 * Split AST accessor owner: AST_CALL and identifier-rename accessors.
 */

#include "ast_constructors_internal.h"
#include "../common/string_compat.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

GenericParams*
ast_call_generic_args(const ASTNode* node)
{
    if (node == NULL || node->type != AST_CALL)
        return NULL;
    return node->data.call.generic_args;
}

size_t
ast_call_generic_arg_count(const ASTNode* node)
{
    GenericParams *generic_args = ast_call_generic_args(node);
    return generic_args != NULL ? generic_args->count : 0;
}

GenericParam*
ast_call_generic_arg(const ASTNode* node, size_t index)
{
    GenericParams *generic_args = ast_call_generic_args(node);
    if (generic_args == NULL
        || generic_args->params == NULL
        || index >= generic_args->count) {
        return NULL;
    }
    return generic_args->params[index];
}

ASTNode*
ast_call_callee(const ASTNode* node)
{
    if (node == NULL || node->type != AST_CALL)
        return NULL;
    return node->data.call.callee;
}

uint32_t
ast_call_semantic_callee_decl_id(const ASTNode *node)
{
    return node != NULL && node->type == AST_CALL
        ? node->data.call.semantic_callee_decl_id
        : 0;
}

bool
ast_call_set_semantic_callee_decl_id(ASTNode *node, uint32_t decl_id)
{
    if (node == NULL || node->type != AST_CALL)
        return false;
    node->data.call.semantic_callee_decl_id = decl_id;
    return true;
}

uint32_t
ast_call_semantic_callee_value_binding_id(const ASTNode *node)
{
    return node != NULL && node->type == AST_CALL
        ? node->data.call.semantic_callee_value_binding_id : 0;
}

bool
ast_call_semantic_callee_is_stdlib(const ASTNode *node)
{
    return node != NULL && node->type == AST_CALL && node->data.call.semantic_callee_is_stdlib;
}

bool
ast_call_set_semantic_callee_is_stdlib(ASTNode *node, bool is_stdlib)
{
    if (node == NULL || node->type != AST_CALL) return false;
    node->data.call.semantic_callee_is_stdlib = is_stdlib;
    return true;
}

bool
ast_call_compiler_builtin(const ASTNode *node)
{
    return node != NULL && node->type == AST_CALL && node->data.call.compiler_builtin;
}

bool
ast_call_set_compiler_builtin(ASTNode *node)
{
    if (node == NULL || node->type != AST_CALL) return false;
    node->data.call.compiler_builtin = true;
    return true;
}

bool
ast_call_semantic_diverges(const ASTNode *node)
{
    return node != NULL && node->type == AST_CALL && node->data.call.semantic_diverges;
}

bool
ast_call_set_semantic_diverges(ASTNode *node, bool diverges)
{
    if (node == NULL || node->type != AST_CALL) return false;
    node->data.call.semantic_diverges = diverges;
    return true;
}

bool
ast_call_semantic_callee_declared_callable(const ASTNode *node)
{
    return node != NULL && node->type == AST_CALL
        && node->data.call.semantic_callee_declared_callable;
}

bool
ast_call_set_semantic_callee_declared_callable(ASTNode *node,
                                              bool declared)
{
    if (node == NULL || node->type != AST_CALL) return false;
    node->data.call.semantic_callee_declared_callable = declared;
    return true;
}

const char *
ast_call_semantic_value_type_name(const ASTNode *node)
{
    return node != NULL && node->type == AST_CALL
        ? node->data.call.semantic_value_type_name : NULL;
}

bool
ast_call_clear_semantic_value_type_name(ASTNode *node)
{
    if (node == NULL || node->type != AST_CALL)
        return false;
    node->data.call.semantic_owns_string_array = false;
    free(node->data.call.semantic_value_type_name);
    node->data.call.semantic_value_type_name = NULL;
    return true;
}

bool
ast_call_set_semantic_value_type_name_copy(ASTNode *node,
                                           const char *type_name)
{
    char *copy;

    if (node == NULL || node->type != AST_CALL || type_name == NULL
        || type_name[0] == '\0')
        return false;
    copy = pergyra_strdup(type_name);
    if (copy == NULL)
        return false;
    node->data.call.semantic_owns_string_array = false;
    free(node->data.call.semantic_value_type_name);
    node->data.call.semantic_value_type_name = copy;
    return true;
}

bool
ast_call_set_owned_string_array_result(ASTNode *node, const char *type_name)
{
    if (!type_name || strcmp(type_name, "Array<String>") ||
        !ast_call_set_semantic_value_type_name_copy(node, type_name)) return false;
    node->data.call.semantic_owns_string_array = true;
    return true;
}

bool
ast_call_owns_string_array(const ASTNode *node)
{
    return node && node->type == AST_CALL && node->data.call.semantic_owns_string_array;
}

size_t
ast_call_semantic_generic_arg_count(const ASTNode *node)
{
    return node != NULL && node->type == AST_CALL
        ? node->data.call.semantic_generic_arg_count : 0;
}

const char *
ast_call_semantic_generic_arg_type_name(const ASTNode *node, size_t index)
{
    if (index >= ast_call_semantic_generic_arg_count(node))
        return NULL;
    return node->data.call.semantic_generic_arg_type_names[index];
}

bool
ast_call_seal_semantic_generic_arg_type_names(ASTNode *node,
                                              char **type_names,
                                              size_t count)
{
    if (node == NULL || node->type != AST_CALL || type_names == NULL
        || count == 0)
        return false;
    for (size_t i = 0; i < count; i++) {
        if (type_names[i] == NULL || type_names[i][0] == '\0')
            return false;
    }
    for (size_t i = 0; i < node->data.call.semantic_generic_arg_count; i++)
        free(node->data.call.semantic_generic_arg_type_names[i]);
    free(node->data.call.semantic_generic_arg_type_names);
    node->data.call.semantic_generic_arg_type_names = type_names;
    node->data.call.semantic_generic_arg_count = count;
    return true;
}

bool
ast_call_set_semantic_callee_value_binding_id(ASTNode *node, uint32_t binding_id)
{
    if (node == NULL || node->type != AST_CALL)
        return false;
    node->data.call.semantic_callee_value_binding_id = binding_id;
    return true;
}

bool
ast_call_semantic_callee_builtin_kind(const ASTNode *node,
                                      uint32_t *kind_out)
{
    if (kind_out != NULL)
        *kind_out = 0;
    if (node == NULL || node->type != AST_CALL
        || !node->data.call.semantic_callee_builtin_kind_set) {
        return false;
    }
    if (kind_out != NULL)
        *kind_out = node->data.call.semantic_callee_builtin_kind;
    return true;
}

bool
ast_call_set_semantic_callee_builtin_kind(ASTNode *node, uint32_t kind)
{
    if (node == NULL || node->type != AST_CALL)
        return false;
    /* A new checked target selection starts a new runtime ABI occurrence.
     * Even the same builtin kind must earn a fresh argument/type receipt. */
    node->data.call.semantic_runtime_call_abi_id = 0;
    node->data.call.semantic_runtime_call_abi_id_set = false;
    node->data.call.semantic_callee_builtin_kind = kind;
    node->data.call.semantic_callee_builtin_kind_set = true;
    return true;
}

bool
ast_call_semantic_runtime_call_abi_id(
    const ASTNode *node, uint32_t *runtime_call_abi_id_out)
{
    if (runtime_call_abi_id_out != NULL)
        *runtime_call_abi_id_out = 0;
    if (node == NULL || node->type != AST_CALL
        || !node->data.call.semantic_runtime_call_abi_id_set
        || node->data.call.semantic_runtime_call_abi_id == 0) {
        return false;
    }
    if (runtime_call_abi_id_out != NULL) {
        *runtime_call_abi_id_out =
            node->data.call.semantic_runtime_call_abi_id;
    }
    return true;
}

bool
ast_call_set_semantic_runtime_call_abi_id(
    ASTNode *node, uint32_t runtime_call_abi_id)
{
    if (node == NULL || node->type != AST_CALL || runtime_call_abi_id == 0)
        return false;
    node->data.call.semantic_runtime_call_abi_id = runtime_call_abi_id;
    node->data.call.semantic_runtime_call_abi_id_set = true;
    return true;
}

bool
ast_call_semantic_collection_effect(
    const ASTNode *node,
    uint32_t *kind_out,
    uint32_t *receiver_binding_id_out,
    uint32_t *source_binding_id_out)
{
    if (kind_out != NULL)
        *kind_out = 0;
    if (receiver_binding_id_out != NULL)
        *receiver_binding_id_out = 0;
    if (source_binding_id_out != NULL)
        *source_binding_id_out = 0;
    if (node == NULL || node->type != AST_CALL
        || !node->data.call.semantic_collection_effect_set
        || node->data.call.semantic_collection_effect_kind == 0
        || node->data.call.semantic_collection_receiver_binding_id == 0) {
        return false;
    }
    if (kind_out != NULL)
        *kind_out = node->data.call.semantic_collection_effect_kind;
    if (receiver_binding_id_out != NULL) {
        *receiver_binding_id_out =
            node->data.call.semantic_collection_receiver_binding_id;
    }
    if (source_binding_id_out != NULL) {
        *source_binding_id_out =
            node->data.call.semantic_collection_source_binding_id;
    }
    return true;
}

bool
ast_call_set_semantic_collection_effect(
    ASTNode *node,
    uint32_t kind,
    uint32_t receiver_binding_id,
    uint32_t source_binding_id)
{
    if (node == NULL || node->type != AST_CALL || kind == 0
        || receiver_binding_id == 0
        || node->data.call.semantic_collection_effect_set) {
        return false;
    }
    node->data.call.semantic_collection_effect_kind = kind;
    node->data.call.semantic_collection_receiver_binding_id =
        receiver_binding_id;
    node->data.call.semantic_collection_source_binding_id = source_binding_id;
    node->data.call.semantic_collection_effect_set = true;
    return true;
}

bool
ast_call_uses_braced_initializer_syntax(const ASTNode *node)
{
    return node != NULL && node->type == AST_CALL
        && node->data.call.uses_braced_initializer_syntax;
}

bool
ast_call_mark_braced_initializer_syntax(ASTNode *node)
{
    if (node == NULL || node->type != AST_CALL)
        return false;
    node->data.call.uses_braced_initializer_syntax = true;
    return true;
}

size_t
ast_call_arg_count(const ASTNode* node)
{
    if (node == NULL || node->type != AST_CALL)
        return 0;
    return node->data.call.arg_count;
}

ASTNode**
ast_call_arguments(const ASTNode* node, size_t* count_out)
{
    if (count_out != NULL)
        *count_out = ast_call_arg_count(node);
    if (node == NULL || node->type != AST_CALL)
        return NULL;
    return node->data.call.arguments;
}

ASTNode*
ast_call_argument(const ASTNode* node, size_t index)
{
    if (node == NULL || node->type != AST_CALL
        || index >= node->data.call.arg_count) {
        return NULL;
    }
    return node->data.call.arguments[index];
}

const char*
ast_call_argument_name(const ASTNode* node, size_t index)
{
    if (node == NULL || node->type != AST_CALL
        || node->data.call.arg_names == NULL
        || index >= node->data.call.arg_count) {
        return NULL;
    }
    return node->data.call.arg_names[index];
}

bool
ast_call_has_named_arguments(const ASTNode* node)
{
    if (node == NULL || node->type != AST_CALL
        || node->data.call.arg_names == NULL) {
        return false;
    }
    for (size_t i = 0; i < node->data.call.arg_count; i++) {
        if (node->data.call.arg_names[i] != NULL)
            return true;
    }
    return false;
}

ASTNode*
ast_call_find_named_argument(const ASTNode* node, const char* field_name)
{
    if (node == NULL || node->type != AST_CALL
        || node->data.call.arg_names == NULL || field_name == NULL) {
        return NULL;
    }
    for (size_t i = 0; i < node->data.call.arg_count; i++) {
        const char* nm = node->data.call.arg_names[i];
        if (nm != NULL && strcmp(nm, field_name) == 0)
            return node->data.call.arguments[i];
    }
    return NULL;
}

bool
ast_replace_identifier_name_copy(ASTNode* node, const char* name)
{
    char *copy;

    if (node == NULL || node->type != AST_IDENTIFIER || name == NULL)
        return false;
    copy = pergyra_strdup(name);
    if (copy == NULL)
        return false;
    free(node->data.identifier.name);
    node->data.identifier.name = copy;
    return true;
}

void
ast_init_call_borrowed_view(ASTNode* node, ASTNode* callee,
                            ASTNode** arguments, size_t arg_count,
                            GenericParams* generic_args)
{
    if (node == NULL)
        return;
    memset(node, 0, sizeof(*node));
    node->type = AST_CALL;
    node->data.call.callee = callee;
    node->data.call.arguments = arguments;
    node->data.call.arg_count = arg_count;
    node->data.call.generic_args = generic_args;
}

static void
call_callee_become_function(ASTNode *callee, char *owned_name)
{
    ast_destroy(callee->data.member.object);
    free(callee->data.member.name);
    memset(&callee->data, 0, sizeof(callee->data));
    callee->type = AST_IDENTIFIER;
    callee->data.identifier.name = owned_name;
}

bool
ast_call_pass_receiver(ASTNode *call, const char *function_name)
{
    if (call == NULL || call->type != AST_CALL || function_name == NULL
        || call->data.call.callee == NULL
        || call->data.call.callee->type != AST_MEMBER_ACCESS
        || call->data.call.callee->data.member.object == NULL)
        return false;
    size_t count = call->data.call.arg_count;
    char *name = pergyra_strdup(function_name);
    ASTNode **arguments = calloc(count + 1, sizeof(*arguments));
    char **names = calloc(count + 1, sizeof(*names));
    if (name == NULL || arguments == NULL || names == NULL) {
        free(name);
        free(arguments);
        free(names);
        return false;
    }
    ASTNode *callee = call->data.call.callee;
    arguments[0] = callee->data.member.object;
    for (size_t i = 0; i < count; i++) {
        arguments[i + 1] = call->data.call.arguments[i];
        if (call->data.call.arg_names != NULL)
            names[i + 1] = call->data.call.arg_names[i];
    }
    free(call->data.call.arguments);
    free(call->data.call.arg_names);
    call->data.call.arguments = arguments;
    call->data.call.arg_names = names;
    call->data.call.arg_count = count + 1;
    callee->data.member.object = NULL;
    call_callee_become_function(callee, name);
    return true;
}

bool
ast_call_name_function(ASTNode *call, const char *function_name)
{
    if (call == NULL || call->type != AST_CALL || function_name == NULL
        || call->data.call.callee == NULL
        || call->data.call.callee->type != AST_MEMBER_ACCESS)
        return false;
    char *name = pergyra_strdup(function_name);
    if (name == NULL)
        return false;
    call_callee_become_function(call->data.call.callee, name);
    return true;
}
