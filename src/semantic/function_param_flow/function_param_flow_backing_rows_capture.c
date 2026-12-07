#include "function_param_flow_backing_rows_capture_shared.h"

/* A rows capture reaches claims only through a sealed program-point index.
 * The index check already replayed the call identity, arity and every saved
 * argument relation for this generation. Keep the remaining lookup local to
 * that sealed view instead of re-walking the AST for every backing edge. */
bool rows_capture_call_argument_claim(
    FunctionParamFlowSummaryStore *store,
    const FunctionParamFlowProgramPointIndex *index,
    size_t claim_ordinal, ASTNode *call, size_t argument_ordinal,
    ASTNode **callee, size_t *formal, bool *physical, bool verify)
{
    if (callee == NULL || formal == NULL) return false;
    *callee = NULL;
    *formal = SIZE_MAX;
    if (physical != NULL) *physical = false;
    if (store == NULL || index == NULL || index->claims == NULL ||
        index->claims->failed || !index->claims->checked ||
        index->claims->checked_generation != index->claims->generation ||
        index->claims->checked_locals != index->local_count ||
        index->claims->rows == NULL ||
        claim_ordinal >= index->claims->count || call == NULL ||
        call->type != AST_CALL)
        return false;

    const FunctionParamFlowIndexClaim *claim =
        &index->claims->rows[claim_ordinal];
    if (claim->node != call || claim->shape != AST_CALL ||
        !claim->semantic_promoted ||
        argument_ordinal >= claim->call_argument_count ||
        (claim->call_argument_count != 0 && claim->call_arguments == NULL))
        return false;
    const FunctionParamFlowCallArgumentClaim *argument =
        &claim->call_arguments[argument_ordinal];
    if (!argument->admitted ||
        ((argument->callee == NULL) != (argument->formal == SIZE_MAX)))
        return false;

    ASTNode *saved_callee = argument->callee;
    size_t saved_formal = argument->formal;
    bool saved_physical = argument->physical;
    if (verify) {
        ASTNode *replayed_callee = NULL;
        size_t replayed_formal = SIZE_MAX;
        bool replayed_physical = false;
        bool replayed = function_param_flow_call_argument_claim_current(
            index->claims, claim_ordinal, call, argument_ordinal,
            &replayed_callee, &replayed_formal, &replayed_physical);
        if (!replayed || replayed_callee != saved_callee ||
            replayed_formal != saved_formal ||
            replayed_physical != saved_physical) {
            function_param_flow_fail(store, call,
                "sealed call argument projection diverged from its full replay");
            return false;
        }
    }
    *callee = saved_callee;
    *formal = saved_formal;
    if (physical != NULL) *physical = saved_physical;
    return true;
}

/* Typed publication inputs are sealed for the lifetime of the flow store.
 * The program-point index therefore owns this header verdict.  Verification
 * mode deliberately replays the sealed-input check and fails closed if the
 * stored projection ever diverges. */
bool rows_capture_relation_header_ready(FunctionParamFlowSummaryStore *store,
    FunctionParamFlowProgramPointIndex *index, ASTNode *decl, bool verify)
{
    if (index->relation_header_checked) {
        bool ready = index->relation_header_ready;
        if (!verify) return ready;
        bool replay = semantic_param_publication_routine_relation_header_ready(
            store->ctx, decl);
        if (replay != ready) {
            function_param_flow_fail(store, decl,
                "rows capture relation header projection diverged from sealed inputs");
            return false;
        }
        return replay;
    }
    index->relation_header_ready =
        semantic_param_publication_routine_relation_header_ready(store->ctx, decl);
    index->relation_header_checked = true;
    return index->relation_header_ready;
}

/* One synchronous capture owns one validated view of every reached index.
 * A later top-level currency replay creates a fresh set and checks it again;
 * cycles and shared DAG descendants inside this capture reuse the pointer
 * that this capture already found current. */
static size_t rows_capture_pointer_hash(const void *pointer, uint64_t salt)
{
    uint64_t h = (uint64_t)(uintptr_t)pointer ^ (salt * 0x9E3779B97F4A7C15ull);
    h ^= h >> 33;
    h *= 0xff51afd7ed558ccdull;
    h ^= h >> 33;
    return (size_t)h;
}

