#include "hir_lower_cfg_internal.h"
#include "hir_lower_cfg.h"
#include "../../semantic/builtin_kind.h"
#include "../../parser/ast_api.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static bool
hir_lower_cfg_next_capacity(size_t *capacity, size_t initial, size_t elem_size)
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

bool
hir_cfg_append_stmt(ASTNode ***items, size_t *count, size_t *capacity, ASTNode *node)
{
    if (items == NULL || count == NULL || capacity == NULL)
        return false;
    if (node == NULL)
        return true;

    if (*count == *capacity) {
        size_t next_capacity = *capacity;
        if (!hir_lower_cfg_next_capacity(&next_capacity, 8, sizeof(ASTNode *)))
            return false;
        ASTNode **grown = realloc(*items, next_capacity * sizeof(ASTNode *));
        if (grown == NULL)
            return false;
        *items = grown;
        *capacity = next_capacity;
    }
    (*items)[*count] = node;
    (*count)++;
    return true;
}

bool
hir_cfg_append_resource_scope_exit(HIRBasicBlock *block, ASTNode *with_stmt)
{
    if (block == NULL || with_stmt == NULL || with_stmt->type != AST_WITH_STMT)
        return false;
    return hir_cfg_append_stmt(&block->resource_scope_exits,
                               &block->resource_scope_exit_count,
                               &block->resource_scope_exit_capacity,
                               with_stmt);
}

void
hir_cfg_apply_pin_region(HIRBasicBlock *block, const HIRPinRegionContext *pin)
{
    if (block == NULL || pin == NULL || !pin->active)
        return;
    block->is_pin_region = true;
    block->pin_view_is_write = pin->view_is_write;
    block->pin_source_name = pin->source_name;
    block->pin_view_name = pin->view_name;
    block->pin_block_ast = pin->block_ast;
}

ssize_t
hir_cfg_new_block(HIRBasicBlock **blocks, size_t *count, size_t *capacity)
{
    if (*count == *capacity) {
        size_t next_capacity = *capacity;
        if (!hir_lower_cfg_next_capacity(&next_capacity, 8, sizeof(HIRBasicBlock)))
            return -1;
        HIRBasicBlock *grown = realloc(*blocks, next_capacity * sizeof(HIRBasicBlock));
        if (grown == NULL)
            return -1;
        *blocks = grown;
        *capacity = next_capacity;
    }
    memset(&(*blocks)[*count], 0, sizeof(HIRBasicBlock));
    (*blocks)[*count].id = *count;
    (*blocks)[*count].terminator_kind = HIR_BLOCK_FALLTHROUGH;
    (*count)++;
    return (ssize_t)(*count - 1);
}

ssize_t
hir_cfg_new_region_block(HIRBasicBlock **blocks,
                         size_t *count,
                         size_t *capacity,
                         const HIRPinRegionContext *pin)
{
    ssize_t id = hir_cfg_new_block(blocks, count, capacity);
    if (id >= 0)
        hir_cfg_apply_pin_region(&(*blocks)[(size_t)id], pin);
    return id;
}

bool
hir_cfg_set_goto(HIRBasicBlock *block, size_t succ)
{
    if (block == NULL)
        return false;
    block->terminator_kind = HIR_BLOCK_GOTO;
    block->succ_true = succ;
    block->has_succ_true = true;
    block->has_succ_false = false;
    block->terminator_condition = NULL;
    block->terminator_value = NULL;
    return true;
}

bool
hir_cfg_set_branch(HIRBasicBlock *block,
                   ASTNode *condition,
                   size_t succ_true,
                   size_t succ_false)
{
    return hir_cfg_set_branch_with_value(block, condition, NULL,
                                         succ_true, succ_false);
}

bool
hir_cfg_set_branch_with_value(HIRBasicBlock *block,
                              ASTNode *condition,
                              ASTNode *value,
                              size_t succ_true,
                              size_t succ_false)
{
    if (block == NULL)
        return false;
    block->terminator_kind = HIR_BLOCK_BRANCH;
    block->terminator_condition = condition;
    block->succ_true = succ_true;
    block->succ_false = succ_false;
    block->has_succ_true = true;
    block->has_succ_false = true;
    block->terminator_value = value;
    return true;
}

