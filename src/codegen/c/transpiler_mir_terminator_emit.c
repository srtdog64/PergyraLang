#include "transpiler_mir_terminator_emit.h"

#include <stdlib.h>
#include <string.h>

#include "transpiler_context.h"
#include "transpiler_format.h"
#include "../codegen_match_variant_policy.h"
#include "transpiler_control_flow_emit.h"
#include "transpiler_defer_emit.h"
#include "transpiler_func_flow_policy.h"
#include "transpiler_inventory_view.h"
#include "transpiler_mir_cfg_control_emit.h"
#include "transpiler_mir_phi_emit.h"
#include "transpiler_mir_pin_emit.h"
#include "transpiler_mir_resource_hook_emit.h"
#include "transpiler_release_value_emit.h"
#include "transpiler_mir_ssa_names.h"
#include "../../semantic/diag_codes.h"
#include "../../compiler/mir/mir_loop_collection_cleanup.h"
#include "../../compiler/mir/mir_value_release.h"

static bool transpiler_emit_collection_retirements(TranspilerCtx *ctx, const MIRRoutine *routine,
    const MIRBasicBlock *block, size_t target, int indent)
{
    for (size_t i = 0; i < block->instruction_count; i++) {
        const MIRInstruction *inst = &block->instructions[i];
        if (inst->collection_cleanup_kind == 0 || inst->collection_cleanup_target != target) continue;
        const MIRResourceRuntimeRow *runtime = mir_collection_retirement_runtime_row(inst);
        if (inst->collection_cleanup_kind == 3 && runtime == NULL) {
            transpiler_set_mir_topology_invalid(ctx, "MIR scalar retirement has no runtime ABI fact");
            return false;
        }
        const char *release = runtime != NULL ? runtime->runtime_fn
            : inst->collection_cleanup_kind == 4 ? transpiler_release_value_fn(ctx, inst->abi_type_name)
            : "pgy_array_drop_owned_String";
        if (release == NULL) return false;
        char *value = inst->collection_cleanup_element != 0
            ? transpiler_value_element_name(&routine->value_elements[inst->collection_cleanup_element - 1])
            : transpiler_render_ssa_name(ctx, inst->arg0);
        if (value == NULL) {
            transpiler_set_mir_topology_invalid(ctx, "MIR collection retirement has no current SSA storage");
            return false;
        }
        write_indent_to(ctx->out, indent);
        codebuf_write(ctx->out, "%s(&%s);\n", release, value);
        free(value);
    }
    return true;
}

static void
transpiler_mir_set_pin_cleanup_error(TranspilerCtx *ctx,
                                     const char *name,
                                     const MIRBasicBlock *block,
                                     const char *block_reason)
{
    if (ctx == NULL || ctx->backend_error != NULL || block == NULL)
        return;
    transpiler_set_mir_topology_invalid(
        ctx,
        "MIR pin cleanup emission failed in function '%s' at block %llu: %s",
        name != NULL ? name : "<function>",
        (unsigned long long) block->id,
        block_reason != NULL && block_reason[0] != '\0'
            ? block_reason
            : "unknown reason");
}

static ASTNode *
transpiler_mir_return_callable_type(TranspilerCtx *ctx,
                                    const MIRRoutine *mir_routine)
{
    ASTNode *return_type = transpiler_mir_routine_return_type(mir_routine);

    if (return_type != NULL) {
        if (return_type->type == AST_EVENT_HANDLER_TYPE)
            return return_type;
        return NULL;
    }
    return transpiler_func_current_return_callable_type(ctx);
}

