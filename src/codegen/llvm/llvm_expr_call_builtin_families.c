#ifdef PGY_LLVM_ENABLED
#include "llvm_expr_call_builtin_families.h"
#include "llvm_expr_array_calls.h"
#include "llvm_expr_clone_value.h"
#include "llvm_expr_allocator_calls.h"
#include "llvm_expr_boundary_projection_helpers.h"
#include "llvm_expr_call_inline_policy.h"
#include "llvm_expr_call_intent_policy.h"
#include "llvm_expr_call_collections_extended.h"
#include "llvm_expr_collection_base_calls.h"
#include "llvm_expr_call_variable.h"
#include "llvm_expr_constructor_calls.h"
#include "llvm_expr_domain_query_calls.h"
#include "llvm_expr_event_calls.h"
#include "llvm_expr_intent_observability_calls.h"
#include "llvm_expr_log_calls.h"
#include "expression/math_calls.h"
#include "llvm_expr_member_lvalue.h"
#include "llvm_expr_projection_path_helpers.h"
#include "llvm_expr_rc_calls.h"
#include "llvm_expr_result_option_calls.h"
#include "llvm_expr_scalar_core.h"
#include "llvm_expr_slot_device_calls.h"
#include "llvm_expr_spawn_call_helpers.h"
#include "llvm_expr_stdlib_scalar_io_calls.h"
#include "llvm_expr_task_channel_calls.h"
#include "llvm_expr_text_builder_calls.h"
#include "llvm_mir_signature.h"
#include "llvm_mir_store_coercion.h"
#include "llvm_intent_internal.h"
#include "llvm_internal_api.h"
#include "llvm_inventory_decl_lookup.h"
#include "llvm_inventory_host_methods.h"
#include "llvm_member_call_emit.h"
#include "../../compiler/mir/mir_decl_headers.h"
#include "../../parser/ast_api.h"

LLVMValueRef
llvm_emit_builtin_family_call(ASTNode *node, LLVMGenCtx *ctx,
                              const char *callee_name, size_t argc,
                              bool *handled)
{
    *handled = true;
    LLVMCallInlineOp inline_op = llvm_call_inline_lookup(callee_name, argc);

    if (inline_op == LLVM_CALL_INLINE_OP_CLONE) {
        LLVMValueRef value = llvm_emit_expression(
            ast_call_argument(node, 0), ctx);
        if (value == NULL)
            return NULL;
        return llvm_emit_clone_value(node, ctx,
            ast_call_semantic_value_type_name(node), value);
    }

    {
        LLVMValueRef constructor_value = llvm_emit_constructor_call(node, ctx, callee_name);
        if (ctx->has_error)
            return NULL;
        if (constructor_value != NULL)
            return constructor_value;
    }

    if (inline_op == LLVM_CALL_INLINE_OP_TO_OBJECT) {
        LLVMValueRef projection = llvm_emit_subject_projection(node, ctx);
        if (ctx->has_error)
            return NULL;
        return projection;
    }

    {
        LLVMValueRef domain_query = NULL;
        if (llvm_emit_domain_query_call(node, ctx, callee_name, &domain_query))
            return domain_query;
    }

    {
        LLVMValueRef log_call = NULL;
        if (llvm_emit_log_family_call(node, ctx, callee_name, &log_call)) {
            if (ctx->has_error)
                return NULL;
            return log_call;
        }
    }

    {
        LLVMValueRef rc_call = NULL;
        if (llvm_emit_rc_builtin_call(node, ctx, callee_name, &rc_call)) {
            if (ctx->has_error)
                return NULL;
            return rc_call;
        }
    }

    {
        LLVMValueRef slot_builtin = NULL;
        if (llvm_emit_slot_builtin_call(node, ctx, callee_name, &slot_builtin)) {
            if (ctx->has_error)
                return NULL;
            return slot_builtin;
        }
    }

    {
        LLVMValueRef math_call = NULL;
        if (llvm_emit_scalar_math_call(node, ctx, callee_name, &math_call))
            return math_call;
    }

    {
        LLVMValueRef array_call = NULL;
        if (llvm_emit_array_builtin_call(node, ctx, callee_name, &array_call))
            return array_call;
        if (llvm_emit_allocator_builtin_call(node, ctx, callee_name, &array_call))
            return array_call;
        if (llvm_emit_text_builder_builtin_call(node, ctx, callee_name, &array_call))
            return array_call;
    }

    {
        LLVMValueRef collection_call = NULL;
        if (llvm_emit_collection_base_call(node, ctx, callee_name, &collection_call))
            return collection_call;
    }

    {
        LLVMValueRef collection_ext = NULL;
        if (llvm_emit_collection_extended_call(node, ctx, callee_name, &collection_ext))
            return collection_ext;
    }

    {
        LLVMValueRef stdlib_call = NULL;
        if (llvm_emit_stdlib_string_file_call(node, ctx, callee_name, &stdlib_call)) {
            if (ctx->has_error)
                return NULL;
            return stdlib_call;
        }
    }

    {
        LLVMValueRef intent_call = NULL;
        if (llvm_emit_intent_observability_call(node, ctx, callee_name, &intent_call))
            return intent_call;
    }
    {
        LLVMValueRef runtime_io_call = NULL;
        if (llvm_emit_stdlib_runtime_io_call(node, ctx, callee_name,
                &runtime_io_call)) {
            if (ctx->has_error)
                return NULL;
            return runtime_io_call;
        }
    }

    {
        LLVMValueRef result_option_call = llvm_emit_result_option_call(node, ctx, callee_name);
        if (ctx->has_error)
            return NULL;
        if (result_option_call != NULL)
            return result_option_call;
    }

    {
        LLVMValueRef task_channel_call = llvm_emit_task_channel_call(node, ctx, callee_name);
        if (ctx->has_error)
            return NULL;
        if (task_channel_call != NULL)
            return task_channel_call;
    }
    *handled = false;
    return NULL;
}

#endif
