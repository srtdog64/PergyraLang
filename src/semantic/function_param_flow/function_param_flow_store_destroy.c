#include "function_param_flow_store_destroy_shared.h"

bool function_param_flow_unsupported_relation_current(FunctionParamFlowSummaryStore *store,
    const FunctionParamFlowPendingRelation *edge)
{
    if (edge->call == NULL || edge->call->type != AST_CALL || edge->call_id == 0 ||
        edge->call_id != ast_node_stable_id(edge->call) ||
        !semantic_param_publication_checked_call(store->ctx, edge->call) ||
        !semantic_param_publication_value(store->ctx, edge->call).ok) return false;
    for (size_t p = 0; p < ast_call_arg_count(edge->call); p++)
        if (!semantic_param_publication_checked_argument(store->ctx, edge->call, p) ||
            !semantic_param_publication_value(store->ctx, ast_call_argument(edge->call, p)).ok) return false;
    if (edge->callee_id == 0)
        return edge->ordinal == SIZE_MAX && semantic_param_publication_call_analysis_unmodelled(store->ctx, edge->call);
    ASTNode *callee, *receiver = NULL;
    size_t formal = 0;
    if (edge->ordinal == FUNCTION_PARAM_FLOW_RECEIVER_ORDINAL) {
        callee = semantic_param_publication_direct_callee(store->ctx, edge->call);
        if (callee == NULL || !semantic_param_publication_instance_receiver(store->ctx, edge->call, &receiver) ||
            receiver == NULL) return false;
    } else {
        callee = semantic_param_publication_callee(store->ctx, edge->call, edge->ordinal);
        if (callee == NULL ||
            !semantic_param_publication_formal_for_actual(store->ctx, edge->call, edge->ordinal, &formal)) return false;
    }
    if (edge->callee_id != ast_node_stable_id(callee)) return false;
    for (size_t i = 0; i < store->count; i++) {
        FunctionParamFlowSummaryEntry *entry = &store->entries[i];
        if (entry->function_decl != callee || entry->param_index != formal) continue;
        if (!entry->analysis_unsupported || entry->mask != SLOT_PARAM_SUMMARY_ALL ||
            !entry->returned_backing_unproved || entry->returned_backing_pending || entry->output_dependencies_ready) return false;
        FunctionParamFlowProgramPointIndex *index;
        if (!function_param_flow_program_point_index_build(store, callee, &index) || index->backing_frames == NULL ||
            formal >= index->backing_frame_count) return false;
        FunctionParamFlowBackingFact *fact = index->backing_frames[formal];
        return fact != NULL && fact->analysis_unsupported && !fact->complete && !fact->pending;
    }
    return false;
}
bool function_param_flow_backing_unsupported_call(FunctionParamFlowSummaryStore *store,
    FunctionParamFlowBackingFact *fact, ASTNode *call)
{
    if (!fact->complete && !fact->analysis_unsupported) return false;
    if (!semantic_param_publication_call_analysis_unmodelled(store->ctx, call)) return false;
    if (!fact->analysis_unsupported) fact->unsupported_relation =
        (FunctionParamFlowPendingRelation){
            .call = call, .call_id = ast_node_stable_id(call),
            .callee_id = 0, .ordinal = SIZE_MAX,
            .claim_ordinal = SIZE_MAX};
    fact->analysis_unsupported = true; fact->complete = false; fact->pending = false;
    free(fact->pending_relations); fact->pending_relations = NULL;
    fact->pending_relation_count = fact->sealed_pending_relation_count = 0;
    return true;
}
ASTNode *function_param_flow_receiver_readonly_current(FunctionParamFlowSummaryStore *store,
    ASTNode *call, bool demand)
{
    if (store == NULL || store->failed) return NULL;
    ASTNode *receiver = NULL;
    ASTNode *decl = semantic_param_publication_direct_callee(store->ctx, call);
    if (decl == NULL || !semantic_param_publication_instance_receiver(store->ctx, call, &receiver)
        || receiver == NULL || !semantic_param_publication_value(store->ctx, receiver).ok) return NULL;
    if (demand && !store->validating_current) (void)function_param_flow_summary_demand(
        &(SlotFunctionLookup){store->ctx, store->program_root}, decl, 0);
    size_t at = function_param_flow_find(store, ast_node_stable_id(decl), 0);
    if (store->failed || at == SIZE_MAX) return NULL;
    const FunctionParamFlowSummaryEntry *entry = &store->entries[at];
    /* A reused frame is checked before this pass demands every callee it
     * names, so an entry of the closure the pass has not reached yet answers
     * by its last evaluation, as an argument edge's does. A change there
     * marks this frame's routine, and the seal runs only after a pass with
     * none. */
    bool last_evaluation = !demand && entry->state == FUNCTION_PARAM_FLOW_UNSEEN
        && at >= store->active_start;
    if (entry->function_decl != decl || entry->analysis_unsupported
        || (entry->state != FUNCTION_PARAM_FLOW_COMPLETE
            && !(store->solving && (last_evaluation
                || entry->state == FUNCTION_PARAM_FLOW_EVALUATED)))
        || (entry->mask & ~SLOT_PARAM_SUMMARY_READ) != 0
        || entry->returned_backing_unproved || entry->returned_backing_pending
        || !entry->output_dependencies_ready || entry->output_dependencies == NULL
        || entry->output_count != ast_func_param_count(decl)) return NULL;
    for (size_t p = 0; p < entry->output_count; p++)
        if (entry->output_dependencies[p]) return NULL;
    FunctionParamFlowOutputProducer producer = entry->output_producer;
    FunctionParamFlowProgramPointIndex *index;
    if (!function_param_flow_program_point_index_build(store, decl, &index))
        return NULL;
    if (producer == FUNCTION_PARAM_FLOW_OUTPUT_BACKING_FRAME) {
        FunctionParamFlowBackingFact *frame = index->backing_frames != NULL
            && index->backing_frame_count > 0 ? index->backing_frames[0] : NULL;
        if (frame == NULL || frame->epoch == 0 || !frame->complete || frame->building
            || frame->pending || frame->analysis_unsupported || frame->claims != index->claims
            || frame->input_ordinal != 0 || frame->input_id == 0
            || frame->input_id != ast_func_param_stable_id(ast_func_param(decl, 0))
            || !function_param_flow_backing_effect_facets_current(frame)
            || frame->outputs == NULL
            || frame->origin_count != 1 || frame->origin_words != 1
            || frame->destination_count != ast_func_param_count(decl)
            || frame->destination_words != (frame->destination_count + 63) / 64
            || (frame->effects[0] & ~SLOT_PARAM_SUMMARY_READ) != 0) return NULL;
        for (size_t w = 0; w < frame->destination_words; w++) if (frame->outputs[w] != 0) return NULL;
        if (frame->private_stores_closed && !function_param_flow_no_store_graph(store, decl)) return NULL;
    } else if (producer != FUNCTION_PARAM_FLOW_OUTPUT_CLOSED_SCALAR_RETURN
        || !semantic_param_publication_routine_return_dependency_is_scalar(store->ctx, decl)
        || index->mutable_output_required || index->private_local_stores
        || index->contextual_output_required
        || !semantic_param_publication_routine_no_output_header_ready(store->ctx, decl)
        || !function_param_flow_no_store_graph(store, decl)) return NULL;
    return decl;
}


