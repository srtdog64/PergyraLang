#include "function_param_flow_store_destroy_shared.h"
void function_param_flow_callee_unfinished(const SlotFunctionLookup *lookup,
    ASTNode *call, size_t ordinal, FunctionParamFlowBackingFact *fact)
{
    if (fact->analysis_unsupported) return;
    if (!fact->complete) return;
    FunctionParamFlowSummaryStore *store = lookup->ctx->function_param_flow_summaries;
    size_t claim_ordinal = SIZE_MAX, formal = SIZE_MAX;
    ASTNode *target = NULL;
    if (!function_param_flow_claim_record_ordinal(
            lookup->ctx, fact->claims, call, &claim_ordinal) ||
        !function_param_flow_call_argument_claim_current(
            fact->claims, claim_ordinal, call, ordinal, &target, &formal,
            NULL)) {
        fact->complete = false; return;
    }
    FunctionParamFlowPendingRelation unsupported = {
        .call = call,
        .call_id = ast_node_stable_id(call),
        .callee_id = ast_node_stable_id(target),
        .ordinal = ordinal,
        .claim_ordinal = claim_ordinal};
    if (target != NULL && function_param_flow_unsupported_relation_current(store, &unsupported)) {
        fact->analysis_unsupported = true; fact->unsupported_relation = unsupported;
        fact->complete = false; fact->pending = false;
        free(fact->pending_relations); fact->pending_relations = NULL;
        fact->pending_relation_count = fact->sealed_pending_relation_count = 0;
        return;
    }
    if (!function_param_flow_callee_relation_pending(lookup, call, ordinal)) { fact->complete = false; return; }
    ASTNode *callee = target;
    uint32_t call_id = ast_node_stable_id(call), callee_id = ast_node_stable_id(callee);
    if (call_id == 0 || callee_id == 0 || !semantic_param_publication_checked_argument(lookup->ctx, call, ordinal)) {
        fact->complete = false; return;
    }
    /* A pending edge reopens the whole relation set, including existing edges. */
    fact->pending = true; fact->sealed_pending_relation_count = 0;
    for (size_t e = 0; e < fact->pending_relation_count; e++) {
        FunctionParamFlowPendingRelation *edge = &fact->pending_relations[e];
        if (edge->call == call && edge->call_id == call_id && edge->callee_id == callee_id && edge->ordinal == ordinal) {
            if (edge->claim_ordinal != claim_ordinal) fact->complete = false;
            return;
        }
    }
    if (fact->pending_relation_count == SIZE_MAX / sizeof(*fact->pending_relations)) {
        function_param_flow_fail(lookup->ctx->function_param_flow_summaries, call, "pending relation size overflow"); fact->complete = false; return;
    }
    FunctionParamFlowPendingRelation *rows = realloc(fact->pending_relations,
        (fact->pending_relation_count + 1) * sizeof(*rows));
    if (rows == NULL) {
        function_param_flow_fail(lookup->ctx->function_param_flow_summaries, call, "pending relation allocation failed"); fact->complete = false; return;
    }
    fact->pending_relations = rows;
    rows[fact->pending_relation_count++] = (FunctionParamFlowPendingRelation){
        .call = call,
        .call_id = call_id,
        .callee_id = callee_id,
        .ordinal = ordinal,
        .claim_ordinal = claim_ordinal};
}

static FunctionParamFlowBackingFact *active_entry_frame(
    FunctionParamFlowSummaryStore *store, size_t entry_index,
    FunctionParamFlowProgramPointIndex **index)
{
    FunctionParamFlowSummaryEntry *entry = &store->entries[entry_index];
    if (entry->output_producer != FUNCTION_PARAM_FLOW_OUTPUT_BACKING_FRAME ||
        !function_param_flow_program_point_index_build(
            store, entry->function_decl, index) ||
        (*index)->backing_frames == NULL ||
        entry->param_index >= (*index)->backing_frame_count) return NULL;
    return (*index)->backing_frames[entry->param_index];
}

