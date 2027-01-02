#ifdef PGY_LLVM_ENABLED

#include "llvm_release_value.h"
#include "llvm_expr_aggregate.h"
#include "llvm_expr_assignment_member_projection.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../codegen_place_order.h"
#include "../codegen_slot_type_policy.h"
#include "llvm_expr_array_raw_nominal_calls.h"
#include "llvm_expr_assignment_projection.h"
#include "llvm_expr_member_lvalue.h"
#include "llvm_expr_scalar_core.h"
#include "llvm_internal_api.h"
#include "llvm_ordered_operand.h"
#include "llvm_runtime_internal.h"
#include "llvm_mir_local_expected_type.h"
#include "llvm_mir_store_coercion.h"
#include "../../compiler/mir/mir_abi_layout.h"
#include "../../compiler/mir/mir_source_local_expr_types.h"

static LLVMValueRef
llvm_assignment_error(LLVMGenCtx *ctx, ASTNode *node, const char *message)
{
    if (ctx != NULL && !ctx->has_error) {
        llvm_set_error_at_with_hints(ctx, node,
            PGY_CODE_LLVM_TYPE_UNSUPPORTED,
            PGY_CAUSE_LLVM_TYPE_UNSUPPORTED,
            PGY_FIX_INSPECT_MIR_INVENTORY,
            "%s", message != NULL ? message
                : "LLVM assignment requires registered target metadata");
    }
    return NULL;
}

static LLVMValueRef
llvm_emit_current_host_field_assignment(ASTNode *node,
                                        LLVMGenCtx *ctx,
                                        const char *name,
                                        ASTNode *target,
                                        ASTNode *value)
{
    const char *host_name;
    LLVMClassTypeEntry *cls;
    LLVMValueRef base_ptr;
    LLVMValueRef gep;
    LLVMValueRef val;
    LLVMTypeRef field_type;
    int field_idx;

    if (ctx == NULL || name == NULL || value == NULL)
        return NULL;
    host_name = llvm_current_host_class_name(ctx);
    if (host_name == NULL)
        return NULL;
    cls = llvm_lookup_class(ctx, host_name);
    field_idx = cls != NULL ? llvm_class_field_index(cls, name) : -1;
    if (field_idx < 0)
        return NULL;

    base_ptr = llvm_current_self_base_ptr(ctx, cls);
    if (base_ptr == NULL)
        return NULL;
    field_type = llvm_class_field_type_at_index(cls, field_idx);
    if (field_type == NULL)
        return NULL;

    val = llvm_emit_expression(value, ctx);
    if (val == NULL)
        return llvm_assignment_error(ctx, node,
            "LLVM host field assignment could not lower value expression");
    if (LLVMTypeOf(val) != field_type) {
        if ((field_type == ctx->type_i32 || field_type == ctx->type_i64)
            && (LLVMTypeOf(val) == ctx->type_f32
                || LLVMTypeOf(val) == ctx->type_f64)) {
            val = llvm_build_checked_fptosi(ctx, val, field_type,
                llvm_tmp_name(ctx));
        } else if ((field_type == ctx->type_f32
                    || field_type == ctx->type_f64)
                   && (LLVMTypeOf(val) == ctx->type_i32
                       || LLVMTypeOf(val) == ctx->type_i64)) {
            val = LLVMBuildSIToFP(ctx->builder, val, field_type,
                llvm_tmp_name(ctx));
        } else if ((field_type == ctx->type_i32 || field_type == ctx->type_i64)
                   && (LLVMTypeOf(val) == ctx->type_i32
                       || LLVMTypeOf(val) == ctx->type_i64)) {
            val = LLVMGetIntTypeWidth(field_type)
                    > LLVMGetIntTypeWidth(LLVMTypeOf(val))
                ? LLVMBuildSExt(ctx->builder, val, field_type,
                    llvm_tmp_name(ctx))
                : LLVMBuildTrunc(ctx->builder, val, field_type,
                    llvm_tmp_name(ctx));
        }
    }

    gep = LLVMBuildStructGEP2(ctx->builder, cls->struct_type, base_ptr,
        (unsigned)field_idx, llvm_tmp_name(ctx));
    LLVMBuildStore(ctx->builder, val, gep);
    {
        LLVMVarEntry local_alias;
        if (llvm_scope_lookup_snapshot(ctx, name, &local_alias)
            && local_alias.alloca != NULL
            && local_alias.alloca != gep
            && local_alias.type == field_type) {
            LLVMBuildStore(ctx->builder, val, local_alias.alloca);
        }
    }
    llvm_emit_host_projection_invalidations(ctx, target);
    llvm_emit_world_embedded_assignment_sync(ctx, target);
    return val;
}