static bool
transpiler_emit_mir_branch_terminator(const MIRRoutine *mir_routine,
                                      const MIRBasicBlock *block,
                                      size_t block_index,
                                      const MIRInstruction *inst,
                                      const char *name,
                                      TranspilerCtx *ctx,
                                      TranspilerSSANameMap *block_ssa_map,
                                      char *block_reason,
                                      size_t block_reason_cap)
{
    mir_value_copies_begin(&ctx->value_copies, inst);
    char *cond = transpiler_mir_render_branch_condition(
        mir_routine, inst, block->succ_true, ctx, block_ssa_map);
    if (!mir_value_copies_done(&ctx->value_copies)) {
        free(cond);
        cond = NULL;
    }
    /* What the condition looked at is released before either way is taken. */
    if (cond != NULL && inst->value_temp_count != 0) {
        char *known = strdup_fmt("_pgy_cond_%d", ++ctx->tmp_counter);
        write_indent(ctx);
        codebuf_write(ctx->out, "bool %s = %s;\n", known, cond);
        free(cond);
        cond = known;
        if (!transpiler_release_value_temps(ctx, ctx->out, inst)) {
            free(cond);
            return false;
        }
    }

    if (cond == NULL) {
        if (ctx != NULL && ctx->backend_error == NULL) {
            transpiler_set_mir_topology_invalid(ctx,
                "MIR branch condition emission failed in function '%s' at block %llu",
                name != NULL ? name : "<function>",
                (unsigned long long) block->id);
        }
        return false;
    }

    if (!transpiler_emit_mir_pin_exit_local(ctx->out, ctx, block,
                                            block_reason,
                                            block_reason_cap)) {
        free(cond);
        transpiler_mir_set_pin_cleanup_error(ctx, name, block, block_reason);
        return false;
    }

    write_indent(ctx);
    transpiler_write_condition_head(ctx, "if", cond, " {\n");
    if (!transpiler_emit_collection_retirements(ctx, mir_routine, block, block->succ_true, ctx->indent + 1)) {
        free(cond); return false;
    }
    if (block->has_succ_true) {
        transpiler_emit_mir_phi_copies(ctx->out, ctx, ctx->indent + 1, block_index,
            block, &mir_routine->blocks[block->succ_true]);
    }
    write_indent_to(ctx->out, ctx->indent + 1);
    codebuf_write(ctx->out, "goto _pgy_mir_bb_%s_%zu;\n",
                  name, block->succ_true);
    write_indent(ctx);
    codebuf_write(ctx->out, "} else {\n");
    if (!transpiler_emit_collection_retirements(ctx, mir_routine, block, block->succ_false, ctx->indent + 1)) {
        free(cond); return false;
    }
    if (block->has_succ_false) {
        transpiler_emit_mir_phi_copies(ctx->out, ctx, ctx->indent + 1,
            block_index, block, &mir_routine->blocks[block->succ_false]);
    }
    write_indent_to(ctx->out, ctx->indent + 1);
    codebuf_write(ctx->out, "goto _pgy_mir_bb_%s_%zu;\n",
                  name, block->succ_false);
    write_indent(ctx);
    codebuf_write(ctx->out, "}\n");
    free(cond);
    return true;
}