bool
hir_cfg_set_return(HIRBasicBlock *block, ASTNode *value)
{
    if (block == NULL)
        return false;
    block->terminator_kind = HIR_BLOCK_RETURN;
    block->terminator_value = value;
    block->has_succ_true = false;
    block->has_succ_false = false;
    block->terminator_condition = NULL;
    return true;
}

bool
hir_cfg_set_unreachable(HIRBasicBlock *block)
{
    if (block == NULL)
        return false;
    block->terminator_kind = HIR_BLOCK_UNREACHABLE;
    block->has_succ_true = false;
    block->has_succ_false = false;
    block->terminator_condition = NULL;
    block->terminator_value = NULL;
    return true;
}

bool
hir_cfg_resolve_loop_target(const HIRLoopContext *loop,
                            const char *label,
                            bool continue_target,
                            size_t *target_out)
{
    for (const HIRLoopContext *it = loop; it != NULL; it = it->parent) {
        if (!it->active)
            continue;
        if (label != NULL) {
            if (it->label == NULL || strcmp(it->label, label) != 0)
                continue;
        }
        if (target_out != NULL)
            *target_out = continue_target ? it->continue_target : it->break_target;
        return true;
    }
    return false;
}

/* First resource-neutral transaction boundary.  These are checked Void
 * observation builtins, selected by semantic identity, never spelling.
 * Other call shapes retain the existing fail-closed source route until a
 * typed callable/resource cleanup receipt is available. */
static bool
hir_direct_transaction_scalar_call_shape(const ASTNode *call)
{
    if (call == NULL || call->type != AST_CALL
        || ast_node_stable_id(call) == 0
        || ast_call_callee(call) == NULL
        || ast_call_callee(call)->type != AST_IDENTIFIER
        || ast_call_has_named_arguments(call)
        || ast_call_generic_arg_count(call) != 0)
        return false;
    for (size_t i = 0; i < ast_call_arg_count(call); i++) {
        ASTNode *arg = ast_call_argument(call, i);
        if (arg == NULL || (arg->type != AST_NUMBER
            && arg->type != AST_STRING && arg->type != AST_BOOLEAN))
            return false;
    }
    return true;
}

static bool
hir_direct_transaction_observation(const ASTNode *call)
{
    uint32_t builtin = 0, kind = 0, receiver = 0, source = 0;
    if (!hir_direct_transaction_scalar_call_shape(call)
        || ast_call_semantic_diverges(call)
        || ast_call_semantic_callee_declared_callable(call)
        || ast_call_semantic_callee_decl_id(call) != 0
        || ast_call_semantic_callee_value_binding_id(call) != 0
        || ast_call_semantic_collection_effect(call, &kind, &receiver, &source)
        || !ast_call_semantic_callee_builtin_kind(call, &builtin))
        return false;
    if (builtin != BUILTIN_LOG && builtin != BUILTIN_LOG_RAW
        && builtin != BUILTIN_LOG_BANNER && builtin != BUILTIN_LOG_BLOCK)
        return false;
    /* Nominal builtin owner: Log admits variadic typed values; raw/banner/
     * block require exactly one String. */
    if (builtin != BUILTIN_LOG
        && (ast_call_arg_count(call) != 1
            || ast_call_argument(call, 0) == NULL
            || ast_call_argument(call, 0)->type != AST_STRING))
        return false;
    return true;
}

/* After an admitted bare fail there is no body successor. The semantic
 * flow owner deliberately stops typing those source statements. Accept
 * only the same structural scalar-call family with no resolved callable
 * or resource facts; the tail is never placed into executable HIR/MIR. */
static bool
hir_direct_transaction_dead_tail(const ASTNode *call)
{
    uint32_t builtin = 0, kind = 0, receiver = 0, source = 0;
    if (hir_direct_transaction_observation(call))
        return true;
    return hir_direct_transaction_scalar_call_shape(call)
        && !ast_call_semantic_diverges(call)
        && !ast_call_semantic_callee_declared_callable(call)
        && ast_call_semantic_callee_decl_id(call) == 0
        && ast_call_semantic_callee_value_binding_id(call) == 0
        && !ast_call_semantic_collection_effect(call, &kind, &receiver, &source)
        && !ast_call_semantic_callee_builtin_kind(call, &builtin);
}