/* A method call reads its receiver formal's summary only once that summary is
 * finished, so a frame holding such a call is incomplete while the method
 * waits for a recursive group. That frame and every entry pending on it
 * cannot close together with the group. This marks them: the group closes
 * first, and the next pass evaluates the marked entries against its finished
 * summaries. NULL when the marks cannot be allocated. */
static bool *held_active_entries(FunctionParamFlowSummaryStore *store, size_t end)
{
    size_t start = store->active_start, count = end - start;
    bool *held = calloc(count == 0 ? 1 : count, sizeof(*held));
    if (held == NULL) return NULL;
    bool grew = false;
    for (size_t offset = 0; offset < count; offset++) {
        FunctionParamFlowProgramPointIndex *index = NULL;
        const FunctionParamFlowBackingFact *fact =
            active_entry_frame(store, start + offset, &index);
        held[offset] = fact != NULL && fact->epoch != 0 && !fact->complete &&
            !fact->building && !fact->analysis_unsupported;
        grew |= held[offset];
    }
    while (grew) {
        grew = false;
        for (size_t offset = 0; offset < count; offset++) {
            if (held[offset] || !store->entries[start + offset].returned_backing_pending) continue;
            FunctionParamFlowProgramPointIndex *index = NULL;
            const FunctionParamFlowBackingFact *fact =
                active_entry_frame(store, start + offset, &index);
            for (size_t e = 0; fact != NULL && e < fact->pending_relation_count && !held[offset]; e++) {
                const FunctionParamFlowPendingRelation *edge = &fact->pending_relations[e];
                ASTNode *callee = NULL;
                size_t formal = SIZE_MAX;
                if (!function_param_flow_call_argument_claim_current(
                        index->claims, edge->claim_ordinal, edge->call,
                        edge->ordinal, &callee, &formal, NULL)) continue;
                size_t target = function_param_flow_find(store, edge->callee_id, formal);
                held[offset] = target != SIZE_MAX && target >= start &&
                    target < end && held[target - start];
            }
            grew |= held[offset];
        }
    }
    return held;
}