bool function_param_flow_no_store_member_admitted(
    const FunctionParamFlowSummaryStore *store, size_t ordinal)
{
    if (ordinal >= store->program_point_index_count) return false;
    const FunctionParamFlowProgramPointIndex *index = &store->program_point_indexes[ordinal];
    size_t position = index->admitted_no_store_position;
    return store->solving && store->demand_epoch != 0 &&
        index->admitted_no_store_epoch == store->demand_epoch &&
        position != 0 && position <= store->admitted_no_store_count &&
        store->admitted_no_store_indexes[position - 1] == ordinal;
}
/* The union is one admitted set in this demand, not copied per root. Replaying
 * it checks every premise, including edges into the set. An epoch alone is
 * never permission; current typed facts and exact membership must still join.
 * The set only grows within a demand and its typed inputs are sealed, so a
 * query without a capture replays only the members added since the last
 * complete replay in this demand. A capture needs every member, and
 * PGY_VERIFY_FLOW_CURRENCY_MEMO replays all of them. */
bool function_param_flow_no_store_admitted_current(FunctionParamFlowSummaryStore *store,
    FunctionParamFlowInputCapture capture, void *user)
{
    size_t first = capture == NULL && store->demand_epoch != 0 &&
        store->admitted_no_store_replayed_epoch == store->demand_epoch &&
        store->admitted_no_store_replayed_count <= store->admitted_no_store_count &&
        getenv("PGY_VERIFY_FLOW_CURRENCY_MEMO") == NULL
        ? store->admitted_no_store_replayed_count : 0;
    for (size_t m = first; m < store->admitted_no_store_count; m++) {
        size_t ordinal = store->admitted_no_store_indexes[m];
        if (!function_param_flow_no_store_member_admitted(store, ordinal)) return false;
        FunctionParamFlowProgramPointIndex *index = &store->program_point_indexes[ordinal];
        ASTNode *decl = index->function_decl;
        if (index->function_id != ast_node_stable_id(decl) ||
            index->failed_no_store_epoch == store->demand_epoch ||
            !semantic_param_publication_routine_no_output_header_ready(store->ctx, decl) ||
            (!function_param_flow_program_point_index_read_sealed(
                store, decl, &index) &&
             !function_param_flow_program_point_index_build(store, decl, &index)) ||
            !index->dependency_roots_ready || index->mutable_output_required ||
            index->contextual_output_required) return false;
        if (capture != NULL && !capture(store->ctx, decl, index->claims, NULL, user)) return false;
        for (size_t e = 0; e < index->no_store_call_count; e++) {
            ASTNode *call = index->no_store_calls[e];
            ASTNode *callee = semantic_param_publication_direct_callee(store->ctx, call);
            if (callee == NULL) return false;
            for (size_t p = 0; p < ast_call_arg_count(call); p++)
                if (!semantic_param_publication_checked_argument(store->ctx, call, p) ||
                    !semantic_param_publication_value(store->ctx, ast_call_argument(call, p)).ok) return false;
            size_t target = function_param_flow_program_point_index_find(store, ast_node_stable_id(callee));
            if (!function_param_flow_no_store_member_admitted(store, target) ||
                store->program_point_indexes[target].function_decl != callee) return false;
            if (capture != NULL && !capture(store->ctx, decl, NULL, call, user)) return false;
        }
    }
    if (capture == NULL) {
        store->admitted_no_store_replayed_epoch = store->demand_epoch;
        store->admitted_no_store_replayed_count = store->admitted_no_store_count;
    }
    return true;
}
bool function_param_flow_callee_relation_ready(const SlotFunctionLookup *lookup, ASTNode *call, size_t ordinal)
{
    if (lookup == NULL || lookup->ctx == NULL) return false;
    ASTNode *decl = semantic_param_publication_callee(lookup->ctx, call, ordinal);
    size_t formal = 0;
    FunctionParamFlowSummaryStore *store = lookup->ctx->function_param_flow_summaries;
    if (decl == NULL || store == NULL || store->failed ||
        !semantic_param_publication_formal_for_actual(lookup->ctx, call, ordinal, &formal)) return false;
    uint32_t function_id = ast_node_stable_id(decl);
    size_t i = function_id == 0 ? SIZE_MAX :
        function_param_flow_find(store, function_id, formal);
    if (i == SIZE_MAX || i >= store->count) return false;
    FunctionParamFlowSummaryEntry *row = &store->entries[i];
    bool ready =
        (row->state == FUNCTION_PARAM_FLOW_EVALUATED ||
         row->state == FUNCTION_PARAM_FLOW_COMPLETE) &&
        !row->returned_backing_unproved && !row->returned_backing_pending &&
        (store->solving || function_param_flow_output_current(store, i, false));
    if (!ready || row->output_producer !=
            FUNCTION_PARAM_FLOW_OUTPUT_BACKING_FRAME)
        return ready;
    unsigned outward_effects = SLOT_PARAM_SUMMARY_NONE;
    return function_param_flow_entry_outward_effects_current(store, i,
        &outward_effects);
}

