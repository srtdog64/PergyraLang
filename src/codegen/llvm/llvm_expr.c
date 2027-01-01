/*
 * Copyright (c) 2025 Pergyra Language Project
 * All rights reserved.
 *
 * LLVM backend expression emission.
 */

#ifdef PGY_LLVM_ENABLED

#include "llvm_internal.h"
#include "../../compiler/mir/mir_string_result.h"

LLVMValueRef llvm_emit_expression(ASTNode *node, LLVMGenCtx *ctx);
#include "llvm_expr_emit_support.h"
#include "llvm_expr_aggregate.h"
#include "llvm_expr_cast.h"
#include "llvm_expr_member_lvalue.h"
#include "llvm_expr_host_spawn_literal_helpers.h"
#include "llvm_expr_spawn_call_helpers.h"
#include "llvm_expr_banner_string_helpers.h"
#include "llvm_expr_string_coerce.h"
#include "llvm_expr_identifier_slot_helpers.h"
#include "llvm_expr_assignment_member_projection.h"
#include "llvm_expr_member_access.h"
#include "llvm_expr_scalar_core.h"
#include "llvm_expr_call_projection_sync.h"
#include "llvm_expr_call_methods_domain_slice.h"
#include "llvm_expr_event_calls.h"
#include "llvm_mir_async_fact.h"
#include "llvm_member_call_emit.h"
#include "llvm_expr_call_owners.h"
#include "llvm_ordered_operand.h"

/* A hoisted lambda body is its own function: its returns run only the
 * defers it registers itself, never the enclosing function's. */
typedef struct {
    int counts[MAX_SCOPE_DEPTH];
    const MIRBasicBlock *exit_block;
} LLVMLambdaDeferFrame;

static void
llvm_lambda_defer_frame_enter(LLVMGenCtx *ctx, LLVMLambdaDeferFrame *frame)
{
    memcpy(frame->counts, ctx->defer_body_counts, sizeof(frame->counts));
    frame->exit_block = ctx->current_defer_exit_block;
    for (int depth = 0; depth < ctx->defer_scope_depth
            && depth < MAX_SCOPE_DEPTH; depth++)
        ctx->defer_body_counts[depth] = 0;
    ctx->current_defer_exit_block = NULL;
}

static void
llvm_lambda_defer_frame_leave(LLVMGenCtx *ctx,
                              const LLVMLambdaDeferFrame *frame)
{
    memcpy(ctx->defer_body_counts, frame->counts, sizeof(frame->counts));
    ctx->current_defer_exit_block = frame->exit_block;
}

/* Closure environment ABI (docs/135 Stage A). Emit a captured lambda as a
 * value of struct type { fn_ptr, env }: the hoisted function takes the env as a
 * hidden leading pointer parameter and reads each capture through a shadow
 * alloca; the closure value is materialized in the enclosing function with the
 * captured values snapshotted into the env. */
