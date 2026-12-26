/*
 * Copyright (c) 2025 Pergyra Language Project
 * AST node constructors
 */

#include "ast_constructors_internal.h"
#include "../common/string_compat.h"
#include "../common/numeric_parse.h"

#include <stdlib.h>
#include <string.h>
#include <stdio.h>
static char *
ast_strdup_range(const char *src, size_t len)
{
    char *out = malloc(len + 1);
    if (out == NULL)
        return pergyra_strdup("");

    if (len > 0 && src != NULL) {
        memcpy(out, src, len);
    }
    out[len] = '\0';
    return out;
}

static char *
ast_unescape_string_literal(const char *value)
{
    size_t len;
    char *out;
    size_t i;
    size_t j = 0;

    if (value == NULL)
        return pergyra_strdup("");

    len = strlen(value);
    out = (char *)malloc(len + 1);
    if (out == NULL)
        return pergyra_strdup("");

    for (i = 0; i < len; i++) {
        if (value[i] == '\\' && i + 1 < len) {
            i++;
            switch (value[i]) {
            case 'n': out[j++] = '\n'; break;
            case 'r': out[j++] = '\r'; break;
            case 't': out[j++] = '\t'; break;
            case '\\': out[j++] = '\\'; break;
            case '"': out[j++] = '"'; break;
            case '0': out[j++] = '\0'; break;
            default:
                out[j++] = value[i];
                break;
            }
        } else {
            out[j++] = value[i];
        }
    }
    out[j] = '\0';
    return out;
}

/*
 * Per-parse AST-node budget. A pathologically malformed input (e.g. tens of
 * thousands of injected braces interacting with later constructs) can drive the
 * recursive-descent parser to allocate tens of millions of nodes and exhaust
 * memory. The budget is reset for each parser (ast_reset_node_budget, called
 * from parser_create) and caps a single parse at a generous limit far above any
 * real program; exceeding it is a defined, bounded refusal rather than an
 * out-of-memory kill.
 */
#define AST_NODE_BUDGET_MAX 1000000u
static size_t g_ast_node_budget_used = 0;

void
ast_reset_node_budget(void)
{
    g_ast_node_budget_used = 0;
}

ASTNode* ast_create_node(ASTNodeType type) {
    if (++g_ast_node_budget_used > AST_NODE_BUDGET_MAX) {
        fprintf(stderr,
            "pgy: fatal: AST node budget exceeded; input is too large or "
            "pathologically nested\n");
        exit(1);
    }
    ASTNode* node = calloc(1, sizeof(ASTNode));
    if (!node) {
        fprintf(stderr,
            "pgy: fatal: out of memory allocating AST node; aborting\n");
        abort();
    }
    node->type = type;
    node->access = ACCESS_PUBLIC;
    node->has_explicit_access = false;
    node->is_exported = false;
    node->has_explicit_export = false;
    node->is_async_decl = false;
    node->stable_id = 0;
    return node;
}


ASTNode* ast_create_program(void) {
    ASTNode* node = ast_create_node(AST_PROGRAM);
    node->data.program.statements = NULL;
    node->data.program.count = 0;
    return node;
}

size_t
ast_program_statement_count(const ASTNode* node)
{
    if (node == NULL || node->type != AST_PROGRAM)
        return 0;
    return node->data.program.count;
}

ASTNode**
ast_program_statements(const ASTNode* node, size_t* count_out)
{
    if (count_out != NULL)
        *count_out = ast_program_statement_count(node);
    if (node == NULL || node->type != AST_PROGRAM)
        return NULL;
    return node->data.program.statements;
}

ASTNode*
ast_program_statement(const ASTNode* node, size_t index)
{
    if (node == NULL || node->type != AST_PROGRAM
        || index >= node->data.program.count)
        return NULL;
    return node->data.program.statements[index];
}

