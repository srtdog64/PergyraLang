#include "hir_lower_cfg_internal.h"
#include "hir_cfg_internal.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static bool
hir_cfg_next_capacity(size_t *capacity, size_t initial, size_t elem_size)
{
    if (capacity == NULL || initial == 0 || elem_size == 0)
        return false;

    size_t current = *capacity;
    size_t next_capacity = initial;
    if (current != 0) {
        if (current > SIZE_MAX / 2)
            return false;
        next_capacity = current * 2;
    }
    if (next_capacity > SIZE_MAX / elem_size)
        return false;

    *capacity = next_capacity;
    return true;
}

static bool
hir_cfg_append_index_unique(size_t **items, size_t *count, size_t *capacity, size_t value)
{
    for (size_t i = 0; i < *count; i++) {
        if ((*items)[i] == value)
            return true;
    }

    if (*count == *capacity) {
        size_t next_capacity = *capacity;
        if (!hir_cfg_next_capacity(&next_capacity, 4, sizeof(size_t)))
            return false;
        size_t *grown = realloc(*items, next_capacity * sizeof(size_t));
        if (grown == NULL)
            return false;
        *items = grown;
        *capacity = next_capacity;
    }
    (*items)[*count] = value;
    (*count)++;
    return true;
}

bool
hir_cfg_append_name_unique(const char ***names,
                           size_t *count,
                           size_t *capacity,
                           const char *name)
{
    if (names == NULL || count == NULL || name == NULL || *name == '\0')
        return true;
    for (size_t i = 0; i < *count; i++) {
        if ((*names)[i] != NULL && strcmp((*names)[i], name) == 0)
            return true;
    }

    if (*count == *capacity) {
        size_t next_capacity = *capacity;
        if (!hir_cfg_next_capacity(&next_capacity, 4, sizeof(const char *)))
            return false;
        const char **grown = realloc((void *)*names, next_capacity * sizeof(const char *));
        if (grown == NULL)
            return false;
        *names = grown;
        *capacity = next_capacity;
    }
    (*names)[*count] = name;
    (*count)++;
    return true;
}

static void
hir_cfg_mark_reachable(HIRRoutine *routine, size_t block_id)
{
    if (routine == NULL || !routine->has_cfg || block_id >= routine->cfg.block_count)
        return;

    HIRBasicBlock *block = &routine->cfg.blocks[block_id];
    if (block->is_reachable)
        return;
    block->is_reachable = true;

    if (block->has_succ_true)
        hir_cfg_mark_reachable(routine, block->succ_true);
    if (block->has_succ_false)
        hir_cfg_mark_reachable(routine, block->succ_false);
}

/* Nothing runs after an `if` or a `match` whose arms all leave. The block
 * that follows leads nowhere, or the join behind it would wait for a value
 * from it. */
static void
hir_cfg_end_dead_blocks(HIRRoutine *routine)
{
    hir_cfg_mark_reachable(routine, routine->cfg.entry_block);
    for (size_t i = 0; i < routine->cfg.block_count; i++)
        if (!routine->cfg.blocks[i].is_reachable && routine->cfg.blocks[i].terminator_kind == HIR_BLOCK_GOTO)
            hir_cfg_set_unreachable(&routine->cfg.blocks[i]);
}

bool
hir_finalize_cfg(HIRRoutine *routine)
{
    if (routine == NULL || !routine->has_cfg || routine->cfg.blocks == NULL)
        return true;
    hir_cfg_end_dead_blocks(routine);

    for (size_t i = 0; i < routine->cfg.block_count; i++) {
        HIRBasicBlock *block = &routine->cfg.blocks[i];
        if (block->has_succ_true
            && !hir_cfg_append_index_unique(&routine->cfg.blocks[block->succ_true].predecessors,
                                            &routine->cfg.blocks[block->succ_true].predecessor_count,
                                            &routine->cfg.blocks[block->succ_true].predecessor_capacity,
                                            i)) {
            return false;
        }
        if (block->has_succ_false
            && !hir_cfg_append_index_unique(&routine->cfg.blocks[block->succ_false].predecessors,
                                            &routine->cfg.blocks[block->succ_false].predecessor_count,
                                            &routine->cfg.blocks[block->succ_false].predecessor_capacity,
                                            i)) {
            return false;
        }
    }

    return true;
}

