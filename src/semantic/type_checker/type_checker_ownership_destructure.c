/*
 * Copyright (c) 2025 Pergyra Language Project
 * All rights reserved.
 *
 * Destructuring ownership-boundary checks.
 */

#include <string.h>

#include "../diag_codes.h"
#include "type_checker_internal.h"
#include "type_checker_flow_universe.h"
#include "type_checker_ownership_consumers_internal.h"
#include "type_checker_ownership_internal.h"
#include "type_checker_ownership_let_internal.h"
#include "../destructure_type_fact.h"
#include "../function_param_flow/function_param_publication_owner.h"
#include "../array_storage_release_owner.h"

static Type *
ownership_destructure_normalize_type(Type *type)
{
    return type != NULL ? type : TYPE_UNKNOWN;
}

static uint32_t
ownership_destructure_binding_syntax_id(const ASTNode *node,
                                        size_t binding_index)
{
    if (node == NULL)
        return 0;
    return ast_let_destructure_binding_stable_id(node, binding_index);
}

static bool
type_check_let_destructure_tail(ASTNode *node, ASTNode *init,
                                SemanticContext *ctx)
{
    Type *init_type = init != NULL
        ? ownership_destructure_normalize_type(type_check_expression(init, ctx))
        : TYPE_UNKNOWN;

    if (type_is_tuple(init_type)) {
        size_t arity = type_tuple_arity(init_type);
        size_t binds = ast_let_destructure_name_count(node);
        if (arity != binds) {
            semantic_error_with_hints(ctx, PGY_CODE_SEM_TYPE_MISMATCH,
                PGY_CAUSE_DESTRUCTURING_ARITY_MISMATCH,
                PGY_FIX_ALIGN_DESTRUCTURING_ARITY,
                node,
                "Tuple destructuring arity mismatch: binding %llu, tuple arity %llu",
                (unsigned long long) binds, (unsigned long long) arity);
            return false;
        }
        for (size_t i = 0; i < binds; i++) {
            const char *binding_name = ast_let_destructure_name(node, i);
            Type *elem = type_tuple_get_element(init_type, i);
            if (!semantic_destructure_type_fact_record(ctx, node, i, binds,
                    elem != NULL ? elem : TYPE_UNKNOWN)) {
                semantic_error(ctx, node,
                    "Destructure binding type fact capture failed");
                return false;
            }
            if (init != NULL) {
                semantic_validate_borrowed_escape(
                    node, init, ctx, init_type, NULL,
                    OWNERSHIP_CONSUMER_DESTRUCTURE_TARGET_BINDING, NULL,
                    binding_name, NULL,
                    false, NULL, NULL);
            }
            semantic_local_name_rule_check(ctx, node, binding_name);
            Symbol *s = symbol_create_variable(
                binding_name,
                elem != NULL ? elem : TYPE_UNKNOWN,
                node->line, node->column);
            symbol_mark_declaration(s,
                ownership_destructure_binding_syntax_id(
                    node, i), false);
            if (init != NULL && init->type == AST_TUPLE_LITERAL
                && i < ast_tuple_literal_count(init))
                semantic_array_storage_initialize(
                    s, ast_tuple_literal_element(init, i), ctx);
            scope_declare(ctx->scope, s);
        }
        return true;
    }

    for (size_t i = 0; i < ast_let_destructure_name_count(node); i++) {
        const char *binding_name = ast_let_destructure_name(node, i);
        Type *elem_type = TYPE_UNKNOWN;
        if (type_is_constructed_named(init_type, "Array")
            || type_is_constructed_named(init_type, "Slice")) {
            elem_type = type_get_constructed_arg(init_type, 0);
        }
        if (!semantic_destructure_type_fact_record(ctx, node, i,
                ast_let_destructure_name_count(node), elem_type)) {
            semantic_error(ctx, node,
                "Destructure binding type fact capture failed");
            return false;
        }
        if (init != NULL) {
            semantic_validate_borrowed_escape(
                node, init, ctx, init_type, NULL,
                OWNERSHIP_CONSUMER_DESTRUCTURE_TARGET_BINDING, NULL,
                binding_name, NULL,
                false, NULL, NULL);
        }
        semantic_local_name_rule_check(ctx, node, binding_name);
        Symbol *s = symbol_create_variable(
            binding_name, elem_type,
            node->line, node->column);
        symbol_mark_declaration(s,
            ownership_destructure_binding_syntax_id(
                node, i), false);
        scope_declare(ctx->scope, s);
    }

    return true;
}