// Function declaration
ASTNode* ast_create_function(const char* name) {
    ASTNode* node = ast_create_node(AST_FUNC_DECL);
    node->data.func_decl.name = pergyra_strdup(name);
    node->data.func_decl.params = NULL;
    node->data.func_decl.param_count = 0;
    node->data.func_decl.param_capacity = 0;
    node->data.func_decl.return_type = NULL;
    node->data.func_decl.body = NULL;
    node->data.func_decl.generic_params = NULL;
    node->data.func_decl.where_clause = NULL;
    node->data.func_decl.has_effects_clause = false;
    node->data.func_decl.declared_effects = 0;
    node->data.func_decl.has_caps_clause = false;
    node->data.func_decl.declared_capabilities = 0;
    node->data.func_decl.access = ACCESS_PUBLIC;
    node->data.func_decl.has_explicit_access = false;
    node->data.func_decl.is_action = false;
    node->data.func_decl.required_abilities = NULL;
    node->data.func_decl.required_ability_count = 0;
    node->data.func_decl.required_ability_capacity = 0;
    node->data.func_decl.within_zone = NULL;
    node->data.func_decl.causes_effect = NULL;
    node->data.func_decl.authorized_by = NULL;
    node->data.func_decl.authorized_by_count = 0;
    node->data.func_decl.authorized_by_capacity = 0;
    return node;
}

// Class declaration
ASTNode* ast_create_class(const char* name) {
    ASTNode* node = ast_create_node(AST_CLASS_DECL);
    node->data.class_decl.name = pergyra_strdup(name);
    node->data.class_decl.fields = NULL;
    node->data.class_decl.field_count = 0;
    node->data.class_decl.field_capacity = 0;
    node->data.class_decl.methods = NULL;
    node->data.class_decl.method_count = 0;
    node->data.class_decl.method_capacity = 0;
    node->data.class_decl.generic_params = NULL;
    node->data.class_decl.where_clause = NULL;
    node->data.class_decl.is_struct = false;
    node->data.class_decl.nominal_kind = NOMINAL_DECL_CLASS;
    node->data.class_decl.field_destructures = NULL;
    node->data.class_decl.field_destructure_count = 0;
    node->data.class_decl.field_destructure_capacity = 0;
    return node;
}

ASTNode* ast_create_subject(const char* name) {
    ASTNode* node = ast_create_class(name);
    if (node) {
        node->data.class_decl.nominal_kind = NOMINAL_DECL_SUBJECT;
    }
    return node;
}

ASTNode* ast_create_vessel(const char* name) {
    ASTNode* node = ast_create_struct(name);
    if (node) {
        node->data.class_decl.nominal_kind = NOMINAL_DECL_VESSEL;
    }
    return node;
}

// Struct declaration
ASTNode* ast_create_struct(const char* name) {
    ASTNode* node = ast_create_class(name);
    if (node) {
        node->data.class_decl.is_struct = true;
        node->data.class_decl.nominal_kind = NOMINAL_DECL_STRUCT;
    }
    return node;
}

ASTNode* ast_create_object(const char* name) {
    ASTNode* node = ast_create_struct(name);
    if (node) {
        /* object is a local/internal projection contract, not a struct alias */
        node->data.class_decl.nominal_kind = NOMINAL_DECL_OBJECT;
    }
    return node;
}

ASTNode* ast_create_tobject(const char* name) {
    ASTNode* node = ast_create_struct(name);
    if (node) {
        /* tobject is a boundary transfer contract, not a struct alias */
        node->data.class_decl.nominal_kind = NOMINAL_DECL_TOBJECT;
    }
    return node;
}

ASTNode* ast_create_extern_block(const char* abi) {
    ASTNode* node = ast_create_node(AST_EXTERN_BLOCK);
    if (!node) return NULL;
    node->data.extern_block.abi = pergyra_strdup(abi);
    node->data.extern_block.declarations = NULL;
    node->data.extern_block.count = 0;
    return node;
}

