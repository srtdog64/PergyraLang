#include "function_param_flow_program_point_index_owner_shared.h"

static bool
function_param_flow_program_point_index_reserve(
    FunctionParamFlowSummaryStore *store,
    size_t minimum)
{
    FunctionParamFlowProgramPointIndex **grown;
    size_t capacity;

    if (store == NULL)
        return false;
    if (minimum <= store->program_point_index_capacity)
        return true;
    capacity = store->program_point_index_capacity == 0
        ? 8 : store->program_point_index_capacity;
    while (capacity < minimum) {
        if (capacity > SIZE_MAX / 2)
            return false;
        capacity *= 2;
    }
    if (capacity > SIZE_MAX / sizeof(*grown))
        return false;
    grown = realloc(store->program_point_indexes,
                    capacity * sizeof(*grown));
    if (grown == NULL)
        return false;
    memset(grown + store->program_point_index_capacity, 0,
           (capacity - store->program_point_index_capacity) * sizeof(*grown));
    store->program_point_indexes = grown;
    store->program_point_index_capacity = capacity;
    return true;
}

static bool
function_param_flow_program_point_append(
    FunctionParamFlowProgramPointIndex *index,
    size_t param_index,
    ASTNode *root)
{
    ASTNode **grown;
    size_t capacity;

    if (index == NULL || root == NULL || param_index >= index->param_count)
        return false;
    if (index->root_counts[param_index]
            == index->root_capacities[param_index]) {
        capacity = index->root_capacities[param_index] == 0
            ? 8 : index->root_capacities[param_index];
        if (capacity > SIZE_MAX / 2)
            return false;
        capacity *= 2;
        if (capacity > SIZE_MAX / sizeof(*grown))
            return false;
        grown = realloc(index->roots_by_param[param_index],
                        capacity * sizeof(*grown));
        if (grown == NULL)
            return false;
        index->roots_by_param[param_index] = grown;
        index->root_capacities[param_index] = capacity;
    }
    index->roots_by_param[param_index][index->root_counts[param_index]++] = root;
    index->relevant_root_count++;
    return true;
}