/* Match the precise direct-body subset before any CFG allocation. The
 * parser stores every compensation separately; a failure runs all in
 * reverse, not just a prefix registered before the failure. */
static bool
hir_direct_transaction_shape(const ASTNode *node, size_t *fail_index)
{
    if (node == NULL || node->type != AST_TRANSACTION_BLOCK
        || ast_node_stable_id(node) == 0 || fail_index == NULL)
        return false;
    ASTNode *body = ast_transaction_block_body(node);
    if (body == NULL || body->type != AST_BLOCK || ast_block_is_pin_block(body))
        return false;
    size_t count = 0;
    ASTNode **items = ast_block_statements(body, &count);
    if (count == 0 || items == NULL)
        return false;
    size_t found = SIZE_MAX;
    for (size_t i = 0; i < count; i++) {
        ASTNode *stmt = items[i];
        if (stmt == NULL || ast_node_stable_id(stmt) == ast_node_stable_id(node))
            return false;
        for (size_t j = 0; j < i; j++)
            if (items[j] == stmt || ast_node_stable_id(items[j]) == ast_node_stable_id(stmt))
                return false;
        if (stmt->type == AST_FAIL_STMT) {
            if (found != SIZE_MAX || ast_node_stable_id(stmt) == 0
                || ast_fail_stmt_reason(stmt) != NULL)
                return false;
            found = i;
        } else if (found == SIZE_MAX
                   ? !hir_direct_transaction_observation(stmt)
                   : !hir_direct_transaction_dead_tail(stmt)) {
            return false;
        }
    }
    if (found == SIZE_MAX)
        return false;
    size_t n = node->data.transaction_block.compensation_count;
    ASTNode **compensations = node->data.transaction_block.compensations;
    if (n != 0 && compensations == NULL)
        return false;
    for (size_t i = 0; i < n; i++) {
        ASTNode *handler = compensations[i];
        if (!hir_direct_transaction_observation(handler)
            || ast_node_stable_id(handler) == ast_node_stable_id(node))
            return false;
        for (size_t j = 0; j < count; j++)
            if (handler == items[j] || ast_node_stable_id(handler) == ast_node_stable_id(items[j]))
                return false;
        for (size_t j = 0; j < i; j++)
            if (handler == compensations[j]
                || ast_node_stable_id(handler) == ast_node_stable_id(compensations[j]))
                return false;
    }
    *fail_index = found;
    return true;
}