static LLVMValueRef
llvm_emit_assignment_store(ASTNode *diagnostic_anchor,
                           ASTNode *target,
                           ASTNode *value,
                           AstAssignmentOperation operation,
                           LLVMGenCtx *ctx)
{
    ASTNode *node = diagnostic_anchor != NULL ? diagnostic_anchor : target;

    if (target == NULL)
        return llvm_assignment_error(ctx, node,
            "LLVM assignment requires a target expression");

    if (target->type == AST_ARRAY_ACCESS) {
        ASTNode *array_node = ast_array_access_array(target);
        if (array_node == NULL)
            return llvm_assignment_error(ctx, node,
                "LLVM indexed array assignment requires a receiver");
        {
            LLVMValueRef array_ptr = NULL;
            LLVMTypeRef array_type = NULL;
            LLVMTypeRef elem_type = NULL;
            const char *recv_struct = NULL;
            bool recv_is_slice = false;
            LLVMValueRef idx = operation == AST_ASSIGN_SET
                ? llvm_emit_expression(ast_array_access_index(target), ctx) : NULL;
            LLVMValueRef val = operation == AST_ASSIGN_SET
                ? llvm_emit_stored_element(value, ctx->expected_type_name,
                      llvm_stmt_infer_expr_type(ctx, target), ctx) : NULL;
            const char *suffix;
            char fn_name[64];
            LLVMFuncEntry *fn;
            LLVMValueRef index64;

            if (array_node->type == AST_IDENTIFIER) {
                const char *name = ast_identifier_name(array_node);
                LLVMVarEntry arr_var;
                LLVMArrayVarEntry *entry = llvm_lookup_array_var(ctx, name);
                if (llvm_scope_lookup_snapshot(ctx, name, &arr_var)) {
                    array_ptr = arr_var.alloca;
                    array_type = arr_var.type;
                    elem_type = entry != NULL
                        ? entry->elem_type
                        : llvm_stmt_resolve_array_elem_type(ctx, array_node, NULL);
                } else {
                    /* The host's own Array field, e.g. a zone's shared
                     * state written inside a zone method. Its element type
                     * comes from the runtime struct name below. */
                    array_ptr = llvm_implicit_host_field_ptr(ctx, name,
                        &array_type);
                }
            } else if (array_node->type == AST_MEMBER_ACCESS) {
                array_ptr = llvm_emit_member_lvalue_ptr(
                    array_node, ctx, &array_type);
            } else {
                return llvm_assignment_error(ctx, node,
                    "LLVM indexed array assignment requires an identifier or member receiver");
            }
            if (array_type != NULL
                && LLVMGetTypeKind(array_type) == LLVMStructTypeKind) {
                recv_struct = LLVMGetStructName(array_type);
            }
            if (recv_struct != NULL
                && (strncmp(recv_struct, "PgyArray_", 9) == 0
                    || strncmp(recv_struct, "PgySlice_", 9) == 0)) {
                recv_is_slice = strncmp(recv_struct, "PgySlice_", 9) == 0;
                if (elem_type == NULL)
                    elem_type = pergyra_type_to_llvm(ctx, recv_struct + 9);
            }

            if (array_ptr == NULL || elem_type == NULL)
                return llvm_assignment_error(ctx, node,
                    "LLVM indexed array assignment requires concrete Array<T> receiver metadata");
            if (operation != AST_ASSIGN_SET)
                idx = llvm_emit_expression(ast_array_access_index(target), ctx);
            if (idx == NULL)
                return llvm_assignment_error(ctx, node,
                    "LLVM indexed array assignment could not lower index expression");
            if (operation == AST_ASSIGN_SET && val == NULL)
                return llvm_assignment_error(ctx, node,
                    "LLVM indexed array assignment could not lower value expression");

            suffix = llvm_type_to_suffix(ctx, elem_type);
            /* An Array or nominal element has no scalar kernel; the raw
             * kernel copies its bytes, as ArraySet and the C leg do. */
            if ((suffix == NULL || strcmp(suffix, "Unknown") == 0)
                && operation == AST_ASSIGN_SET && !recv_is_slice
                && LLVMGetTypeKind(elem_type) == LLVMStructTypeKind
                && LLVMTypeOf(val) == elem_type) {
                LLVMValueRef placeholder = NULL;
                index64 = LLVMTypeOf(idx) == ctx->type_i64 ? idx
                    : LLVMBuildSExtOrBitCast(ctx->builder, idx,
                        ctx->type_i64, llvm_tmp_name(ctx));
                llvm_hold_array_part(ctx, target, array_ptr, elem_type, index64);
                llvm_array_emit_raw_nominal_set(ctx, node, "ArraySet",
                    array_ptr, elem_type, index64, val, &placeholder);
                return ctx->has_error ? NULL : val;
            }
            if (suffix == NULL || strcmp(suffix, "Unknown") == 0) {
                llvm_set_error_at_with_hints(ctx, node,
                    PGY_CODE_LLVM_TYPE_UNSUPPORTED,
                    PGY_CAUSE_LLVM_TYPE_UNSUPPORTED,
                    PGY_FIX_ANNOTATE_CONCRETE_TYPE,
                    "LLVM indexed array assignment requires concrete Array<T> element metadata");
                return NULL;
            }
            if (operation != AST_ASSIGN_SET) {
                index64 = idx;
                if (LLVMTypeOf(index64) != ctx->type_i64)
                    index64 = LLVMBuildSExtOrBitCast(ctx->builder, index64,
                        ctx->type_i64, llvm_tmp_name(ctx));
                snprintf(fn_name, sizeof(fn_name),
                    recv_is_slice ? "pgy_slice_get_%s" : "pgy_array_get_%s", suffix);
                LLVMFuncEntry *read = llvm_required_runtime_function(ctx, node,
                    "compound indexed assignment", "indexed read", fn_name);
                if (read == NULL)
                    return NULL;
                LLVMValueRef read_args[] = {array_ptr, index64};
                LLVMValueRef old = LLVMBuildCall2(ctx->builder, read->fn_type, read->fn,
                    read_args, 2, llvm_tmp_name(ctx));
                val = llvm_emit_expression(value, ctx);
                val = llvm_emit_scalar_binary_values(node,
                    ast_assignment_binary_operator(operation), old, val, target, value, ctx);
                if (val == NULL)
                    return NULL;
            }
            if (LLVMTypeOf(val) != elem_type) {
                if ((elem_type == ctx->type_i32
                     || elem_type == ctx->type_i64)
                    && (LLVMTypeOf(val) == ctx->type_f32
                        || LLVMTypeOf(val) == ctx->type_f64)) {
                    val = llvm_build_checked_fptosi(ctx, val,
                        elem_type, llvm_tmp_name(ctx));
                } else if ((elem_type == ctx->type_f32
                            || elem_type == ctx->type_f64)
                           && (LLVMTypeOf(val) == ctx->type_i32
                               || LLVMTypeOf(val) == ctx->type_i64)) {
                    val = LLVMBuildSIToFP(ctx->builder, val,
                        elem_type, llvm_tmp_name(ctx));
                }
            }
            snprintf(fn_name, sizeof(fn_name),
                recv_is_slice ? "pgy_slice_set_%s" : "pgy_array_set_%s",
                suffix);
            fn = llvm_required_runtime_function(ctx, node,
                recv_is_slice
                    ? "indexed slice assignment"
                    : "indexed array assignment",
                recv_is_slice ? "SliceSet" : "ArraySet", fn_name);
            if (fn == NULL)
                return NULL;
            index64 = idx;
            if (LLVMTypeOf(index64) != ctx->type_i64) {
                index64 = LLVMBuildSExtOrBitCast(ctx->builder, index64,
                    ctx->type_i64, llvm_tmp_name(ctx));
            }
            LLVMValueRef args[] = { array_ptr, index64, val };
            llvm_hold_array_part(ctx, target, array_ptr, elem_type, index64);
            LLVMBuildCall2(ctx->builder, fn->fn_type, fn->fn, args, 3, "");
            return val;
        }
    }

    if (target->type == AST_MEMBER_ACCESS) {
        LLVMTypeRef field_type = NULL;
        LLVMTypeRef saved_current_ret_type;
        LLVMValueRef gep = llvm_emit_member_lvalue_ptr(
            target, ctx, &field_type);
        LLVMValueRef val;
        if (gep == NULL || field_type == NULL)
            return llvm_assignment_error(ctx, node,
                "LLVM member assignment requires a writable member lvalue");
        /* The registered field layout owns target-typed constructors on the
         * RHS. Keep the context bounded to this expression; payload inference
         * must not mint an anonymous Option/Result aggregate. */
        saved_current_ret_type = ctx->current_ret_type;
        ctx->current_ret_type = field_type;
        LLVMValueRef old = operation == AST_ASSIGN_SET ? NULL
            : LLVMBuildLoad2(ctx->builder, field_type, gep, llvm_tmp_name(ctx));
        val = llvm_emit_expression(value, ctx);
        if (operation != AST_ASSIGN_SET)
            val = llvm_emit_scalar_binary_values(node,
                ast_assignment_binary_operator(operation), old, val, target, value, ctx);
        ctx->current_ret_type = saved_current_ret_type;
        if (val == NULL)
            return llvm_assignment_error(ctx, node,
                "LLVM member assignment could not lower value expression");
        if (LLVMTypeOf(val) != field_type) {
            if ((field_type == ctx->type_i32 || field_type == ctx->type_i64)
                && (LLVMTypeOf(val) == ctx->type_f32 || LLVMTypeOf(val) == ctx->type_f64)) {
                val = llvm_build_checked_fptosi(ctx, val, field_type, llvm_tmp_name(ctx));
            } else if ((field_type == ctx->type_f32 || field_type == ctx->type_f64)
                && (LLVMTypeOf(val) == ctx->type_i32 || LLVMTypeOf(val) == ctx->type_i64)) {
                val = LLVMBuildSIToFP(ctx->builder, val, field_type, llvm_tmp_name(ctx));
            } else if ((field_type == ctx->type_i32 || field_type == ctx->type_i64)
                && (LLVMTypeOf(val) == ctx->type_i32 || LLVMTypeOf(val) == ctx->type_i64)) {
                val = (LLVMGetIntTypeWidth(field_type) > LLVMGetIntTypeWidth(LLVMTypeOf(val)))
                    ? LLVMBuildSExt(ctx->builder, val, field_type, llvm_tmp_name(ctx))
                    : LLVMBuildTrunc(ctx->builder, val, field_type, llvm_tmp_name(ctx));
            }
        }
        /* What the place holds once the new value is made is what the store
         * replaces: a call in there may have put it there. */
        if (ctx->replaced_place != NULL && ctx->replaced_place == target) {
            ctx->replaced_old = LLVMBuildLoad2(ctx->builder, field_type, gep, "replaced");
            ctx->replaced_place = NULL;
        }
        LLVMBuildStore(ctx->builder, val, gep);
        llvm_emit_host_projection_invalidations(ctx, target);
        llvm_emit_world_embedded_assignment_sync(ctx, target);
        return val;
    }

    const char *name = NULL;
    if (target->type == AST_IDENTIFIER)
        name = ast_identifier_name(target);

    if (name == NULL)
        return llvm_assignment_error(ctx, node,
            "LLVM assignment requires an identifier, member, or indexed target");

    if (llvm_identifier_may_denote_host_field(target)) {
        if (operation != AST_ASSIGN_SET) {
            LLVMTypeRef field_type = NULL;
            LLVMValueRef field = llvm_implicit_host_field_ptr(ctx, name, &field_type);
            if (field == NULL || field_type == NULL)
                return llvm_assignment_error(ctx, node,
                    "LLVM compound field assignment requires its field storage");
            LLVMValueRef old = LLVMBuildLoad2(ctx->builder, field_type, field, llvm_tmp_name(ctx));
            LLVMTypeRef saved = ctx->current_ret_type;
            ctx->current_ret_type = field_type;
            LLVMValueRef right = llvm_emit_expression(value, ctx);
            ctx->current_ret_type = saved;
            LLVMValueRef updated = llvm_emit_scalar_binary_values(node,
                ast_assignment_binary_operator(operation), old, right, target, value, ctx);
            if (updated == NULL)
                return NULL;
            LLVMBuildStore(ctx->builder, updated, field);
            llvm_emit_host_projection_invalidations(ctx, target);
            llvm_emit_world_embedded_assignment_sync(ctx, target);
            return updated;
        }
        LLVMValueRef host_field_value =
            llvm_emit_current_host_field_assignment(node, ctx, name, target,
                value);
        if (host_field_value != NULL || ctx->has_error)
            return host_field_value;
    }

    LLVMVarEntry var;
    if (!llvm_scope_lookup_snapshot(ctx, name, &var))
        return llvm_assignment_error(ctx, node,
            "LLVM assignment requires a registered local or host field target");

    {
        const char *slot_inner = llvm_lookup_slot_inner(ctx, name);
        if (slot_inner != NULL) {
            if (operation != AST_ASSIGN_SET)
                return llvm_assignment_error(ctx, node,
                    "Compound assignment requires a numeric value, not a slot handle");
            bool is_secure = llvm_lookup_slot_is_secure(ctx, name);
            const MIRResourceRuntimeRow *runtime_row =
                llvm_slot_runtime_row_for_operation(node, ctx,
                    is_secure ? MIR_RESOURCE_ABI_SECURE_SLOT
                              : MIR_RESOURCE_ABI_SLOT,
                    slot_inner, "Write");
            if (ctx->has_error)
                return NULL;
            const char *runtime_fn = runtime_row != NULL
                ? runtime_row->runtime_fn : NULL;
            LLVMFuncEntry *fn = runtime_fn != NULL
                ? llvm_lookup_function(ctx, runtime_fn)
                : NULL;
            LLVMValueRef val = llvm_emit_expression(value, ctx);
            if (val == NULL)
                return llvm_assignment_error(ctx, node,
                    "LLVM slot assignment could not lower value expression");
            if (fn != NULL) {
                if (is_secure) {
                    LLVMVarEntry token_var;
                    if (!llvm_require_secure_token_var(ctx, node, name,
                            "assignment", &token_var))
                        return NULL;
                    LLVMValueRef args[] = {
                        llvm_slot_runtime_arg(ctx, &var),
                        val,
                        token_var.alloca
                    };
                    LLVMBuildCall2(ctx->builder, fn->fn_type, fn->fn, args, 3, "");
                } else {
                    LLVMValueRef args[] = {
                        llvm_slot_runtime_arg(ctx, &var),
                        val
                    };
                    LLVMBuildCall2(ctx->builder, fn->fn_type, fn->fn, args, 2, "");
                }
            } else if (llvm_slot_inner_has_external_runtime_helpers(slot_inner)) {
                if (runtime_fn != NULL) {
                    llvm_required_runtime_function(ctx, node,
                        is_secure ? "secure slot" : "slot",
                        "assignment", runtime_fn);
                    return NULL;
                }
                llvm_set_error_at_with_hints(ctx, node,
                    PGY_CODE_LLVM_TYPE_UNSUPPORTED,
                    PGY_CAUSE_LLVM_TYPE_UNSUPPORTED,
                    PGY_FIX_INSPECT_MIR_INVENTORY,
                    "LLVM slot assignment requires MIR ABI runtime function row");
                return NULL;
            } else {
                if (is_secure)
                    llvm_emit_structural_secure_slot_write(ctx, &var, val);
                else
                    llvm_direct_slot_write(ctx, &var, val);
            }
            return val;
        }
    }

    {
        LLVMTypeRef saved_current_ret_type = ctx->current_ret_type;
        LLVMValueRef val;
        ctx->current_ret_type = var.type;
        LLVMValueRef old = operation == AST_ASSIGN_SET ? NULL
            : LLVMBuildLoad2(ctx->builder, var.type, var.alloca, llvm_tmp_name(ctx));
        val = llvm_emit_expression(value, ctx);
        if (operation != AST_ASSIGN_SET)
            val = llvm_emit_scalar_binary_values(node,
                ast_assignment_binary_operator(operation), old, val, target, value, ctx);
        ctx->current_ret_type = saved_current_ret_type;
        if (val == NULL)
            return llvm_assignment_error(ctx, node,
                "LLVM assignment could not lower value expression");

        /* A literal the local's type did not reach (a negated `-3` stored
         * in a Long) is widened with its sign, as a declaration is. */
        val = llvm_mir_coerce_value_for_store(ctx, val, var.type);
        if (ctx->replaced_place != NULL && ctx->replaced_place == target) {
            ctx->replaced_old = LLVMBuildLoad2(ctx->builder, var.type, var.alloca, "replaced");
            ctx->replaced_place = NULL;
        }
        LLVMBuildStore(ctx->builder, val, var.alloca);
        return val;
    }
}