bool
function_param_flow_program_point_index_build(
    FunctionParamFlowSummaryStore *store,
    ASTNode *function_decl,
    FunctionParamFlowProgramPointIndex **index_out)
{
    FunctionParamFlowProgramPointIndex *index;
    ASTNode *body;
    uint32_t function_id;
    size_t existing;
    size_t param_count;

    if (store == NULL || function_decl == NULL || index_out == NULL)
        return false;
    function_id = ast_node_stable_id(function_decl);
    if (function_id == 0)
        return false;
    existing = function_param_flow_program_point_index_find(
        store, function_id);
    if (existing != SIZE_MAX) {
        *index_out = store->program_point_indexes[existing];
        bool same_decl = (*index_out)->function_decl == function_decl;
        bool roots_ready = (*index_out)->dependency_roots_ready;
        bool roots_current = roots_ready &&
            function_param_flow_index_roots_current(*index_out);
        bool claims_current = roots_current &&
            function_param_flow_index_claims_current(store->ctx, *index_out);
        if ((!same_decl || !roots_ready || !roots_current || !claims_current) &&
            getenv("PGY_DEBUG_FUNCTION_PARAM_FLOW") != NULL) {
            const char *requested = ast_declaration_name(function_decl);
            const char *indexed = ast_declaration_name((*index_out)->function_decl);
            fprintf(stderr,
                "pgy: function-param-flow-index-stale id=%u requested=%s"
                " indexed=%s same_decl=%d roots_ready=%d roots_current=%d"
                " claims_current=%d\n",
                function_id,
                requested != NULL ? requested : "<unknown>",
                indexed != NULL ? indexed : "<unknown>",
                same_decl, roots_ready, roots_current, claims_current);
        }
        return same_decl && roots_ready && roots_current && claims_current;
    }

    if (store->validating_current) return false;
    param_count = ast_func_param_count(function_decl);
    if (!function_param_flow_program_point_index_reserve(
            store, store->program_point_index_count + 1)
        || (param_count > SIZE_MAX / sizeof(ASTNode **))
        || (param_count > SIZE_MAX / sizeof(size_t))) {
        return false;
    }

    index = calloc(1, sizeof(*index));
    if (index == NULL) return false;
    existing = store->program_point_index_count++;
    store->program_point_indexes[existing] = index;
    index->ordinal = existing;
    index->function_id = function_id;
    index->function_decl = function_decl;
    index->param_count = param_count;
    function_param_flow_program_point_hash_append(store, existing);
    if (param_count > 0) {
        index->roots_by_param = calloc(param_count, sizeof(ASTNode **));
        index->root_counts = calloc(param_count, sizeof(size_t));
        index->root_capacities = calloc(param_count, sizeof(size_t));
        if (index->roots_by_param == NULL
            || index->root_counts == NULL
            || index->root_capacities == NULL) {
            function_param_flow_program_point_index_destroy(index);
            free(index);
            store->program_point_index_count--;
            function_param_flow_program_point_hash_disable(store);
            return false;
        }
    }

    body = ast_func_body(function_decl);
    index->dependency_body = body;
    index->dependency_body_id = ast_node_stable_id(body);
    if (body == NULL) {
        index->dependency_roots_ready = true;
        *index_out = index;
        return true;
    }

    if (body->type == AST_BLOCK) {
        index->dependency_root_count = ast_block_statement_count(body);
        if (index->dependency_root_count > SIZE_MAX / sizeof(*index->dependency_roots)) return false;
        index->dependency_roots = calloc(index->dependency_root_count, sizeof(*index->dependency_roots));
        index->dependency_root_ids = calloc(index->dependency_root_count, sizeof(*index->dependency_root_ids));
        if (index->dependency_root_count != 0 && (index->dependency_roots == NULL || index->dependency_root_ids == NULL)) return false;
        for (size_t s = 0; s < ast_block_statement_count(body); s++) {
            ASTNode *statement = ast_block_statement(body, s);
            index->dependency_roots[s] = statement;
            index->dependency_root_ids[s] = ast_node_stable_id(statement);
            index->statement_count++;
            store->indexed_statement_visits++;
            for (size_t p = 0; p < param_count; p++) {
                FuncParam *param = ast_func_param(function_decl, p);
                if (param == NULL || param->name == NULL
                    || !function_param_flow_has_identifier_ref(
                        statement, param->name))
                    continue;
                if (!function_param_flow_program_point_append(
                        index, p, statement)) {
                    store->indexed_program_points -=
                        index->relevant_root_count;
                    function_param_flow_program_point_index_destroy(index);
                    free(index);
                    store->program_point_index_count--;
                    function_param_flow_program_point_hash_disable(store);
                    return false;
                }
                store->indexed_program_points++;
            }
        }
    } else {
        index->dependency_roots = malloc(sizeof(*index->dependency_roots));
        index->dependency_root_ids = malloc(sizeof(*index->dependency_root_ids));
        if (index->dependency_roots == NULL || index->dependency_root_ids == NULL) return false;
        index->dependency_roots[0] = body;
        index->dependency_root_ids[0] = ast_node_stable_id(body);
        index->dependency_root_count = 1;
        index->statement_count = 1;
        store->indexed_statement_visits++;
        for (size_t p = 0; p < param_count; p++) {
            FuncParam *param = ast_func_param(function_decl, p);
            if (param == NULL || param->name == NULL
                || !function_param_flow_has_identifier_ref(body, param->name))
                continue;
            if (!function_param_flow_program_point_append(index, p, body)) {
                store->indexed_program_points -= index->relevant_root_count;
                function_param_flow_program_point_index_destroy(index);
                free(index);
                store->program_point_index_count--;
                function_param_flow_program_point_hash_disable(store);
                return false;
            }
            store->indexed_program_points++;
        }
    }

    if (!function_param_flow_index_claims_snapshot(store->ctx, index, body) ||
        !function_param_flow_locals_record(index, body)) return false;
    index->mutable_output_required = function_param_flow_mutable_output_required(store->ctx, function_decl, index, body);
    index->dependency_roots_ready = true;
    *index_out = index;
    /* Construction reads the live typed generation. Seal the resulting
     * projection once here so downstream owners can distinguish a read of
     * that sealed view from a request to replay its currency memo. */
    return function_param_flow_index_claims_current(store->ctx, index);
}

