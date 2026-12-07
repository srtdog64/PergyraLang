#include "hir_collection_owned_local_transition_adapter_shared.h"

bool hir_owned_expression(HIRCollectionOperations *operations, ASTNode *node)
{
    if (!operations->source_only || node == NULL) return hir_owned_expression_body(operations, node);
    for (const HIRSourceExpressionVisit *p = operations->source_active; p != NULL; p = p->previous)
        if (p->node == node)
            return hir_source_failure(operations, node, "source expression cycle");
    HIRSourceExpressionVisit visit = {node, operations->source_active};
    operations->source_active = &visit;
    bool current = hir_owned_expression_body(operations, node);
    operations->source_active = visit.previous;
    return current;
}

static bool hir_collection_source_expression_current_detail(
    const PgyCollectionEffectSnapshot *snapshot,
    const HIRRoutine *routine, ASTNode *root,
    ASTNode **failure_node, const char **failure_reason)
{
    if (failure_node != NULL) *failure_node = NULL;
    if (failure_reason != NULL) *failure_reason = NULL;
    if (snapshot == NULL || routine == NULL || routine->source_syntax_id == 0 || root == NULL ||
        !semantic_collection_effect_snapshot_source_root(snapshot, routine->source_syntax_id, root)) {
        if (failure_node != NULL) *failure_node = root;
        if (failure_reason != NULL) *failure_reason = "source root";
        return false;
    }
    HIRCollectionOperations operations = {.routine = routine, .snapshot = snapshot, .source_only = true};
    bool current = hir_owned_expression(&operations, root);
    if (!current) {
        if (failure_node != NULL) *failure_node = (ASTNode *)(operations.failure_node != NULL
            ? operations.failure_node : root);
        if (failure_reason != NULL) *failure_reason = operations.failure_reason != NULL
            ? operations.failure_reason : "source expression";
    }
    return current;
}

bool hir_collection_source_expression_current(const PgyCollectionEffectSnapshot *snapshot,
    const HIRRoutine *routine, ASTNode *root)
{
    return hir_collection_source_expression_current_detail(
        snapshot, routine, root, NULL, NULL);
}

bool hir_collection_source_execution_current(const PgyCollectionEffectSnapshot *snapshot,
    const HIRRoutine *routine, ASTNode *root, const ASTNode *execution_root,
    bool *occurrences, size_t count, bool *writes, size_t write_count)
{
    if (snapshot == NULL || routine == NULL || routine->source_syntax_id == 0 || root == NULL ||
        (count != 0 && occurrences == NULL) || (write_count != 0 && writes == NULL) ||
        !semantic_collection_effect_snapshot_source_root(snapshot, routine->source_syntax_id, root)) return false;
    HIRCollectionOperations operations = {.routine = routine, .snapshot = snapshot, .source_only = true,
        .track_execution = true, .source_occurrences = occurrences, .source_occurrence_count = count,
        .execution_root = execution_root, .write_seen = writes, .write_count = write_count};
    return hir_owned_expression(&operations, root);
}

/* Retained control-container ASTs are source inventory. Their body blocks and
 * terminators, not recursive replay of that inventory, own actual evaluation. */
static bool hir_collection_block_execution_current(const PgyCollectionEffectSnapshot *snapshot,
    const HIRRoutine *routine, const HIRBasicBlock *block, bool *occurrences,
    const PgyCollectionEffectView *view, bool *writes)
{
    if (!block->is_reachable) return true;
    for (size_t s = 0; s < block->statement_count; s++) {
        ASTNode *root = block->statements[s];
        if (root->type == AST_FOR_LOOP)
            root = ast_for_iterable(root) != NULL ? ast_for_iterable(root) : ast_for_range_start(root);
        else if (root->type != AST_RETURN && hir_stmt_ast_is_cfg_owned_control(root)) continue;
        if (root != NULL && !hir_collection_source_execution_current(snapshot, routine, root, root,
                occurrences, view->independent_string_result_count, writes, view->string_write_count)) return false;
    }
    ASTNode *condition = block->terminator_condition;
    if (condition != NULL && condition->type == AST_FOR_LOOP)
        condition = ast_for_iterable(condition) == NULL ? ast_for_range_end(condition) : NULL;
    else if (condition != NULL && condition->type == AST_MATCH_CASE)
        condition = ast_match_case_guard(condition);
    if (condition != NULL && !hir_collection_source_execution_current(snapshot, routine, condition, condition,
            occurrences, view->independent_string_result_count, writes, view->string_write_count)) return false;
    ASTNode *value = block->terminator_kind == HIR_BLOCK_RETURN ? NULL : block->terminator_value;
    return value == NULL || hir_collection_source_execution_current(snapshot, routine, value, value,
        occurrences, view->independent_string_result_count, writes, view->string_write_count);
}