bool function_param_flow_entry_outward_effects_current(
    FunctionParamFlowSummaryStore *store, size_t entry_index,
    unsigned *effects)
{
    if (effects != NULL) *effects = SLOT_PARAM_SUMMARY_NONE;
    if (store == NULL || store->failed || effects == NULL ||
        entry_index >= store->count) return false;
    FunctionParamFlowSummaryEntry *entry = &store->entries[entry_index];
    ASTNode *decl = entry->function_decl;
    size_t formal = entry->param_index;
    if (decl == NULL || decl->type != AST_FUNC_DECL ||
        formal >= ast_func_param_count(decl) ||
        (entry->state != FUNCTION_PARAM_FLOW_EVALUATED &&
         entry->state != FUNCTION_PARAM_FLOW_COMPLETE) ||
        entry->analysis_unsupported || entry->returned_backing_unproved ||
        entry->returned_backing_pending || !entry->output_dependencies_ready ||
        (!store->solving &&
         !function_param_flow_output_current(store, entry_index, false)))
        return false;

    const unsigned outward = SLOT_PARAM_SUMMARY_RETURN_ESCAPE |
        SLOT_PARAM_SUMMARY_CALL_ESCAPE | SLOT_PARAM_SUMMARY_CHANNEL_ESCAPE;
    if (entry->output_producer != FUNCTION_PARAM_FLOW_OUTPUT_BACKING_FRAME) {
        if (entry->output_producer != FUNCTION_PARAM_FLOW_OUTPUT_CLOSED_SELECTOR &&
            entry->output_producer !=
                FUNCTION_PARAM_FLOW_OUTPUT_CLOSED_SCALAR_RETURN)
            return false;
        if (entry->output_producer ==
                FUNCTION_PARAM_FLOW_OUTPUT_CLOSED_SELECTOR) {
            FunctionParamFlowProgramPointIndex *index = NULL;
            if ((function_param_flow_program_point_index_read_sealed(
                    store, decl, &index) ||
                 function_param_flow_program_point_index_build(store, decl,
                    &index)) &&
                function_param_flow_unused_formal_current(index, formal)) {
                *effects = SLOT_PARAM_SUMMARY_NONE;
                return true;
            }
        }
        *effects = entry->mask & outward;
        return true;
    }

    FunctionParamFlowProgramPointIndex *index = NULL;
    if ((!function_param_flow_program_point_index_read_sealed(
            store, decl, &index) &&
         !function_param_flow_program_point_index_build(store, decl, &index)) ||
        index == NULL || index->backing_frames == NULL ||
        formal >= index->backing_frame_count) return false;
    FunctionParamFlowBackingFact *frame = index->backing_frames[formal];
    if (frame == NULL || frame->input_ordinal != formal ||
        frame->input_id == 0 ||
        frame->input_id != ast_func_param_stable_id(
            ast_func_param(decl, formal)) ||
        frame->origin_count != 1 || frame->origin_words != 1 ||
        !function_param_flow_backing_effect_facets_current(frame) ||
        (frame->building && !store->settling_recursive_backing) ||
        !frame->complete || frame->pending ||
        frame->analysis_unsupported)
        return false;

    /* The backing frame owns the exact outward answer. During recursive SCC
     * replay it grows before the public entry mask is published at the end of
     * the replay step. A recursive edge must read that provisional owner, not
     * reject the expected one-step projection lag. Outside that bounded
     * settlement window the public projection must already be exact. */
    bool provisional_recursive_owner = store->settling_recursive_backing &&
        frame->building;
    if (!provisional_recursive_owner &&
        !function_param_flow_backing_effect_projection_current(
            frame, entry->mask))
        return false;
    *effects = frame->outward_effects[0] & outward;
    return true;
}