/* A derived reachability bit is not authority for deleting a source receipt.
 * Replay the same CFG edges read-only before consumers use those bits. */
bool hir_cfg_reachability_current(const HIRRoutine *routine)
{
    if (routine == NULL || !routine->has_cfg || routine->cfg.block_count == 0 ||
        routine->cfg.block_count > routine->cfg.block_capacity || routine->cfg.blocks == NULL ||
        routine->cfg.entry_block >= routine->cfg.block_count ||
        routine->cfg.block_count > SIZE_MAX / sizeof(size_t)) return false;
    size_t count = routine->cfg.block_count, pending = 0;
    bool *seen = calloc(count, sizeof(*seen));
    size_t *work = malloc(count * sizeof(*work));
    if (seen == NULL || work == NULL) { free(seen); free(work); return false; }
    seen[routine->cfg.entry_block] = true;
    work[pending++] = routine->cfg.entry_block;
    bool valid = true;
    while (pending != 0 && valid) {
        const HIRBasicBlock *block = &routine->cfg.blocks[work[--pending]];
        size_t targets[2] = {block->succ_true, block->succ_false};
        bool present[2] = {block->has_succ_true, block->has_succ_false};
        for (size_t e = 0; e < 2; e++) {
            if (!present[e]) continue;
            if (targets[e] >= count) { valid = false; break; }
            if (!seen[targets[e]]) {
                seen[targets[e]] = true;
                work[pending++] = targets[e];
            }
        }
    }
    for (size_t b = 0; b < count && valid; b++)
        valid = routine->cfg.blocks[b].id == b && routine->cfg.blocks[b].is_reachable == seen[b];
    free(seen); free(work);
    return valid;
}

static void
hir_cfg_collect_rpo_postorder(const HIRRoutine *routine,
                              size_t block_id,
                              bool *visited,
                              size_t *postorder,
                              size_t *post_count)
{
    if (routine == NULL || !routine->has_cfg || block_id >= routine->cfg.block_count || visited[block_id])
        return;

    visited[block_id] = true;
    const HIRBasicBlock *block = &routine->cfg.blocks[block_id];
    if (block->has_succ_true)
        hir_cfg_collect_rpo_postorder(routine, block->succ_true, visited, postorder, post_count);
    if (block->has_succ_false)
        hir_cfg_collect_rpo_postorder(routine, block->succ_false, visited, postorder, post_count);
    postorder[(*post_count)++] = block_id;
}

static size_t
hir_cfg_intersect_idom(const HIRRoutine *routine, size_t *idoms, size_t a, size_t b)
{
    while (a != b) {
        while (routine->cfg.blocks[a].rpo_index > routine->cfg.blocks[b].rpo_index)
            a = idoms[a];
        while (routine->cfg.blocks[b].rpo_index > routine->cfg.blocks[a].rpo_index)
            b = idoms[b];
    }
    return a;
}

static bool
hir_cfg_block_dominates(const HIRRoutine *routine, size_t dom, size_t block_id)
{
    if (routine == NULL || !routine->has_cfg || dom >= routine->cfg.block_count
        || block_id >= routine->cfg.block_count) {
        return false;
    }

    if (!routine->cfg.blocks[dom].is_reachable || !routine->cfg.blocks[block_id].is_reachable)
        return false;

    size_t runner = block_id;
    while (true) {
        if (runner == dom)
            return true;
        if (!routine->cfg.blocks[runner].has_immediate_dominator)
            return false;
        size_t next = routine->cfg.blocks[runner].immediate_dominator;
        if (next == runner)
            return false;
        runner = next;
    }
}