bool rows_capture_node_rows_build(RowsCaptureNodeRows *rows,
    const FunctionParamFlowBackingFact *fact)
{
    size_t capacity = 16;
    while (capacity / 2 < fact->node_count) {
        if (capacity > SIZE_MAX / (2 * sizeof(*rows->slots))) return false;
        capacity *= 2;
    }
    rows->slots = calloc(capacity, sizeof(*rows->slots));
    if (rows->slots == NULL) return false;
    rows->mask = capacity - 1;
    for (size_t n = 0; n < fact->node_count; n++) {
        size_t slot = rows_capture_pointer_hash(fact->nodes[n].node,
            fact->nodes[n].id) & rows->mask;
        while (rows->slots[slot] != 0) slot = (slot + 1) & rows->mask;
        rows->slots[slot] = n + 1;
    }
    return true;
}

bool rows_capture_node_rows_has(const RowsCaptureNodeRows *rows,
    const FunctionParamFlowBackingFact *fact, const ASTNode *node, uint32_t id)
{
    for (size_t slot = rows_capture_pointer_hash(node, id) & rows->mask;
         rows->slots[slot] != 0; slot = (slot + 1) & rows->mask) {
        const FunctionParamFlowBackingNode *row = &fact->nodes[rows->slots[slot] - 1];
        if (row->node == node && row->id == id) return true;
    }
    return false;
}

/* Slot of `decl` in the entry table: its entry + 1, or the empty slot where
 * it would go. */
static size_t rows_capture_seen_slot(const RowsCaptureIndexes *seen,
    const ASTNode *decl)
{
    size_t mask = seen->slot_capacity - 1;
    size_t slot = rows_capture_pointer_hash(decl, 0) & mask;
    while (seen->slots[slot] != 0 && seen->decls[seen->slots[slot] - 1] != decl)
        slot = (slot + 1) & mask;
    return slot;
}

/* Keeps the entry table at most half full. False only when it could not
 * grow; the caller then keeps the entry uncached, as with the entry arrays. */
static bool rows_capture_seen_reserve(RowsCaptureIndexes *seen)
{
    if (seen->slot_capacity != 0 && (seen->count + 1) * 2 <= seen->slot_capacity)
        return true;
    size_t next = seen->slot_capacity == 0 ? 16 : seen->slot_capacity * 2;
    if (next < seen->slot_capacity || next > SIZE_MAX / sizeof(*seen->slots))
        return false;
    size_t *slots = calloc(next, sizeof(*slots));
    if (slots == NULL) return false;
    free(seen->slots);
    seen->slots = slots;
    seen->slot_capacity = next;
    for (size_t i = 0; i < seen->count; i++)
        seen->slots[rows_capture_seen_slot(seen, seen->decls[i])] = i + 1;
    return true;
}

bool rows_capture_index(FunctionParamFlowSummaryStore *store, RowsCaptureIndexes *seen,
    ASTNode *decl, FunctionParamFlowProgramPointIndex **index)
{
    size_t reused = SIZE_MAX;
    if (seen->slot_capacity != 0) {
        size_t entry = seen->slots[rows_capture_seen_slot(seen, decl)];
        if (entry != 0) reused = seen->positions[entry - 1];
    }
    if (reused != SIZE_MAX && reused < store->program_point_index_count &&
        store->program_point_indexes[reused].function_decl == decl) {
        *index = &store->program_point_indexes[reused];
        return true;
    }
    if (!function_param_flow_program_point_index_read_sealed(
            store, decl, index) &&
        !function_param_flow_program_point_index_build(store, decl, index))
        return false;
    if (seen->count == seen->capacity) {
        size_t next = seen->capacity == 0 ? 8 : seen->capacity * 2;
        if (next < seen->capacity || next > SIZE_MAX / sizeof(*seen->positions)) {
            return true;
        }
        ASTNode **decls = realloc(seen->decls, next * sizeof(*decls));
        if (decls == NULL) return true;
        seen->decls = decls;
        size_t *positions = realloc(seen->positions, next * sizeof(*positions));
        if (positions == NULL) return true;
        seen->positions = positions;
        seen->capacity = next;
    }
    seen->decls[seen->count] = decl;
    seen->positions[seen->count++] = (size_t)(*index - store->program_point_indexes);
    /* A later entry for the same declaration replaces a stale earlier one. */
    if (rows_capture_seen_reserve(seen))
        seen->slots[rows_capture_seen_slot(seen, decl)] = seen->count;
    return true;
}

static bool rows_capture_target_equal(const RowsCaptureTarget *left,
    const RowsCaptureTarget *right)
{
    return left->decl == right->decl && left->kind == right->kind &&
        (left->kind != ROWS_CAPTURE_FORMAL || left->formal == right->formal);
}