static LLVMValueRef
llvm_emit_captured_lambda(ASTNode *node, LLVMGenCtx *ctx)
{
    int lid = ctx->lambda_counter++;
    int pc = (int)ast_lambda_param_count(node);
    size_t cap_count = ast_lambda_capture_count(node);
    ASTNode *lambda_body = ast_lambda_body(node);
    LLVMTypeRef env_ty = NULL;
    LLVMTypeRef fn_ty = NULL;
    LLVMTypeRef clo_ty = llvm_closure_struct_type(ctx, node, &env_ty, &fn_ty);
    LLVMTypeRef ret_type;
    char lname[128];
    LLVMValueRef lfn;
    LLVMValueRef env_param;
    LLVMValueRef env_val;
    LLVMValueRef clo_val;

    if (ctx->has_error || clo_ty == NULL || env_ty == NULL || fn_ty == NULL)
        return llvm_expression_error(ctx, node,
            "LLVM closure could not lower its environment type");

    ret_type = llvm_stmt_lambda_return_type(ctx, node);
    if (ctx->has_error || ret_type == NULL)
        return llvm_expression_error(ctx, node,
            "LLVM closure could not lower return type");

    if (!llvm_expr_lambda_name(ctx, node, lname, sizeof(lname), lid))
        return NULL;
    lfn = LLVMAddFunction(ctx->module, lname, fn_ty);
    llvm_register_function(ctx, LLVMGetValueName(lfn), lfn, fn_ty, ret_type);

    LLVMBasicBlockRef saved_bb = LLVMGetInsertBlock(ctx->builder);
    LLVMValueRef saved_fn = ctx->current_function;
    LLVMTypeRef saved_ret = ctx->current_ret_type;
    LLVMTypeRef saved_function_ret = ctx->current_function_ret_type;
    const char *saved_return_type_name = ctx->current_return_type_name;
    ASTNode *saved_return_callable_type = ctx->current_return_callable_type;
    /* A lambda hoisted out of a parallel-join wrapper body must not
     * inherit the wrapper's give/any cells: its loops are not join
     * back-edges and a retire ret would target the wrong function. */
    LLVMValueRef saved_pjoin_give_ptr = ctx->pjoin_give_ptr;
    LLVMTypeRef saved_pjoin_give_type = ctx->pjoin_give_type;
    LLVMValueRef saved_pjoin_any_state = ctx->pjoin_any_state_ptr;
    LLVMValueRef saved_pjoin_any_res = ctx->pjoin_any_res_ptr;
    LLVMLexicalRegistrySnapshot lexical_snapshot =
        llvm_lexical_registry_snapshot(ctx);
    LLVMLambdaDeferFrame defer_frame;

    llvm_lambda_defer_frame_enter(ctx, &defer_frame);
    ctx->current_function = lfn;
    ctx->current_ret_type = ret_type;
    ctx->current_function_ret_type = ret_type;
    ctx->pjoin_give_ptr = NULL;
    ctx->pjoin_give_type = NULL;
    ctx->pjoin_any_state_ptr = NULL;
    ctx->pjoin_any_res_ptr = NULL;
    {
        ASTNode *lambda_return_type = ast_lambda_return_type(node);
        ctx->current_return_type_name = lambda_return_type != NULL
            ? llvm_stmt_render_type_annotation_copy(ctx, lambda_return_type)
            : NULL;
        ctx->current_return_callable_type = lambda_return_type != NULL
            && lambda_return_type->type == AST_EVENT_HANDLER_TYPE
                ? lambda_return_type : NULL;
    }

    LLVMBasicBlockRef entry = LLVMAppendBasicBlockInContext(
        ctx->context, lfn, "entry");
    LLVMPositionBuilderAtEnd(ctx->builder, entry);
    llvm_scope_push(ctx);

    /* Shadow allocas for captures, read from the env pointer (param 0). */
    env_param = LLVMGetParam(lfn, 0);
    for (size_t i = 0; i < cap_count; i++) {
        const char *cap_name = ast_lambda_capture_name(node, i);
        LLVMTypeRef field_ty = LLVMStructGetTypeAtIndex(env_ty, (unsigned)i);
        LLVMValueRef field_ptr = LLVMBuildStructGEP2(ctx->builder, env_ty,
            env_param, (unsigned)i, cap_name);
        LLVMValueRef cap_val = LLVMBuildLoad2(ctx->builder, field_ty,
            field_ptr, cap_name);
        LLVMValueRef cap_alloca = LLVMBuildAlloca(ctx->builder, field_ty,
            cap_name);
        LLVMBuildStore(ctx->builder, cap_val, cap_alloca);
        llvm_scope_declare(ctx, cap_name, cap_alloca, field_ty);
    }

    /* Lambda parameters occupy LLVM params 1..pc (env is param 0). */
    for (int j = 0; j < pc; j++) {
        ASTNode *p = ast_lambda_param(node, (size_t)j);
        const char *pname = NULL;
        if (p != NULL && p->type == AST_IDENTIFIER)
            pname = ast_identifier_name(p);
        else if (p != NULL && p->type == AST_LET_DECL)
            pname = ast_let_name(p);
        if (pname == NULL || pname[0] == '\0') {
            llvm_expression_error(ctx, node,
                "LLVM closure requires named parameters");
            break;
        }
        LLVMValueRef param_val = LLVMGetParam(lfn, (unsigned)(j + 1));
        LLVMTypeRef pty = LLVMTypeOf(param_val);
        LLVMValueRef param_alloca = LLVMBuildAlloca(ctx->builder, pty, pname);
        LLVMBuildStore(ctx->builder, param_val, param_alloca);
        llvm_scope_declare(ctx, pname, param_alloca, pty);
        llvm_register_typed_var_binding(ctx, pname, param_alloca,
            llvm_stmt_lambda_param_type_node(ctx, node, p, (size_t)j));
    }

    if (lambda_body != NULL) {
        if (lambda_body->type == AST_BLOCK) {
            llvm_emit_block(lambda_body, ctx);
        } else {
            LLVMValueRef val = llvm_emit_expression(lambda_body, ctx);
            if (ret_type != ctx->type_void && val != NULL)
                LLVMBuildRet(ctx->builder, val);
            else if (ret_type == ctx->type_void)
                LLVMBuildRetVoid(ctx->builder);
            else {
                llvm_expression_error(ctx, node,
                    "LLVM closure could not lower body expression");
                LLVMValueRef zero = llvm_zero_value_for_type(ctx, ret_type);
                if (zero != NULL)
                    LLVMBuildRet(ctx->builder, zero);
            }
        }
    }
    if (LLVMGetBasicBlockTerminator(
            LLVMGetInsertBlock(ctx->builder)) == NULL) {
        if (ret_type == ctx->type_void)
            LLVMBuildRetVoid(ctx->builder);
        else {
            LLVMValueRef zero = llvm_zero_value_for_type(ctx, ret_type);
            if (zero != NULL)
                LLVMBuildRet(ctx->builder, zero);
        }
    }

    llvm_scope_pop(ctx);
    llvm_lexical_registry_restore(ctx, lexical_snapshot);
    llvm_lambda_defer_frame_leave(ctx, &defer_frame);
    ctx->current_function = saved_fn;
    ctx->current_ret_type = saved_ret;
    ctx->current_function_ret_type = saved_function_ret;
    ctx->current_return_type_name = saved_return_type_name;
    ctx->current_return_callable_type = saved_return_callable_type;
    ctx->pjoin_give_ptr = saved_pjoin_give_ptr;
    ctx->pjoin_give_type = saved_pjoin_give_type;
    ctx->pjoin_any_state_ptr = saved_pjoin_any_state;
    ctx->pjoin_any_res_ptr = saved_pjoin_any_res;
    if (saved_bb != NULL)
        LLVMPositionBuilderAtEnd(ctx->builder, saved_bb);

    /* Materialize the closure value: snapshot captures from the enclosing scope
     * into the env, then build { fn, env }. */
    env_val = LLVMGetUndef(env_ty);
    for (size_t i = 0; i < cap_count; i++) {
        const char *cap_name = ast_lambda_capture_name(node, i);
        LLVMVarEntry entry;
        if (!llvm_scope_lookup_snapshot(ctx, cap_name, &entry))
            return llvm_expression_error(ctx, node,
                "LLVM closure capture is not in the enclosing scope");
        LLVMValueRef loaded = LLVMBuildLoad2(ctx->builder, entry.type,
            entry.alloca, cap_name);
        env_val = LLVMBuildInsertValue(ctx->builder, env_val, loaded,
            (unsigned)i, llvm_tmp_name(ctx));
    }
    clo_val = LLVMGetUndef(clo_ty);
    clo_val = LLVMBuildInsertValue(ctx->builder, clo_val, lfn, 0,
        llvm_tmp_name(ctx));
    clo_val = LLVMBuildInsertValue(ctx->builder, clo_val, env_val, 1,
        llvm_tmp_name(ctx));
    return clo_val;
}

