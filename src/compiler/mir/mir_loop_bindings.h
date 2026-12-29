#ifndef PERGYRA_MIR_LOOP_BINDINGS_H
#define PERGYRA_MIR_LOOP_BINDINGS_H

#include <stdlib.h>
#include "mir_types.h"

/* A structured for body is the dominator subtree rooted at its true
 * successor. The header and exit inherit only the surrounding bindings.
 * Share the enclosing chain between siblings, independent of emission order. */
typedef struct MIRLoopBindings {
    const MIRInstruction *branch; /* Only set on a body entry. */
    const struct MIRLoopBindings *innermost;
    const struct MIRLoopBindings *outer;
    size_t work; /* Traversal queue, then scratch for outer-first queries. */
} MIRLoopBindings;

static inline MIRLoopBindings *
mir_loop_bindings_build(const MIRRoutine *routine)
{
    if (!routine || !routine->blocks || routine->entry_block >= routine->block_count)
        return NULL;
    MIRLoopBindings *map = calloc(routine->block_count, sizeof(*map));
    if (map == NULL)
        return NULL;
    size_t count = 1;
    map[0].work = routine->entry_block;
    for (size_t i = 0; i < count; ++i) {
        size_t id = map[i].work;
        const MIRBasicBlock *block = &routine->blocks[id];
        const MIRInstruction *branch = NULL;
        if ((block->instruction_count && !block->instructions)
            || (block->source_dom_tree_child_count && !block->source_dom_tree_children))
            goto invalid;
        for (size_t j = 0; j < block->instruction_count; ++j) {
            const MIRInstruction *inst = &block->instructions[j];
            if (inst->kind == MIR_INST_BRANCH
                && (inst->branch_shape == MIR_BRANCH_FOR_RANGE
                    || inst->branch_shape == MIR_BRANCH_FOR_IN)) {
                branch = inst;
                break;
            }
        }
        bool needs_entry = branch != NULL;
        for (size_t j = 0; j < block->source_dom_tree_child_count; ++j) {
            size_t child = block->source_dom_tree_children[j];
            if (child >= routine->block_count || count >= routine->block_count)
                goto invalid;
            map[count++].work = child;
            map[child].innermost = map[id].innermost;
            if (branch && block->has_succ_true && child == block->succ_true) {
                needs_entry = false;
                map[child].branch = branch;
                map[child].outer = map[id].innermost;
                map[child].innermost = &map[child];
            }
        }
        if (needs_entry)
            goto invalid;
    }
    return map;
invalid:
    free(map);
    return NULL;
}

/* Pop map[--depth].work to visit enclosing body entries outermost first. */
static inline size_t
mir_loop_bindings_collect(MIRLoopBindings *map, size_t id)
{
    size_t depth = 0;
    for (const MIRLoopBindings *body = map[id].innermost; body; body = body->outer)
        map[depth++].work = (size_t)(body - map);
    return depth;
}

#endif