/* Replay cached source claims once, then join expected calls to the actual
 * CFG. Source membership alone cannot witness an erased or duplicated call. */
bool hir_collection_effect_snapshot_current(const SemanticResult *semantic,
    const HIRProgram *hir, char **error_message)
{
    PgyCollectionEffectView view = {0};
    const char *stage = "input";
    size_t caller_index = SIZE_MAX, routine_index = SIZE_MAX;
    size_t block_index = SIZE_MAX, slot_index = SIZE_MAX;
    uint32_t routine_syntax_id = 0, caller_syntax_id = 0;
    ASTNode *failure_node = NULL;
    const char *failure_reason = NULL;
    const char *routine_name = NULL;
    bool valid = semantic != NULL && hir != NULL;
    if (valid) {
        stage = "HIR execution census";
        valid = hir_cfg_program_execution_current(hir,
            semantic->annotated_ast);
    }
    if (valid) {
        stage = "source identity";
        valid = semantic->annotated_ast != NULL &&
            hir->source_program_syntax_id ==
                ast_node_stable_id(semantic->annotated_ast) &&
            hir->routine_count <= hir->routine_capacity &&
            (hir->routine_count == 0 || hir->routines != NULL);
    }
    if (valid) {
        stage = "semantic effect snapshot";
        valid = semantic_collection_effect_snapshot_current(
            semantic->collection_effect_snapshot,
            semantic->annotated_ast, &view);
    }
    bool *seen = !valid || view.effect_count == 0 ? NULL : calloc(view.effect_count, sizeof(*seen));
    if (valid && view.effect_count != 0 && seen == NULL) {
        stage = "effect seen allocation";
        valid = false;
    }
    bool *occurrences = !valid || view.independent_string_result_count == 0 ? NULL :
        calloc(view.independent_string_result_count, sizeof(*occurrences));
    bool *writes = !valid || view.string_write_count == 0 ? NULL : calloc(view.string_write_count, sizeof(*writes));
    if (valid && ((view.independent_string_result_count != 0 && occurrences == NULL) ||
            (view.string_write_count != 0 && writes == NULL))) {
        stage = "source execution allocation";
        valid = false;
    }
    for (size_t c = 0; valid && c < view.caller_count; c++) {
        caller_index = c;
        const PgyCollectionEffectCaller *caller = &view.callers[c];
        caller_syntax_id = caller->decl_id;
        const HIRRoutine *actual = NULL;
        for (size_t r = 0; valid && r < hir->routine_count; r++) {
            routine_index = r;
            const HIRRoutine *routine = &hir->routines[r];
            if (routine->source_syntax_id != caller->decl_id) continue;
            stage = "effect caller identity";
            if (actual != NULL || routine->ast != caller->decl || routine->body != caller->body ||
                ast_node_stable_id(routine->ast) != caller->decl_id ||
                ast_node_stable_id(routine->body) != caller->body_id) {
                valid = false; break;
            }
            actual = routine;
        }
        routine_syntax_id = actual != NULL ? actual->source_syntax_id : 0;
        routine_name = actual != NULL ? actual->name : NULL;
        stage = "effect caller CFG";
        if (!valid || actual == NULL || !actual->has_cfg || actual->cfg.block_count == 0 ||
            actual->cfg.block_count > actual->cfg.block_capacity ||
            actual->cfg.blocks == NULL) { valid = false; break; }
        HIRCollectionOperations operations = {.routine = actual,
            .snapshot = semantic->collection_effect_snapshot, .effect_seen = seen,
            .caller = c, .effect_count = view.effect_count};
        for (size_t b = 0; valid && b < actual->cfg.block_count; b++) {
            block_index = b;
            const HIRBasicBlock *block = &actual->cfg.blocks[b];
            stage = "effect block storage";
            if (block->statement_count > block->statement_capacity ||
                (block->statement_count != 0 && block->statements == NULL)) {
                valid = false; break;
            }
            for (size_t s = 0; valid && s < block->statement_count; s++) {
                slot_index = s;
                stage = "effect statement replay";
                failure_node = block->statements[s];
                valid = failure_node != NULL &&
                    hir_owned_expression(&operations, failure_node);
                if (!valid && operations.failure_node != NULL) {
                    failure_node = (ASTNode *)operations.failure_node;
                    failure_reason = operations.failure_reason;
                }
            }
            if (valid) {
                slot_index = SIZE_MAX;
                stage = "effect condition replay";
                failure_node = block->terminator_condition;
                valid = hir_owned_expression(&operations, failure_node);
                if (!valid && operations.failure_node != NULL) {
                    failure_node = (ASTNode *)operations.failure_node;
                    failure_reason = operations.failure_reason;
                }
            }
            if (valid) {
                stage = "effect terminator replay";
                failure_node = block->terminator_value;
                valid = hir_owned_expression(&operations, failure_node);
                if (!valid && operations.failure_node != NULL) {
                    failure_node = (ASTNode *)operations.failure_node;
                    failure_reason = operations.failure_reason;
                }
            }
        }
    }
    for (size_t e = 0; valid && e < view.effect_count; e++) {
        slot_index = e;
        stage = "effect completeness";
        valid = seen[e];
    }
    for (size_t r = 0; valid && (view.source_use_count != 0 || view.nonowner_risk_count != 0 ||
            view.string_definition_count != 0 || view.permanent_element_count != 0 ||
            view.independent_string_result_count != 0) &&
            r < hir->routine_count; r++) {
        routine_index = r;
        caller_index = SIZE_MAX;
        block_index = SIZE_MAX;
        slot_index = SIZE_MAX;
        const HIRRoutine *routine = &hir->routines[r];
        routine_syntax_id = routine->source_syntax_id;
        routine_name = routine->name;
        caller_syntax_id = 0;
        if (!routine->has_cfg) continue;
        for (size_t c = 0; valid && c < view.caller_count; c++) {
            if (view.callers[c].decl_id == routine->source_syntax_id &&
                view.callers[c].independent_string_result_count != 0) {
                caller_index = c;
                caller_syntax_id = view.callers[c].decl_id;
                stage = "source routine execution";
                valid = hir_cfg_execution_current(routine) &&
                    hir_cfg_reachability_current(routine);
            }
        }
        if (!valid) break;
        stage = "source routine CFG";
        if (routine->cfg.block_count > routine->cfg.block_capacity ||
            (routine->cfg.block_count != 0 && routine->cfg.blocks == NULL)) { valid = false; break; }
        for (size_t b = 0; valid && b < routine->cfg.block_count; b++) {
            block_index = b;
            const HIRBasicBlock *block = &routine->cfg.blocks[b];
            stage = "source block storage";
            if (block->statement_count > block->statement_capacity ||
                (block->statement_count != 0 && block->statements == NULL)) { valid = false; break; }
            for (size_t s = 0; valid && s < block->statement_count; s++) {
                slot_index = s;
                ASTNode *statement = block->statements[s];
                stage = "source statement identity";
                if (statement == NULL) { valid = false; break; }
                if (statement->type == AST_RETURN) {
                    stage = "source return placement";
                    if (s + 1 != block->statement_count || block->terminator_kind != HIR_BLOCK_RETURN ||
                        block->terminator_value != ast_return_value(statement)) { valid = false; break; }
                } else {
                    stage = "source statement evaluation";
                    failure_node = statement;
                    if (!semantic_collection_effect_snapshot_source_evaluation(
                            semantic->collection_effect_snapshot,
                            routine->source_syntax_id, statement)) {
                        failure_reason = "source evaluation";
                        valid = false; break;
                    }
                }
                stage = "source statement replay";
                valid = hir_collection_source_expression_current_detail(
                    semantic->collection_effect_snapshot, routine, statement,
                    &failure_node, &failure_reason);
            }
            if (valid && block->terminator_condition != NULL) {
                slot_index = SIZE_MAX;
                stage = "source condition replay";
                failure_node = block->terminator_condition;
                valid = semantic_collection_effect_snapshot_source_evaluation(
                    semantic->collection_effect_snapshot, routine->source_syntax_id,
                    block->terminator_condition) &&
                    hir_collection_source_expression_current_detail(
                        semantic->collection_effect_snapshot, routine,
                        block->terminator_condition, &failure_node,
                        &failure_reason);
            }
            if (valid && block->terminator_value != NULL) {
                slot_index = SIZE_MAX;
                const ASTNode *statement = block->statement_count == 0 ? NULL :
                    block->statements[block->statement_count - 1];
                stage = block->terminator_kind == HIR_BLOCK_RETURN
                    ? "source return replay" : "source terminator replay";
                failure_node = block->terminator_value;
                valid = (block->terminator_kind == HIR_BLOCK_RETURN ?
                    semantic_collection_effect_snapshot_source_return(semantic->collection_effect_snapshot,
                        routine->source_syntax_id,
                        statement != NULL && statement->type == AST_RETURN ? statement : NULL,
                        block->terminator_value) :
                    semantic_collection_effect_snapshot_source_evaluation(
                        semantic->collection_effect_snapshot, routine->source_syntax_id,
                        block->terminator_value)) &&
                    hir_collection_source_expression_current_detail(
                        semantic->collection_effect_snapshot, routine,
                        block->terminator_value, &failure_node,
                        &failure_reason);
            }
            if (valid && view.independent_string_result_count != 0) {
                stage = "source block execution replay";
                valid = hir_collection_block_execution_current(semantic->collection_effect_snapshot,
                    routine, block, occurrences, &view, writes);
            }
        }
        if (valid && view.independent_string_result_count != 0) {
            block_index = SIZE_MAX;
            slot_index = SIZE_MAX;
            stage = "source execution completeness";
            valid = semantic_collection_effect_snapshot_source_execution_complete(
                semantic->collection_effect_snapshot, routine->source_syntax_id,
                occurrences, view.independent_string_result_count, writes, view.string_write_count);
        }
    }
    free(seen);
    free(occurrences);
    free(writes);
    if (!valid && error_message != NULL) {
        const ASTNode *callee = failure_node != NULL
                && failure_node->type == AST_CALL
            ? ast_call_callee(failure_node) : NULL;
        const char *call_name = callee != NULL
                && callee->type == AST_IDENTIFIER
            ? ast_identifier_name(callee) : NULL;
        char detail[512];
        (void)snprintf(detail, sizeof(detail),
            "HIR collection effect snapshot failed at %s"
            " (routine=%zu/%u, caller=%zu/%u, block=%zu, slot=%zu,"
            " node=%u kind=%d line=%u column=%u, routine_name=%s,"
            " call=%s, reason=%s, path=%s)",
            stage, routine_index, (unsigned)routine_syntax_id,
            caller_index, (unsigned)caller_syntax_id,
            block_index, slot_index,
            (unsigned)ast_node_stable_id(failure_node),
            failure_node != NULL ? (int)failure_node->type : -1,
            failure_node != NULL ? failure_node->line : 0,
            failure_node != NULL ? failure_node->column : 0,
            routine_name != NULL ? routine_name : "<none>",
            call_name != NULL ? call_name : "<none>",
            failure_reason != NULL ? failure_reason : "<none>",
            failure_node != NULL && failure_node->origin_path != NULL
                ? failure_node->origin_path : "<none>");
        *error_message = pergyra_strdup(detail);
    }
    return valid;
}