/* A reader consumes the actual SSA operands evaluated by its emitter. Nested
 * readers finish before publishing their own value to the enclosing frame. */
typedef struct LLVMStringOperands {
    const ASTNode *nodes[PGY_STRING_OPERANDS];
    LLVMValueRef values[PGY_STRING_OPERANDS];
} LLVMStringOperands;

static LLVMValueRef llvm_emit_value(ASTNode *node, LLVMGenCtx *ctx);

LLVMValueRef
llvm_ordered_operand(const LLVMGenCtx *ctx, const ASTNode *node)
{
    for (const LLVMOrderedOperands *at = ctx->ordered_operands; at != NULL;
         at = at->outer) {
        for (size_t i = 0; i < at->count; i++) {
            if (at->nodes[i] == node)
                return at->values[i];
        }
    }
    return NULL;
}

LLVMValueRef
llvm_emit_expression(ASTNode *node, LLVMGenCtx *ctx)
{
    if (!ctx || !node || ctx->has_error) return NULL;
    LLVMValueRef ordered = llvm_ordered_operand(ctx, node);
    if (ordered != NULL) return ordered;
    if (ctx->pending_value_copy == node) {
        ctx->pending_value_copy = NULL;
        LLVMValueRef text = llvm_emit_expression(node, ctx);
        LLVMFuncEntry *concat = llvm_lookup_function(ctx, "StringConcat");
        if (!text || !concat || LLVMTypeOf(text) != ctx->type_i8ptr)
            return llvm_expression_error(ctx, node, "Missing text for the release plan to copy");
        LLVMValueRef args[] = {text, LLVMBuildGlobalStringPtr(ctx->builder, "", "empty")};
        return LLVMBuildCall2(ctx->builder, concat->fn_type, concat->fn, args, 2, "copied");
    }
    if (node->type != AST_BINARY && node->type != AST_CALL)
        return llvm_emit_value(node, ctx);

    const unsigned mask = ctx->mir
        ? pgy_string_site(ctx->mir->string_lifetime, ast_node_stable_id(node))
            & PGY_STRING_RELEASE_MASK : 0;
    LLVMStringOperands *outer = ctx->string_operands;
    LLVMStringOperands frame = {0};
    if (mask) {
        for (unsigned i = 0; i < PGY_STRING_OPERANDS; i++)
            if (mask & (1u << i))
                frame.nodes[i] = node->type == AST_CALL ? ast_call_argument(node, i)
                    : i == 0 ? ast_binary_left(node) : ast_binary_right(node);
        ctx->string_operands = &frame;
    }
    LLVMValueRef value = llvm_emit_value(node, ctx);
    ctx->string_operands = outer;
    if (ctx->has_error) return NULL;
    if (mask) {
        LLVMFuncEntry *release = llvm_lookup_function(ctx, "free");
        for (unsigned i = 0; i < PGY_STRING_OPERANDS; i++) {
            if (!(mask & (1u << i))) continue;
            if (!release || !frame.values[i] ||
                LLVMGetTypeKind(LLVMTypeOf(frame.values[i])) != LLVMPointerTypeKind)
                return llvm_expression_error(ctx, node, "Missing String release operand");
            LLVMBuildCall2(ctx->builder, release->fn_type, release->fn, &frame.values[i], 1, "");
        }
    }
    const MIRInstruction *inst = ctx->current_mir_instruction;
    if (inst && inst->stored_array_site == node) {
        if (!ctx->stored_arrays || !ctx->current_mir_routine ||
            inst->stored_array_slot >= ctx->current_mir_routine->stored_array_count || !value ||
            LLVMTypeOf(value) != LLVMGetAllocatedType(ctx->stored_arrays[inst->stored_array_slot]))
            return llvm_expression_error(ctx, node, "Invalid stored array receipt");
        LLVMBuildStore(ctx->builder, value, ctx->stored_arrays[inst->stored_array_slot]);
    }
    size_t slot = mir_string_leaf_slot(inst, node);
    if (slot != SIZE_MAX) {
        const MIRRoutine *r = ctx->current_mir_routine;
        LLVMValueRef dest = NULL;
        bool returning = inst->kind == MIR_INST_RETURN || inst->string_receipt_forward;
        if (returning && r && slot < r->string_receipt_width) {
            LLVMValueRef index = LLVMConstInt(ctx->type_i64, slot, false);
            dest = LLVMBuildGEP2(ctx->builder, ctx->type_i8ptr,
                LLVMGetParam(ctx->current_function, LLVMCountParams(ctx->current_function) - 1),
                &index, 1, "receipt.field");
        } else if (!returning && r && ctx->local_strings && slot < r->local_string_count)
            dest = ctx->local_strings[slot];
        if (!value || !dest || LLVMTypeOf(value) != ctx->type_i8ptr)
            return llvm_expression_error(ctx, node, "Invalid String allocation receipt");
        LLVMBuildStore(ctx->builder, value, dest);
    }
    if (outer) {
        for (unsigned i = 0; i < PGY_STRING_OPERANDS; i++) {
            if (outer->nodes[i] != node) continue;
            if (outer->values[i])
                return llvm_expression_error(ctx, node, "String operand evaluated twice");
            outer->values[i] = value;
        }
    }
    return value;
}

