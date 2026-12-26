#include "mir_string_result.h"
#include "../../parser/ast_api.h"
#include "mir_source_local_type_shape.h"
#include "mir_program_fact_validate.h"
#include "mir_abi_layout.h"
#include "mir_call_fact.h"
#include "mir_loop_collection_cleanup.h"
#include "mir_resource_runtime_population.h"
#include <string.h>

/* Follow only proven construction edges. Stop at an allocation, even
 * when its operands also allocate: those die at the operand consumer.
 * References, inactive variants and regions contribute no addresses. */
static void collect(const MIRRoutine *r, const ASTNode *node,
    const ASTNode **out, size_t *count)
{
    if (!node) return;
    unsigned facts = pgy_string_site(r->program->string_lifetime, ast_node_stable_id(node));
    if (facts & PGY_STRING_HEAP) {
        if (out) out[*count] = node;
        ++*count;
    } else if ((facts & PGY_STRING_VALUE_CONSTRUCTION) && node->type == AST_CALL) {
        for (size_t i = 0; i < ast_call_arg_count(node); ++i)
            collect(r, ast_call_argument(node, i), out, count);
    }
}

size_t mir_string_plan_leaves(MIRRoutine *r, MIRInstruction *inst, const ASTNode *root)
{
    size_t count = 0;
    collect(r, root, NULL, &count);
    if (!count) return 0;
    if (count > SIZE_MAX / sizeof(*inst->string_leaves)) return SIZE_MAX;
    const ASTNode **nodes = pgy_arena_calloc(&r->scratch, count * sizeof(*nodes));
    if (!nodes) return SIZE_MAX;
    count = 0;
    collect(r, root, nodes, &count);
    inst->string_leaves = nodes;
    inst->string_leaf_count = count;
    return count;
}

size_t mir_string_leaf_slot(const MIRInstruction *inst, const ASTNode *node)
{
    if (inst)
        for (size_t i = 0; i < inst->string_leaf_count; ++i)
            if (inst->string_leaves[i] == node) return inst->string_leaf_first + i;
    return SIZE_MAX;
}

/* A structural Clone may allocate more than one independent String. Give
 * each potential allocation a zero-initialized slot, including a skipped
 * Option payload. No container or identity-bearing field participates. */
bool mir_string_clone_leaves(const MIRProgram *program, const char *type, size_t depth, size_t *count)
{
    if (!type || depth > 16) return false;
    if (!strcmp(type, "String")) {
        if (*count == SIZE_MAX) return false;
        (*count)++;
        return true;
    }
    char inner[MIR_SOURCE_LOCAL_TYPE_SCRATCH_SIZE];
    if (mir_source_local_unwrap_option_type(type, inner, sizeof(inner)))
        return mir_string_clone_leaves(program, inner, depth + 1, count);
    if (!strcmp(type, "Int") || !strcmp(type, "Long") || !strcmp(type, "Bool") ||
        !strcmp(type, "Float") || !strcmp(type, "Double") || !strcmp(type, "Duration")) return true;
    const MIRDeclHeader *decl = mir_find_decl_header_of_type(program, AST_CLASS_DECL, type);
    if (!decl || decl->nominal_kind != NOMINAL_DECL_STRUCT || decl->generic_param_count ||
        decl->field_count != decl->field_metadata_count ||
        (decl->field_count && !decl->field_metadata)) return false;
    for (size_t i = 0; i < decl->field_count; ++i) {
        const MIRDeclField *f = &decl->field_metadata[i];
        if (f->is_subject_like || f->is_dynamic ||
            !mir_string_clone_leaves(program, f->type_name, depth + 1, count)) return false;
    }
    return true;
}

/* The table holds a descriptor. Preserve the actual independent copy
 * through all local uses, including key replacement and early returns. */
bool mir_plan_stored_array(MIRRoutine *r, MIRInstruction *inst, const ASTNode *root, const char *type)
{
    if (!mir_abi_resource_runtime_row_for_type_name(type, "ReleaseStorage")) return true;
    if (!r->stored_array_rows) {
        if (r->instruction_count > SIZE_MAX / sizeof(*r->stored_array_rows)) return false;
        r->stored_array_rows = pgy_arena_calloc(&r->scratch,
            r->instruction_count * sizeof(*r->stored_array_rows));
    }
    if (!r->stored_array_rows || r->stored_array_count >= r->instruction_count) return false;
    MIRResourceRuntimeRow *row = &r->stored_array_rows[r->stored_array_count];
    if (!mir_materialize_resource_runtime_row(r, type, "ReleaseStorage", row) ||
        !row->runtime_call_abi_id) return false;
    inst->stored_array_site = root;
    inst->stored_array_slot = r->stored_array_count++;
    return true;
}

/* Resolve only an immutable SSA definition immediately preceding this
 * exit. No mutation of a lending table can intervene. */
const MIRInstruction *mir_immediate_return_binding(const MIRRoutine *r, const MIRInstruction *ret)
{
    if (!ret || ret->kind != MIR_INST_RETURN || !ret->expr0 ||
        ret->expr0->type != AST_IDENTIFIER || ret->use_count != 1 || !ret->uses) return NULL;
    for (size_t b = 0; b < r->block_count; ++b) {
        const MIRBasicBlock *block = &r->blocks[b];
        for (size_t j = 1; j < block->instruction_count; ++j) {
            if (&block->instructions[j] != ret) continue;
            const MIRInstruction *def = &block->instructions[j - 1];
            return def->kind == MIR_INST_DEF && def->binding_syntax_id && def->ast &&
                def->ast->type == AST_LET_DECL && !ast_let_is_mutable(def->ast) &&
                !ast_let_is_alias(def->ast) && !def->defer_part_count && def->result_name &&
                ret->uses[0] && !strcmp(ret->uses[0], def->result_name) &&
                ast_identifier_binding_syntax_id(ret->expr0) == def->binding_syntax_id ? def : NULL;
        }
    }
    return NULL;
}