static size_t rows_capture_queue_slot(const RowsCaptureQueue *queue,
    const RowsCaptureTarget *target)
{
    size_t mask = queue->slot_capacity - 1;
    size_t formal = target->kind == ROWS_CAPTURE_FORMAL ? target->formal : 0;
    size_t slot = rows_capture_pointer_hash(target->decl,
        (uint64_t)target->kind * 0x10001u + (uint64_t)formal) & mask;
    while (queue->slots[slot] != 0 &&
           !rows_capture_target_equal(&queue->items[queue->slots[slot] - 1], target))
        slot = (slot + 1) & mask;
    return slot;
}

/* Grows the set so one more target keeps it at most half full. */
static bool rows_capture_queue_reserve_slots(RowsCaptureQueue *queue)
{
    if ((queue->count + 1) * 2 <= queue->slot_capacity) return true;
    size_t next = queue->slot_capacity == 0 ? 16 : queue->slot_capacity * 2;
    if (next < queue->slot_capacity || next > SIZE_MAX / sizeof(*queue->slots))
        return false;
    size_t *slots = calloc(next, sizeof(*slots));
    if (slots == NULL) return false;
    free(queue->slots);
    queue->slots = slots;
    queue->slot_capacity = next;
    for (size_t i = 0; i < queue->count; i++)
        queue->slots[rows_capture_queue_slot(queue, &queue->items[i])] = i + 1;
    return true;
}

/* Appends `target` to the validation queue unless it is already there. */
bool rows_capture_enqueue(FunctionParamFlowSummaryStore *store,
    ASTNode *current, RowsCaptureQueue *queue, RowsCaptureTarget target)
{
    if (!rows_capture_queue_reserve_slots(queue)) {
        function_param_flow_fail(store, current,
            "backing validation queue set allocation failed");
        return false;
    }
    size_t slot = rows_capture_queue_slot(queue, &target);
    if (queue->slots[slot] != 0) return true;
    if (queue->count == queue->capacity) {
        if (queue->capacity > SIZE_MAX / 2 / sizeof(*queue->items)) {
            function_param_flow_fail(store, current,
                "backing validation queue size overflow");
            return false;
        }
        RowsCaptureTarget *grown = realloc(queue->items,
            queue->capacity * 2 * sizeof(*queue->items));
        if (grown == NULL) {
            function_param_flow_fail(store, current,
                "backing validation queue allocation failed");
            return false;
        }
        queue->items = grown;
        queue->capacity *= 2;
    }
    queue->items[queue->count++] = target;
    queue->slots[slot] = queue->count;
    return true;
}

static bool rows_capture_declaration_claim_current(
    const FunctionParamFlowIndexClaims *claims, uint32_t binding)
{
    for (size_t c = 0; c < claims->count; c++) {
        const FunctionParamFlowIndexClaim *claim = &claims->rows[c];
        if (claim->id != binding || claim->node == NULL ||
            ast_node_stable_id(claim->node) != binding) continue;
        if (claim->shape == AST_LET_DECL && claim->node->type == AST_LET_DECL)
            return true;
        if (claim->shape == AST_FOR_LOOP && claim->node->type == AST_FOR_LOOP &&
            ast_for_variable(claim->node) != NULL)
            return true;
        if (claim->shape == AST_IDENTIFIER && claim->node->type == AST_IDENTIFIER &&
            ast_identifier_binding_syntax_id(claim->node) == binding)
            return true;
    }
    return false;
}