static LLVMValueRef
llvm_emit_value(ASTNode *node, LLVMGenCtx *ctx)
{
    if (ctx == NULL || node == NULL || ctx->has_error)
        return NULL;

    switch (node->type) {
    case AST_NUMBER:        return llvm_emit_number(node, ctx);
    case AST_STRING:        return llvm_emit_string(node, ctx);
    case AST_BOOLEAN:       return llvm_emit_boolean(node, ctx);
    case AST_IDENTIFIER:    return llvm_emit_identifier(node, ctx);
    case AST_BINARY:        return llvm_emit_binary(node, ctx);
    case AST_UNARY:         return llvm_emit_unary(node, ctx);
    case AST_CALL:          return llvm_emit_call(node, ctx);
    case AST_ASSIGNMENT:    return llvm_emit_assignment(node, ctx);
    case AST_MEMBER_ACCESS: return llvm_emit_member_access(node, ctx);
    case AST_TUPLE_LITERAL: return llvm_emit_tuple_literal_expr(node, ctx);
    case AST_ARRAY_LITERAL: return llvm_emit_array_literal_expr(node, ctx);
    case AST_MAP_LITERAL:   return llvm_emit_map_literal_expr(node, ctx);
    case AST_SET_LITERAL:
        if (ast_set_literal_count(node) == 0
            && ctx->expected_type_name != NULL
            && pgy_classify_type(ctx->expected_type_name) == PGY_TK_HASHMAP) {
            return llvm_emit_map_literal_expr(node, ctx);
        }
        return llvm_emit_set_literal_expr(node, ctx);
    case AST_CAST:          return llvm_emit_cast_expr(node, ctx);
    case AST_TYPE_TEST:     return llvm_emit_type_test_expr(node, ctx);
    case AST_ARRAY_ACCESS:  return llvm_emit_array_access_expr(node, ctx);

    case AST_CONTEXT_ACCESS: {
        LLVMVarEntry self_var;
        if (!llvm_scope_lookup_snapshot(ctx, "self", &self_var))
            return llvm_expression_error(ctx, node,
                "LLVM context access requires a registered self parameter");

        LLVMValueRef self_val = LLVMBuildLoad2(ctx->builder,
            ctx->type_i8ptr, self_var.alloca, llvm_tmp_name(ctx));
        return self_val;
    }

    case AST_PARTY_INSTANCE: {
        const char *pty = ast_party_instance_party_type(node);
        LLVMClassTypeEntry *cls = llvm_lookup_class(ctx, pty);
        if (cls == NULL)
            return llvm_expression_error(ctx, node,
                "LLVM party instance requires registered class metadata");

        LLVMValueRef alloca = llvm_create_entry_alloca(ctx,
            cls->struct_type, llvm_tmp_name(ctx));
        if (alloca == NULL)
            return llvm_expression_error(ctx, node,
                "LLVM party instance allocation failed");

        LLVMValueRef zero = LLVMConstNull(cls->struct_type);
        LLVMBuildStore(ctx->builder, zero, alloca);

        for (size_t i = 0; i < ast_party_instance_assignment_count(node); i++) {
            const char *slot_name =
                ast_party_instance_assignment_slot_name(node, i);
            ASTNode *val_node =
                ast_party_instance_assignment_value(node, i);
            int field_index = llvm_class_field_index(cls, slot_name);

            if (field_index < 0) {
                llvm_set_error_at_with_hints(ctx, node,
                    PGY_CODE_LLVM_TYPE_UNSUPPORTED,
                    PGY_CAUSE_LLVM_TYPE_UNSUPPORTED,
                    PGY_FIX_INSPECT_MIR_INVENTORY,
                    "LLVM party instance field '%s' is not present in class metadata",
                    slot_name != NULL ? slot_name : "<unnamed>");
                return NULL;
            }
            LLVMValueRef field_ptr = LLVMBuildStructGEP2(
                ctx->builder, cls->struct_type, alloca,
                (unsigned)field_index, llvm_tmp_name(ctx));
            LLVMValueRef val = llvm_emit_expression(val_node, ctx);
            if (val == NULL)
                return llvm_expression_error(ctx, node,
                    "LLVM party instance could not lower assigned value");
            LLVMBuildStore(ctx->builder, val, field_ptr);
        }

        return LLVMBuildLoad2(ctx->builder, cls->struct_type,
            alloca, llvm_tmp_name(ctx));
    }

    case AST_CHANNEL_SEND:
        return llvm_emit_channel_send_expr(node, ctx);

    case AST_CHANNEL_RECV:
        return llvm_emit_channel_recv_expr(node, ctx);

    case AST_SPAWN_EXPR:
        return llvm_emit_spawn_expr(node, ctx);

    case AST_PARALLEL_BLOCK:
        /* Expression-form parallel join (docs/181 R2). */
        return llvm_emit_parallel_join_expr(node, ctx);

    case AST_AWAIT_EXPR:
        if (ast_await_expression(node) != NULL) {
            ASTNode *inner_expr = ast_await_expression(node);
            const char *future_name = NULL;
            const char *inner = NULL;
            char inner_from_mir[256];
            bool is_remote = false;

            inner_from_mir[0] = '\0';
            if (inner_expr->type == AST_SPAWN_EXPR) {
                inner = llvm_infer_spawn_future_inner(ctx, inner_expr);
                if (inner == NULL || inner[0] == '\0') {
                    llvm_set_error_at_with_hints(ctx, node,
                        PGY_CODE_LLVM_TYPE_UNSUPPORTED,
                        PGY_CAUSE_LLVM_TYPE_UNSUPPORTED,
                        PGY_FIX_ANNOTATE_CONCRETE_TYPE,
                        "LLVM await spawn expression requires concrete Future<T> result metadata");
                    return NULL;
                }
                LLVMValueRef task = llvm_emit_spawn_expr(inner_expr, ctx);
                return llvm_await_task_handle(ctx, node, task, inner, false);
            }

            if (inner_expr->type != AST_IDENTIFIER) {
                llvm_set_error_at_with_hints(ctx, node,
                    PGY_CODE_LLVM_TYPE_UNSUPPORTED,
                    PGY_CAUSE_LLVM_TYPE_UNSUPPORTED,
                    PGY_FIX_ANNOTATE_CONCRETE_TYPE,
                    "LLVM await expression requires a named Future<T> operand");
                return NULL;
            }
            future_name = ast_identifier_name(inner_expr);
            inner = llvm_lookup_future_inner(ctx, future_name);
            is_remote = llvm_lookup_future_is_remote(ctx, future_name);
            if (inner == NULL || inner[0] == '\0') {
                bool mir_is_remote = false;
                if (llvm_mir_async_fact_future_inner_from_source_local(
                        ctx->current_mir_routine,
                        future_name,
                        inner_from_mir,
                        sizeof(inner_from_mir),
                        &mir_is_remote)) {
                    inner = inner_from_mir;
                    is_remote = mir_is_remote;
                }
            }
            if (inner == NULL || inner[0] == '\0') {
                llvm_set_error_at_with_hints(ctx, node,
                    PGY_CODE_LLVM_TYPE_UNSUPPORTED,
                    PGY_CAUSE_LLVM_TYPE_UNSUPPORTED,
                    PGY_FIX_ANNOTATE_CONCRETE_TYPE,
                    "LLVM await expression requires registered Future<T> result metadata");
                return NULL;
            }
            {
                LLVMValueRef task = llvm_emit_expression(inner_expr, ctx);
                return llvm_await_task_handle(ctx, node, task, inner, is_remote);
            }
        }
        return llvm_expression_error(ctx, node,
            "LLVM await expression requires an operand expression");

    case AST_LAMBDA_EXPR: {
        if (ast_lambda_capture_count(node) > 0)
            return llvm_emit_captured_lambda(node, ctx);
        int lid = ctx->lambda_counter++;
        int pc = (int)ast_lambda_param_count(node);
        ASTNode *lambda_body = ast_lambda_body(node);
        if (pc > 8)
            return llvm_expression_error(ctx, node,
                "LLVM lambda expression supports at most 8 parameters");

        LLVMTypeRef ret_type = llvm_stmt_lambda_return_type(ctx, node);
        if (ctx->has_error || ret_type == NULL)
            return llvm_expression_error(ctx, node,
                "LLVM lambda expression could not lower return type");

        LLVMTypeRef lparams[8];
        for (int j = 0; j < pc && j < 8; j++) {
            ASTNode *p = ast_lambda_param(node, (size_t)j);
            if (p == NULL)
                return llvm_expression_error(ctx, node,
                    "LLVM lambda expression has a missing parameter");
            lparams[j] = llvm_stmt_lambda_param_type(ctx, node, p, (size_t)j);
            if (ctx->has_error || lparams[j] == NULL)
                return llvm_expression_error(ctx, node,
                    "LLVM lambda expression could not lower parameter type");
        }

        char lname[128];
        if (!llvm_expr_lambda_name(ctx, node, lname, sizeof(lname), lid))
            return NULL;
        LLVMTypeRef lft = LLVMFunctionType(ret_type,
            lparams, (unsigned)pc, 0);
        LLVMValueRef lfn = LLVMAddFunction(ctx->module, lname, lft);
        llvm_register_function(ctx, LLVMGetValueName(lfn),
            lfn, lft, ret_type);

        LLVMBasicBlockRef saved_bb = LLVMGetInsertBlock(ctx->builder);
        LLVMValueRef saved_fn = ctx->current_function;
        LLVMTypeRef saved_ret = ctx->current_ret_type;
        LLVMTypeRef saved_function_ret = ctx->current_function_ret_type;
        const char *saved_return_type_name = ctx->current_return_type_name;
        ASTNode *saved_return_callable_type =
            ctx->current_return_callable_type;
        /* Same isolation as the captured-lambda path: a hoisted lambda
         * body must not inherit the enclosing join wrapper's give/any
         * cells (its loops would retire the wrong function). */
        LLVMValueRef saved_pjoin_give_ptr = ctx->pjoin_give_ptr;
        LLVMTypeRef saved_pjoin_give_type = ctx->pjoin_give_type;
        LLVMValueRef saved_pjoin_any_state = ctx->pjoin_any_state_ptr;
        LLVMValueRef saved_pjoin_any_res = ctx->pjoin_any_res_ptr;
        LLVMLexicalRegistrySnapshot lexical_snapshot =
            llvm_lexical_registry_snapshot(ctx);
        LLVMLambdaDeferFrame defer_frame;

        llvm_lambda_defer_frame_enter(ctx, &defer_frame);
        ctx->current_function = lfn;
        ctx->current_ret_type = ret_type;
        ctx->current_function_ret_type = ret_type;
        ctx->pjoin_give_ptr = NULL;
        ctx->pjoin_give_type = NULL;
        ctx->pjoin_any_state_ptr = NULL;
        ctx->pjoin_any_res_ptr = NULL;
        {
            ASTNode *lambda_return_type = ast_lambda_return_type(node);
            ctx->current_return_type_name =
                lambda_return_type != NULL
                    ? llvm_stmt_render_type_annotation_copy(ctx,
                        lambda_return_type)
                    : NULL;
            ctx->current_return_callable_type =
                lambda_return_type != NULL
                && lambda_return_type->type == AST_EVENT_HANDLER_TYPE
                    ? lambda_return_type
                    : NULL;
        }

        LLVMBasicBlockRef entry = LLVMAppendBasicBlockInContext(
            ctx->context, lfn, "entry");
        LLVMPositionBuilderAtEnd(ctx->builder, entry);

        llvm_scope_push(ctx);
        for (int j = 0; j < pc; j++) {
            ASTNode *p = ast_lambda_param(node, (size_t)j);
            const char *pname = NULL;
            if (p != NULL && p->type == AST_IDENTIFIER)
                pname = ast_identifier_name(p);
            else if (p != NULL && p->type == AST_LET_DECL)
                pname = ast_let_name(p);
            if (pname == NULL || pname[0] == '\0') {
                llvm_expression_error(ctx, node,
                    "LLVM lambda expression requires named parameters");
                break;
            }
            LLVMValueRef alloca = LLVMBuildAlloca(ctx->builder,
                lparams[j], pname);
            LLVMBuildStore(ctx->builder, LLVMGetParam(lfn, (unsigned)j),
                alloca);
            llvm_scope_declare(ctx, pname, alloca, lparams[j]);
            llvm_register_typed_var_binding(ctx, pname, alloca,
                llvm_stmt_lambda_param_type_node(ctx, node, p, (size_t)j));
        }

        if (lambda_body != NULL) {
            if (lambda_body->type == AST_BLOCK) {
                llvm_emit_block(lambda_body, ctx);
            } else {
                LLVMValueRef val = llvm_emit_expression(lambda_body, ctx);
                if (ret_type != ctx->type_void && val != NULL)
                    LLVMBuildRet(ctx->builder, val);
                else if (ret_type == ctx->type_void)
                    LLVMBuildRetVoid(ctx->builder);
                else {
                    llvm_expression_error(ctx, node,
                        "LLVM lambda expression could not lower body expression");
                    LLVMValueRef zero = llvm_zero_value_for_type(ctx, ret_type);
                    if (zero != NULL)
                        LLVMBuildRet(ctx->builder, zero);
                }
            }
        }

        if (LLVMGetBasicBlockTerminator(
                LLVMGetInsertBlock(ctx->builder)) == NULL) {
            if (ret_type == ctx->type_void)
                LLVMBuildRetVoid(ctx->builder);
            else {
                LLVMValueRef zero = llvm_zero_value_for_type(ctx, ret_type);
                if (zero != NULL)
                    LLVMBuildRet(ctx->builder, zero);
            }
        }

        llvm_scope_pop(ctx);
        llvm_lexical_registry_restore(ctx, lexical_snapshot);
        llvm_lambda_defer_frame_leave(ctx, &defer_frame);

        ctx->current_function = saved_fn;
        ctx->current_ret_type = saved_ret;
        ctx->current_function_ret_type = saved_function_ret;
        ctx->current_return_type_name = saved_return_type_name;
        ctx->current_return_callable_type = saved_return_callable_type;
        ctx->pjoin_give_ptr = saved_pjoin_give_ptr;
        ctx->pjoin_give_type = saved_pjoin_give_type;
        ctx->pjoin_any_state_ptr = saved_pjoin_any_state;
        ctx->pjoin_any_res_ptr = saved_pjoin_any_res;
        if (saved_bb != NULL)
            LLVMPositionBuilderAtEnd(ctx->builder, saved_bb);

        return lfn;
    }

    case AST_EVENT_SUBSCRIBE:
        return llvm_emit_event_subscribe_expr(node, ctx);

    case AST_EVENT_UNSUBSCRIBE:
        return llvm_emit_event_unsubscribe_expr(node, ctx);

    case AST_EVENT_INVOKE:
        return llvm_emit_event_invoke_expr(node, ctx);

    case AST_WORLD_ACTIVATE:
    case AST_WORLD_DEACTIVATE:
    case AST_WORLD_MAINTAIN:
    case AST_WORLD_STATE:
    case AST_ZONE_APPLY:
    case AST_ZONE_LINK:
    case AST_ZONE_DETACH:
    case AST_ZONE_UNLINK:
    case AST_ZONE_REFRESH:
    case AST_ZONE_AUTHORITY:
    case AST_ZONE_STATE:
        llvm_set_error_at_with_hints(ctx, node,
            PGY_CODE_LLVM_TYPE_UNSUPPORTED,
            PGY_CAUSE_LLVM_TYPE_UNSUPPORTED,
            PGY_FIX_INSPECT_MIR_INVENTORY,
            "LLVM domain AST node %d reached expression emission; domain operations must lower through MIR/domain emitters, not silent expression fallback",
            (int)node->type);
        return NULL;

    default:
        llvm_set_error_at_with_hints(ctx, node,
            PGY_CODE_LLVM_TYPE_UNSUPPORTED,
            PGY_CAUSE_LLVM_TYPE_UNSUPPORTED,
            PGY_FIX_INSPECT_MIR_INVENTORY,
            "LLVM expression emitter has no lowering for AST node type %d; add an explicit lowering or route this declaration metadata through the domain/MIR emitter",
            (int)node->type);
        return NULL;
    }
}

#endif /* PGY_LLVM_ENABLED */