bool
hir_compute_cfg_dominance(HIRRoutine *routine)
{
    if (routine == NULL || !routine->has_cfg || routine->cfg.blocks == NULL)
        return true;

    if (routine->cfg.entry_block >= routine->cfg.block_count)
        return false;

    if (routine->cfg.block_count > SIZE_MAX / sizeof(bool))
        return false;
    if (routine->cfg.block_count > SIZE_MAX / sizeof(size_t))
        return false;

    for (size_t i = 0; i < routine->cfg.block_count; i++) {
        routine->cfg.blocks[i].is_reachable = false;
        routine->cfg.blocks[i].rpo_index = 0;
        routine->cfg.blocks[i].has_immediate_dominator = false;
        routine->cfg.blocks[i].immediate_dominator = 0;
    }

    hir_cfg_mark_reachable(routine, routine->cfg.entry_block);

    bool *visited = pgy_arena_calloc(&routine->scratch,
        routine->cfg.block_count * sizeof(bool));
    size_t *postorder = pgy_arena_calloc(&routine->scratch,
        routine->cfg.block_count * sizeof(size_t));
    size_t *idoms = pgy_arena_alloc(&routine->scratch,
        routine->cfg.block_count * sizeof(size_t));
    if (visited == NULL || postorder == NULL || idoms == NULL)
        return false;

    size_t post_count = 0;
    hir_cfg_collect_rpo_postorder(routine,
                                  routine->cfg.entry_block,
                                  visited,
                                  postorder,
                                  &post_count);

    for (size_t i = 0; i < routine->cfg.block_count; i++)
        idoms[i] = SIZE_MAX;

    for (size_t i = 0; i < post_count; i++) {
        size_t block_id = postorder[post_count - 1 - i];
        routine->cfg.blocks[block_id].rpo_index = i;
    }

    idoms[routine->cfg.entry_block] = routine->cfg.entry_block;
    bool changed = true;
    while (changed) {
        changed = false;
        for (size_t i = 0; i < post_count; i++) {
            size_t block_id = postorder[post_count - 1 - i];
            if (block_id == routine->cfg.entry_block)
                continue;

            const HIRBasicBlock *block = &routine->cfg.blocks[block_id];
            size_t new_idom = SIZE_MAX;
            for (size_t j = 0; j < block->predecessor_count; j++) {
                size_t pred = block->predecessors[j];
                if (!routine->cfg.blocks[pred].is_reachable || idoms[pred] == SIZE_MAX)
                    continue;
                if (new_idom == SIZE_MAX)
                    new_idom = pred;
                else
                    new_idom = hir_cfg_intersect_idom(routine, idoms, pred, new_idom);
            }

            if (new_idom != SIZE_MAX && idoms[block_id] != new_idom) {
                idoms[block_id] = new_idom;
                changed = true;
            }
        }
    }

    for (size_t i = 0; i < routine->cfg.block_count; i++) {
        if (!routine->cfg.blocks[i].is_reachable || idoms[i] == SIZE_MAX)
            continue;
        routine->cfg.blocks[i].immediate_dominator = idoms[i];
        routine->cfg.blocks[i].has_immediate_dominator = true;
    }

    return true;
}

bool
hir_compute_cfg_dominance_frontier(HIRRoutine *routine)
{
    if (routine == NULL || !routine->has_cfg || routine->cfg.blocks == NULL)
        return true;

    for (size_t i = 0; i < routine->cfg.block_count; i++) {
        HIRBasicBlock *block = &routine->cfg.blocks[i];
        free(block->dominance_frontier);
        block->dominance_frontier = NULL;
        block->dominance_frontier_count = 0;
        block->dominance_frontier_capacity = 0;
    }

    for (size_t i = 0; i < routine->cfg.block_count; i++) {
        HIRBasicBlock *block = &routine->cfg.blocks[i];
        if (!block->is_reachable || block->predecessor_count < 2 || !block->has_immediate_dominator)
            continue;

        for (size_t j = 0; j < block->predecessor_count; j++) {
            size_t runner = block->predecessors[j];
            while (runner != block->immediate_dominator) {
                if (!hir_cfg_append_index_unique(&routine->cfg.blocks[runner].dominance_frontier,
                                                 &routine->cfg.blocks[runner].dominance_frontier_count,
                                                 &routine->cfg.blocks[runner].dominance_frontier_capacity,
                                                 i)) {
                    return false;
                }
                if (!routine->cfg.blocks[runner].has_immediate_dominator)
                    break;
                size_t next = routine->cfg.blocks[runner].immediate_dominator;
                if (next == runner)
                    break;
                runner = next;
            }
        }
    }

    return true;
}

