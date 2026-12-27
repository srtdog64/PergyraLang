#include "function_param_flow_program_point_index_owner_shared.h"

static bool function_param_flow_index_private_local(
    const FunctionParamFlowProgramPointIndex *index, uint32_t binding,
    const ASTNode **definition)
{
    if (definition != NULL) *definition = NULL;
    if (index == NULL || binding == 0) return false;
    for (size_t i = 0; i < index->local_count; i++) {
        ASTNode *local = index->local_definitions[i];
        if (index->local_ids[i] != binding || local == NULL ||
            local->type != AST_LET_DECL || ast_node_stable_id(local) != binding ||
            ast_let_is_alias(local)) continue;
        if (definition != NULL) *definition = local;
        return true;
    }
    return false;
}

static bool function_param_flow_index_inout_array_formal(
    SemanticContext *ctx, const FunctionParamFlowProgramPointIndex *index,
    uint32_t binding)
{
    if (ctx == NULL || index == NULL || index->function_decl == NULL ||
        binding == 0 || index->param_count !=
            ast_func_param_count(index->function_decl))
        return false;
    for (size_t formal = 0; formal < index->param_count; formal++) {
        FuncParam *parameter = ast_func_param(index->function_decl, formal);
        if (parameter == NULL || parameter->mode != PARAM_MODE_MUT_REF ||
            ast_func_param_stable_id(parameter) != binding ||
            parameter->type == NULL)
            continue;
        return type_is_constructed_named(
            semantic_type_resolution_lookup_metadata_type_ref(
                ctx, parameter->type), "Array");
    }
    return false;
}

bool function_param_flow_private_output_call(
    SemanticContext *ctx, const FunctionParamFlowProgramPointIndex *index,
    ASTNode *call, bool require_current, bool allow_forwarded,
    bool *uses_local, bool *uses_forwarded)
{
    if (uses_local != NULL) *uses_local = false;
    if (uses_forwarded != NULL) *uses_forwarded = false;
    if (ctx == NULL || index == NULL || call == NULL || call->type != AST_CALL ||
        index->function_decl == NULL ||
        index->function_id != ast_node_stable_id(index->function_decl))
        return false;
    ASTNode *callee = semantic_param_publication_direct_callee(ctx, call);
    if (callee == NULL ||
        !semantic_param_publication_routine_relation_header_ready(ctx, callee))
        return false;
    bool saw_inout = false;
    SlotFunctionLookup lookup = {ctx, ctx->program_root};
    for (size_t formal = 0; formal < ast_func_param_count(callee); formal++) {
        FuncParam *parameter = ast_func_param(callee, formal);
        if (parameter == NULL || parameter->mode == PARAM_MODE_OWN) return false;
        if (parameter->mode != PARAM_MODE_MUT_REF) continue;
        size_t matched = SIZE_MAX;
        for (size_t actual = 0; actual < ast_call_arg_count(call); actual++) {
            size_t selected = SIZE_MAX;
            if (!semantic_param_publication_checked_argument(ctx, call, actual) ||
                !semantic_param_publication_value(ctx,
                    ast_call_argument(call, actual)).ok ||
                !semantic_param_publication_formal_for_actual(
                    ctx, call, actual, &selected))
                return false;
            if (selected != formal) continue;
            if (matched != SIZE_MAX) return false;
            matched = actual;
        }
        if (matched == SIZE_MAX) return false;
        ASTNode *value = ast_call_argument(call, matched);
        const ASTNode *root = NULL, *definition = NULL;
        uint32_t binding = semantic_param_publication_binding(ctx, value);
        if (value == NULL || value->type != AST_IDENTIFIER ||
            !slot_checked_call_argument_root(&lookup, call, matched, &root) ||
            root != value)
            return false;
        bool local = function_param_flow_index_private_local(
                index, binding, &definition) && definition != NULL &&
            definition->type == AST_LET_DECL &&
            !ast_let_is_alias(definition) &&
            ast_let_initializer(definition) != NULL &&
            ast_let_initializer(definition)->type == AST_ARRAY_LITERAL;
        if (local && require_current)
            local = semantic_param_publication_private_array_literal_value(
                    ctx, value, index->function_decl) ||
                semantic_param_publication_private_array_literal_inout_actual_current(
                    ctx, value, index->function_decl, call, callee, matched,
                    formal);
        bool forwarded = !local && allow_forwarded &&
            function_param_flow_index_inout_array_formal(ctx, index, binding);
        if (!local && !forwarded) return false;
        if (local && uses_local != NULL) *uses_local = true;
        if (forwarded && uses_forwarded != NULL) *uses_forwarded = true;
        for (size_t prior = 0; prior < formal; prior++) {
            FuncParam *prior_parameter = ast_func_param(callee, prior);
            if (prior_parameter == NULL ||
                prior_parameter->mode != PARAM_MODE_MUT_REF) continue;
            for (size_t actual = 0; actual < ast_call_arg_count(call); actual++) {
                size_t selected = SIZE_MAX;
                if (!semantic_param_publication_formal_for_actual(
                        ctx, call, actual, &selected)) return false;
                if (selected == prior &&
                    semantic_param_publication_binding(
                        ctx, ast_call_argument(call, actual)) == binding)
                    return false;
            }
        }
        saw_inout = true;
    }
    return saw_inout;
}