static bool
transpiler_emit_mir_return_terminator(const MIRBasicBlock *block,
                                      const MIRRoutine *mir_routine,
                                      const MIRInstruction *inst,
                                      const char *name,
                                      TranspilerCtx *ctx,
                                      TranspilerSSANameMap *block_ssa_map,
                                      char *block_reason,
                                      size_t block_reason_cap)
{
    char *ret_expr = NULL;
    char return_temp[64];
    const char *return_expr = NULL;

    if (inst->expr0 != NULL) {
        const char *saved_expected_type = ctx->expected_type;
        ASTNode *saved_expected_callable_type = ctx->expected_callable_type;
        ASTNode *return_callable_type =
            transpiler_mir_return_callable_type(ctx, mir_routine);
        if (return_callable_type != NULL)
            ctx->expected_callable_type = return_callable_type;
        if (ctx->current_return_type[0] != '\0'
            && strcmp(ctx->current_return_type, "Void") != 0
            && strcmp(ctx->current_return_type, "void") != 0) {
            ctx->expected_type = ctx->current_return_type;
        }
        const MIRInstruction *saved_inst = ctx->active_mir_instruction;
        ctx->active_mir_instruction = inst;
        mir_value_copies_begin(&ctx->value_copies, inst);
        ret_expr = emit_expression_with_ssa_map(inst->expr0, ctx, block_ssa_map);
        if (!mir_value_copies_done(&ctx->value_copies)) {
            free(ret_expr);
            ret_expr = NULL;
        }
        ctx->active_mir_instruction = saved_inst;
        ctx->expected_callable_type = saved_expected_callable_type;
        ctx->expected_type = saved_expected_type;
        if (ret_expr == NULL) {
            if (ctx != NULL && ctx->backend_error == NULL) {
                transpiler_set_backend_error_with_hints(ctx,
                    PGY_CODE_C_TYPE_UNSUPPORTED,
                    PGY_CAUSE_C_TYPE_UNSUPPORTED,
                    PGY_FIX_INSPECT_MIR_INVENTORY,
                    "MIR return terminator in function '%s' could not lower return value",
                    name != NULL ? name : "<function>");
            }
            return false;
        }
        if (inst->string_detach_map_value) {
            char *copy = strdup_fmt("(*__pgy_out_string = StringConcat(%s, \"\"))", ret_expr);
            free(ret_expr);
            if (!copy) {
                transpiler_set_mir_topology_invalid(ctx, "Missing detached String result");
                return false;
            }
            ret_expr = copy;
        }
        return_expr = transpiler_emit_return_capture(
            ctx, ret_expr, return_temp, sizeof(return_temp), block);
        if (return_expr == NULL || !transpiler_release_value_temps(ctx, ctx->out, inst)) {
            free(ret_expr);
            return false;
        }
    } else if (strcmp(ctx->current_return_type, "Void") != 0) {
        if (ctx != NULL && ctx->backend_error == NULL) {
            transpiler_set_backend_error_with_hints(ctx,
                PGY_CODE_C_TYPE_UNSUPPORTED,
                PGY_CAUSE_CFG_MISSING_RETURN,
                PGY_FIX_ADD_RETURN_ON_ALL_PATHS,
                "MIR non-Void return terminator in function '%s' requires a value",
                name != NULL ? name : "<function>");
        }
        return false;
    }
    const MIRBasicBlock *saved_defer_exit = ctx->active_defer_exit_block;
    ctx->active_defer_exit_block = block;
    transpiler_emit_defers_from(ctx, 0);
    ctx->active_defer_exit_block = saved_defer_exit;
    if (ctx->backend_error != NULL) {
        free(ret_expr);
        return false;
    }
    if (!transpiler_emit_mir_pin_exit_local(ctx->out, ctx, block,
                                            block_reason,
                                            block_reason_cap)) {
        free(ret_expr);
        transpiler_mir_set_pin_cleanup_error(ctx, name, block, block_reason);
        return false;
    }

    transpiler_emit_mut_ref_writebacks(ctx);
    if (!transpiler_emit_collection_retirements(ctx, mir_routine, block, SIZE_MAX, ctx->indent)) {
        free(ret_expr); return false;
    }
    if (!transpiler_emit_mir_embedded_zone_local_cleanups(
            ctx, ctx->out, ctx->indent)) {
        free(ret_expr);
        return false;
    }
    transpiler_region_scope_destroy(ctx);
    if (block->string_receipt_local) {
        char *value = transpiler_render_ssa_name(ctx, block->string_receipt_local);
        if (!value) { free(ret_expr); return false; }
        write_indent(ctx);
        codebuf_write(ctx->out, "*__pgy_out_string = (char *)%s;\n", value);
        free(value);
    }
    for (size_t i = 0; i < mir_routine->stored_array_count; ++i) {
        write_indent(ctx);
        codebuf_write(ctx->out, "%s(&__pgy_stored_array_%zu);\n",
            mir_routine->stored_array_rows[i].runtime_fn, i);
    }
    if (block->string_release_count) {
        write_indent(ctx);
        codebuf_write(ctx->out, "for (size_t i = 0; i < %zu; ++i) %s\n",
            block->string_release_count, mir_routine->returned_map_binding ?
                "if (__pgy_local_strings[i]) pgy_array_push_String(__pgy_carried, __pgy_local_strings[i]);" :
                "free(__pgy_local_strings[i]);");
    }
    if (mir_routine->retains_loop_strings && !mir_routine->forwards_carried_strings) {
        write_indent(ctx);
        codebuf_write(ctx->out, "pgy_array_drop_owned_String(__pgy_carried);\n");
    }
    if (block->string_receipt_field) {
        write_indent(ctx);
        codebuf_write(ctx->out, "*__pgy_out_string = (char *)%s.%s.%s;\n", return_expr,
            pgy_codegen_match_variant_c_payload_field(PGY_MATCH_VARIANT_OK),
            block->string_receipt_field);
    }
    if (block->consumes_string_receipt) {
        write_indent(ctx);
        codebuf_write(ctx->out, "free(__pgy_read_string);\n");
    }
    write_indent(ctx);
    if (inst->expr0 != NULL) {
        codebuf_write(ctx->out, "return %s;\n", return_expr);
    } else {
        codebuf_write(ctx->out, "return;\n");
    }
    free(ret_expr);
    return true;
}

