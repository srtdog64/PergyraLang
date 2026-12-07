#include "function_param_flow_backing_rows_capture_shared.h"
#include "function_param_flow_rows_check_memo.h"

bool function_param_flow_backing_rows_capture_target(
    FunctionParamFlowSummaryStore *store, ASTNode *decl,
    RowsCaptureTargetKind root_kind, size_t root_formal,
    FunctionParamFlowInputCapture capture, void *user)
{
    if (store == NULL || decl == NULL) return false;
    RowsCaptureQueue queue = {.capacity = 8};
    queue.items = malloc(queue.capacity * sizeof(*queue.items));
    if (queue.items == NULL) {
        function_param_flow_fail(store, decl,
            "backing validation queue allocation failed");
        return false;
    }
    RowsCaptureIndexes seen = {
        .verify = getenv("PGY_VERIFY_FLOW_CURRENCY_MEMO") != NULL,
    };
    bool valid = rows_capture_enqueue(store, decl, &queue,
        (RowsCaptureTarget){.decl = decl, .kind = root_kind,
            .formal = root_formal});
    for (size_t at = 0; at < queue.count && valid; at++) {
        RowsCaptureTarget target = queue.items[at];
        ASTNode *current = target.decl;
        bool all_rows = target.kind == ROWS_CAPTURE_ALL;
        FunctionParamFlowProgramPointIndex *index;
        if (!rows_capture_index(store, &seen, current, &index) ||
            !function_param_flow_index_roots_current(index) ||
            !rows_capture_relation_header_ready(store, index, current,
                seen.verify)) {
            valid = false;
            break;
        }
        /* A closed no-store graph is a premise of the declared-result frame,
         * so it is replayed exactly when that frame is a premise of this
         * check: an exact declared-result edge consumed the frame, and the
         * routine-wide audit reads the frame only once it is established
         * (the same test as the result-frame row below). A frame object
         * whose first query was refused at its no-store graph, or one still
         * building, pending or built incomplete, is no premise of any
         * summary. Whether such an object exists depends only on which
         * demand reached the routine first, so it must not decide currency. */
        const FunctionParamFlowBackingFact *declared = index->declared_result;
        bool declared_established = declared != NULL && declared->epoch != 0 &&
            declared->complete && !declared->building && !declared->pending;
        bool declared_result_stores_current = true;
        bool declared_result_index_current = true;
        if ((target.kind == ROWS_CAPTURE_DECLARED_RESULT && declared != NULL) ||
            (all_rows && declared_established)) {
            declared_result_stores_current =
                function_param_flow_no_store_graph_capture(
                    store, current, capture, user);
            if (declared_result_stores_current)
                declared_result_index_current =
                    function_param_flow_program_point_index_read_sealed(
                        store, current, &index);
        }
        if (!declared_result_stores_current ||
            !declared_result_index_current) {
            valid = false;
            break;
        }
        FunctionParamFlowBackingFact **frames = index->backing_frames;
        size_t frame_count = index->backing_frame_count;
        size_t parameter_count = index->param_count;
        FunctionParamFlowIndexClaims *claims = index->claims;
        FunctionParamFlowBackingFact *result = index->declared_result;
        if (capture != NULL && !capture(store->ctx, current, claims, NULL, user)) { valid = false; break; }
        if (frames == NULL && result == NULL) {
            if (frame_count != 0 || !all_rows) {
                valid = false;
            }
            continue;
        }
        if (frame_count != parameter_count || (parameter_count != 0 && frames == NULL) ||
            parameter_count > SIZE_MAX - 63 ||
            claims == NULL) {
            valid = false;
            break;
        }
        /* A passed check whose shapes are unchanged answers again. With
         * PGY_VERIFY_FLOW_CURRENCY_MEMO it is also checked in full, and a
         * divergence fails the store. */
        size_t ordinal = (size_t)(index - store->program_point_indexes);
        bool memo_reused = all_rows && capture == NULL &&
            function_param_flow_rows_memo_current(store, ordinal);
        if (memo_reused) store->rows_memo_reuses++;
        if (memo_reused && !seen.verify) {
            const FunctionParamFlowRowsMemo *memo = &store->program_point_indexes[ordinal].rows_memo;
            for (size_t c = 0; c < memo->callee_count && valid; c++)
                valid = rows_capture_enqueue(store, current, &queue,
                    (RowsCaptureTarget){.decl = memo->callees[c],
                        .kind = ROWS_CAPTURE_ALL, .formal = SIZE_MAX});
            continue;
        }
        RowsCaptureFormals formals = {0};
        FunctionParamFlowRowsMemo memo_notes = {0};
        bool notes_kept = all_rows && capture == NULL;
        size_t input_begin = 0;
        size_t input_end = frame_count + (result != NULL);
        if (target.kind == ROWS_CAPTURE_FORMAL) {
            if (target.formal >= frame_count || frames == NULL ||
                frames[target.formal] == NULL) {
                valid = false;
                rows_capture_formals_destroy(&formals);
                break;
            }
            input_begin = target.formal;
            input_end = target.formal + 1;
        } else if (target.kind == ROWS_CAPTURE_DECLARED_RESULT) {
            if (result == NULL) {
                valid = false;
                rows_capture_formals_destroy(&formals);
                break;
            }
            input_begin = frame_count;
            input_end = frame_count + 1;
        }
        for (size_t input = input_begin; input < input_end && valid; input++) {
            bool result_frame = input == frame_count;
            FunctionParamFlowBackingFact *fact = result_frame ? result : frames[input];
            /* Only an established declared result (built, complete, neither
             * building nor pending) is a premise of a summary:
             * declared_result_frame_current answers any other with NULL, and
             * its callers use the callee's summaries. One an enclosing check
             * is still building (a demand opened inside that build, as
             * between mutually recursive routines), one pending on such a
             * build, or one not built yet may become established later, so a
             * pass that skips it keeps no memo. One built incomplete and not
             * pending is never rebuilt. */
            if (fact == NULL) continue;
            if (result_frame && (fact->building || fact->pending || fact->epoch == 0)) { notes_kept = false; continue; }
            if (result_frame && !fact->complete) continue;
            if (!result_frame && !store->solving && !fact->analysis_unsupported &&
                (fact->epoch == 0 || !fact->complete || fact->building || fact->pending)) {
                bool required = false;
                if (!semantic_param_publication_return_backing_required(store->ctx, current, input, &required) ||
                    required) { valid = false; break; }
            }
            size_t destination_count = result_frame ? 1 : parameter_count;
            size_t destination_words = (destination_count + 63) / 64;
            uint64_t final_mask = destination_count % 64 == 0 ? UINT64_MAX :
                (UINT64_C(1) << (destination_count % 64)) - 1;
            uint32_t input_id = result_frame ? 0 : ast_func_param_stable_id(ast_func_param(current, input));
            if ((result_frame ? (fact->input_id != 0 || fact->input_ordinal != SIZE_MAX ||
                 fact->epoch == 0 || !fact->complete || fact->building || fact->pending ||
                 fact->analysis_unsupported || !fact->private_stores_closed ||
                 fact->pending_relation_count != 0 || !semantic_param_publication_routine_result_current(
                     store->ctx, current, fact->declared_result_type)) :
                (input_id == 0 || fact->input_ordinal != input || fact->input_id != input_id ||
                 fact->declared_result_type != NULL)) ||
                fact->origin_count != 1 || fact->origin_words != 1 ||
                fact->destination_count != destination_count || fact->destination_words != destination_words ||
                fact->claims != claims ||
                !function_param_flow_backing_effect_facets_current(fact) ||
                fact->outputs == NULL ||
                (fact->node_count != 0 && fact->nodes == NULL) ||
                (fact->binding_count != 0 && fact->bindings == NULL) ||
                (fact->pending_relation_count != 0 && fact->pending_relations == NULL) ||
                (fact->sealed_pending_relation_count != 0 && fact->sealed_pending_relation_count != fact->pending_relation_count) ||
                (!fact->pending && !fact->building && fact->pending_relation_count != fact->sealed_pending_relation_count) ||
                !function_param_flow_result_path_valid(&fact->result_path) ||
                (!result_frame && fact->complete && !fact->pending && !fact->building &&
                 (!fact->result_path_ready ||
                  (((fact->outward_effects[0] & SLOT_PARAM_SUMMARY_RETURN_ESCAPE) != 0) &&
                   !fact->result_path.present))) ||
                (fact->outputs[destination_words - 1] & ~final_mask) != 0) {
                valid = false;
                break;
            }
            if (result_frame && (fact->effects[0] != 0 ||
                fact->outward_effects[0] != 0 || fact->outputs[0] != 0)) {
                valid = false;
                break;
            }
            if (fact->analysis_unsupported) {
                /* A row holds the call, or holds the intent call it is a step of. */
                bool owned = false;
                for (size_t n = 0; n < fact->node_count && !owned; n++)
                    owned = fact->nodes[n].node == fact->unsupported_relation.call &&
                        fact->nodes[n].id == fact->unsupported_relation.call_id;
                for (size_t n = 0; n < fact->node_count && !owned; n++)
                    owned = function_param_flow_intent_step_call(store->ctx, fact->nodes[n].node,
                        fact->unsupported_relation.call);
                if (!owned || fact->complete || fact->pending || fact->building ||
                    !function_param_flow_unsupported_relation_current(store, &fact->unsupported_relation)) { valid = false; break; }
            }
            /* Each relation's call must be one of the frame's node rows. A
             * frame with many of both probes a hash of its rows; the answer
             * is the one the linear scan gives. */
            RowsCaptureNodeRows node_rows = {0};
            bool hashed_rows = fact->pending_relation_count > 4 &&
                fact->node_count > 32;
            if (hashed_rows && !rows_capture_node_rows_build(&node_rows, fact)) {
                function_param_flow_fail(store, current,
                    "backing relation node index allocation failed");
                valid = false;
                break;
            }
            for (size_t e = 0; e < fact->pending_relation_count && valid; e++) {
                FunctionParamFlowPendingRelation *edge = &fact->pending_relations[e];
                ASTNode *callee = NULL;
                size_t formal = SIZE_MAX;
                bool backing_target = false;
                bool owned = hashed_rows && rows_capture_node_rows_has(
                    &node_rows, fact, edge->call, edge->call_id);
                for (size_t n = 0; !hashed_rows && n < fact->node_count && !owned; n++)
                    owned = fact->nodes[n].node == edge->call &&
                        fact->nodes[n].id == edge->call_id;
                for (size_t n = 0; n < fact->node_count && !owned; n++)
                    owned = function_param_flow_intent_step_call(
                        store->ctx, fact->nodes[n].node, edge->call);
                valid = owned && edge->call != NULL && edge->call->type == AST_CALL && edge->call_id != 0 &&
                    edge->call_id == ast_node_stable_id(edge->call) && edge->callee_id != 0 &&
                    rows_capture_call_argument_claim(
                        store, index, edge->claim_ordinal, edge->call, edge->ordinal,
                        &callee, &formal, NULL, seen.verify) &&
                    callee != NULL && edge->callee_id == ast_node_stable_id(callee);
                if (valid) {
                    size_t target = function_param_flow_find(store,
                        edge->callee_id, formal);
                    if (target == SIZE_MAX || target >= store->count) {
                        valid = false;
                        break;
                    }
                    FunctionParamFlowSummaryEntry *entry = &store->entries[target];
                    backing_target = entry->output_producer ==
                        FUNCTION_PARAM_FLOW_OUTPUT_BACKING_FRAME;
                    if (store->solving) {
                        bool active = target >= store->active_start;
                        bool provisional = active &&
                            (entry->state == FUNCTION_PARAM_FLOW_COMPUTING ||
                             entry->state == FUNCTION_PARAM_FLOW_UNSEEN);
                        /* The pending edge is exact, but its target has not
                         * reached this pass's fixed point yet.  Keep the
                         * source frame pending; the settlement pass below
                         * replays this same edge after every target is
                         * EVALUATED.  Treating it as stale here prevents the
                         * fixed point from ever producing its own evidence. */
                        if (provisional) continue;
                        valid = entry->function_decl == callee &&
                            (entry->state == FUNCTION_PARAM_FLOW_EVALUATED ||
                             entry->state == FUNCTION_PARAM_FLOW_COMPLETE) &&
                            !entry->analysis_unsupported;
                        if (valid && !backing_target)
                            valid = (entry->output_producer ==
                                        FUNCTION_PARAM_FLOW_OUTPUT_CLOSED_SELECTOR ||
                                     entry->output_producer ==
                                        FUNCTION_PARAM_FLOW_OUTPUT_CLOSED_SCALAR_RETURN) &&
                                !entry->returned_backing_pending &&
                                !entry->returned_backing_unproved &&
                                entry->output_dependencies_ready;
                    }
                    if (!valid) break;
                    if (store->solving && !backing_target) {
                        /* A closed target contributes no backing rows.  Its
                         * evaluated summary above is the exact dependency;
                         * demanding a nonexistent formal frame would turn a
                         * read-only helper inside a recursive SCC into a
                         * false stale relation. */
                        continue;
                    }
                    if (!store->solving) {
                        bool required;
                        FunctionParamFlowProgramPointIndex *callee_index = NULL;
                        valid = entry->function_decl == callee && entry->state == FUNCTION_PARAM_FLOW_COMPLETE &&
                            !entry->analysis_unsupported && !entry->returned_backing_pending &&
                            !entry->returned_backing_unproved &&
                            function_param_flow_backing_required(store, callee, formal, &required);
                        if (valid && required &&
                            entry->output_producer != FUNCTION_PARAM_FLOW_OUTPUT_BACKING_FRAME)
                            valid = entry->output_producer ==
                                    FUNCTION_PARAM_FLOW_OUTPUT_CLOSED_SELECTOR &&
                                rows_capture_index(store, &seen, callee,
                                    &callee_index) &&
                                function_param_flow_unused_formal_current(
                                    callee_index, formal);
                        if (valid && entry->output_producer == FUNCTION_PARAM_FLOW_OUTPUT_BACKING_FRAME) {
                            if (!entry->output_dependencies_ready || entry->output_dependencies == NULL ||
                                entry->output_count != ast_func_param_count(callee) ||
                                (callee_index == NULL && !rows_capture_index(store,
                                    &seen, callee, &callee_index)) ||
                                callee_index->backing_frames == NULL || formal >= callee_index->backing_frame_count) { valid = false; break; }
                            FunctionParamFlowBackingFact *callee_fact = callee_index->backing_frames[formal];
                            valid = callee_fact != NULL && !callee_fact->analysis_unsupported &&
                                callee_fact->epoch != 0 && callee_fact->complete &&
                                !callee_fact->pending && !callee_fact->building && callee_fact->input_ordinal == formal &&
                                callee_fact->input_id == ast_func_param_stable_id(ast_func_param(callee, formal));
                        }
                    }
                }
                if (valid && !all_rows && backing_target)
                    valid = rows_capture_enqueue(store, current, &queue,
                        (RowsCaptureTarget){.decl = callee,
                            .kind = ROWS_CAPTURE_FORMAL,
                            .formal = formal});
            }
            free(node_rows.slots);
            if (!rows_capture_formals_build(store, current, parameter_count,
                    &formals)) {
                valid = false;
                break;
            }
            if (formals.count != 0)
                memset(formals.seen, 0, formals.count * sizeof(*formals.seen));
            for (size_t b = 0; b < fact->binding_count && valid; b++) {
                FunctionParamFlowBackingBinding *binding = &fact->bindings[b];
                if (binding->binding == 0 || binding->origins == NULL || binding->destinations == NULL ||
                    binding->origin_read_epoch > fact->epoch || binding->destination_read_epoch > fact->epoch ||
                    (binding->origins[0] & ~UINT64_C(1)) != 0 ||
                    (binding->origin_path != NULL &&
                     !function_param_flow_result_path_valid(
                         binding->origin_path)) ||
                    (((binding->origins[0] & UINT64_C(1)) != 0) !=
                     (binding->origin_path != NULL && binding->origin_path->present)) ||
                    (binding->destinations[destination_words - 1] & ~final_mask) != 0) {
                    valid = false;
                    break;
                }
                size_t formal = rows_capture_formal_find(&formals,
                    binding->binding);
                if (formal != SIZE_MAX) {
                    ParamMode mode = formals.modes[formal];
                    if (binding->local || formals.seen[formal] ||
                        (result_frame ?
                            (binding->origins[0] != 0 ||
                             binding->destinations[0] != 0) :
                            ((formal == input &&
                              binding->origins[0] != UINT64_C(1)) ||
                             /* Only a parameter this call owns can be rebound
                              * to hold the input. */
                             (formal != input &&
                              mode != PARAM_MODE_DEFAULT &&
                              mode != PARAM_MODE_OWN &&
                              binding->origins[0] != 0) ||
                             ((mode == PARAM_MODE_REF ||
                               mode == PARAM_MODE_MUT_REF) &&
                              (binding->destinations[formal / 64] &
                               (UINT64_C(1) << (formal % 64))) == 0)))) {
                        valid = false;
                        break;
                    }
                    formals.seen[formal] = 1;
                    continue;
                }
                if (!binding->local) {
                    valid = false;
                    break;
                }
                if (!rows_capture_declarations_build(store, current, claims) ||
                    !rows_capture_declaration_current(store, current, claims,
                        binding->binding, seen.verify))
                    valid = false;
            }
            for (size_t p = 0; p < formals.count && valid; p++)
                if (!formals.seen[p]) valid = false;
            for (size_t n = 0; n < fact->node_count && valid; n++) {
                FunctionParamFlowBackingNode *row = &fact->nodes[n];
                const FunctionParamFlowIndexClaim *claim =
                    row->claim_ordinal < claims->count
                    ? &claims->rows[row->claim_ordinal] : NULL;
                if (row->node == NULL || row->origins == NULL ||
                    (row->origins[0] & ~UINT64_C(1)) != 0 ||
                    row->id == 0 || row->shape != row->node->type || claim == NULL ||
                    claim->node != row->node || claim->id != row->id ||
                    claim->shape != row->shape || !claim->semantic_promoted) {
                    valid = false;
                    break;
                }
                if (row->node->type == AST_IDENTIFIER) {
                    if (!claim->value_ready ||
                        (!claim->value_meta && claim->binding == 0)) {
                        valid = false;
                    }
                }
                if ((row->result_callee_id == 0) != (row->result_type == NULL)) { valid = false; break; }
                if (row->result_callee_id != 0 && row->node->type != AST_CALL) { valid = false; break; }
                if (row->receiver == NULL ? (row->receiver_id != 0 || row->receiver_type != NULL || row->receiver_callee_id != 0 || row->receiver_formal_id != 0 || row->receiver_summarized) : row->node->type != AST_CALL) { valid = false; break; }
                if (row->result_callee_id == 0 ?
                    (row->result_argument_count != 0 || row->result_argument_kinds != NULL) :
                    (row->result_argument_count != claim->call_argument_count ||
                     (row->result_argument_count != 0 && row->result_argument_kinds == NULL))) { valid = false; break; }
                if (row->node->type != AST_CALL) continue;
                if (claim->call_argument_count != 0 && claim->call_arguments == NULL) {
                    valid = false; break;
                }
                if (capture != NULL && !capture(store->ctx, current, NULL, row->node, user)) { valid = false; break; }
                ASTNode *edge_call = row->node;
                uint32_t edge_callee_id = row->result_callee_id;
                const Type *edge_type = row->result_type;
                unsigned char *edge_modes = row->result_argument_kinds;
                size_t edge_arity = claim->call_argument_count;
                bool result_edge = row->result_callee_id != 0;
                bool receiver_edge = row->receiver != NULL;
                /* An intent call depends on the actions its steps call. */
                size_t call_edges = edge_arity + result_edge + receiver_edge;
                /* For an exact frame, ordinary argument edges without a
                 * result relation are already owned by pending_relations
                 * above. They produce no target and no result-kind check
                 * here; only a routine-wide audit needs to enumerate them. */
                size_t edge_begin = !all_rows && !result_edge
                    ? edge_arity : 0;
                size_t intent_edges = claim->call_intent_action_count;
                if (intent_edges != 0 &&
                    (claim->call_intent_action_callees == NULL ||
                     claim->call_intent_action_callee_ids == NULL)) {
                    valid = false; break;
                }
                for (size_t p = edge_begin;
                     p < call_edges + intent_edges && valid; p++) {
                    ASTNode *callee = NULL;
                    bool backing_formal_edge = false;
                    RowsCaptureTarget edge_target = {.decl = NULL,
                        .kind = ROWS_CAPTURE_ALL, .formal = SIZE_MAX};
                    if (p >= call_edges) {
                        size_t action = p - call_edges;
                        callee = claim->call_intent_action_callees[action];
                        valid = callee != NULL &&
                            claim->call_intent_action_callee_ids[action] != 0 &&
                            claim->call_intent_action_callee_ids[action] ==
                                ast_node_stable_id(callee);
                        if (valid)
                            edge_target = (RowsCaptureTarget){.decl = callee,
                                .kind = ROWS_CAPTURE_ALL,
                                .formal = SIZE_MAX};
                    } else if (receiver_edge && p == edge_arity + result_edge) {
                        /* A summarized receiver is revalidated through its
                         * callee's rows, as an argument edge is. */
                        callee = row->receiver_summarized
                            ? claim->call_direct_callee
                            : function_param_flow_receiver_readonly_current(store, edge_call, false);
                        valid = callee != NULL && ast_func_param_count(callee) != 0 &&
                            ast_node_stable_id(callee) == row->receiver_callee_id &&
                            claim->call_receiver_ready && claim->call_receiver == row->receiver &&
                            claim->call_receiver_id == row->receiver_id &&
                            claim->call_receiver_type == row->receiver_type &&
                            ast_func_param_stable_id(ast_func_param(callee, 0)) == row->receiver_formal_id;
                        if (valid && !row->receiver_summarized)
                            notes_kept = notes_kept && function_param_flow_rows_memo_note(
                                &memo_notes.receiver_calls, &memo_notes.receiver_count, edge_call);
                        if (valid && row->receiver_summarized) {
                            /* The edge was recorded from the callee's complete
                             * summary for its receiver formal. A summary with
                             * no backing frame (a closed selector or scalar
                             * return) is itself the dependency; demanding a
                             * formal frame it never had would refuse every
                             * exact check of a routine that calls a read-only
                             * method on a value it returns. */
                            FunctionParamFlowProgramPointIndex *callee_index;
                            bool formal_frame = all_rows ||
                                !rows_capture_index(store, &seen, callee,
                                    &callee_index) ||
                                (callee_index->backing_frames != NULL &&
                                 callee_index->backing_frame_count != 0 &&
                                 callee_index->backing_frames[0] != NULL);
                            if (formal_frame)
                                edge_target = (RowsCaptureTarget){.decl = callee,
                                    .kind = ROWS_CAPTURE_FORMAL, .formal = 0};
                            else
                                valid = rows_capture_closed_receiver_summary_ready(
                                    store, callee);
                        }
                    } else if (result_edge && p == edge_arity) {
                        const Type *type = claim->call_declared_result_type;
                        callee = claim->call_declared_result;
                        FunctionParamFlowProgramPointIndex *callee_index;
                        bool result_edge_current = callee != NULL &&
                            ast_node_stable_id(callee) == edge_callee_id &&
                            type == edge_type &&
                            edge_arity + receiver_edge ==
                                ast_func_param_count(callee) &&
                            rows_capture_index(store, &seen, callee,
                                &callee_index) &&
                            callee_index->declared_result != NULL &&
                            callee_index->declared_result->declared_result_type
                                == type;
                        if (!result_edge_current) {
                            valid = false;
                            break;
                        }
                        edge_target = (RowsCaptureTarget){.decl = callee,
                            .kind = ROWS_CAPTURE_DECLARED_RESULT,
                            .formal = SIZE_MAX};
                    } else {
                        size_t formal = SIZE_MAX;
                        bool physical = false;
                        valid = rows_capture_call_argument_claim(
                            store, index, row->claim_ordinal, edge_call, p,
                            &callee, &formal, &physical, seen.verify);
                        if (valid && result_edge) {
                            unsigned char kind = FUNCTION_PARAM_FLOW_RESULT_ARGUMENT_UNPROVED;
                            if (physical)
                                kind = FUNCTION_PARAM_FLOW_RESULT_ARGUMENT_PHYSICAL;
                            else if (callee != NULL && ast_node_stable_id(callee) == edge_callee_id) {
                                size_t s = function_param_flow_find(store,
                                    edge_callee_id, formal);
                                if (s != SIZE_MAX && s < store->count) {
                                    const FunctionParamFlowSummaryEntry *entry = &store->entries[s];
                                    bool entry_ready = entry->function_decl == callee &&
                                        !entry->analysis_unsupported &&
                                        !entry->returned_backing_unproved &&
                                        !entry->returned_backing_pending &&
                                        entry->output_dependencies_ready &&
                                        entry->output_dependencies != NULL &&
                                        entry->output_count == ast_func_param_count(callee) &&
                                        (entry->state == FUNCTION_PARAM_FLOW_COMPLETE ||
                                         (store->solving &&
                                          (entry->state == FUNCTION_PARAM_FLOW_EVALUATED ||
                                           (entry->state == FUNCTION_PARAM_FLOW_UNSEEN &&
                                            s >= store->active_start))));
                                    if (entry_ready &&
                                        entry->output_producer ==
                                            FUNCTION_PARAM_FLOW_OUTPUT_CLOSED_SELECTOR) {
                                        FunctionParamFlowProgramPointIndex *callee_index;
                                        bool outputs_clear = true;
                                        for (size_t q = 0; q < entry->output_count; q++)
                                            if (entry->output_dependencies[q])
                                                outputs_clear = false;
                                        if (outputs_clear &&
                                            rows_capture_index(store, &seen, callee,
                                                &callee_index) &&
                                            function_param_flow_unused_formal_current(
                                                callee_index, formal))
                                            kind = FUNCTION_PARAM_FLOW_RESULT_ARGUMENT_INDEPENDENT;
                                    }
                                    /* A reused frame is checked before this pass demands
                                     * every callee it names, so an entry of the closure the
                                     * pass has not reached yet answers by its last
                                     * evaluation. A change there marks the closure changed,
                                     * and the seal runs only after a pass with none. */
                                    if (kind == FUNCTION_PARAM_FLOW_RESULT_ARGUMENT_UNPROVED &&
                                        entry_ready &&
                                        entry->output_producer == FUNCTION_PARAM_FLOW_OUTPUT_BACKING_FRAME &&
                                        entry->output_dependencies_ready) {
                                        FunctionParamFlowProgramPointIndex *callee_index;
                                        bool source_ready = rows_capture_index(store,
                                                &seen, callee, &callee_index) &&
                                            callee_index->backing_frames != NULL &&
                                            formal < callee_index->backing_frame_count;
                                        FunctionParamFlowBackingFact *source =
                                            source_ready
                                            ? callee_index->backing_frames[formal]
                                            : NULL;
                                        source_ready = source_ready && source != NULL &&
                                            source->epoch != 0 && source->complete &&
                                            !source->building && !source->pending &&
                                            !source->analysis_unsupported &&
                                            source->claims == callee_index->claims &&
                                            source->input_ordinal == formal &&
                                            source->input_id == ast_func_param_stable_id(
                                                ast_func_param(callee, formal)) &&
                                            entry->output_count <= SIZE_MAX - 63 &&
                                            source->destination_count == entry->output_count &&
                                            source->destination_words ==
                                                (entry->output_count + 63) / 64 &&
                                            function_param_flow_backing_effect_projection_current(
                                                source, entry->mask) &&
                                            source->outputs != NULL;
                                        bool output_current = source_ready;
                                        for (size_t q = 0;
                                             q < entry->output_count && output_current;
                                             q++)
                                            if ((source->outputs[q / 64] &
                                                    (UINT64_C(1) << (q % 64))) != 0 &&
                                                !entry->output_dependencies[q])
                                                output_current = false;
                                        bool stores_current = output_current &&
                                            (!source->private_stores_closed ||
                                             function_param_flow_no_store_graph_capture(
                                                 store, callee, capture, user));
                                        if (stores_current) {
                                            if (source->private_stores_closed)
                                                notes_kept = notes_kept &&
                                                    function_param_flow_rows_memo_note(
                                                        &memo_notes.no_store_routines,
                                                        &memo_notes.no_store_count,
                                                        callee);
                                            kind = (source->outward_effects[0] &
                                                    SLOT_PARAM_SUMMARY_RETURN_ESCAPE) != 0
                                                ? FUNCTION_PARAM_FLOW_RESULT_ARGUMENT_DEPENDENT
                                                : FUNCTION_PARAM_FLOW_RESULT_ARGUMENT_INDEPENDENT;
                                            backing_formal_edge = true;
                                        }
                                    }
                                }
                            }
                            valid = kind !=
                                    FUNCTION_PARAM_FLOW_RESULT_ARGUMENT_UNPROVED &&
                                kind == edge_modes[p];
                        }
                        if (valid && backing_formal_edge)
                            edge_target = (RowsCaptureTarget){.decl = callee,
                                .kind = ROWS_CAPTURE_FORMAL,
                                .formal = formal};
                    }
                    if (!valid || callee == NULL) continue;
                    notes_kept = notes_kept && function_param_flow_rows_memo_note(
                        &memo_notes.callees, &memo_notes.callee_count, callee);
                    if (all_rows)
                        edge_target = (RowsCaptureTarget){.decl = callee,
                            .kind = ROWS_CAPTURE_ALL, .formal = SIZE_MAX};
                    if (edge_target.decl != NULL)
                        valid = rows_capture_enqueue(store, current, &queue,
                            edge_target);
                }
            }
        }
        if (memo_reused && (!valid ||
                (notes_kept && !function_param_flow_rows_memo_matches(store, ordinal, &memo_notes))))
            function_param_flow_fail(store, current, "rows check memo diverged from its full check");
        rows_capture_formals_destroy(&formals);
        if (all_rows && capture == NULL)
            function_param_flow_rows_memo_record(store, ordinal, &memo_notes,
                valid && notes_kept);
        else {
            free(memo_notes.callees);
            free(memo_notes.no_store_routines);
            free(memo_notes.receiver_calls);
        }
    }
    free(queue.items);
    free(queue.slots);
    free(seen.decls);
    free(seen.positions);
    free(seen.slots);
    return valid;
}