/* A direct Array store into this routine's inout formal is an output, but a
 * caller that supplies an exact private local owns that output contextually.
 * This records only the operation shape; the no-store graph owns whether the
 * caller edge actually supplies that permission. */
bool function_param_flow_contextual_array_output_current(
    SemanticContext *ctx, const FunctionParamFlowProgramPointIndex *index,
    ASTNode *call)
{
    size_t stored = SIZE_MAX;
    if (ctx == NULL || index == NULL || call == NULL ||
        !semantic_param_publication_checked_array_store(ctx, call, &stored) ||
        ast_call_arg_count(call) == 0 || stored >= ast_call_arg_count(call))
        return false;
    ASTNode *receiver = ast_call_argument(call, 0);
    uint32_t binding = receiver != NULL && receiver->type == AST_IDENTIFIER
        ? semantic_param_publication_binding(ctx, receiver) : 0;
    if (binding == 0 ||
        binding != ast_identifier_binding_syntax_id(receiver) ||
        !function_param_flow_index_inout_array_formal(ctx, index, binding))
        return false;
    for (size_t actual = 0; actual < ast_call_arg_count(call); actual++)
        if (!semantic_param_publication_checked_argument(ctx, call, actual) ||
            !semantic_param_publication_value(
                ctx, ast_call_argument(call, actual)).ok)
            return false;
    return true;
}

bool function_param_flow_current_begin(SemanticContext *ctx, bool *previous)
{
    FunctionParamFlowSummaryStore *store = ctx == NULL ? NULL : ctx->function_param_flow_summaries;
    if (previous == NULL || store == NULL || store->failed || store->solving || ctx->has_error ||
        store->ctx != ctx || store->program_root != ctx->program_root ||
        !semantic_param_publication_inputs_ready(ctx)) return false;
    *previous = store->validating_current;
    store->validating_current = true;
    return true;
}
void function_param_flow_current_end(SemanticContext *ctx, bool previous)
{
    ctx->function_param_flow_summaries->validating_current = previous;
}
bool function_param_flow_private_string_receiver_current(SemanticContext *ctx,
    ASTNode *routine, uint32_t binding)
{
    bool previous;
    if (!function_param_flow_current_begin(ctx, &previous)) return false;
    bool current = function_param_flow_private_string_receiver_replay(ctx, routine, binding);
    function_param_flow_current_end(ctx, previous);
    return current;
}
bool function_param_flow_string_result_independent_current(SemanticContext *ctx, const ASTNode *call)
{
    bool previous;
    if (!function_param_flow_current_begin(ctx, &previous)) return false;
    bool current = function_param_flow_string_result_independent_replay(ctx, call);
    function_param_flow_current_end(ctx, previous);
    return current;
}
bool function_param_flow_result_lane_string_owned_current(
    SemanticContext *ctx, const ASTNode *call)
{
    bool previous;
    if (!function_param_flow_current_begin(ctx, &previous)) return false;
    bool current = function_param_flow_result_lane_string_owned_replay(ctx, call);
    function_param_flow_current_end(ctx, previous);
    return current;
}