bool
llvm_bind_place_indexes(LLVMOrderedOperands *frame, ASTNode *place,
                        LLVMGenCtx *ctx)
{
    size_t count = codegen_place_indexed_parts(place, NULL, 0);
    ASTNode **parts = calloc(count + 1, sizeof(*parts));
    LLVMOrderedOperands *outer = ctx->ordered_operands;
    bool bound = parts != NULL;

    if (bound)
        (void)codegen_place_indexed_parts(place, parts, count);
    ctx->ordered_operands = frame;
    for (size_t i = 0; bound && i < count; i++) {
        ASTNode *index = ast_array_access_index(parts[i]);
        LLVMValueRef value = llvm_emit_expression(index, ctx);

        bound = value != NULL;
        if (!bound)
            break;
        frame->nodes[frame->count] = index;
        frame->values[frame->count++] = value;
        if (parts[i] != place)
            bound = llvm_emit_expression(parts[i], ctx) != NULL;
    }
    ctx->ordered_operands = outer;
    free(parts);
    return bound;
}

/* The new value of the place: the written one, or what the operator makes of
 * the value the place holds before the written one is evaluated. */
static LLVMValueRef
llvm_emit_assignment_new_value(ASTNode *node, ASTNode *target, ASTNode *value,
                               AstAssignmentOperation operation,
                               LLVMGenCtx *ctx)
{
    LLVMValueRef old = operation == AST_ASSIGN_SET
        ? NULL : llvm_emit_expression(target, ctx);
    LLVMValueRef made;

    if (operation != AST_ASSIGN_SET && old == NULL)
        return NULL;
    made = llvm_emit_stored_element(value, ctx->expected_type_name,
        target->type == AST_MEMBER_ACCESS
            ? llvm_member_place_field_type(target, ctx)
            : llvm_stmt_infer_expr_type(ctx, target), ctx);
    if (made != NULL && operation != AST_ASSIGN_SET)
        made = llvm_emit_scalar_binary_values(node,
            ast_assignment_binary_operator(operation), old, made, target,
            value, ctx);
    return made;
}

