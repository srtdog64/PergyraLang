#include "mir_source_local_expr_binding_facts.h"
#include "mir_source_local_types.h"

#include <string.h>

#include "mir_decl_headers.h"
#include "mir_source_local_type_shape.h"
#include "../../parser/ast_api.h"

static const MIRDeclHeader *
mir_source_local_decl_header(const MIRProgram *program, const char *name)
{
    if (program == NULL || name == NULL)
        return NULL;
    for (size_t i = 0; i < program->decl_header_count; i++) {
        const MIRDeclHeader *header = &program->decl_headers[i];
        if (header->name != NULL && strcmp(header->name, name) == 0)
            return header;
    }
    return NULL;
}

static bool
mir_source_local_decl_header_is_constructor_type(const MIRDeclHeader *header)
{
    if (header == NULL)
        return false;
    switch (header->ast_type) {
    case AST_CLASS_DECL:
    case AST_ZONE_DECL:
    case AST_WORLD_DECL:
    case AST_RELATION_DECL:
    case AST_EFFECT_DECL:
    case AST_PARTY_DECL:
    case AST_ROSTER_DECL:
        return true;
    default:
        return false;
    }
}

static const MIRDeclHeader *
mir_source_local_decl_header_for_value_type(const MIRProgram *program,
                                            const char *type_name)
{
    char unwrapped[128];
    const MIRDeclHeader *header =
        mir_source_local_decl_header(program, type_name);

    if (header != NULL)
        return header;
    if (!mir_source_local_unwrap_slot_like_type(type_name, unwrapped,
            sizeof(unwrapped))) {
        return NULL;
    }
    return mir_source_local_decl_header(program, unwrapped);
}

static const MIRDeclField *
mir_source_local_header_field(const MIRDeclHeader *header, const char *name)
{
    if (header == NULL || name == NULL)
        return NULL;
    for (size_t i = 0; i < header->field_metadata_count; i++) {
        const MIRDeclField *field = &header->field_metadata[i];
        if (field->name != NULL && strcmp(field->name, name) == 0)
            return field;
    }
    return NULL;
}

static const MIRDeclMethod *
mir_source_local_header_method(const MIRDeclHeader *header, const char *name)
{
    if (header == NULL || name == NULL)
        return NULL;
    for (size_t i = 0; i < header->method_metadata_count; i++) {
        const MIRDeclMethod *method = &header->method_metadata[i];
        if (method->name != NULL && strcmp(method->name, name) == 0)
            return method;
    }
    return NULL;
}

static const char *
mir_source_local_param_type_name(const MIRProgram *program,
                                 const MIRRoutine *routine,
                                 uint32_t binding_syntax_id,
                                 const char *name,
                                 size_t *matches)
{
    const char *type_name = NULL;
    *matches = 0;

    if (routine == NULL || name == NULL || binding_syntax_id == 0
        || !routine->has_signature)
        return NULL;
    for (size_t i = 0; i < routine->param_count; i++) {
        FuncParam *param = routine->params != NULL ? routine->params[i] : NULL;
        if (param == NULL
            || ast_func_param_stable_id(param) != binding_syntax_id)
            continue;
        (*matches)++;
        if (param->name == NULL || strcmp(param->name, name) != 0)
            return NULL;
        type_name = mir_routine_param_type_name(routine, i);
        /* The role owns the implementation. Its subject owns the fields
         * of the receiver identified by this formal. */
        if (type_name == NULL && strcmp(name, "self") == 0) {
            if (routine->owner_ast_type == AST_ROLE_DECL) {
                const MIRDeclHeader *role =
                    mir_source_local_decl_header(program, routine->owner_name);
                type_name = mir_decl_header_role_subject_type_name(role);
            } else {
                type_name = routine->owner_name;
            }
        }
    }
    return *matches == 1 ? type_name : NULL;
}

static const char *
mir_source_local_routine_owner_name(const MIRRoutine *routine)
{
    if (routine == NULL)
        return NULL;
    if (routine->owner_name != NULL)
        return routine->owner_name;
    return routine->hir_routine != NULL ? routine->hir_routine->owner_name
                                        : NULL;
}

static const char *
mir_source_local_owner_field_type_name(const MIRProgram *program,
                                       const MIRRoutine *routine,
                                       uint32_t binding_syntax_id,
                                       const char *name)
{
    const char *owner_name = mir_source_local_routine_owner_name(routine);
    const MIRDeclHeader *owner;
    const char *type_name = NULL;
    size_t matches = 0;

    if (name == NULL || owner_name == NULL || binding_syntax_id == 0)
        return NULL;
    owner = mir_source_local_decl_header(program, owner_name);
    if (owner == NULL || owner->field_count != owner->field_metadata_count
        || (owner->field_metadata_count > 0 && owner->field_metadata == NULL))
        return NULL;
    for (size_t i = 0; i < mir_decl_header_field_count(owner); i++) {
        const MIRDeclField *field = mir_decl_header_field(owner, i);
        if (mir_decl_field_source_syntax_id(field) != binding_syntax_id)
            continue;
        if (mir_decl_field_name(field) == NULL
            || strcmp(mir_decl_field_name(field), name) != 0)
            return NULL;
        matches++;
        type_name = field->type_name;
    }
    return matches == 1 ? type_name : NULL;
}