bool function_param_flow_index_roots_current(const FunctionParamFlowProgramPointIndex *index)
{
    ASTNode *body = ast_func_body(index->function_decl);
    if (body == NULL || body != index->dependency_body || ast_node_stable_id(body) != index->dependency_body_id ||
        (body->type == AST_BLOCK ? ast_block_statement_count(body) : 1) != index->dependency_root_count) return false;
    for (size_t r = 0; r < index->dependency_root_count; r++)
        if (index->dependency_root_ids[r] == 0 ||
            ast_node_stable_id(index->dependency_roots[r]) != index->dependency_root_ids[r] ||
            index->dependency_roots[r] != (body->type == AST_BLOCK ? ast_block_statement(body, r) : body)) return false;
    return true;
}

bool function_param_flow_program_point_index_read_sealed(
    FunctionParamFlowSummaryStore *store, ASTNode *function_decl,
    FunctionParamFlowProgramPointIndex **index_out)
{
    int verify_currency = -1;
    if (index_out != NULL) *index_out = NULL;
    if (store == NULL || function_decl == NULL || index_out == NULL)
        return false;
    uint32_t function_id = ast_node_stable_id(function_decl);
    size_t at = function_param_flow_program_point_index_find(store,
        function_id);
    if (function_id == 0 || at == SIZE_MAX ||
        at >= store->program_point_index_count)
        return false;
    FunctionParamFlowProgramPointIndex *index =
        store->program_point_indexes[at];
    FunctionParamFlowIndexClaims *claims = index->claims;
    bool header_current = index->function_decl == function_decl &&
        index->function_id == function_id &&
        index->dependency_roots_ready && claims != NULL &&
        !claims->failed && claims->checked &&
        claims->checked_generation == claims->generation &&
        claims->checked_locals == index->local_count;
    if (!header_current)
        return false;
    bool reused = index->sealed_read_current;
    if (verify_currency < 0)
        verify_currency = getenv("PGY_VERIFY_FLOW_CURRENCY_MEMO") != NULL;
    bool verify = verify_currency != 0;
    if (reused && !verify) {
        *index_out = index;
        return true;
    }
    bool roots_current = function_param_flow_index_roots_current(index);
    if (reused && !roots_current) {
        function_param_flow_fail(store, function_decl,
            "sealed program-point index receipt diverged from root replay");
        return false;
    }
    if (!roots_current) return false;
    index->sealed_read_current = true;
    *index_out = index;
    return true;
}

static bool
function_param_flow_identifier_matches(const char *candidate, void *userdata)
{
    const char *name = userdata;
    return candidate != NULL && name != NULL && strcmp(candidate, name) == 0;
}

bool
function_param_flow_has_identifier_ref(const ASTNode *node, const char *name)
{
    return node != NULL && name != NULL
        && ast_contains_identifier_ref(
            node, function_param_flow_identifier_matches, (void *)name);
}

bool
function_param_flow_unused_formal_current(
    const FunctionParamFlowProgramPointIndex *index, size_t formal)
{
    if (index == NULL || index->function_decl == NULL ||
        index->function_decl->type != AST_FUNC_DECL ||
        index->function_id == 0 ||
        index->function_id != ast_node_stable_id(index->function_decl) ||
        formal >= index->param_count ||
        formal >= ast_func_param_count(index->function_decl) ||
        index->root_counts == NULL || index->root_counts[formal] != 0 ||
        !function_param_flow_index_roots_current(index))
        return false;
    FuncParam *parameter = ast_func_param(index->function_decl, formal);
    if (parameter == NULL || parameter->name == NULL ||
        ast_func_param_stable_id(parameter) == 0 ||
        /* Host methods may read receiver fields without spelling `self` in
         * the body.  A name-only absence is therefore not receiver absence. */
        strcmp(parameter->name, "self") == 0)
        return false;
    for (size_t root = 0; root < index->dependency_root_count; root++)
        if (function_param_flow_has_identifier_ref(
                index->dependency_roots[root], parameter->name))
            return false;
    return true;
}

