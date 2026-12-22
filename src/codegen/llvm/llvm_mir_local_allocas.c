#ifdef PGY_LLVM_ENABLED

#include "llvm_mir_local_emit_shared.h"
#include "../../compiler/mir/mir_branch_source_facts.h"

void
llvm_emit_mir_local_allocas(const MIRRoutine *routine, LLVMGenCtx *ctx,
                            LLVMMirVar **vars_ptr, size_t *var_capacity_ptr,
                            size_t *var_count_ptr)
{
    LLVMMirVar *vars = vars_ptr != NULL ? *vars_ptr : NULL;
    size_t var_capacity = var_capacity_ptr != NULL ? *var_capacity_ptr : 0;
    size_t var_count = var_count_ptr != NULL ? *var_count_ptr : 0;

    if (routine == NULL || ctx == NULL || vars_ptr == NULL
        || var_capacity_ptr == NULL || var_count_ptr == NULL)
        return;

    for (size_t b = 0; b < routine->block_count; b++) {
        const MIRBasicBlock *mir_block = &routine->blocks[b];
        for (size_t j = 0; j < mir_block->instruction_count; j++) {
            const MIRInstruction *inst = &mir_block->instructions[j];
            if ((inst->kind == MIR_INST_DEF || inst->kind == MIR_INST_PHI)
                && inst->result_name != NULL) {
                LLVMTypeRef alloca_type = NULL;
                LLVMTypeRef layout_type = llvm_mir_type_from_abi_layout(
                    ctx, inst->type_layout);
                ASTNode *value_expr =
                    llvm_mir_local_initializer_expr(inst->expr0);
                const bool is_closure_local_decl =
                    value_expr != NULL
                    && value_expr->type == AST_LAMBDA_EXPR
                    && ast_lambda_capture_count(value_expr) > 0;
                const MIRSourceLocalType *source_local_fact = NULL;
                const char *source_local_type_name = NULL;
                char base_name[128];
                bool has_base_name = llvm_mir_base_name_from_versioned(
                    inst->result_name, base_name, sizeof(base_name));
                const char *instruction_type_name = inst->abi_type_name;
                const bool is_binding_assignment = inst->kind == MIR_INST_DEF
                    && inst->expr1 != NULL
                    && inst->expr1->type == AST_IDENTIFIER
                    && !mir_instruction_uses_source_local_decl_emit(inst);
                bool prefer_instruction_type_name = is_binding_assignment
                    && instruction_type_name != NULL
                    && instruction_type_name[0] != '\0';
                if (is_binding_assignment && !prefer_instruction_type_name) {
                    llvm_set_mir_inventory_missing(ctx,
                        "MIR-only LLVM path missing assignment binding type for '%s'",
                        inst->result_name);
                    return;
                }

                if (!is_closure_local_decl
                    && mir_instruction_uses_source_local_decl_emit(inst)) {
                    source_local_fact = llvm_mir_local_source_fact(
                        routine, inst, has_base_name ? base_name : inst->result_name);
                    if (source_local_fact != NULL)
                        source_local_type_name = source_local_fact->type_name;
                    prefer_instruction_type_name =
                        instruction_type_name != NULL
                        && instruction_type_name[0] != '\0'
                        && (source_local_fact == NULL
                            || !source_local_fact->is_callable);
                    if (prefer_instruction_type_name)
                        source_local_type_name = instruction_type_name;
                    if (source_local_fact == NULL
                        && !prefer_instruction_type_name) {
                        llvm_set_mir_inventory_missing(ctx,
                            "MIR-only LLVM path missing source-local type metadata for '%s'",
                            inst->result_name != NULL
                                ? inst->result_name
                                : "(anonymous-local)");
                        return;
                    }
                }

                if (is_closure_local_decl) {
                    source_local_fact = llvm_mir_local_source_fact(
                        routine, inst, has_base_name ? base_name : inst->result_name);
                    if (source_local_fact == NULL
                        || !source_local_fact->is_callable
                        || !source_local_fact->is_closure_local) {
                        llvm_set_mir_inventory_missing(ctx,
                            "MIR-only LLVM path missing closure callable metadata for '%s'",
                            inst->result_name != NULL
                                ? inst->result_name
                                : "(anonymous-local)");
                        return;
                    }
                }

                if (is_closure_local_decl) {
                    alloca_type = llvm_closure_struct_type(ctx, value_expr,
                        NULL, NULL);
                    if (ctx->has_error || alloca_type == NULL) {
                        llvm_set_mir_inventory_missing(ctx,
                            "MIR-only LLVM path cannot lower closure local '%s'",
                            inst->result_name != NULL
                                ? inst->result_name
                                : "(anonymous-local)");
                        return;
                    }
                } else if (prefer_instruction_type_name) {
                    alloca_type = pergyra_type_to_llvm(ctx,
                        instruction_type_name);
                    if (ctx->has_error || alloca_type == NULL) {
                        llvm_set_mir_inventory_missing(ctx,
                            "MIR-only LLVM path cannot lower source-local DEF type metadata for '%s'",
                            inst->result_name != NULL
                                ? inst->result_name
                                : "(anonymous-local)");
                        return;
                    }
                } else if (source_local_fact != NULL) {
                    alloca_type = llvm_mir_local_type_from_source_fact_entry(
                        ctx, source_local_fact);
                    if (ctx->has_error || alloca_type == NULL) {
                        llvm_set_mir_inventory_missing(ctx,
                            "MIR-only LLVM path cannot lower source-local type metadata for '%s'",
                            inst->result_name != NULL
                                ? inst->result_name
                                : "(anonymous-local)");
                        return;
                    }
                } else if (layout_type != NULL) {
                    alloca_type = layout_type;
                } else if (value_expr != NULL) {
                    if (inst->arg0 != NULL) {
                        alloca_type = llvm_mir_local_type_from_source_fact(
                            routine, ctx, inst, inst->arg0);
                        if (ctx->has_error)
                            return;
                    }
                    if (alloca_type == NULL && has_base_name) {
                        alloca_type = llvm_mir_local_type_from_source_fact(
                            routine, ctx, inst, base_name);
                        if (ctx->has_error)
                            return;
                    }
                    if (inst->arg1 != NULL
                        && strcmp(inst->arg1, "SliceCopy") == 0) {
                        alloca_type =
                            llvm_mir_local_type_from_instruction_fact(
                                routine, ctx, inst, vars, var_count, 0);
                    }
                    if (alloca_type == NULL) {
                        alloca_type = llvm_mir_local_type_from_value_fact(
                            inst, vars, var_count);
                    }
                    if (alloca_type == NULL && has_base_name) {
                        alloca_type = llvm_mir_local_type_from_vars(
                            vars, var_count, base_name);
                    }
                    if (alloca_type == NULL) {
                        alloca_type = llvm_mir_local_type_from_instruction_fact(
                            routine, ctx, inst, vars, var_count, 0);
                        if (ctx->has_error)
                            return;
                    }
                    if (alloca_type == NULL) {
                        alloca_type = llvm_mir_local_infer_expr_type(routine,
                            ctx, inst, has_base_name ? base_name : NULL,
                            value_expr);
                    }
                    if (ctx->has_error || alloca_type == NULL)
                        return;
                } else if (has_base_name) {
                    /* A phi of a name reused after its block closes joins
                     * one binding; its identity, not the latest same-named
                     * variable, owns the slot's type. */
                    if (inst->binding_syntax_id != 0
                        && mir_routine_source_local_type_fact_by_binding_syntax_id(
                            routine, inst->binding_syntax_id) != NULL) {
                        alloca_type = llvm_mir_local_type_from_source_fact(
                            routine, ctx, inst, base_name);
                        if (ctx->has_error)
                            return;
                    }
                    if (alloca_type == NULL)
                        alloca_type = llvm_mir_local_type_from_vars(
                            vars, var_count, base_name);
                    if (alloca_type == NULL) {
                        alloca_type = llvm_mir_local_type_from_source_fact(
                            routine, ctx, inst, base_name);
                        if (ctx->has_error)
                            return;
                    }
                }
                if (alloca_type == NULL) {
                    alloca_type = llvm_mir_local_type_from_instruction_fact(
                        routine, ctx, inst, vars, var_count, 0);
                    if (ctx->has_error)
                        return;
                }
                if (alloca_type == NULL) {
                    alloca_type = llvm_mir_local_type_from_source_fact(
                        routine, ctx, inst, inst->result_name);
                    if (ctx->has_error)
                        return;
                }
                if (alloca_type == NULL) {
                    llvm_set_mir_inventory_missing(ctx,
                        "MIR-only LLVM path missing local type metadata for '%s'",
                        inst->result_name != NULL
                            ? inst->result_name
                            : "(anonymous-local)");
                    return;
                }
                {
                    const char *expected_type_name =
                        llvm_mir_local_expected_type_name(routine, inst,
                            has_base_name ? base_name : NULL);
                    if (expected_type_name != NULL
                        && pgy_classify_type(expected_type_name)
                            == PGY_TK_CHANNEL) {
                        alloca_type = LLVMArrayType(
                            LLVMInt8TypeInContext(ctx->context), 256);
                    }
                }
                if (var_count >= var_capacity) {
                    size_t new_capacity = var_capacity > 0 ? var_capacity * 2 : 64;
                    LLVMMirVar *grown = pgy_arena_calloc(&ctx->scratch,
                        new_capacity * sizeof(LLVMMirVar));
                    if (grown == NULL)
                        return;
                    if (vars != NULL && var_count > 0)
                        memcpy(grown, vars, var_count * sizeof(LLVMMirVar));
                    vars = grown;
                    var_capacity = new_capacity;
                }
                vars[var_count].mir_name = inst->result_name;
                vars[var_count].abi_type_name =
                    instruction_type_name != NULL
                        && instruction_type_name[0] != '\0'
                    ? instruction_type_name
                    : source_local_type_name;
                vars[var_count].type = alloca_type;
                vars[var_count].alloca = llvm_create_entry_alloca(
                    ctx, alloca_type, inst->result_name);
                /* Each SSA version of a collection local has its own storage,
                 * and its operations find a receiver by name and storage.
                 * The declaring `let` registers its version when emitted; a
                 * version made by a reassignment under a branch or loop, or
                 * by the join PHI, takes the element type from its binding's
                 * declared type here. The binding may be a parameter: an
                 * inout Array rebound in a loop joins at a PHI too. */
                if (has_base_name && vars[var_count].alloca != NULL
                    && inst->binding_syntax_id != 0
                    && (inst->kind == MIR_INST_PHI
                        || inst->source_node_type == AST_ASSIGNMENT)) {
                    const char *binding_type_name =
                        mir_collection_binding_type_name(
                            routine, inst->binding_syntax_id);
                    LLVMTypeRef elem_type = binding_type_name != NULL
                        ? llvm_mir_local_elem_type_from_type_name(ctx,
                            binding_type_name)
                        : NULL;
                    char elem_name[256];
                    if (elem_type != NULL
                        && llvm_constructed_arg_name_copy(
                            binding_type_name, 0, elem_name,
                            sizeof(elem_name)))
                        llvm_register_array_var_binding(ctx, base_name,
                            vars[var_count].alloca, elem_type, elem_name, -1);
                    switch (binding_type_name != NULL
                            ? pgy_classify_type(binding_type_name)
                            : PGY_TK_UNKNOWN) {
                    case PGY_TK_HASHMAP:
                    case PGY_TK_LIST:
                    case PGY_TK_QUEUE:
                    case PGY_TK_SET:
                        llvm_register_typed_var_abi_binding(ctx, base_name,
                            vars[var_count].alloca, binding_type_name);
                        break;
                    default:
                        break;
                    }
                }
                if (has_base_name && vars[var_count].alloca != NULL
                    && llvm_current_host_class_name(ctx) != NULL
                    && llvm_scope_contains(ctx, "self")) {
                    LLVMClassTypeEntry *_host_cls = llvm_lookup_class(ctx,
                        llvm_current_host_class_name(ctx));
                    if (_host_cls != NULL
                        && llvm_class_field_index(_host_cls, base_name) >= 0) {
                        llvm_mir_copy_host_field_to_versioned_local(ctx,
                            base_name, &vars[var_count]);
                    }
                }
                if (has_base_name && source_local_fact != NULL) {
                    char *owned_base =
                        pgy_arena_strdup(&ctx->persistent, base_name);
                    if (owned_base == NULL) {
                        llvm_set_mir_topology_invalid(ctx,
                            "LLVM MIR typed local scope binding out of memory");
                        return;
                    }
                    llvm_scope_declare(ctx, owned_base,
                        vars[var_count].alloca, vars[var_count].type);
                    if (ctx->has_error)
                        return;
                    if (source_local_fact != NULL
                        && source_local_fact->is_callable) {
                        llvm_register_callable_signature_names(ctx, owned_base,
                            source_local_fact->callable_param_count,
                            (const char *const *)
                            source_local_fact->callable_param_type_names,
                            source_local_fact->callable_return_type_name);
                    } else if (source_local_type_name != NULL) {
                        llvm_register_typed_var_abi_binding(ctx, owned_base,
                            vars[var_count].alloca, source_local_type_name);
                    }
                    if (source_local_type_name != NULL
                        && llvm_lookup_class(ctx, source_local_type_name) != NULL)
                        llvm_register_var_class(ctx, owned_base,
                            source_local_type_name);
                } else if (has_base_name
                           && inst->abi_type_name != NULL) {
                    llvm_register_typed_var_abi_binding(ctx, base_name,
                        vars[var_count].alloca,
                        inst->abi_type_name);
                } else if (has_base_name
                           && mir_instruction_uses_source_local_decl_emit(inst)) {
                    llvm_mir_bind_source_local_base(routine, ctx, inst,
                        base_name, vars[var_count].alloca,
                        vars[var_count].type);
                    if (ctx->has_error)
                        return;
                }
                if (has_base_name
                    && value_expr != NULL
                    && value_expr->type == AST_ARRAY_LITERAL) {
                    if (!llvm_mir_register_source_local_array_fact(routine,
                            ctx, inst, base_name, value_expr,
                            vars[var_count].alloca))
                        return;
                } else if (has_base_name
                    && value_expr != NULL
                    && value_expr->type == AST_CALL
                    && ast_call_callee(value_expr) != NULL
                    && ast_call_callee(value_expr)->type == AST_MEMBER_ACCESS
                    && ast_member_name(ast_call_callee(value_expr)) != NULL
                    && strcmp(ast_member_name(ast_call_callee(value_expr)),
                        "Slice") == 0) {
                    ASTNode *receiver =
                        ast_member_object(ast_call_callee(value_expr));
                    LLVMTypeRef elem_type =
                        llvm_mir_slice_fact_elem_type_from_receiver(ctx,
                            receiver, vars, var_count);
                    if (elem_type == NULL)
                        elem_type = llvm_mir_local_elem_type_from_layout(
                            ctx, inst->type_layout);
                    if (!llvm_mir_local_require_elem_type(ctx, value_expr,
                            elem_type, base_name))
                        return;
                    llvm_register_array_var_binding(ctx, base_name,
                        vars[var_count].alloca, elem_type, NULL, -1);
                }
                if (has_base_name) {
                    LLVMClassTypeEntry *value_cls =
                        llvm_stmt_lookup_class_by_type(ctx, vars[var_count].type);
                    if (value_cls != NULL) {
                        llvm_register_var_class(ctx, base_name,
                            value_cls->class_name);
                    }
                }
                var_count++;
            }
        }
    }

    *vars_ptr = vars;
    *var_capacity_ptr = var_capacity;
    *var_count_ptr = var_count;
}

#endif