bool function_param_flow_formal_outward_effects_current(
    FunctionParamFlowSummaryStore *store, ASTNode *decl, size_t formal,
    unsigned *effects)
{
    if (effects != NULL) *effects = SLOT_PARAM_SUMMARY_NONE;
    if (store == NULL || store->failed || decl == NULL ||
        decl->type != AST_FUNC_DECL || formal >= ast_func_param_count(decl) ||
        effects == NULL) return false;
    size_t entry = function_param_flow_find(store, ast_node_stable_id(decl),
        formal);
    if (entry == SIZE_MAX) {
        if (ast_func_body(decl) == NULL ||
            !semantic_param_publication_inputs_ready(store->ctx) ||
            !semantic_param_publication_routine_inputs_current(
                store->ctx, decl, true))
            return false;
        (void)function_param_flow_summary_for_param(store->ctx, decl, formal);
        store = store->ctx->function_param_flow_summaries;
        if (store == NULL || store->failed) return false;
        entry = function_param_flow_find(store, ast_node_stable_id(decl),
            formal);
    }
    return !store->failed && entry != SIZE_MAX &&
        function_param_flow_entry_outward_effects_current(store, entry,
            effects);
}

bool function_param_flow_callee_outward_effects_current(
    const SlotFunctionLookup *lookup, ASTNode *call, size_t ordinal,
    unsigned *effects)
{
    if (effects != NULL) *effects = SLOT_PARAM_SUMMARY_NONE;
    if (lookup == NULL || lookup->ctx == NULL || call == NULL ||
        call->type != AST_CALL || effects == NULL ||
        ordinal >= ast_call_arg_count(call)) return false;
    ASTNode *decl = semantic_param_publication_callee(lookup->ctx, call,
        ordinal);
    size_t formal = 0;
    FunctionParamFlowSummaryStore *store =
        lookup->ctx->function_param_flow_summaries;
    if (decl == NULL || store == NULL || store->failed ||
        !semantic_param_publication_checked_argument(lookup->ctx, call,
            ordinal) ||
        !semantic_param_publication_formal_for_actual(lookup->ctx, call,
            ordinal, &formal)) return false;

    size_t entry_index = function_param_flow_find(store,
        ast_node_stable_id(decl), formal);
    /* Prepared flow summaries normally own this row already. Demand it only
     * while the typed publication is still current; a post-landing or opaque
     * external query must fail closed without emitting a secondary internal
     * "sealed inputs" diagnostic. A row this pass has not evaluated yet is
     * demanded the same way: the caller stands before its callee, and the
     * demand also records the read that brings the caller back when the row
     * changes. */
    if (entry_index == SIZE_MAX ||
        (store->solving && entry_index >= store->active_start &&
         store->entries[entry_index].state == FUNCTION_PARAM_FLOW_UNSEEN)) {
        if (ast_func_body(decl) == NULL ||
            !semantic_param_publication_inputs_ready(lookup->ctx) ||
            !semantic_param_publication_routine_inputs_current(
                lookup->ctx, decl, true))
            return false;
        (void)function_param_flow_summary_for_call(lookup, call, ordinal);
        store = lookup->ctx->function_param_flow_summaries;
        if (store == NULL || store->failed) return false;
        entry_index = function_param_flow_find(store,
            ast_node_stable_id(decl), formal);
    }
    return !store->failed && entry_index != SIZE_MAX &&
        function_param_flow_callee_relation_ready(lookup, call, ordinal) &&
        function_param_flow_entry_outward_effects_current(store, entry_index,
            effects);
}