bool function_param_flow_complete_pending_relations(FunctionParamFlowSummaryStore *store)
{
    if (store == NULL || store->failed || !store->solving || store->changed ||
        !store->active_had_recursion) {
        return false;
    }
    size_t end = store->count;
    for (size_t i = store->active_start; i < end; i++) {
        FunctionParamFlowSummaryEntry *entry = &store->entries[i];
        if (entry->state != FUNCTION_PARAM_FLOW_EVALUATED) {
            return false;
        }
        /* Validate the exact pending seeds before changing any frame. Other
         * required formals can be unresolved members of the same routine SCC;
         * selecting and replaying that component below is what completes them.
         * A required row outside the component remains unproved and the final
         * output-current consumer still rejects it. */
        if (!entry->returned_backing_pending) continue;
        if (!function_param_flow_output_current(store, i, true)) {
            return false;
        }
        if (store->count != end)
            return false;
        if (!entry->returned_backing_pending) continue;
        FunctionParamFlowProgramPointIndex *index;
        if (entry->output_producer != FUNCTION_PARAM_FLOW_OUTPUT_BACKING_FRAME ||
            !function_param_flow_program_point_index_build(
                store, entry->function_decl, &index) ||
            index->backing_frames == NULL ||
            entry->param_index >= index->backing_frame_count) {
            return false;
        }
        FunctionParamFlowBackingFact *fact = index->backing_frames[entry->param_index];
        if (fact == NULL || !fact->pending || !fact->complete || fact->building || fact->pending_relation_count == 0 ||
            fact->pending_relations == NULL || entry->output_dependencies == NULL ||
            entry->output_count != fact->destination_count ||
            (fact->effects[0] & ~entry->mask) != 0) {
            return false;
        }
        for (size_t p = 0; p < entry->output_count; p++)
            if (entry->output_dependencies[p] != ((fact->outputs[p / 64] & (UINT64_C(1) << (p % 64))) != 0)) {
                return false;
            }
        for (size_t e = 0; e < fact->pending_relation_count; e++) {
            FunctionParamFlowPendingRelation edge = fact->pending_relations[e];
            ASTNode *callee = NULL;
            size_t formal = SIZE_MAX;
            if (!function_param_flow_call_argument_claim_current(
                    index->claims, edge.claim_ordinal, edge.call,
                    edge.ordinal, &callee, &formal, NULL) ||
                callee == NULL || ast_node_stable_id(callee) != edge.callee_id) {
                return false;
            }
            size_t target = 0;
            while (target < end && (store->entries[target].function_id != edge.callee_id ||
                store->entries[target].param_index != formal)) target++;
            if (target == end) {
                return false;
            }
            if (target < store->active_start) {
                if (store->entries[target].state != FUNCTION_PARAM_FLOW_COMPLETE ||
                    store->entries[target].returned_backing_pending || store->entries[target].returned_backing_unproved ||
                    !function_param_flow_output_current(store, target, false))
                    return false;
            } else if (store->entries[target].state != FUNCTION_PARAM_FLOW_EVALUATED)
                return false;
        }
    }

    size_t active_count = end - store->active_start;
    bool *held = held_active_entries(store, end);
    bool *replay = calloc(active_count == 0 ? 1 : active_count, sizeof(*replay));
    if (held == NULL || replay == NULL) {
        free(held); free(replay);
        function_param_flow_fail(store, store->entries[store->active_start].function_decl,
            "recursive backing replay set allocation failed");
        return false;
    }
    bool closes = false, waits = false, required_waits = false;
    for (size_t i = store->active_start; i < end; i++) {
        size_t offset = i - store->active_start;
        FunctionParamFlowSummaryEntry *entry = &store->entries[i];
        bool required = false;
        if (held[offset])
            required_waits |= !function_param_flow_backing_required(store,
                entry->function_decl, entry->param_index, &required) || required;
        if (!entry->returned_backing_pending) continue;
        replay[offset] = !held[offset];
        closes |= replay[offset];
        waits |= held[offset];
    }
    if (waits && !closes) {
        free(held); free(replay);
        return false;
    }

    /* Validation above observes every pending edge while all entries still
     * have their fixed-point state.  Seal them simultaneously so replay of a
     * self or mutual edge reads one coherent provisional snapshot. */
    for (size_t i = store->active_start; i < end; i++) {
        FunctionParamFlowSummaryEntry *entry = &store->entries[i];
        if (!replay[i - store->active_start]) continue;
        FunctionParamFlowProgramPointIndex *index;
        if (!function_param_flow_program_point_index_build(store, entry->function_decl, &index)) {
            free(held); free(replay);
            return false;
        }
        FunctionParamFlowBackingFact *fact = index->backing_frames[entry->param_index];
        fact->sealed_pending_relation_count = fact->pending_relation_count;
        fact->pending = false;
        fact->result_path_ready =
            (fact->outward_effects[0] & SLOT_PARAM_SUMMARY_RETURN_ESCAPE) == 0 ||
            fact->result_path.present;
        if (!fact->result_path_ready) {
            free(held); free(replay);
            return false;
        }
        entry->returned_backing_pending = false; entry->returned_backing_unproved = false;
        entry->output_dependencies_ready = true;
        entry->result_path = fact->result_path;
        entry->result_path_ready = true;
        entry->output_current_epoch = 0;
    }

    /* A relation can have completed earlier while reading a provisional mask
     * from another member of the same recursion.  Pending edges alone cannot
     * recover that member: by definition its edge was already complete.  Use
     * publication's sealed body-call graph to select the exact routine SCC.
     * Replaying every active relation is too broad because it can disturb a
     * one-way inout dependency that never participates in the cycle. */
    SemanticParamPublicationView publication = {0};
    if (!semantic_param_publication_admitted_view(store->ctx, &publication) ||
        !semantic_param_publication_view_current(store->ctx, &publication)) {
        free(held); free(replay);
        return false;
    }
    for (size_t e = 0; e < publication.body_call_count; e++) {
        const PendingBodyCall *edge = NULL;
        if (!semantic_param_publication_body_call_at_current(
                store->ctx, e, &edge) ||
            edge != &publication.body_calls[e]) {
            free(held); free(replay);
            return false;
        }
    }
    bool *forward = calloc(active_count == 0 ? 1 : active_count,
        sizeof(*forward));
    bool *backward = calloc(active_count == 0 ? 1 : active_count,
        sizeof(*backward));
    if (forward == NULL || backward == NULL) {
        free(forward); free(backward); free(held); free(replay);
        function_param_flow_fail(store,
            store->entries[store->active_start].function_decl,
            "recursive backing component allocation failed");
        return false;
    }
    for (size_t i = 0; i < active_count; i++)
        forward[i] = backward[i] = replay[i];

    bool graph_changed;
    do {
        graph_changed = false;
        for (size_t offset = 0; offset < active_count; offset++) {
            if (!forward[offset]) continue;
            size_t i = store->active_start + offset;
            FunctionParamFlowSummaryEntry *entry = &store->entries[i];
            for (size_t e = 0; e < publication.body_call_count; e++) {
                const PendingBodyCall *edge = &publication.body_calls[e];
                if (edge->caller_id != entry->function_id) continue;
                for (size_t target = store->active_start;
                     target < end; target++) {
                    if (store->entries[target].function_id != edge->callee_id)
                        continue;
                    size_t target_offset = target - store->active_start;
                    if (!forward[target_offset]) {
                        forward[target_offset] = true;
                        graph_changed = true;
                    }
                    break;
                }
            }
        }
    } while (graph_changed);

    do {
        graph_changed = false;
        for (size_t offset = 0; offset < active_count; offset++) {
            if (backward[offset]) continue;
            size_t i = store->active_start + offset;
            FunctionParamFlowSummaryEntry *entry = &store->entries[i];
            bool reaches_seed = false;
            for (size_t e = 0;
                 e < publication.body_call_count && !reaches_seed; e++) {
                const PendingBodyCall *edge = &publication.body_calls[e];
                if (edge->caller_id != entry->function_id) continue;
                for (size_t target = store->active_start;
                     target < end; target++) {
                    if (store->entries[target].function_id == edge->callee_id &&
                        backward[target - store->active_start]) {
                        reaches_seed = true;
                        break;
                    }
                }
            }
            if (reaches_seed) {
                backward[offset] = true;
                graph_changed = true;
            }
        }
    } while (graph_changed);

    size_t growth_bound = 1;
    for (size_t offset = 0; offset < active_count; offset++) {
        replay[offset] = forward[offset] && backward[offset] && !held[offset];
        if (!replay[offset]) continue;
        size_t i = store->active_start + offset;
        FunctionParamFlowSummaryEntry *entry = &store->entries[i];
        if (entry->output_producer !=
            FUNCTION_PARAM_FLOW_OUTPUT_BACKING_FRAME) {
            replay[offset] = false;
            continue;
        }
        FunctionParamFlowProgramPointIndex *index;
        if (!function_param_flow_program_point_index_build(store,
                entry->function_decl, &index) || index->backing_frames == NULL ||
            entry->param_index >= index->backing_frame_count) {
            free(forward); free(backward); free(held); free(replay);
            return false;
        }
        FunctionParamFlowBackingFact *fact =
            index->backing_frames[entry->param_index];
        /* A member can have completed before the edge that exposed the
         * recursion, so zero pending relations is valid here. The sealed
         * body-call SCC is its replay authority. */
        if (fact == NULL || !fact->complete || fact->pending ||
            fact->building ||
            !function_param_flow_backing_effect_facets_current(fact) ||
            (fact->pending_relation_count != 0 &&
             fact->pending_relations == NULL) ||
            fact->sealed_pending_relation_count != fact->pending_relation_count ||
            entry->returned_backing_pending || entry->returned_backing_unproved ||
            !entry->output_dependencies_ready ||
            entry->output_dependencies == NULL ||
            entry->output_count != fact->destination_count) {
            free(forward); free(backward); free(held); free(replay);
            return false;
        }
        size_t entry_bound = sizeof(unsigned) * CHAR_BIT +
            entry->output_count + FUNCTION_PARAM_FLOW_RESULT_PATH_LIMIT +
            FUNCTION_PARAM_FLOW_RESULT_BRANCH_LIMIT + 2;
        if (entry_bound < entry->output_count ||
            growth_bound > SIZE_MAX - entry_bound) {
            free(forward); free(backward); free(held); free(replay);
            function_param_flow_fail(store, entry->function_decl,
                "recursive backing replay growth bound overflow");
            return false;
        }
        growth_bound += entry_bound;
    }
    free(forward); free(backward);

    /* Every replay frame accumulated effects while at least one recursive
     * edge was unresolved. Those provisional effects are not evidence: a
     * RETURN-only cycle can otherwise retain a transient CALL forever. Drop
     * only the outward effect lattice, simultaneously for the sealed set;
     * keep access/release bits and all origin/destination/path evidence. The
     * full body replay below then rebuilds the least outward fixed point. */
    const unsigned escape_mask = SLOT_PARAM_SUMMARY_RETURN_ESCAPE |
        SLOT_PARAM_SUMMARY_CALL_ESCAPE | SLOT_PARAM_SUMMARY_CHANNEL_ESCAPE;
    bool any_change = false;
    for (size_t i = store->active_start; i < end; i++) {
        if (!replay[i - store->active_start]) continue;
        FunctionParamFlowSummaryEntry *entry = &store->entries[i];
        FunctionParamFlowProgramPointIndex *index;
        if (!function_param_flow_program_point_index_build(store,
                entry->function_decl, &index) || index->backing_frames == NULL ||
            entry->param_index >= index->backing_frame_count) {
            free(held); free(replay);
            return false;
        }
        FunctionParamFlowBackingFact *fact =
            index->backing_frames[entry->param_index];
        any_change |= (entry->mask & escape_mask) != 0 ||
            fact->effects[0] != SLOT_PARAM_SUMMARY_NONE ||
            fact->outward_effects[0] != SLOT_PARAM_SUMMARY_NONE;
        entry->mask &= ~escape_mask;
        fact->effects[0] = SLOT_PARAM_SUMMARY_NONE;
        fact->outward_effects[0] = SLOT_PARAM_SUMMARY_NONE;
        entry->output_current_epoch = 0;
    }

    bool settled = true, grew;
    size_t rounds = 0;
    store->settling_recursive_backing = true;
    do {
        grew = false;
        if (rounds++ >= growth_bound) {
            function_param_flow_fail(store, store->entries[store->active_start].function_decl,
                "recursive backing replay exceeded its fact growth bound");
            settled = false;
            break;
        }
        for (size_t i = store->active_start; i < end; i++) {
            if (!replay[i - store->active_start]) continue;
            FunctionParamFlowSummaryEntry *entry = &store->entries[i];
            ASTNode *entry_decl = entry->function_decl;
            size_t entry_param = entry->param_index;
            FunctionParamFlowProgramPointIndex *index;
            if (!function_param_flow_program_point_index_build(store,
                    entry_decl, &index) || index->backing_frames == NULL ||
                entry_param >= index->backing_frame_count) {
                settled = false; break;
            }
            FunctionParamFlowBackingFact *fact = index->backing_frames[entry_param];
            size_t relation_count = fact->pending_relation_count;
            FunctionParamFlowPendingRelation *relations = relation_count == 0
                ? NULL : malloc(relation_count * sizeof(*relations));
            if (relation_count != 0 && relations == NULL) {
                settled = false; break;
            }
            if (relation_count != 0)
                memcpy(relations, fact->pending_relations,
                    relation_count * sizeof(*relations));
            size_t output_count = entry->output_count;
            bool private_stores_closed = fact->private_stores_closed;
            bool *outputs = calloc(output_count == 0 ? 1 : output_count,
                sizeof(*outputs));
            unsigned effects = SLOT_PARAM_SUMMARY_NONE;
            unsigned previous_outward = fact->outward_effects[0];
            bool pending = false;
            FunctionParamFlowResultPath path = {0};
            bool replayed = outputs != NULL &&
                function_param_flow_replay_recursive_backing_effects(store,
                    entry_decl, entry_param, &effects, outputs,
                    output_count, &pending, &path, private_stores_closed);
            bool shape_current = fact->pending_relation_count >= relation_count &&
                fact->sealed_pending_relation_count == fact->pending_relation_count &&
                (relation_count == 0 || (fact->pending_relations != NULL &&
                 memcmp(relations, fact->pending_relations,
                    relation_count * sizeof(*relations)) == 0));
            if (!replayed || pending || !shape_current) {
                free(relations); free(outputs);
                settled = false; break;
            }
            if (fact->pending_relation_count != relation_count)
                any_change = true;
            free(relations);

            /* The replay can grow only the already-owned outward lattice.
             * Reacquire the entry because nested demands may move the array. */
            entry = &store->entries[i];
            unsigned next_mask = (entry->mask & ~escape_mask) |
                (effects & escape_mask);
            if (next_mask != entry->mask) {
                entry->mask = next_mask;
                grew = any_change = true;
            }
            if (fact->outward_effects[0] != previous_outward)
                grew = any_change = true;
            for (size_t p = 0; p < output_count; p++) {
                if (outputs[p] && !entry->output_dependencies[p]) {
                    entry->output_dependencies[p] = true;
                    grew = any_change = true;
                }
            }
            free(outputs);
            if (!entry->result_path_ready ||
                !function_param_flow_result_path_equal(&entry->result_path, &path)) {
                entry->result_path = path;
                grew = any_change = true;
            }
            entry->returned_backing_pending = false;
            entry->returned_backing_unproved = false;
            entry->output_dependencies_ready = true;
            entry->result_path_ready = true;
            entry->output_current_epoch = 0;
        }
    } while (settled && grew);
    store->settling_recursive_backing = false;
    free(held); free(replay);
    if (!settled || store->failed) {
        return false;
    }
    /* Replaying a newly visible relation can demand another formal or grow a
     * published mask/output/path.  Re-enter the ordinary closure instead of
     * sealing a partial graph; the next pass owns those new readers and any
     * pending frames they introduce. An entry held back above is evaluated
     * again for the same reason. */
    if (any_change || store->count != end || (closes && required_waits)) {
        for (size_t i = store->active_start; i < store->count; i++)
            store->entries[i].dirty = true;
        return true;
    }

    for (size_t i = store->active_start; i < end; i++)
        if (!function_param_flow_output_current(store, i, false)) {
            function_param_flow_fail(store, store->entries[i].function_decl, "completed recursive backing proof is stale"); return false;
        }
    return !store->failed && store->count == end;
}