bool
type_check_let_destructure_stmt(ASTNode *node, SemanticContext *ctx)
{
    ASTNode *init;

    if (node == NULL || node->type != AST_LET_DESTRUCTURE)
        return true;

    init = ast_let_destructure_initializer(node);

    if (init != NULL
        && init->type == AST_CALL
        && ast_call_callee(init) != NULL
        && ast_call_callee(init)->type == AST_IDENTIFIER
        && ast_identifier_name(ast_call_callee(init)) != NULL
        && ast_call_generic_arg_count(init) >= 1) {
        const char *callee_name =
            ast_identifier_name(ast_call_callee(init));
        bool is_claim_slot =
            (strcmp(callee_name, "ClaimSlot") == 0);
        bool is_claim_secure =
            (strcmp(callee_name, "ClaimSecureSlot") == 0);
        if ((is_claim_slot || is_claim_secure)
            && scope_lookup(ctx->scope, callee_name) == NULL) {
            (void)type_check_expression(init, ctx);
            if (ctx->has_error)
                return false;
            uint32_t checked_builtin = 0;
            BuiltinKind expected_builtin = is_claim_secure
                ? BUILTIN_CLAIM_SECURE_SLOT : BUILTIN_CLAIM_SLOT;
            if (!ast_call_semantic_callee_builtin_kind(init, &checked_builtin)
                || checked_builtin != (uint32_t)expected_builtin
                || ast_call_semantic_callee_declared_callable(init)
                || ast_call_semantic_callee_decl_id(init) != 0
                || ast_call_semantic_callee_value_binding_id(init) != 0) {
                semantic_error(ctx, init, "Slot claim requires the checked canonical builtin identity");
                return false;
            }
            Type *inner_type =
                ownership_let_resolve_first_call_type_arg(init, ctx);
            if (inner_type == NULL)
                inner_type = TYPE_UNKNOWN;

            Type *slot_type = type_create_slot(inner_type, is_claim_secure);
            if (is_claim_secure)
                semantic_record_effect(ctx, EFFECT_SECURE);

            if (is_claim_secure && ast_let_destructure_name_count(node) == 2) {
                const char *slot_name =
                    ast_let_destructure_name(node, 0);
                const char *token_name =
                    ast_let_destructure_name(node, 1);
                Symbol *slot_sym = symbol_create_slot(slot_name, slot_type,
                    true, token_name, node->line, node->column);
                Type *token_args[1] = { inner_type };
                Type *token_type = type_create_constructed(TYPE_TOKEN,
                    token_args, 1);
                if (!semantic_destructure_type_fact_record(ctx, node, 0, 2,
                        slot_type)
                    || !semantic_destructure_type_fact_record(ctx, node, 1, 2,
                        token_type)) {
                    semantic_error(ctx, node,
                        "Secure claim destructure type fact capture failed");
                    symbol_destroy(slot_sym);
                    return false;
                }
                symbol_mark_declaration(slot_sym,
                    ownership_destructure_binding_syntax_id(
                        node, 0), false);
                if (scope_declare(ctx->scope, slot_sym)
                    && !resource_flow_universe_record_declaration(ctx, slot_sym)) {
                    semantic_error(ctx, node,
                        "ResourceFlowUniverse declaration identity allocation failed");
                    return false;
                }
                Symbol *tok_sym = symbol_create_token(token_name,
                    slot_name, node->line, node->column);
                if (tok_sym != NULL)
                    tok_sym->type = token_type;
                symbol_mark_declaration(tok_sym,
                    ownership_destructure_binding_syntax_id(
                        node, 1), false);
                if (!scope_declare(ctx->scope, tok_sym))
                    symbol_destroy(tok_sym);
                scope_register_slot(ctx->scope, slot_sym);
                if (!ctx->has_error && semantic_param_publication_pending(ctx) &&
                    !semantic_param_publication_record_owned_slot_binding(ctx, node, slot_type,
                        ownership_destructure_binding_syntax_id(node, 0), token_type,
                        ownership_destructure_binding_syntax_id(node, 1), token_name)) {
                    semantic_error(ctx, node, "Checked secure Slot birth publication failed"); return false;
                }
                return true;
            }
            if (is_claim_slot && ast_let_destructure_name_count(node) == 1) {
                const char *slot_name =
                    ast_let_destructure_name(node, 0);
                Symbol *slot_sym = symbol_create_slot(slot_name, slot_type,
                    false, NULL, node->line, node->column);
                if (!semantic_destructure_type_fact_record(ctx, node, 0, 1,
                        slot_type)) {
                    semantic_error(ctx, node,
                        "Slot claim destructure type fact capture failed");
                    symbol_destroy(slot_sym);
                    return false;
                }
                symbol_mark_declaration(slot_sym,
                    ownership_destructure_binding_syntax_id(
                        node, 0), false);
                if (scope_declare(ctx->scope, slot_sym)
                    && !resource_flow_universe_record_declaration(ctx, slot_sym)) {
                    semantic_error(ctx, node,
                        "ResourceFlowUniverse declaration identity allocation failed");
                    return false;
                }
                scope_register_slot(ctx->scope, slot_sym);
                if (!ctx->has_error && semantic_param_publication_pending(ctx) &&
                    !semantic_param_publication_record_owned_slot_binding(ctx, node, slot_type,
                        ownership_destructure_binding_syntax_id(node, 0), NULL, 0, NULL)) {
                    semantic_error(ctx, node, "Checked Slot birth publication failed"); return false;
                }
                return true;
            }
        }
    }

    return type_check_let_destructure_tail(node, init, ctx);
}