bool function_param_flow_callee_returned_dependent_clone_current(
    const SlotFunctionLookup *lookup, ASTNode *call, size_t ordinal,
    bool *dependent_clone)
{
    if (dependent_clone != NULL) *dependent_clone = false;
    if (lookup == NULL || lookup->ctx == NULL || call == NULL ||
        call->type != AST_CALL || dependent_clone == NULL ||
        ordinal >= ast_call_arg_count(call))
        return false;
    if ((function_param_flow_summary_for_call(lookup, call, ordinal) &
            SLOT_PARAM_SUMMARY_RETURN_ESCAPE) == 0 ||
        !function_param_flow_callee_relation_ready(lookup, call, ordinal))
        return false;
    ASTNode *decl = semantic_param_publication_callee(lookup->ctx, call,
        ordinal);
    size_t formal = 0;
    FunctionParamFlowSummaryStore *store =
        lookup->ctx->function_param_flow_summaries;
    if (decl == NULL || store == NULL || store->failed ||
        !semantic_param_publication_formal_for_actual(lookup->ctx, call,
            ordinal, &formal))
        return false;
    size_t entry = function_param_flow_find(store, ast_node_stable_id(decl),
        formal);
    if (entry == SIZE_MAX || entry >= store->count)
        return false;
    FunctionParamFlowSummaryEntry *summary = &store->entries[entry];
    if (summary->output_producer != FUNCTION_PARAM_FLOW_OUTPUT_BACKING_FRAME)
        return true;
    FunctionParamFlowProgramPointIndex *index = NULL;
    if (!function_param_flow_program_point_index_read_sealed(store, decl,
            &index) ||
        index == NULL || index->backing_frames == NULL ||
        formal >= index->backing_frame_count ||
        index->backing_frames[formal] == NULL)
        return false;
    *dependent_clone =
        index->backing_frames[formal]->returned_dependent_clone;
    return true;
}