bool function_param_flow_no_store_call_append(SemanticContext *ctx,
    FunctionParamFlowProgramPointIndex *index, ASTNode *call)
{
    ASTNode *callee = semantic_param_publication_direct_callee(ctx, call);
    bool uses_local = false, uses_forwarded = false;
    bool private_outputs = function_param_flow_private_output_call(
        ctx, index, call, false, true, &uses_local, &uses_forwarded);
    if (callee == NULL ||
        (!semantic_param_publication_routine_no_output_header_ready(ctx, callee) &&
         !private_outputs)) return false;
    for (size_t p = 0; p < ast_call_arg_count(call); p++)
        if (!semantic_param_publication_value(ctx, ast_call_argument(call, p)).ok) return false;
    size_t count = index->no_store_call_count;
    for (size_t e = 0; e < count; e++) if (index->no_store_calls[e] == call) return true;
    if (count == SIZE_MAX / sizeof(ASTNode *)) return false;
    ASTNode **calls = realloc(index->no_store_calls, (count + 1) * sizeof(*calls));
    if (calls == NULL) return false;
    index->no_store_calls = calls;
    calls[count] = call;
    index->no_store_call_count++;
    index->private_local_stores |= uses_local;
    index->contextual_output_required |= uses_forwarded;
    return true;
}

/* The queue is owned by this closure, not an early parameter mask or an index
 * pointer retained across growable table allocation. Cycles close only after
 * every reached header and local store predicate has been checked. */