void function_param_flow_program_point_hash_disable(
    FunctionParamFlowSummaryStore *store)
{
    free(store->program_point_index_hash);
    store->program_point_index_hash = NULL;
    store->program_point_index_hash_capacity = 0;
    store->program_point_index_hash_count = 0;
}

static size_t function_param_flow_program_point_hash_slot(uint32_t function_id,
    size_t capacity)
{
    return ((size_t)function_id * (size_t)2654435761u) & (capacity - 1);
}

/* Rebuild the projection atomically. Allocation failure retires only the
 * optimization; the exact linear owner remains available. */
static bool function_param_flow_program_point_hash_rebuild(
    FunctionParamFlowSummaryStore *store)
{
    if (store == NULL || store->program_point_index_count > SIZE_MAX / 2)
        return false;
    size_t capacity = 16;
    while (capacity < store->program_point_index_count * 2) {
        if (capacity > SIZE_MAX / 2) return false;
        capacity *= 2;
    }
    size_t *slots = calloc(capacity, sizeof(*slots));
    if (slots == NULL) return false;
    for (size_t i = 0; i < store->program_point_index_count; i++) {
        uint32_t id = store->program_point_indexes[i]->function_id;
        if (id == 0) {
            free(slots);
            return false;
        }
        size_t slot = function_param_flow_program_point_hash_slot(id,
            capacity);
        while (slots[slot] != 0) {
            size_t existing = slots[slot] - 1;
            if (existing >= store->program_point_index_count ||
                store->program_point_indexes[existing]->function_id == id) {
                free(slots);
                return false;
            }
            slot = (slot + 1) & (capacity - 1);
        }
        slots[slot] = i + 1;
    }
    free(store->program_point_index_hash);
    store->program_point_index_hash = slots;
    store->program_point_index_hash_capacity = capacity;
    store->program_point_index_hash_count = store->program_point_index_count;
    return true;
}

void function_param_flow_program_point_hash_append(
    FunctionParamFlowSummaryStore *store, size_t ordinal)
{
    if (store == NULL || ordinal >= store->program_point_index_count ||
        store->program_point_indexes[ordinal]->function_id == 0) {
        function_param_flow_program_point_hash_disable(store);
        return;
    }
    if (store->program_point_index_hash == NULL ||
        store->program_point_index_hash_count + 1 !=
            store->program_point_index_count ||
        store->program_point_index_count >
            store->program_point_index_hash_capacity / 2) {
        if (!function_param_flow_program_point_hash_rebuild(store))
            function_param_flow_program_point_hash_disable(store);
        return;
    }
    uint32_t id = store->program_point_indexes[ordinal]->function_id;
    size_t slot = function_param_flow_program_point_hash_slot(id,
        store->program_point_index_hash_capacity);
    while (store->program_point_index_hash[slot] != 0)
        slot = (slot + 1) &
            (store->program_point_index_hash_capacity - 1);
    store->program_point_index_hash[slot] = ordinal + 1;
    store->program_point_index_hash_count++;
}

size_t
function_param_flow_program_point_index_find(
    const FunctionParamFlowSummaryStore *store,
    uint32_t function_id)
{
    if (store == NULL || function_id == 0)
        return SIZE_MAX;
    if (store->program_point_index_hash != NULL &&
        store->program_point_index_hash_capacity != 0 &&
        store->program_point_index_hash_count ==
            store->program_point_index_count) {
        size_t slot = function_param_flow_program_point_hash_slot(function_id,
            store->program_point_index_hash_capacity);
        while (store->program_point_index_hash[slot] != 0) {
            size_t ordinal = store->program_point_index_hash[slot] - 1;
            if (ordinal >= store->program_point_index_count) break;
            if (store->program_point_indexes[ordinal]->function_id == function_id)
                return ordinal;
            slot = (slot + 1) &
                (store->program_point_index_hash_capacity - 1);
        }
        if (store->program_point_index_hash[slot] == 0) return SIZE_MAX;
    }
    for (size_t i = 0; i < store->program_point_index_count; i++) {
        if (store->program_point_indexes[i]->function_id == function_id)
            return i;
    }
    return SIZE_MAX;
}