bool rows_capture_declarations_build(
    FunctionParamFlowSummaryStore *store, ASTNode *current,
    FunctionParamFlowIndexClaims *claims)
{
    if (claims != NULL && claims->declaration_index_ready &&
        claims->declaration_index_generation == claims->generation) {
        if ((claims->declaration_index_capacity == 0) !=
            (claims->declaration_index_ids == NULL) ||
            (claims->declaration_index_capacity != 0 &&
             (claims->declaration_index_capacity &
              (claims->declaration_index_capacity - 1)) != 0)) {
            function_param_flow_fail(store, current,
                "rows capture declaration projection storage is invalid");
            return false;
        }
        return true;
    }
    if (claims == NULL || claims->failed || !claims->checked ||
        claims->checked_generation != claims->generation) {
        function_param_flow_fail(store, current,
            "rows capture declaration projection has no checked claim generation");
        return false;
    }
    size_t count = 0;
    for (size_t c = 0; c < claims->count; c++) {
        const FunctionParamFlowIndexClaim *claim = &claims->rows[c];
        if (claim->id != 0 && claim->node != NULL &&
            ((claim->shape == AST_LET_DECL &&
              claim->node->type == AST_LET_DECL) ||
             (claim->shape == AST_FOR_LOOP &&
              claim->node->type == AST_FOR_LOOP &&
              ast_for_variable(claim->node) != NULL) ||
             (claim->shape == AST_IDENTIFIER &&
              claim->node->type == AST_IDENTIFIER &&
              claim->binding == claim->id)))
            count++;
    }
    if (count > SIZE_MAX / 2) {
        function_param_flow_fail(store, current,
            "rows capture declaration projection size overflow");
        return false;
    }
    if (count == 0) {
        free(claims->declaration_index_ids);
        claims->declaration_index_ids = NULL;
        claims->declaration_index_capacity = 0;
        claims->declaration_index_generation = claims->generation;
        claims->declaration_index_ready = true;
        return true;
    }
    size_t capacity = 8;
    while (capacity < count * 2) {
        if (capacity > SIZE_MAX / 2) {
            function_param_flow_fail(store, current,
                "rows capture declaration projection size overflow");
            return false;
        }
        capacity *= 2;
    }
    uint32_t *ids = calloc(capacity, sizeof(*ids));
    if (ids == NULL) {
        function_param_flow_fail(store, current,
            "rows capture declaration projection allocation failed");
        return false;
    }
    for (size_t c = 0; c < claims->count; c++) {
        const FunctionParamFlowIndexClaim *claim = &claims->rows[c];
        if (claim->id == 0 || claim->node == NULL ||
            !((claim->shape == AST_LET_DECL &&
               claim->node->type == AST_LET_DECL) ||
              (claim->shape == AST_FOR_LOOP &&
               claim->node->type == AST_FOR_LOOP &&
               ast_for_variable(claim->node) != NULL) ||
              (claim->shape == AST_IDENTIFIER &&
               claim->node->type == AST_IDENTIFIER &&
               claim->binding == claim->id)))
            continue;
        size_t slot = ((size_t)claim->id * (size_t)2654435761u) &
            (capacity - 1);
        while (ids[slot] != 0 && ids[slot] != claim->id)
            slot = (slot + 1) & (capacity - 1);
        ids[slot] = claim->id;
    }
    free(claims->declaration_index_ids);
    claims->declaration_index_ids = ids;
    claims->declaration_index_capacity = capacity;
    claims->declaration_index_generation = claims->generation;
    claims->declaration_index_ready = true;
    return true;
}

bool rows_capture_declaration_current(
    FunctionParamFlowSummaryStore *store, ASTNode *current,
    const FunctionParamFlowIndexClaims *claims,
    uint32_t binding, bool verify)
{
    if (claims == NULL || !claims->declaration_index_ready ||
        claims->declaration_index_generation != claims->generation) {
        function_param_flow_fail(store, current,
            "rows capture declaration projection generation is stale");
        return false;
    }
    if ((claims->declaration_index_capacity == 0) !=
        (claims->declaration_index_ids == NULL) ||
        (claims->declaration_index_capacity != 0 &&
         (claims->declaration_index_capacity &
          (claims->declaration_index_capacity - 1)) != 0)) {
        function_param_flow_fail(store, current,
            "rows capture declaration projection storage is invalid");
        return false;
    }
    bool indexed = false;
    if (claims->declaration_index_capacity != 0) {
        size_t slot = ((size_t)binding * (size_t)2654435761u) &
            (claims->declaration_index_capacity - 1);
        while (claims->declaration_index_ids[slot] != 0 &&
            claims->declaration_index_ids[slot] != binding)
            slot = (slot + 1) & (claims->declaration_index_capacity - 1);
        indexed = claims->declaration_index_ids[slot] == binding;
    }
    if (!verify) return indexed;
    bool current_claim = rows_capture_declaration_claim_current(claims, binding);
    if (current_claim != indexed) {
        function_param_flow_fail(store, current,
            "rows capture declaration projection diverged from typed claims");
        return false;
    }
    return current_claim;
}

void rows_capture_formals_destroy(RowsCaptureFormals *formals)
{
    if (formals == NULL) return;
    free(formals->ids);
    free(formals->modes);
    free(formals->slots);
    free(formals->seen);
    *formals = (RowsCaptureFormals){0};
}