bool function_param_flow_no_store_graph_replay(FunctionParamFlowSummaryStore *store,
    ASTNode *decl,
    FunctionParamFlowInputCapture capture, void *user)
{
    if (store == NULL || decl == NULL || store->failed) {
        return false;
    }
    uint32_t declaration_id = ast_node_stable_id(decl);
    /* Repeating a refusal cannot grant permission. Its only consumer is the
     * unchanged conservative backing path. Positive set reuse replays every
     * current premise; out-of-solver queries reconstruct the graph. No borrowed
     * index pointer survives closure construction. */
    if (store->solving && store->demand_epoch != 0)
        for (size_t i = 0; i < store->program_point_index_count; i++) {
            FunctionParamFlowProgramPointIndex *index = store->program_point_indexes[i];
            if (index->function_decl == decl && index->function_id == declaration_id &&
                index->failed_no_store_epoch == store->demand_epoch) {
                return false;
            }
        }
    /* The admitted set is a demand-wide union.  It can answer a boolean
     * currency query, but it cannot own an exact input capture for one root:
     * replaying the union would make unrelated routines premises of that
     * root's result fact.  A capture therefore walks the root closure below
     * and records only the members and calls it actually reaches. */
    bool admitted_current = capture == NULL && store->solving &&
        store->demand_epoch != 0 && store->admitted_no_store_count != 0;
    if (admitted_current) {
        if (!function_param_flow_no_store_admitted_current(store, capture, user)) return false;
        size_t ordinal = function_param_flow_program_point_index_find(store, declaration_id);
        if (function_param_flow_no_store_member_admitted(store, ordinal) &&
            store->program_point_indexes[ordinal]->function_decl == decl) return true;
    }
    FunctionParamFlowNoStoreWork *queue = malloc(sizeof(*queue));
    if (queue == NULL) return false;
    queue[0].decl = decl;
    queue[0].private_outputs = false;
    size_t count = 1;
    bool cacheable = true;
    /* Solver work belongs to its current demand. A fresh synchronous currency
     * check outside that solve has its own bounded closure, not the last solve's
     * exhausted counter. Every reached member is still charged below. */
    size_t local_work = 0;
    size_t *work = store->solving ? &store->work_units : &local_work;
    bool closed = true;
    for (size_t at = 0; at < count && closed; at++) {
        ASTNode *current = queue[at].decl;
        bool private_outputs = queue[at].private_outputs;
        if (private_outputs) cacheable = false;
        if (*work >= store->work_budget) {
            closed = false;
            break;
        }
        (*work)++;
        FunctionParamFlowProgramPointIndex *index;
        bool header_current = private_outputs
            ? semantic_param_publication_routine_relation_header_ready(
                store->ctx, current)
            : semantic_param_publication_routine_no_output_header_ready(
                store->ctx, current);
        bool index_current =
            function_param_flow_program_point_index_read_sealed(
                store, current, &index) ||
            function_param_flow_program_point_index_build(
                store, current, &index);
        if (!header_current || !index_current || !index->dependency_roots_ready ||
            index->mutable_output_required ||
            (!private_outputs && index->contextual_output_required)) {
            closed = false;
            break;
        }
        if (capture != NULL &&
            !capture(store->ctx, current, index->claims, NULL, user)) {
            closed = false;
            break;
        }
        for (size_t e = 0; e < index->no_store_call_count; e++) {
            ASTNode *call = index->no_store_calls[e];
            ASTNode *callee = semantic_param_publication_direct_callee(store->ctx, call);
            if (callee == NULL) {
                closed = false;
                break;
            }
            for (size_t p = 0; p < ast_call_arg_count(call); p++)
                if (!semantic_param_publication_value(
                        store->ctx, ast_call_argument(call, p)).ok) {
                    closed = false;
                }
            if (!closed) break;
            if (capture != NULL &&
                !capture(store->ctx, current, NULL, call, user)) {
                closed = false;
                break;
            }
            bool regular_edge =
                semantic_param_publication_routine_no_output_header_ready(
                    store->ctx, callee);
            bool uses_local = false, uses_forwarded = false;
            bool private_edge = !regular_edge &&
                function_param_flow_private_output_call(
                    store->ctx, index, call, true, private_outputs,
                    &uses_local, &uses_forwarded);
            if (!regular_edge && !private_edge) {
                closed = false;
                break;
            }
            if (private_edge) cacheable = false;
            if (admitted_current && regular_edge) {
                size_t ordinal = function_param_flow_program_point_index_find(store, ast_node_stable_id(callee));
                if (function_param_flow_no_store_member_admitted(store, ordinal) &&
                    store->program_point_indexes[ordinal]->function_decl == callee) continue;
            }
            size_t found = 0;
            while (found < count && queue[found].decl != callee) found++;
            if (found != count) {
                /* A globally no-output path is stricter than the contextual
                 * private-output path and therefore wins if both reach the
                 * same routine. */
                if (regular_edge) queue[found].private_outputs = false;
                continue;
            }
            if (count == SIZE_MAX / sizeof(*queue)) { closed = false; break; }
            FunctionParamFlowNoStoreWork *grown = realloc(
                queue, (count + 1) * sizeof(*queue));
            if (grown == NULL) { closed = false; break; }
            queue = grown;
            queue[count].decl = callee;
            queue[count].private_outputs = private_edge;
            count++;
        }
    }
    /* The admitted set is keyed only by routine.  A contextual edge cannot
     * enter it because that would silently turn caller-private storage into a
     * global property of the callee. */
    if (closed && cacheable && store->solving && store->demand_epoch != 0) {
        size_t prior = store->admitted_no_store_count;
        if (count > SIZE_MAX - prior || prior + count > SIZE_MAX / sizeof(size_t)) closed = false;
        else {
            size_t *members = realloc(store->admitted_no_store_indexes, (prior + count) * sizeof(*members));
            if (members == NULL) closed = false;
            else {
                store->admitted_no_store_indexes = members;
                for (size_t m = 0; m < count; m++) {
                    size_t ordinal = function_param_flow_program_point_index_find(
                        store, ast_node_stable_id(queue[m].decl));
                    if (ordinal == SIZE_MAX ||
                        store->program_point_indexes[ordinal]->function_decl !=
                            queue[m].decl) { closed = false; break; }
                    members[prior + m] = ordinal;
                }
                if (closed) {
                    store->admitted_no_store_count = prior + count;
                    for (size_t m = prior; m < prior + count; m++) {
                        FunctionParamFlowProgramPointIndex *index = store->program_point_indexes[members[m]];
                        index->admitted_no_store_epoch = store->demand_epoch;
                        index->admitted_no_store_position = m + 1;
                    }
                }
            }
        }
    }
    free(queue);
    if (!closed && store->solving && store->demand_epoch != 0)
        for (size_t i = 0; i < store->program_point_index_count; i++) {
            FunctionParamFlowProgramPointIndex *index = store->program_point_indexes[i];
            if (index->function_decl == decl && index->function_id == declaration_id) {
                index->failed_no_store_epoch = store->demand_epoch;
                break;
            }
        }
    return closed;
}