bool function_param_flow_backing_unsupported(FunctionParamFlowSummaryStore *store, ASTNode *decl, size_t ordinal)
{
    FunctionParamFlowProgramPointIndex *index;
    if (!function_param_flow_program_point_index_build(store, decl, &index) ||
        index->backing_frames == NULL ||
        ordinal >= index->backing_frame_count) return false;
    FunctionParamFlowBackingFact *fact = index->backing_frames[ordinal];
    return fact != NULL && fact->analysis_unsupported && !fact->complete && !fact->pending && !fact->building &&
        function_param_flow_backing_rows_current(store, decl);
}
bool function_param_flow_unproved_current(FunctionParamFlowSummaryStore *store, size_t i)
{
    if (i >= store->count) return false;
    const FunctionParamFlowSummaryEntry *entry = &store->entries[i];
    bool required;
    return entry->analysis_unsupported && entry->mask == SLOT_PARAM_SUMMARY_ALL && entry->array_storage_unproved && entry->array_elements_unproved &&
        entry->array_buffer_unkept &&
        entry->returned_backing_unproved && !entry->returned_backing_pending && !entry->output_dependencies_ready &&
        entry->output_producer == FUNCTION_PARAM_FLOW_OUTPUT_BACKING_FRAME && entry->output_dependencies != NULL &&
        entry->output_count == ast_func_param_count(entry->function_decl) &&
        function_param_flow_backing_required(store, entry->function_decl, entry->param_index, &required) &&
        function_param_flow_backing_unsupported(store, entry->function_decl, entry->param_index);
}
/* The closure frame a failed required relation waited on: the first one left
 * incomplete without a pending edge of its own. While the closure runs, a
 * caller reads an unfinished callee relation as pending, since only the
 * fixed point shows whether the two are recursive. With no recursion that
 * pending is never settled, and the failure lands on the demanded root, far
 * from the frame that is actually incomplete. NULL when every frame of the
 * closure is complete or pending, for a stale relation. */