bool rows_capture_formals_build(FunctionParamFlowSummaryStore *store,
    ASTNode *current, size_t parameter_count, RowsCaptureFormals *formals)
{
    if (formals->prepared) return true;
    if (parameter_count == 0) {
        formals->prepared = true;
        return true;
    }
    if (parameter_count > SIZE_MAX / 2 ||
        parameter_count > SIZE_MAX / sizeof(*formals->ids) ||
        parameter_count > SIZE_MAX / sizeof(*formals->modes) ||
        parameter_count > SIZE_MAX / sizeof(*formals->seen)) {
        function_param_flow_fail(store, current,
            "rows capture formal projection size overflow");
        return false;
    }
    size_t capacity = 8;
    while (capacity < parameter_count * 2) {
        if (capacity > SIZE_MAX / 2) {
            function_param_flow_fail(store, current,
                "rows capture formal projection size overflow");
            return false;
        }
        capacity *= 2;
    }
    formals->ids = malloc(parameter_count * sizeof(*formals->ids));
    formals->modes = malloc(parameter_count * sizeof(*formals->modes));
    formals->seen = malloc(parameter_count * sizeof(*formals->seen));
    formals->slots = calloc(capacity, sizeof(*formals->slots));
    if (formals->ids == NULL || formals->modes == NULL ||
        formals->seen == NULL || formals->slots == NULL) {
        rows_capture_formals_destroy(formals);
        function_param_flow_fail(store, current,
            "rows capture formal projection allocation failed");
        return false;
    }
    formals->count = parameter_count;
    formals->capacity = capacity;
    for (size_t p = 0; p < parameter_count; p++) {
        FuncParam *param = ast_func_param(current, p);
        if (param == NULL) {
            rows_capture_formals_destroy(formals);
            return false;
        }
        uint32_t id = ast_func_param_stable_id(param);
        if (id == 0) {
            rows_capture_formals_destroy(formals);
            return false;
        }
        size_t slot = ((size_t)id * (size_t)2654435761u) & (capacity - 1);
        while (formals->slots[slot] != 0 &&
               formals->ids[formals->slots[slot] - 1] != id)
            slot = (slot + 1) & (capacity - 1);
        if (formals->slots[slot] != 0) {
            rows_capture_formals_destroy(formals);
            return false;
        }
        formals->ids[p] = id;
        formals->modes[p] = param->mode;
        formals->slots[slot] = p + 1;
    }
    formals->prepared = true;
    return true;
}

size_t rows_capture_formal_find(const RowsCaptureFormals *formals,
    uint32_t binding)
{
    if (!formals->prepared || formals->capacity == 0 || binding == 0)
        return SIZE_MAX;
    size_t slot = ((size_t)binding * (size_t)2654435761u) &
        (formals->capacity - 1);
    while (formals->slots[slot] != 0) {
        size_t formal = formals->slots[slot] - 1;
        if (formal < formals->count && formals->ids[formal] == binding)
            return formal;
        slot = (slot + 1) & (formals->capacity - 1);
    }
    return SIZE_MAX;
}

/* The summary of a method's receiver formal, as the frame that recorded a
 * summarized receiver edge read it, when no backing frame produced it. */
bool rows_capture_closed_receiver_summary_ready(
    FunctionParamFlowSummaryStore *store, ASTNode *callee)
{
    size_t at = function_param_flow_find(store, ast_node_stable_id(callee), 0);
    if (at == SIZE_MAX || at >= store->count) return false;
    const FunctionParamFlowSummaryEntry *entry = &store->entries[at];
    return entry->function_decl == callee && !entry->analysis_unsupported &&
        (entry->output_producer == FUNCTION_PARAM_FLOW_OUTPUT_CLOSED_SELECTOR ||
         entry->output_producer ==
            FUNCTION_PARAM_FLOW_OUTPUT_CLOSED_SCALAR_RETURN) &&
        !entry->returned_backing_unproved && !entry->returned_backing_pending &&
        entry->output_dependencies_ready && entry->output_dependencies != NULL &&
        entry->output_count == ast_func_param_count(callee) &&
        (entry->state == FUNCTION_PARAM_FLOW_COMPLETE ||
         (store->solving &&
          (entry->state == FUNCTION_PARAM_FLOW_EVALUATED ||
           (entry->state == FUNCTION_PARAM_FLOW_UNSEEN &&
            at >= store->active_start))));
}