static LLVMValueRef
llvm_emit_ordered_assignment(ASTNode *node, ASTNode *target, ASTNode *value,
                             AstAssignmentOperation operation, LLVMGenCtx *ctx)
{
    size_t count = codegen_place_indexed_parts(target, NULL, 0);
    LLVMOrderedOperands frame = {
        ctx->ordered_operands, calloc(count + 1, sizeof(*frame.nodes)),
        calloc(count + 1, sizeof(*frame.values)), 0
    };
    LLVMValueRef made = NULL;

    if (frame.nodes != NULL && frame.values != NULL
        && llvm_bind_place_indexes(&frame, target, ctx)) {
        ctx->ordered_operands = &frame;
        made = llvm_emit_assignment_new_value(node, target, value,
            operation, ctx);
        if (made != NULL) {
            frame.nodes[frame.count] = value;
            frame.values[frame.count++] = made;
            made = llvm_emit_assignment_store(node, target, value,
                AST_ASSIGN_SET, ctx);
        }
        ctx->ordered_operands = frame.outer;
    }
    free(frame.nodes);
    free(frame.values);
    return made != NULL ? made : llvm_assignment_error(ctx, node,
        "LLVM indexed assignment could not lower its index or value");
}

LLVMValueRef
llvm_emit_assignment_parts(ASTNode *diagnostic_anchor,
                           ASTNode *target,
                           ASTNode *value,
                           AstAssignmentOperation operation,
                           LLVMGenCtx *ctx)
{
    if (codegen_assignment_needs_order(target, value))
        return llvm_emit_ordered_assignment(
            diagnostic_anchor != NULL ? diagnostic_anchor : target,
            target, value, operation, ctx);
    return llvm_emit_assignment_store(diagnostic_anchor, target, value,
        operation, ctx);
}