bool function_param_flow_callee_relation_pending(const SlotFunctionLookup *lookup, ASTNode *call, size_t ordinal)
{
    if (lookup == NULL || lookup->ctx == NULL) return false;
    ASTNode *decl = semantic_param_publication_callee(lookup->ctx, call, ordinal);
    size_t formal = 0;
    FunctionParamFlowSummaryStore *store = lookup->ctx->function_param_flow_summaries;
    if (decl == NULL || store == NULL || store->failed ||
        !semantic_param_publication_formal_for_actual(lookup->ctx, call, ordinal, &formal)) return false;
    uint32_t function_id = ast_node_stable_id(decl);
    size_t i = function_id == 0 ? SIZE_MAX :
        function_param_flow_find(store, function_id, formal);
    if (i == SIZE_MAX || i >= store->count) return false;
    FunctionParamFlowSummaryEntry *row = &store->entries[i];
    if (row->state == FUNCTION_PARAM_FLOW_COMPUTING ||
        (row->state != FUNCTION_PARAM_FLOW_COMPLETE &&
         row->returned_backing_pending)) return true;
    if (row->output_producer !=
            FUNCTION_PARAM_FLOW_OUTPUT_BACKING_FRAME)
        return false;
    FunctionParamFlowProgramPointIndex *index = NULL;
    if (!function_param_flow_program_point_index_build(store, decl,
            &index) || index == NULL || index->backing_frames == NULL ||
        formal >= index->backing_frame_count) return false;
    FunctionParamFlowBackingFact *frame = index->backing_frames[formal];
    if (frame != NULL && (frame->building || frame->pending))
        return true;

    /* An active frame can observe another closure member after that
     * member evaluated but before its backing relation is settled.
     * Preserve this exact call relation as pending; whether it is a
     * recursive SCC is decided only after the whole closure reaches
     * a fixed point. This is not admission: a relation outside the
     * selected SCC remains pending during replay and is rejected. */
    return store->solving &&
        i >= store->active_start &&
        row->function_decl == decl &&
        row->state == FUNCTION_PARAM_FLOW_EVALUATED &&
        !row->analysis_unsupported &&
        row->returned_backing_unproved &&
        !row->returned_backing_pending &&
        !row->output_dependencies_ready &&
        row->output_dependencies != NULL &&
        row->output_count == ast_func_param_count(decl) &&
        frame != NULL && frame->epoch != 0 &&
        !frame->analysis_unsupported && !frame->building &&
        !frame->complete && !frame->pending &&
        frame->claims == index->claims &&
        frame->input_ordinal == formal && frame->input_id != 0 &&
        frame->input_id == ast_func_param_stable_id(
            ast_func_param(decl, formal)) &&
        frame->origin_count == 1 && frame->origin_words == 1 &&
        frame->destination_count == row->output_count &&
        frame->destination_words == (row->output_count + 63) / 64 &&
        function_param_flow_backing_effect_facets_current(frame) &&
        (frame->pending_relation_count == 0 ||
         frame->pending_relations != NULL) &&
        frame->sealed_pending_relation_count ==
            frame->pending_relation_count;
}
/* A receiver into a method whose receiver-formal summary is unsupported
 * makes this frame unsupported, as an argument into an unsupported formal
 * does in function_param_flow_callee_unfinished. */
bool function_param_flow_receiver_unsupported(ReturnedBacking *state, ASTNode *call, ASTNode *decl)
{
    FunctionParamFlowBackingFact *fact = state->fact;
    if (fact->analysis_unsupported) return true;
    if (!fact->complete || decl == NULL) return false;
    FunctionParamFlowPendingRelation unsupported = {
        .call = call,
        .call_id = ast_node_stable_id(call),
        .callee_id = ast_node_stable_id(decl),
        .ordinal = FUNCTION_PARAM_FLOW_RECEIVER_ORDINAL,
        .claim_ordinal = SIZE_MAX};
    if (!function_param_flow_unsupported_relation_current(state->store, &unsupported)) return false;
    fact->analysis_unsupported = true; fact->unsupported_relation = unsupported;
    fact->complete = false; fact->pending = false;
    free(fact->pending_relations); fact->pending_relations = NULL;
    fact->pending_relation_count = fact->sealed_pending_relation_count = 0;
    return true;
}