bool
transpiler_emit_mir_explicit_terminator(const MIRRoutine *mir_routine,
                                        const MIRBasicBlock *block,
                                        size_t block_index,
                                        const char *name,
                                        TranspilerCtx *ctx,
                                        TranspilerSSANameMap *block_ssa_map,
                                        bool *terminator_emitted,
                                        char *block_reason,
                                        size_t block_reason_cap)
{
    if (terminator_emitted != NULL)
        *terminator_emitted = false;
    for (size_t j = 0; j < block->instruction_count; j++) {
        const MIRInstruction *inst = &block->instructions[j];
        if (inst->kind == MIR_INST_RESOURCE_OP)
            continue;
        if (inst->kind == MIR_INST_BRANCH) {
            if (!transpiler_emit_mir_branch_terminator(
                    mir_routine, block, block_index, inst, name, ctx,
                    block_ssa_map, block_reason, block_reason_cap)) {
                return false;
            }
            if (terminator_emitted != NULL)
                *terminator_emitted = true;
            return true;
        }
        if (inst->kind == MIR_INST_RETURN) {
            if (!transpiler_emit_mir_return_terminator(
                    block, mir_routine, inst, name, ctx, block_ssa_map,
                    block_reason, block_reason_cap)) {
                return false;
            }
            if (terminator_emitted != NULL)
                *terminator_emitted = true;
            return true;
        }
    }
    return true;
}

bool
transpiler_emit_mir_fallthrough_terminator(const MIRRoutine *mir_routine,
                                           const MIRBasicBlock *block,
                                           size_t block_index,
                                           const char *name,
                                           TranspilerCtx *ctx,
                                           char *block_reason,
                                           size_t block_reason_cap)
{
    if (block->has_succ_true) {
        if (block->consumes_string_receipt) {
            write_indent(ctx);
            codebuf_write(ctx->out, "free(__pgy_read_string);\n");
        }
        if (!transpiler_emit_collection_retirements(ctx, mir_routine, block, block->succ_true, ctx->indent))
            return false;
        transpiler_emit_mir_phi_copies(ctx->out, ctx, ctx->indent,
            block_index, block, &mir_routine->blocks[block->succ_true]);
        if (!transpiler_mir_emit_loop_backedge_increment(ctx->out, ctx,
                                                         mir_routine,
                                                         block)) {
            return false;
        }
        if (!transpiler_emit_mir_pin_exit_local(ctx->out, ctx, block,
                                                block_reason,
                                                block_reason_cap)) {
            transpiler_mir_set_pin_cleanup_error(ctx, name, block, block_reason);
            return false;
        }
        write_indent(ctx);
        codebuf_write(ctx->out, "goto _pgy_mir_bb_%s_%zu;\n",
                      name, block->succ_true);
        return true;
    }

    if (!block->has_succ_false) {
        const MIRBasicBlock *saved_defer_exit = ctx->active_defer_exit_block;
        ctx->active_defer_exit_block = block;
        transpiler_emit_defers_from(ctx, 0);
        ctx->active_defer_exit_block = saved_defer_exit;
        if (ctx->backend_error != NULL)
            return false;
        if (!transpiler_emit_mir_pin_exit_local(ctx->out, ctx, block,
                                                block_reason,
                                                block_reason_cap)) {
            transpiler_mir_set_pin_cleanup_error(ctx, name, block, block_reason);
            return false;
        }
        transpiler_emit_mut_ref_writebacks(ctx);
        if (!transpiler_emit_mir_embedded_zone_local_cleanups(
                ctx, ctx->out, ctx->indent)) {
            return false;
        }
        transpiler_region_scope_destroy(ctx);
        write_indent(ctx);
        if (strcmp(ctx->current_return_type, "Void") == 0) {
            codebuf_write(ctx->out, "return;\n");
        } else {
            /* Non-void fall-through is unreachable for well-typed values, so
             * fail closed -- matching the AST-direct emitter
             * (transpiler_func_class_flow_emit.c) and the LLVM backend
             * (llvm_mir_block_emit.c) -- rather than leaving UB if an invalid
             * discriminant from the unsafe/FFI boundary reaches the
             * no-arm-matched end of an exhaustive match. */
            codebuf_write(ctx->out,
                "PGY_PANIC(\"non-void function reached end without return\");\n");
            write_indent(ctx);
            codebuf_write(ctx->out, "__builtin_unreachable();\n");
        }
    }
    return true;
}