bool
hir_cfg_try_direct_transaction(ASTNode *node, HIRBasicBlock **blocks,
                               size_t *count, size_t *capacity,
                               ssize_t current_block, const HIRPinRegionContext *pin,
                               ssize_t *continuation_out)
{
    size_t fail_index = 0, ignored = 0;
    if (blocks == NULL || *blocks == NULL || count == NULL || capacity == NULL
        || continuation_out == NULL || current_block < 0
        || (size_t)current_block >= *count
        || (pin != NULL && pin->active)
        || (*blocks)[(size_t)current_block].terminator_kind != HIR_BLOCK_FALLTHROUGH
        || !hir_direct_transaction_shape(node, &fail_index))
        return false;

    HIRBasicBlock body = {0}, rollback = {0};
    ASTNode **items = ast_block_statements(ast_transaction_block_body(node), &ignored);
    const size_t before = *count;
    const size_t n = node->data.transaction_block.compensation_count;
    if (!hir_cfg_append_stmt(&body.statements, &body.statement_count,
                             &body.statement_capacity, node))
        goto not_committed;
    /* Retain the precise fail source marker; MIR may retire it only when
     * the actual rollback edge and inventory rejoin the source. */
    for (size_t i = 0; i <= fail_index; i++)
        if (!hir_cfg_append_stmt(&body.statements, &body.statement_count,
                                 &body.statement_capacity, items[i]))
            goto not_committed;
    for (size_t i = n; i > 0; i--)
        if (!hir_cfg_append_stmt(&rollback.statements, &rollback.statement_count,
                                 &rollback.statement_capacity,
                                 node->data.transaction_block.compensations[i - 1]))
            goto not_committed;

    ssize_t body_id = hir_cfg_new_region_block(blocks, count, capacity, pin);
    if (body_id < 0)
        goto not_committed;
    ssize_t rollback_id = hir_cfg_new_region_block(blocks, count, capacity, pin);
    if (rollback_id < 0)
        goto not_committed;
    ssize_t continuation_id = hir_cfg_new_region_block(blocks, count, capacity, pin);
    if (continuation_id < 0)
        goto not_committed;

    HIRBasicBlock *body_block = &(*blocks)[(size_t)body_id];
    HIRBasicBlock *rollback_block = &(*blocks)[(size_t)rollback_id];
    body_block->statements = body.statements;
    body_block->statement_count = body.statement_count;
    body_block->statement_capacity = body.statement_capacity;
    rollback_block->statements = rollback.statements;
    rollback_block->statement_count = rollback.statement_count;
    rollback_block->statement_capacity = rollback.statement_capacity;
    body_block->source_transaction_owner = node;
    body_block->source_transaction_fail = items[fail_index];
    body_block->source_transaction_rollback_block = (size_t)rollback_id;
    body_block->source_transaction_continuation_block = (size_t)continuation_id;
    hir_cfg_set_goto(body_block, (size_t)rollback_id);
    hir_cfg_set_goto(rollback_block, (size_t)continuation_id);
    /* The only modification to existing blocks is last. */
    hir_cfg_set_goto(&(*blocks)[(size_t)current_block], (size_t)body_id);
    *continuation_out = continuation_id;
    return true;

not_committed:
    /* New blocks still own no staged vectors.  Roll back their census;
     * leave the original block untouched so the old refusal path remains. */
    *count = before;
    free(body.statements);
    free(rollback.statements);
    return false;
}

bool
hir_cfg_transaction_failure_ready(const HIRRoutine *routine,
                                  size_t failure_block, const ASTNode *fail_stmt)
{
    if (routine == NULL || !routine->has_cfg || routine->cfg.blocks == NULL
        || failure_block >= routine->cfg.block_count || fail_stmt == NULL)
        return false;
    const HIRBasicBlock *body = &routine->cfg.blocks[failure_block];
    const size_t rb = body->source_transaction_rollback_block;
    const size_t cont = body->source_transaction_continuation_block;
    ASTNode *owner = body->source_transaction_owner;
    size_t fail_index = 0, ignored = 0;
    if (body->id != failure_block || body->source_transaction_fail != fail_stmt
        || !hir_direct_transaction_shape(owner, &fail_index)
        || rb >= routine->cfg.block_count || cont >= routine->cfg.block_count
        || rb == failure_block || cont == failure_block || rb == cont
        || body->terminator_kind != HIR_BLOCK_GOTO || !body->has_succ_true
        || body->has_succ_false || body->succ_true != rb
        || body->statement_count != fail_index + 2 || body->statements == NULL
        || body->statements[0] != owner)
        return false;
    ASTNode **items = ast_block_statements(ast_transaction_block_body(owner), &ignored);
    if (items[fail_index] != fail_stmt)
        return false;
    for (size_t i = 0; i <= fail_index; i++)
        if (body->statements[i + 1] != items[i])
            return false;
    const HIRBasicBlock *rollback = &routine->cfg.blocks[rb];
    size_t n = owner->data.transaction_block.compensation_count;
    if (rollback->id != rb || routine->cfg.blocks[cont].id != cont
        || rollback->terminator_kind != HIR_BLOCK_GOTO || !rollback->has_succ_true
        || rollback->has_succ_false || rollback->succ_true != cont
        || rollback->statement_count != n || (n != 0 && rollback->statements == NULL))
        return false;
    for (size_t i = 0; i < n; i++)
        if (rollback->statements[i] != owner->data.transaction_block.compensations[n - 1 - i])
            return false;
    return true;
}
