#include "mir_string_result.h"
#include "../../parser/ast_api.h"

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