static const FunctionParamFlowSummaryEntry *function_param_flow_incomplete_frame(
    const FunctionParamFlowSummaryStore *store)
{
    for (size_t i = store->active_start; i < store->count; i++) {
        const FunctionParamFlowSummaryEntry *entry = &store->entries[i];
        size_t ordinal = function_param_flow_program_point_index_find(store,
            ast_node_stable_id(entry->function_decl));
        if (ordinal == SIZE_MAX || ordinal >= store->program_point_index_count) continue;
        const FunctionParamFlowProgramPointIndex *index = &store->program_point_indexes[ordinal];
        const FunctionParamFlowBackingFact *frame = index->function_decl == entry->function_decl &&
            index->backing_frames != NULL && entry->param_index < index->backing_frame_count
            ? index->backing_frames[entry->param_index] : NULL;
        if (frame != NULL && !frame->complete && !frame->pending && !frame->building) return entry;
    }
    return NULL;
}
void function_param_flow_complete_return_relations(FunctionParamFlowSummaryStore *store)
{
    for (size_t i = store->active_start;
         !store->failed && i < store->count; i++) {
        bool required;
        bool required_known = function_param_flow_backing_required(store,
            store->entries[i].function_decl,
            store->entries[i].param_index, &required);
        bool output_current = required_known && (!required ||
            function_param_flow_output_current(store, i, false));
        if (required_known && output_current) continue;
        const FunctionParamFlowSummaryEntry *cause = function_param_flow_incomplete_frame(store);
        FuncParam *param = cause == NULL ? NULL : ast_func_param(cause->function_decl, cause->param_index);
        const char *cause_name = cause == NULL ? NULL : ast_declaration_name(cause->function_decl);
        if (cause == NULL || param == NULL || param->name == NULL || cause_name == NULL) {
            function_param_flow_fail(store, store->entries[i].function_decl,
                "required return backing relation is incomplete or stale");
            continue;
        }
        char reason[1024];
        snprintf(reason, sizeof(reason),
            "required return backing relation is incomplete or stale; first incomplete"
            " backing frame: parameter '%s' of '%s' (%s:%u:%u)", param->name, cause_name,
            cause->function_decl->origin_path != NULL ? cause->function_decl->origin_path : "<unknown source>",
            cause->function_decl->line, cause->function_decl->column);
        function_param_flow_fail(store, store->entries[i].function_decl, reason);
    }
}