bool
hir_compute_cfg_dom_tree(HIRRoutine *routine)
{
    if (routine == NULL || !routine->has_cfg || routine->cfg.blocks == NULL)
        return true;

    for (size_t i = 0; i < routine->cfg.block_count; i++) {
        HIRBasicBlock *block = &routine->cfg.blocks[i];
        free(block->dom_tree_children);
        block->dom_tree_children = NULL;
        block->dom_tree_child_count = 0;
        block->dom_tree_child_capacity = 0;
    }

    for (size_t i = 0; i < routine->cfg.block_count; i++) {
        HIRBasicBlock *block = &routine->cfg.blocks[i];
        if (!block->is_reachable || !block->has_immediate_dominator)
            continue;
        if (block->immediate_dominator == i)
            continue;
        if (!hir_cfg_append_index_unique(&routine->cfg.blocks[block->immediate_dominator].dom_tree_children,
                                         &routine->cfg.blocks[block->immediate_dominator].dom_tree_child_count,
                                         &routine->cfg.blocks[block->immediate_dominator].dom_tree_child_capacity,
                                         i)) {
            return false;
        }
    }

    return true;
}

static bool
hir_mark_natural_loop(HIRRoutine *routine, size_t header, size_t latch)
{
    if (routine == NULL || !routine->has_cfg || header >= routine->cfg.block_count
        || latch >= routine->cfg.block_count) {
        return false;
    }
    if (routine->cfg.block_count > SIZE_MAX / sizeof(bool)
        || routine->cfg.block_count > SIZE_MAX / sizeof(size_t)) {
        return false;
    }

    bool *in_loop = pgy_arena_calloc(&routine->scratch,
        routine->cfg.block_count * sizeof(bool));
    size_t *stack = pgy_arena_alloc(&routine->scratch,
        routine->cfg.block_count * sizeof(size_t));
    if (in_loop == NULL || stack == NULL)
        return false;

    size_t stack_count = 0;
    in_loop[header] = true;
    routine->cfg.blocks[header].loop_depth++;
    routine->cfg.blocks[header].is_loop_header = true;

    if (!in_loop[latch]) {
        in_loop[latch] = true;
        routine->cfg.blocks[latch].loop_depth++;
        stack[stack_count++] = latch;
    }

    while (stack_count > 0) {
        size_t block_id = stack[--stack_count];
        HIRBasicBlock *block = &routine->cfg.blocks[block_id];
        for (size_t i = 0; i < block->predecessor_count; i++) {
            size_t pred = block->predecessors[i];
            if (pred >= routine->cfg.block_count || !routine->cfg.blocks[pred].is_reachable)
                continue;
            if (!in_loop[pred]) {
                in_loop[pred] = true;
                routine->cfg.blocks[pred].loop_depth++;
                stack[stack_count++] = pred;
            }
        }
    }

    return true;
}

bool
hir_compute_cfg_loops(HIRRoutine *routine)
{
    if (routine == NULL || !routine->has_cfg || routine->cfg.blocks == NULL)
        return true;

    for (size_t i = 0; i < routine->cfg.block_count; i++) {
        routine->cfg.blocks[i].loop_depth = 0;
        routine->cfg.blocks[i].is_loop_header = false;
    }

    for (size_t i = 0; i < routine->cfg.block_count; i++) {
        HIRBasicBlock *block = &routine->cfg.blocks[i];
        if (!block->is_reachable)
            continue;

        if (block->has_succ_true
            && hir_cfg_block_dominates(routine, block->succ_true, i)
            && !hir_mark_natural_loop(routine, block->succ_true, i)) {
            return false;
        }
        if (block->has_succ_false
            && hir_cfg_block_dominates(routine, block->succ_false, i)
            && !hir_mark_natural_loop(routine, block->succ_false, i)) {
            return false;
        }
    }

    return true;
}

void
hir_finalize_cfg_summary(HIRRoutine *routine)
{
    if (routine == NULL || !routine->has_cfg || routine->cfg.blocks == NULL)
        return;

    routine->reachable_block_count = 0;
    routine->dead_block_count = 0;
    routine->return_block_count = 0;
    routine->normal_exit_block_count = 0;
    for (size_t i = 0; i < routine->cfg.block_count; i++) {
        if (routine->cfg.blocks[i].is_reachable) {
            routine->reachable_block_count++;
            if (routine->cfg.blocks[i].terminator_kind == HIR_BLOCK_RETURN)
                routine->return_block_count++;
            if (routine->cfg.blocks[i].terminator_kind == HIR_BLOCK_UNREACHABLE)
                routine->normal_exit_block_count++;
        } else {
            routine->dead_block_count++;
        }
    }
}