LLVMValueRef
llvm_emit_mir_assignment_parts(const MIRRoutine *routine,
                               const MIRInstruction *inst,
                               ASTNode *diagnostic_anchor,
                               ASTNode *target,
                               ASTNode *value,
                               LLVMGenCtx *ctx)
{
    const char *saved_expected_type_name;
    LLVMTypeRef saved_current_ret_type;
    const char *expected_type_name;
    LLVMValueRef assigned;
    MIRSourceLocalTypeScratch place_scratch = {0};

    if (ctx == NULL)
        return NULL;
    saved_expected_type_name = ctx->expected_type_name;
    saved_current_ret_type = ctx->current_ret_type;
    expected_type_name = llvm_mir_local_expected_type_name(
        routine, inst, inst != NULL ? inst->arg0 : NULL);
    /* A field or element target expects the MIR type of that place, as on the
     * C backend, not the type of the binding it belongs to. */
    if (target != NULL && (target->type == AST_MEMBER_ACCESS
            || target->type == AST_ARRAY_ACCESS)
        && routine != NULL && llvm_active_mir_identity(ctx) != NULL) {
        const char *place_type_name = mir_source_local_expr_type_name(
            llvm_active_mir_identity(ctx), routine, &place_scratch, target);
        if (place_type_name != NULL && place_type_name[0] != '\0')
            expected_type_name = place_type_name;
        else if (target->type == AST_ARRAY_ACCESS)
            expected_type_name = NULL;
    }
    if (expected_type_name != NULL && expected_type_name[0] != '\0') {
        ctx->expected_type_name = expected_type_name;
        ctx->current_ret_type = pergyra_type_to_llvm(ctx, expected_type_name);
    }
    AstAssignmentOperation operation;
    if (!mir_assignment_operation(inst, &operation)) {
        ctx->current_ret_type = saved_current_ret_type;
        ctx->expected_type_name = saved_expected_type_name;
        return llvm_assignment_error(ctx, diagnostic_anchor,
            "MIR assignment opcode is missing or invalid");
    }
    assigned = llvm_emit_assignment_parts(
        diagnostic_anchor, target, value, operation, ctx);
    ctx->current_ret_type = saved_current_ret_type;
    ctx->expected_type_name = saved_expected_type_name;
    return assigned;
}

LLVMValueRef
llvm_emit_assignment(ASTNode *node, LLVMGenCtx *ctx)
{
    return llvm_emit_assignment_parts(node,
        ast_assignment_target(node),
        ast_assignment_value(node),
        ast_assignment_operation(node),
        ctx);
}

#endif