// Let declaration
ASTNode* ast_create_let_declaration(const char* name) {
    ASTNode* node = ast_create_node(AST_LET_DECL);
    node->data.let_decl.name = pergyra_strdup(name);
    node->data.let_decl.type = NULL;
    node->data.let_decl.initializer = NULL;
    node->data.let_decl.is_mutable = false;
    node->data.let_decl.is_alias = false;
    node->data.let_decl.is_match_subject = false;
    node->data.let_decl.is_iteration_source = false;
    return node;
}

ASTNode* ast_create_type_alias(const char* name, ASTNode* target_type) {
    ASTNode* node = ast_create_node(AST_TYPE_ALIAS);
    if (!node) return NULL;
    node->data.type_alias.name = pergyra_strdup(name);
    node->data.type_alias.target_type = target_type;
    return node;
}

ASTNode*
ast_create_lifecycle_declaration(const char* subject)
{
    ASTNode* node = ast_create_node(AST_LIFECYCLE_DECL);
    if (node == NULL)
        return NULL;
    node->data.lifecycle_decl.subject = pergyra_strdup(subject);
    node->data.lifecycle_decl.transitions = NULL;
    node->data.lifecycle_decl.transition_count = 0;
    node->data.lifecycle_decl.transition_capacity = 0;
    return node;
}

bool
ast_lifecycle_add_transition(ASTNode* node, const char* op,
                             const char* from_state, const char* to_state)
{
    LifecycleTransitionDecl *grown;
    LifecycleTransitionDecl *slot;
    char *op_copy;
    char *from_copy;
    char *to_copy;
    size_t next_capacity;

    if (node == NULL || node->type != AST_LIFECYCLE_DECL
        || op == NULL || from_state == NULL || to_state == NULL) {
        return false;
    }

    if (node->data.lifecycle_decl.transition_count
        == node->data.lifecycle_decl.transition_capacity) {
        next_capacity = node->data.lifecycle_decl.transition_capacity == 0
            ? 4
            : node->data.lifecycle_decl.transition_capacity * 2;
        if (next_capacity < node->data.lifecycle_decl.transition_capacity
            || next_capacity > SIZE_MAX / sizeof(LifecycleTransitionDecl)) {
            return false;
        }
        grown = realloc(node->data.lifecycle_decl.transitions,
                        next_capacity * sizeof(LifecycleTransitionDecl));
        if (grown == NULL)
            return false;
        node->data.lifecycle_decl.transitions = grown;
        node->data.lifecycle_decl.transition_capacity = next_capacity;
    }

    op_copy = pergyra_strdup(op);
    from_copy = pergyra_strdup(from_state);
    to_copy = pergyra_strdup(to_state);
    if (op_copy == NULL || from_copy == NULL || to_copy == NULL) {
        free(op_copy);
        free(from_copy);
        free(to_copy);
        return false;
    }

    slot = &node->data.lifecycle_decl.transitions[
        node->data.lifecycle_decl.transition_count++];
    slot->op = op_copy;
    slot->from_state = from_copy;
    slot->to_state = to_copy;
    return true;
}

// With statement
ASTNode* ast_create_with_statement(void) {
    ASTNode* node = ast_create_node(AST_WITH_STMT);
    node->data.with_stmt.slot_type = NULL;
    node->data.with_stmt.alias = NULL;
    node->data.with_stmt.body = NULL;
    node->data.with_stmt.is_secure = false;
    node->data.with_stmt.security_level = NULL;
    return node;
}

ASTNode* ast_create_parallel_block(void) {
    ASTNode* node = ast_create_node(AST_PARALLEL_BLOCK);
    node->data.parallel.tasks = NULL;
    node->data.parallel.task_count = 0;
    return node;
}

ASTNode* ast_create_block(void) {
    ASTNode* node = ast_create_node(AST_BLOCK);
    node->data.block.statements = NULL;
    node->data.block.count = 0;
    node->data.block.is_pin_block = false;
    node->data.block.pin_view_is_write = false;
    node->data.block.pin_source_name = NULL;
    node->data.block.pin_view_name = NULL;
    return node;
}