bool
hir_collection_owned_local_transitions_validate(const HIRRoutine *routine, char **error_message)
{
    const char *failure_stage = "allocation";
    size_t failure_block = SIZE_MAX;
    size_t failure_slot = SIZE_MAX;
    size_t binding_count = 0;
    for (size_t i = 0; i < routine->collection_ownership_fact_count; i++)
        if (pgy_collection_owned_local_fact_tracked(&routine->collection_ownership_facts[i]))
            binding_count++;
    if (binding_count == 0) return true;
    PgyCollectionOwnershipFact *bindings = calloc(binding_count, sizeof(*bindings));
    if (bindings == NULL) return false;
    size_t binding = 0;
    for (size_t i = 0; i < routine->collection_ownership_fact_count; i++)
        if (pgy_collection_owned_local_fact_tracked(&routine->collection_ownership_facts[i]))
            bindings[binding++] = routine->collection_ownership_facts[i];
    HIRCollectionOperations operations = {.routine = routine};
    PgyCollectionTransitionBlock *blocks = calloc(routine->cfg.block_count, sizeof(*blocks));
    size_t predecessor_count = 0;
    for (size_t i = 0; i < routine->cfg.block_count; i++) {
        if (routine->cfg.blocks[i].predecessor_count > SIZE_MAX - predecessor_count) {
            free(blocks); free(bindings); return false;
        }
        predecessor_count += routine->cfg.blocks[i].predecessor_count;
    }
    size_t *predecessors = predecessor_count == 0 ? NULL : calloc(predecessor_count, sizeof(*predecessors));
    bool valid = blocks != NULL && (predecessor_count == 0 || predecessors != NULL);
    size_t offset = 0;
    for (size_t i = 0; valid && i < routine->cfg.block_count; i++) {
        const HIRBasicBlock *block = &routine->cfg.blocks[i];
        blocks[i] = (PgyCollectionTransitionBlock){
            .reachable = block->is_reachable,
            /* SIZE_MAX retirement rows name normal function return edges.
             * Exit/panic/unreachable blocks own no continuing cleanup edge
             * and must not be mistaken for a caller-visible return. */
            .terminal = block->terminator_kind == HIR_BLOCK_RETURN,
            .predecessor_start = offset,
            .predecessor_count = block->predecessor_count,
            .operation_start = operations.count,
            .operation_count = 0,
        };
        for (size_t p = 0; p < block->predecessor_count; p++)
            predecessors[offset++] = block->predecessors[p];
        for (size_t s = 0; valid && s < block->statement_count; s++) {
            failure_stage = "statement";
            failure_block = i;
            failure_slot = s;
            valid = hir_owned_expression(&operations, block->statements[s]);
        }
        if (valid) {
            failure_stage = "terminator-condition";
            failure_block = i;
            failure_slot = SIZE_MAX;
            valid = hir_owned_expression(
                &operations, block->terminator_condition);
        }
        if (valid) {
            failure_stage = "terminator-value";
            valid = hir_owned_expression(&operations, block->terminator_value);
        }
        blocks[i].operation_count = operations.count - blocks[i].operation_start;
    }
    for (size_t i = 0; valid && i < binding_count; i++) {
        if (bindings[i].origin != PGY_COLLECTION_ORIGIN_OWNED_LITERAL
            || bindings[i].disposition
                != PGY_COLLECTION_DISPOSITION_RETIRED)
            continue;
        failure_stage = "pending-owned-literal-retirement";
        valid = hir_pending_retirement_append(
            &operations, bindings[i].binding_syntax_id, true);
    }
    PgyCollectionTransitionView view = {
        .function_syntax_id = routine->source_syntax_id,
        .bindings = bindings,
        .binding_count = binding_count,
        .blocks = blocks,
        .block_count = routine->cfg.block_count,
        .predecessors = predecessors,
        .predecessor_count = predecessor_count,
        .operations = operations.rows,
        .operation_count = operations.count,
        .entry_block = routine->cfg.entry_block,
        /* HIR names only exact pending bindings. MIR must replace each one
         * with concrete cleanup/defer retirement rows. */
        .pending_retirement_bindings = operations.pending_retirements,
        .pending_retirement_count = operations.pending_retirement_count
    };
    if (valid) valid = pgy_collection_owned_local_transitions_validate(&view, error_message);
    if (!valid && error_message != NULL && *error_message == NULL) {
        char detail[512];
        (void)snprintf(detail, sizeof(detail),
            "HIR owned local collection transition witness is invalid"
            " (routine=%s/%u stage=%s block=%zu slot=%zu node=%u"
            " line=%u column=%u reason=%s binding=%u receipt_binding=%u"
            " receipt_source=%u receipt_kind=%u)",
            routine->name != NULL ? routine->name : "<none>",
            (unsigned)routine->source_syntax_id,
            failure_stage, failure_block, failure_slot,
            (unsigned)ast_node_stable_id(operations.failure_node),
            operations.failure_node != NULL
                ? operations.failure_node->line : 0,
            operations.failure_node != NULL
                ? operations.failure_node->column : 0,
            operations.failure_reason != NULL
                ? operations.failure_reason : "<none>",
            (unsigned)operations.failure_binding,
            (unsigned)operations.failure_receipt_binding,
            (unsigned)operations.failure_receipt_source,
            (unsigned)operations.failure_receipt_kind);
        *error_message = pergyra_strdup(detail);
    }
    free(operations.rows);
    free(operations.pending_retirements);
    free(predecessors);
    free(blocks);
    free(bindings);
    return valid;
}
