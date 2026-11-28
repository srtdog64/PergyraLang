/*
 * Copyright (c) 2025 Pergyra Language Project
 * All rights reserved.
 *
 * ClaimSlot / ClaimSecureSlot let-binding ownership handling.
 */

#include <stdio.h>

#include "../diag_codes.h"
#include "type_checker_internal.h"
#include "type_checker_flow_universe.h"
#include "type_checker_ownership_let_internal.h"
#include "../function_param_flow/function_param_publication_owner.h"

bool
ownership_let_try_claim_slot_decl(ASTNode *node,
                                  SemanticContext *ctx,
                                  const char *name,
                                  ASTNode *init,
                                  ASTNode *ann,
                                  bool *handled)
{
    const char *callee_name;
    BuiltinKind bk;
    bool is_secure;
    Type *slot_type = NULL;
    char token_name_buf[256];
    const char *paired_token = NULL;
    Symbol *sym;
    Type *token_type = NULL;

    if (handled != NULL)
        *handled = false;
    if (init == NULL || init->type != AST_CALL
        || ast_call_callee(init) == NULL
        || ast_call_callee(init)->type != AST_IDENTIFIER) {
        return true;
    }

    callee_name = ast_identifier_name(ast_call_callee(init));
    bk = builtin_resolve(callee_name);
    if (bk != BUILTIN_CLAIM_SLOT && bk != BUILTIN_CLAIM_SECURE_SLOT)
        return true;
    /* A lexical callable is not the canonical resource constructor. */
    if (scope_lookup(ctx->scope, callee_name) != NULL)
        return true;

    if (handled != NULL)
        *handled = true;
    /* Only this initializer's own refusal stops the declaration; an error
     * elsewhere in the program must not leave the name undeclared and turn
     * every later use into an undefined-symbol cascade. */
    size_t initializer_diagnostic_base = ctx->diagnostic_count;
    (void)type_check_expression(init, ctx);
    for (size_t i = initializer_diagnostic_base; i < ctx->diagnostic_count; i++) {
        Diagnostic *diagnostic = ctx->diagnostics[i];
        if (diagnostic != NULL && diagnostic->level == DIAG_ERROR)
            return false;
    }
    uint32_t checked_builtin = 0;
    if (!ast_call_semantic_callee_builtin_kind(init, &checked_builtin)
        || checked_builtin != (uint32_t)bk
        || ast_call_semantic_callee_declared_callable(init)
        || ast_call_semantic_callee_decl_id(init) != 0
        || ast_call_semantic_callee_value_binding_id(init) != 0) {
        semantic_error(ctx, init, "Slot claim requires the checked canonical builtin identity");
        return false;
    }
    is_secure = (bk == BUILTIN_CLAIM_SECURE_SLOT);
    if (is_secure)
        semantic_record_effect(ctx, EFFECT_SECURE);

    if (ann != NULL) {
        Type *ann_type = ownership_let_resolve_type_ref(ann, ctx);
        if (ann_type == NULL)
            ann_type = TYPE_UNKNOWN;
        if (ann_type->kind == TYPE_KIND_SLOT) {
            slot_type = ann_type;
            is_secure = type_slot_is_secure(ann_type);
        } else {
            slot_type = type_create_slot(ann_type, is_secure);
        }
    } else {
        Type *inner_type =
            ownership_let_resolve_first_call_type_arg(init, ctx);
        if (inner_type == NULL || inner_type == TYPE_UNKNOWN) {
            semantic_error_with_hints(ctx,
                PGY_CODE_SEM_INFER_REQUIRED,
                PGY_CAUSE_INFER_NO_SOURCE,
                PGY_FIX_ANNOTATE_CONCRETE_TYPE,
                init,
                "Cannot infer %s<T> from %s without a type argument or annotation.\n"
                "Reason:\n"
                "- %s allocates a resource but carries no payload value\n"
                "- defaulting the slot payload to Int would discard generic evidence\n"
                "Fix:\n"
                "- write 'let %s: %s<T> = %s()' with a concrete T\n"
                "- or call '%s<T>()' with a concrete T",
                is_secure ? "SecureSlot" : "Slot",
                callee_name,
                callee_name,
                name != NULL ? name : "slot",
                is_secure ? "SecureSlot" : "Slot",
                callee_name,
                callee_name);
            inner_type = TYPE_UNKNOWN;
        }
        slot_type = type_create_slot(inner_type, is_secure);
    }

    if (is_secure) {
        if (!semantic_format_secure_token_name(
                token_name_buf, sizeof(token_name_buf), name, node, ctx))
            return true;
        paired_token = token_name_buf;
    }
    sym = symbol_create_slot(name, slot_type, is_secure, paired_token,
                             node->line, node->column);
    symbol_mark_declaration(sym, ast_node_stable_id(node), false);
    if (scope_declare(ctx->scope, sym)
        && !resource_flow_universe_record_declaration(ctx, sym)) {
        semantic_error(ctx, node,
            "ResourceFlowUniverse declaration identity allocation failed");
        return false;
    }
    if (is_secure) {
        Symbol *tok = symbol_create_token(paired_token, name,
                                          node->line, node->column);
        if (tok != NULL && slot_type != NULL
            && slot_type->kind == TYPE_KIND_SLOT) {
            Type *token_args[1] = { type_slot_inner_type(slot_type) };
            tok->type = type_create_constructed(TYPE_TOKEN, token_args, 1);
            token_type = tok->type;
        }
        if (!scope_declare(ctx->scope, tok))
            symbol_destroy(tok);
    }
    scope_register_slot(ctx->scope, sym);
    if (!ctx->has_error && semantic_param_publication_pending(ctx) &&
        !semantic_param_publication_record_owned_slot_binding(ctx, node, slot_type, ast_node_stable_id(node), token_type, 0, paired_token)) {
        semantic_error(ctx, node, "Checked Slot birth publication failed");
        return false;
    }
    return true;
}