ASTNode* ast_create_for_loop(void) {
    ASTNode* node = ast_create_node(AST_FOR_LOOP);
    node->data.for_loop.label = NULL;
    node->data.for_loop.variable = NULL;
    node->data.for_loop.range_start = NULL;
    node->data.for_loop.range_end = NULL;
    node->data.for_loop.iterable = NULL;
    node->data.for_loop.body = NULL;
    return node;
}

ASTNode* ast_create_while_loop(void) {
    ASTNode* node = ast_create_node(AST_WHILE_LOOP);
    node->data.while_loop.label = NULL;
    node->data.while_loop.condition = NULL;
    node->data.while_loop.body = NULL;
    return node;
}

// Match statement
ASTNode* ast_create_match_statement(void) {
    ASTNode* node = ast_create_node(AST_MATCH_STMT);
    node->data.match_stmt.subject = NULL;
    node->data.match_stmt.cases = NULL;
    node->data.match_stmt.case_count = 0;
    node->data.match_stmt.case_capacity = 0;
    node->data.match_stmt.default_body = NULL;
    return node;
}

// match case
ASTNode* ast_create_match_case(void) {
    ASTNode* node = ast_create_node(AST_MATCH_CASE);
    node->data.match_case.pattern = NULL;
    node->data.match_case.patterns = NULL;
    node->data.match_case.pattern_count = 0;
    node->data.match_case.pattern_capacity = 0;
    node->data.match_case.guard = NULL;
    node->data.match_case.body = NULL;
    return node;
}

ASTNode* ast_create_import_declaration(const char* path) {
    ASTNode* node = ast_create_node(AST_IMPORT_DECL);
    node->data.import_decl.path = pergyra_strdup(path);
    return node;
}

ASTNode* ast_create_namespace_declaration(const char* name) {
    ASTNode* node = ast_create_node(AST_NAMESPACE_DECL);
    if (!node) return NULL;
    node->data.namespace_decl.name = pergyra_strdup(name);
    node->data.namespace_decl.statements = NULL;
    node->data.namespace_decl.count = 0;
    return node;
}

ASTNode* ast_create_unsafe_block(ASTNode* body) {
    ASTNode* node = ast_create_node(AST_UNSAFE_BLOCK);
    node->data.unsafe_block.body = body;
    node->data.unsafe_block.capability = NULL;
    return node;
}

ASTNode* ast_create_transaction_block(ASTNode* body) {
    ASTNode* node = ast_create_node(AST_TRANSACTION_BLOCK);
    node->data.transaction_block.body = body;
    node->data.transaction_block.compensations = NULL;
    node->data.transaction_block.compensation_count = 0;
    node->data.transaction_block.compensation_capacity = 0;
    return node;
}

ASTNode* ast_create_fail_statement(ASTNode* reason) {
    ASTNode* node = ast_create_node(AST_FAIL_STMT);
    node->data.fail_stmt.reason = reason;
    return node;
}

ASTNode* ast_create_cast(ASTNode* operand, const char* target_type) {
    ASTNode* node = ast_create_node(AST_CAST);
    if (node == NULL)
        return NULL;
    node->data.cast.operand = operand;
    node->data.cast.target_type = target_type != NULL
        ? pergyra_strdup(target_type)
        : NULL;
    return node;
}

ASTNode* ast_create_type_test(ASTNode* operand, const char* target_type) {
    ASTNode* node = ast_create_node(AST_TYPE_TEST);
    if (node == NULL)
        return NULL;
    node->data.type_test.operand = operand;
    node->data.type_test.target_type = target_type != NULL
        ? pergyra_strdup(target_type)
        : NULL;
    return node;
}

ASTNode* ast_create_defer_statement(ASTNode* body) {
    ASTNode* node = ast_create_node(AST_DEFER_STMT);
    node->data.defer_stmt.body = body;
    return node;
}

