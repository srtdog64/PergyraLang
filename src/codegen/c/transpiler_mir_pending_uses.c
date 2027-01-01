#include "transpiler_mir_pending_uses.h"

#include <stdlib.h>
#include <string.h>

#include "../../compiler/mir.h"
#include "../../parser/ast_api.h"
#include "transpiler_context.h"
#include "transpiler_mir_expr_ssa.h"
#include "transpiler_mir_reason.h"
#include "transpiler_mir_ssa_lookup.h"
#include "transpiler_mir_ssa_names.h"
#include "transpiler_mir_ssa_utils.h"
#include "transpiler_symbols.h"
#include "../codegen_type_mapping.h"

typedef struct TranspilerMirPendingBinding {
    ASTNode *initializer;
} TranspilerMirPendingBinding;

static bool
transpiler_find_block_binding_from_mir_insts(const MIRBasicBlock *block,
                                             const char *name,
                                             TranspilerMirPendingBinding *out)
{
    if (block == NULL || name == NULL)
        return false;
    if (out != NULL)
        memset(out, 0, sizeof(*out));

    for (size_t i = 0; i < block->instruction_count; i++) {
        const MIRInstruction *inst = &block->instructions[i];

        if (inst->kind != MIR_INST_DEF || inst->arg0 == NULL)
            continue;
        if (strcmp(inst->arg0, name) != 0)
            continue;

        if (inst->expr0 != NULL
            && mir_instruction_uses_source_local_decl_emit(inst)) {
            if (out != NULL) {
                out->initializer = inst->expr0;
            }
            return true;
        }
    }

    return false;
}

bool
transpiler_materialize_pending_inst_uses(CodeBuf *buf,
                                         TranspilerCtx *ctx,
                                         const MIRRoutine *mir_routine,
                                         const MIRBasicBlock *block,
                                         const MIRInstruction *inst,
                                         TranspilerSSANameMap *ssa_map_out,
                                         int indent,
                                         bool emit_assignments,
                                         char *reason,
                                         size_t reason_cap)
{
    if (ctx == NULL || block == NULL || inst == NULL || ssa_map_out == NULL)
        return true;
    if (mir_routine == NULL) {
        if (reason != NULL && reason_cap > 0) {
            transpiler_mir_reasonf(reason, reason_cap,
                     "MIR pending-use materialization requires routine source-local facts");
        }
        transpiler_set_mir_inventory_missing(ctx,
            "MIR pending-use materialization requires routine source-local facts");
        return false;
    }
    /* A retirement names the version it releases. The source name keeps the
     * version the block left it at. */
    if (inst->collection_cleanup_kind != 0)
        return true;

    for (size_t i = 0; i < inst->use_count; i++) {
        const char *versioned_use = inst->uses[i];
        const char *exit_versioned;
        TranspilerMirPendingBinding binding;
        ASTNode *initializer = NULL;
        const char *existing_type;
        const char *binding_type_name = NULL;
        char base[128];
        size_t version = 0;
        char *lhs = NULL;
        char *rhs = NULL;
        const char *value_type = NULL;

        if (versioned_use == NULL)
            continue;
        if (!transpiler_parse_versioned_name(versioned_use, base,
                sizeof(base), &version)) {
            continue;
        }
        const char *mapped = transpiler_resolve_ssa_name(ssa_map_out, base);
        if (mapped != NULL) {
            char mapped_base[128];
            size_t mapped_version = 0;
            if (strcmp(mapped, versioned_use) != 0
                && transpiler_parse_versioned_name(mapped, mapped_base,
                    sizeof(mapped_base), &mapped_version)) {
                const char *use_type = lookup_typed_var(ctx, versioned_use);
                if ((emit_assignments && use_type == NULL) || !transpiler_ssa_name_map_set(
                        ssa_map_out, base, versioned_use)) {
                    transpiler_set_mir_inventory_missing(ctx,
                        "MIR use '%s' is missing its exact SSA type/storage mapping",
                        versioned_use);
                    return false;
                }
                if (emit_assignments)
                    register_typed_var(ctx, base, use_type);
            }
            continue;
        }
        if (is_slot_var(ctx, base))
            continue;
        existing_type = lookup_typed_var(ctx, base);
        if (existing_type != NULL
            && (transpiler_type_name_is_slot_like(existing_type)
                || transpiler_type_name_is_claim_shape(existing_type)
                || transpiler_type_name_is_channel(existing_type))) {
            continue;
        }
        binding_type_name =
            transpiler_mir_routine_source_local_type_name(mir_routine, base);
        if (binding_type_name != NULL
            && (transpiler_type_name_is_slot_like(binding_type_name)
                || transpiler_type_name_is_claim_shape(binding_type_name)
                || transpiler_type_name_is_channel(binding_type_name))) {
            continue;
        }

        exit_versioned = transpiler_find_block_exit_ssa_name(block, base);
        if (exit_versioned == NULL)
            exit_versioned = transpiler_find_block_renamed_ssa_name(block, base);
        if (exit_versioned == NULL)
            continue;

        memset(&binding, 0, sizeof(binding));
        if (transpiler_find_block_binding_from_mir_insts(block, base, &binding))
            initializer = binding.initializer;
        if (initializer == NULL)
            continue;
        if (initializer->type == AST_CALL
            && ast_call_callee(initializer) != NULL
            && ast_call_callee(initializer)->type == AST_IDENTIFIER
            && ast_identifier_name(ast_call_callee(initializer)) != NULL
            && strncmp(ast_identifier_name(ast_call_callee(initializer)),
                       "Claim", 5) == 0) {
            continue;
        }

        if (emit_assignments) {
            lhs = transpiler_render_ssa_name(ctx, exit_versioned);
            rhs = emit_expression_with_ssa_map(initializer, ctx, ssa_map_out);
            if (lhs == NULL || rhs == NULL) {
                free(lhs);
                free(rhs);
                if (reason != NULL && reason_cap > 0) {
                    transpiler_mir_reasonf(reason, reason_cap,
                             "MIR block %llu emission failed: unable to materialize pending value '%s'",
                             (unsigned long long) block->id, base);
                }
                return false;
            }
            write_indent_to(buf, indent);
            codebuf_write(buf, "%s = %s;\n", lhs, rhs);
            free(lhs);
            free(rhs);
        }

        if (!transpiler_ssa_name_map_set(ssa_map_out, base, exit_versioned))
            return false;

        value_type =
            transpiler_mir_routine_source_local_type_name(mir_routine, base);
        if (value_type == NULL) {
            if (reason != NULL && reason_cap > 0) {
                transpiler_mir_reasonf(reason, reason_cap,
                         "MIR block %llu emission failed: pending value '%s' is missing source-local type metadata",
                         (unsigned long long) block->id, base);
            }
            transpiler_set_mir_inventory_missing(ctx,
                "MIR block %llu emission failed: pending value '%s' is missing source-local type metadata",
                (unsigned long long) block->id, base);
            return false;
        }
        if (value_type != NULL
            && value_type[0] != '\0'
            && strcmp(value_type, "Void") != 0) {
            register_typed_var(ctx, base, value_type);
        }
    }

    return true;
}