const char *
mir_source_local_identifier_type_name(const MIRProgram *program,
                                      const MIRRoutine *routine,
                                      const ASTNode *identifier)
{
    const char *name = ast_identifier_name(identifier);
    uint32_t binding_id = ast_identifier_binding_syntax_id(identifier);
    const MIRSourceLocalType *local;
    const char *parameter_type;
    size_t parameter_matches;

    if (name == NULL || name[0] == '\0' || binding_id == 0)
        return NULL;
    if (ast_identifier_binding_is_host_field(identifier))
        return mir_source_local_owner_field_type_name(program, routine,
            binding_id, name);
    local = mir_routine_source_local_type_fact_by_binding_syntax_id(
        routine, binding_id);
    parameter_type = mir_source_local_param_type_name(program, routine,
        binding_id, name, &parameter_matches);
    if (local != NULL) {
        if (parameter_matches != 0 || strcmp(local->name, name) != 0)
            return NULL;
        return local->type_name;
    }
    return parameter_type;
}

const char *
mir_source_local_member_field_type_name(const MIRProgram *program,
                                        const char *owner_type_name,
                                        const char *member_name)
{
    const MIRDeclField *field = mir_source_local_header_field(
        mir_source_local_decl_header_for_value_type(program, owner_type_name),
        member_name);
    return field != NULL ? field->type_name : NULL;
}

const char *
mir_source_local_member_method_return_type_name(const MIRProgram *program,
                                                const char *owner_type_name,
                                                const char *member_name)
{
    const MIRDeclMethod *method = mir_source_local_header_method(
        mir_source_local_decl_header_for_value_type(program, owner_type_name),
        member_name);
    return method != NULL ? method->return_type_name : NULL;
}

const char *
mir_source_local_decl_call_type_name(const MIRProgram *program,
                                     const char *name)
{
    const MIRDeclHeader *header = mir_source_local_decl_header(program, name);
    const MIRDeclMethod *method;

    if (mir_source_local_decl_header_is_constructor_type(header))
        return header->name;
    if (header != NULL && header->ast_type == AST_INTENT_DECL)
        return "Bool";
    method = mir_source_local_header_method(header, name);
    return method != NULL ? method->return_type_name : NULL;
}

const char *
mir_source_local_owner_method_return_type_name(const MIRProgram *program,
                                               const MIRRoutine *routine,
                                               const char *name)
{
    const char *owner_name = mir_source_local_routine_owner_name(routine);
    const MIRDeclHeader *owner;
    const MIRDeclMethod *method;

    if (name == NULL || owner_name == NULL)
        return NULL;
    owner = mir_source_local_decl_header(program, owner_name);
    method = mir_source_local_header_method(owner, name);
    return method != NULL ? method->return_type_name : NULL;
}

static const char *
mir_source_local_type_find_in_ast_node(ASTNode *node, const char *local_name)
{
    if (node == NULL || local_name == NULL)
        return NULL;
    switch (node->type) {
    case AST_LET_DECL: {
        const char *name = ast_let_name(node);
        if (name != NULL && strcmp(name, local_name) == 0) {
            ASTNode *type_node = ast_let_type(node);
            if (type_node != NULL && type_node->type == AST_TYPE)
                return ast_type_name(type_node);
        }
        return NULL;
    }
    case AST_BLOCK: {
        size_t n = ast_block_statement_count(node);
        for (size_t i = 0; i < n; i++) {
            const char *type_name = mir_source_local_type_find_in_ast_node(
                ast_block_statement(node, i), local_name);
            if (type_name != NULL)
                return type_name;
        }
        return NULL;
    }
    case AST_IF_STMT: {
        const char *type_name = mir_source_local_type_find_in_ast_node(
            ast_if_then_branch(node), local_name);
        if (type_name != NULL)
            return type_name;
        return mir_source_local_type_find_in_ast_node(
            ast_if_else_branch(node), local_name);
    }
    case AST_WHILE_LOOP:
        return mir_source_local_type_find_in_ast_node(
            ast_while_body(node), local_name);
    case AST_FOR_LOOP:
        return mir_source_local_type_find_in_ast_node(
            ast_for_body(node), local_name);
    case AST_WITH_STMT:
        return mir_source_local_type_find_in_ast_node(
            ast_with_body(node), local_name);
    case AST_MATCH_STMT: {
        size_t n = ast_match_case_count(node);
        for (size_t i = 0; i < n; i++) {
            ASTNode *match_case = ast_match_case_at(node, i);
            if (match_case == NULL || match_case->type != AST_MATCH_CASE)
                continue;
            const char *type_name = mir_source_local_type_find_in_ast_node(
                ast_match_case_body(match_case), local_name);
            if (type_name != NULL)
                return type_name;
        }
        return NULL;
    }
    default:
        return NULL;
    }
}

const char *
mir_source_local_type_name_in_ast(ASTNode *body, const char *local_name)
{
    return mir_source_local_type_find_in_ast_node(body, local_name);
}