/* Walk exactly the checked constructor edges that carry the returned
 * value. A call through any other edge has its own retention contract. */
static bool forwarded_value(const MIRRoutine *r, const ASTNode *node, const ASTNode **value)
{
    if (!node) return false;
    unsigned facts = pgy_string_site(r->program->string_lifetime, ast_node_stable_id(node));
    if (node->type == AST_CALL && (facts & PGY_STRING_VALUE_CONSTRUCTION)) {
        for (size_t i = 0; i < ast_call_arg_count(node); i++)
            if (!forwarded_value(r, ast_call_argument(node, i), value)) return false;
        return true;
    }
    if (node->type == AST_IDENTIFIER || mir_direct_callee(r, node)) {
        if (*value) return false;
        *value = node;
        return true;
    }
    return node->type == AST_STRING || node->type == AST_BOOLEAN ||
        node->type == AST_NUMBER || (facts & PGY_STRING_INERT_VALUE);
}

const ASTNode *mir_nested_receipt_call(const MIRRoutine *r, const MIRInstruction *ret)
{
    const ASTNode *value = NULL;
    if (!ret->expr0 || ret->string_leaf_count || ret->defer_part_count ||
        ret->expr0->type != AST_CALL ||
        !(pgy_string_site(r->program->string_lifetime, ast_node_stable_id(ret->expr0)) &
          PGY_STRING_VALUE_CONSTRUCTION)) return NULL;
    return forwarded_value(r, ret->expr0, &value) && value && value->type == AST_CALL ? value : NULL;
}

/* A single immutable definition followed by its transfer can publish
 * straight into the caller slots. Never mine arbitrary preceding statements
 * for apparent allocations. MapSet transfers only when the exact private
 * descriptor, with no alias or other store, is returned from this block. */
size_t mir_forward_stored_leaves(MIRRoutine *r, MIRBasicBlock *block, size_t pos)
{
    if (!pos || r->loop_flow_summary_count) return 0;
    MIRInstruction *ret = &block->instructions[pos];
    MIRInstruction *source = &block->instructions[pos-1];
    const ASTNode *value = NULL;
    if (!forwarded_value(r, ret->expr0, &value) || !value || value->type != AST_IDENTIFIER ||
        !ast_identifier_binding_syntax_id(value) || source->defer_part_count) return 0;
    uint32_t binding = ast_identifier_binding_syntax_id(value);
    const ASTNode *root = NULL;
    if (source->kind == MIR_INST_DEF && source->binding_syntax_id == binding &&
        source->ast && source->ast->type == AST_LET_DECL && !ast_let_is_alias(source->ast) &&
        !ast_let_is_mutable(source->ast)) root = source->expr0;
    if (source->kind == MIR_INST_STMT && ret->expr0 == value && pos > 1 &&
        mir_private_map_birth(&block->instructions[pos-2]) &&
        block->instructions[pos-2].binding_syntax_id == binding &&
        mir_private_map_effect(r, source) && ast_call_arg_count(source->expr0) == 3 &&
        ast_identifier_binding_syntax_id(ast_call_argument(source->expr0, 0)) == binding &&
        !(pgy_string_site(r->program->string_lifetime, ast_node_stable_id(source->expr0)) &
          PGY_STRING_MAP_COPY)) root = ast_call_argument(source->expr0, 2);
    if (!root) return 0;
    size_t width = mir_string_plan_leaves(r, source, root);
    if (width) source->string_receipt_forward = true;
    return width;
}

/* Only local value bindings may cross a join. Prove the declaration,
 * not just the shape of an assignment that might target a formal. */
bool mir_string_local_carrier(const MIRRoutine *r, uint32_t binding)
{
    if (!binding) return false;
    for (size_t b = 0; b < r->block_count; ++b)
        for (size_t j = 0; j < r->blocks[b].instruction_count; ++j) {
            const MIRInstruction *def = &r->blocks[b].instructions[j];
            if (def->kind != MIR_INST_DEF || def->binding_syntax_id != binding ||
                !def->ast || def->ast->type != AST_LET_DECL ||
                ast_node_stable_id(def->ast) != binding) continue;
            size_t leaves = 0;
            return ast_let_is_mutable(def->ast) && !ast_let_is_alias(def->ast) &&
                mir_string_clone_leaves(r->program, def->abi_type_name, 0, &leaves) && leaves;
        }
    return false;
}

bool mir_scalar_loop_join(const MIRRoutine *r, const MIRInstruction *join)
{
    if (!join->binding_syntax_id) return false;
    bool scalar = false;
    for (size_t b = 0; b < r->block_count; ++b)
        for (size_t j = 0; j < r->blocks[b].instruction_count; ++j) {
            const MIRInstruction *def = &r->blocks[b].instructions[j];
            if (def->kind != MIR_INST_DEF || def->binding_syntax_id != join->binding_syntax_id) continue;
            if (!def->expr0 || !(pgy_string_site(r->program->string_lifetime,
                    ast_node_stable_id(def->expr0)) & PGY_STRING_SCALAR)) return false;
            scalar = true;
        }
    return scalar;
}