ASTNode* ast_create_bind_statement(const char* party_var, const char* slot_name,
                                   ASTNode* subject, const char* role_name) {
    ASTNode* node = ast_create_node(AST_BIND_STMT);
    node->data.bind_stmt.party_var = pergyra_strdup(party_var);
    node->data.bind_stmt.slot_name = pergyra_strdup(slot_name);
    node->data.bind_stmt.subject = subject;
    node->data.bind_stmt.role_name = pergyra_strdup(role_name);
    return node;
}

ASTNode*
ast_bind_statement_subject(const ASTNode* node)
{
    if (node == NULL || node->type != AST_BIND_STMT)
        return NULL;
    return node->data.bind_stmt.subject;
}

const char*
ast_bind_statement_party_var(const ASTNode* node)
{
    if (node == NULL || node->type != AST_BIND_STMT)
        return NULL;
    return node->data.bind_stmt.party_var;
}

const char*
ast_bind_statement_slot_name(const ASTNode* node)
{
    if (node == NULL || node->type != AST_BIND_STMT)
        return NULL;
    return node->data.bind_stmt.slot_name;
}

const char*
ast_bind_statement_role_name(const ASTNode* node)
{
    if (node == NULL || node->type != AST_BIND_STMT)
        return NULL;
    return node->data.bind_stmt.role_name;
}

// If statement
ASTNode* ast_create_if_statement(void) {
    ASTNode* node = ast_create_node(AST_IF_STMT);
    node->data.if_stmt.condition = NULL;
    node->data.if_stmt.then_branch = NULL;
    node->data.if_stmt.else_branch = NULL;
    return node;
}

// Return statement
ASTNode* ast_create_return_statement(void) {
    ASTNode* node = ast_create_node(AST_RETURN);
    node->data.return_stmt.value = NULL;
    return node;
}

/* Give statement (docs/181 R2): per-task result of an expression-form
 * parallel join body. */
ASTNode* ast_create_give_statement(ASTNode* value) {
    ASTNode* node = ast_create_node(AST_GIVE_STMT);
    node->data.give_stmt.value = value;
    return node;
}

// Expression constructors
// Binary operation
ASTNode* ast_create_binary(ASTNode* left, Token op, ASTNode* right) {
    ASTNode* node = ast_create_node(AST_BINARY);
    op.text = NULL;
    node->data.binary.left = left;
    node->data.binary.op = op;
    node->data.binary.right = right;
    return node;
}

// Unary operation
ASTNode* ast_create_unary(Token op, ASTNode* operand) {
    ASTNode* node = ast_create_node(AST_UNARY);
    op.text = NULL;
    node->data.unary.op = op;
    node->data.unary.operand = operand;
    return node;
}

// Function call
ASTNode* ast_create_call(ASTNode* callee) {
    ASTNode* node = ast_create_node(AST_CALL);
    node->data.call.callee = callee;
    node->data.call.arguments = NULL;
    node->data.call.arg_names = NULL;
    node->data.call.arg_count = 0;
    node->data.call.generic_args = NULL;
    node->data.call.uses_braced_initializer_syntax = false;
    return node;
}

// Member access
ASTNode* ast_create_member_access(ASTNode* object, const char* member) {
    ASTNode* node = ast_create_node(AST_MEMBER_ACCESS);
    node->data.member.object = object;
    node->data.member.name = pergyra_strdup(member);
    return node;
}

// Array access
ASTNode* ast_create_array_access(ASTNode* array, ASTNode* index) {
    ASTNode* node = ast_create_node(AST_ARRAY_ACCESS);
    node->data.array_access.array = array;
    node->data.array_access.index = index;
    return node;
}

// Assignment
ASTNode* ast_create_assignment(ASTNode* target, ASTNode* value) {
    ASTNode* node = ast_create_node(AST_ASSIGNMENT);
    node->data.assignment.target = target;
    node->data.assignment.value = value;
    return node;
}

// Literal constructors
// Number literal
ASTNode* ast_create_number(const char* value) {
    size_t len = value != NULL ? strlen(value) : 0;
    bool is_long = len > 0 && value[len - 1] == 'L';
    int64_t exact_long_value = 0;
    if (is_long && !pgy_parse_i64_with_suffix(value, 'L', &exact_long_value))
        return NULL;
    ASTNode* node = ast_create_node(AST_NUMBER);
    node->data.number.is_long = is_long;
    node->data.number.is_float = false;
    node->data.number.exact_long_value = exact_long_value;
    if (value != NULL) {
        node->data.number.is_float = strchr(value, '.') != NULL;
    }
    node->data.number.value = strtod(value, NULL);
    return node;
}

// String literal
ASTNode* ast_create_string(const char* value) {
    ASTNode* node = ast_create_node(AST_STRING);
    // Strip quote delimiters before unescaping.
    size_t len = strlen(value);
    const char *inner = value;
    size_t inner_len = len;
    bool is_multiline = len >= 6 &&
        strncmp(value, "\"\"\"", 3) == 0 &&
        strncmp(value + len - 3, "\"\"\"", 3) == 0;

    if (is_multiline) {
        inner = value + 3;
        inner_len = len - 6;
    } else if (len >= 2 && value[0] == '"' && value[len - 1] == '"') {
        inner = value + 1;
        inner_len = len - 2;
    }

    if (is_multiline) {
        node->data.string.value = ast_strdup_range(inner, inner_len);
        if (node->data.string.value == NULL) {
            node->data.string.value = pergyra_strdup("");
        }
    } else if (inner_len > 0) {
        char *raw = pergyra_strndup(inner, inner_len);
        node->data.string.value = ast_unescape_string_literal(raw);
        free(raw);
    } else {
        node->data.string.value = ast_unescape_string_literal("");
    }
    return node;
}

void ast_morph_to_string(ASTNode* node, const char* value) {
    if (node == NULL)
        return;
    node->type = AST_STRING;
    node->data.string.value = pergyra_strdup(value != NULL ? value : "");
}

ASTNode* ast_create_boolean(bool value) {
    ASTNode* node = ast_create_node(AST_BOOLEAN);
    node->data.boolean.value = value;
    return node;
}

// Identifier
ASTNode* ast_create_identifier(const char* name) {
    ASTNode* node = ast_create_node(AST_IDENTIFIER);
    node->data.identifier.name = pergyra_strdup(name);
    return node;
}

// Type reference
ASTNode* ast_create_type(const char* name) {
    ASTNode* node = ast_create_node(AST_TYPE);
    node->data.type.name = pergyra_strdup(name);
    node->data.type.generic_args = NULL;
    node->data.type.tuple_elements = NULL;
    node->data.type.tuple_element_count = 0;
    return node;
}

/* Build `name<inner_type>` where inner_type is an owned AST_TYPE node. The
 * returned node takes ownership of inner_type. On allocation failure the
 * bare `name` type (no generic argument) is returned so the caller still has
 * a usable type reference. */
ASTNode* ast_create_generic_type(const char* name, ASTNode* inner_type) {
    ASTNode* node = ast_create_type(name);
    GenericParams* args;
    GenericParam** slots;
    GenericParam* param;

    if (node == NULL || inner_type == NULL)
        return node;

    args = calloc(1, sizeof(GenericParams));
    slots = calloc(1, sizeof(GenericParam*));
    param = calloc(1, sizeof(GenericParam));
    if (args == NULL || slots == NULL || param == NULL)
    {
        free(args);
        free(slots);
        free(param);
        return node;
    }

    param->name = inner_type->data.type.name != NULL
        ? pergyra_strdup(inner_type->data.type.name) : NULL;
    param->constraint = inner_type;
    slots[0] = param;
    args->params = slots;
    args->count = 1;
    args->capacity = 1;
    node->data.type.generic_args = args;
    return node;
}
