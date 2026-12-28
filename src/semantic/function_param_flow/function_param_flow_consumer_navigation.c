#include "function_param_flow_consumer_navigation_shared.h"

static bool function_param_flow_nonlocal_read(SemanticContext *ctx, ASTNode *routine,
    size_t ordinal, const FunctionParamNonlocalRead *previous);

/* This is a root non-injection proof, not a storage, element or source0 grant.
 * Mutable copies are refused rather than reconstructed as an alias analysis. */
static bool function_param_flow_nonlocal_call(SemanticContext *ctx, ASTNode *routine,
    ASTNode *call, ASTNode *argument, FunctionParamNonlocalRead *active)
{
    if (!semantic_param_publication_checked_call(ctx, call)) return false;
    if (active->direct_only &&
        semantic_param_publication_value(ctx, call).type == TYPE_STRING) return false;
    SemanticPublishedValue value = semantic_param_publication_value(ctx, argument);
    bool leaf = value.ok && !value.meta && (type_equals(value.type, TYPE_STRING) ||
        semantic_param_publication_value_is_physical_scalar(ctx, argument));
    ASTNode *receiver = NULL;
    ASTNode *selected = semantic_param_publication_direct_callee(ctx, call);
    if (selected != NULL && !semantic_param_publication_instance_receiver(ctx, call, &receiver)) return false;
    if (receiver == argument) {
        ASTNode *callee = semantic_param_publication_direct_callee(ctx, call);
        return callee != NULL && function_param_flow_navigation_result_shape(ctx, call, NULL) &&
            function_param_flow_nonlocal_read(ctx, callee, 0, active);
    }
    for (size_t a = 0; a < ast_call_arg_count(call); a++) {
        if (ast_call_argument(call, a) != argument) continue;
        if (!semantic_param_publication_checked_argument(ctx, call, a)) return false;
        if (a == 1 && leaf && semantic_param_publication_private_array_push(ctx, call, routine)) {
            if (active->direct_only) return false;
            active->saw_private_array_push = true;
            return true;
        }
        ASTNode *target = ast_call_callee(call);
        if (a == 0 && ast_call_arg_count(call) == 1 && target != NULL &&
            target->type == AST_IDENTIFIER &&
            ast_identifier_name(target) != NULL && strcmp(ast_identifier_name(target), "ArrayLength") == 0 &&
            semantic_stdlib_array_argument_preserves_elements(call, a, ctx)) return true;
        if (leaf && type_equals(value.type, TYPE_STRING) &&
            semantic_param_publication_string_argument_read_only(ctx, call, a)) return true;
        ASTNode *callee = semantic_param_publication_direct_callee(ctx, call);
        size_t formal = SIZE_MAX;
        bool independent_array = false;
        if (callee == NULL || !function_param_flow_navigation_result_shape(ctx, call, &independent_array) ||
            !semantic_param_publication_formal_for_actual(ctx, call, a, &formal)) return false;
        if (independent_array && semantic_param_publication_value_is_physical_scalar(ctx, argument))
            return function_param_flow_nonlocal_physical_input_current(ctx, call, a);
        return function_param_flow_nonlocal_read(ctx, callee, formal, active);
    }
    return false;
}

static bool function_param_flow_nonlocal_read(SemanticContext *ctx, ASTNode *routine,
    size_t ordinal, const FunctionParamNonlocalRead *previous)
{
    FunctionParamFlowSummaryStore *store = ctx->function_param_flow_summaries;
    if (routine == NULL || routine->type != AST_FUNC_DECL ||
        !semantic_param_publication_routine_inputs_current(ctx, routine, true)) return false;
    FuncParam *formal = ast_func_param(routine, ordinal);
    uint32_t binding = formal == NULL ? 0 : ast_func_param_stable_id(formal);
    if (binding == 0) return false;
    for (const FunctionParamNonlocalRead *p = previous; p != NULL; p = p->previous)
        if (p->routine == routine && p->ordinal == ordinal) return false;
    bool complete = false;
    size_t entry_at = SIZE_MAX;
    for (size_t e = 0; e < store->count; e++) {
        const FunctionParamFlowSummaryEntry *entry = &store->entries[e];
        if (entry->function_decl == routine && entry->function_id == ast_node_stable_id(routine) &&
            entry->param_index == ordinal) {
            complete = entry->state == FUNCTION_PARAM_FLOW_COMPLETE && !entry->analysis_unsupported &&
                (entry->mask & ~(SLOT_PARAM_SUMMARY_READ |
                    SLOT_PARAM_SUMMARY_RETURN_ESCAPE |
                    SLOT_PARAM_SUMMARY_CALL_ESCAPE |
                    SLOT_PARAM_SUMMARY_CHANNEL_ESCAPE)) == 0;
            entry_at = e;
            break;
        }
    }
    unsigned outward_effects = SLOT_PARAM_SUMMARY_NONE;
    if (!complete ||
        !function_param_flow_entry_outward_effects_current(store, entry_at,
            &outward_effects) ||
        (outward_effects & (SLOT_PARAM_SUMMARY_CALL_ESCAPE |
            SLOT_PARAM_SUMMARY_CHANNEL_ESCAPE)) != 0 ||
        !function_param_flow_no_store_graph(store, routine)) return false;
    FunctionParamFlowProgramPointIndex *index = NULL;
    for (size_t i = 0; i < store->program_point_index_count; i++)
        if (store->program_point_indexes[i]->function_decl == routine &&
            store->program_point_indexes[i]->function_id == ast_node_stable_id(routine))
            index = store->program_point_indexes[i];
    if (index == NULL || !function_param_flow_index_roots_current(index) ||
        !function_param_flow_index_claims_current(ctx, index)) return false;
    /* Alias provenance remains owned by the completed normal backing frame.
     * Without it, no local String copy can be declared unrelated to this input. */
    if (!function_param_flow_backing_rows_current(store, routine)) return false;
    index = NULL;
    for (size_t i = 0; i < store->program_point_index_count; i++)
        if (store->program_point_indexes[i]->function_decl == routine)
            index = store->program_point_indexes[i];
    if (index == NULL) return false;
    const FunctionParamFlowIndexClaims *claims = index->claims;
    const FunctionParamFlowBackingFact *frame = index->backing_frames != NULL &&
        ordinal < index->backing_frame_count ? index->backing_frames[ordinal] : NULL;
    bool direct_only = frame == NULL;
    if (direct_only && (entry_at >= store->count ||
        !function_param_flow_physical_result_header_current(ctx, routine) ||
        !function_param_flow_output_current(store, entry_at, false))) return false;
    if (frame != NULL && (frame->epoch == 0 || !frame->complete || frame->building || frame->pending || frame->analysis_unsupported ||
        frame->input_ordinal != ordinal || frame->input_id != binding || frame->claims != claims ||
        frame->origin_count != 1 || frame->origin_words != 1)) return false;
    FunctionParamNonlocalRead active = {routine, ordinal, direct_only, false, previous};
    for (size_t p = 0; p < claims->count; p++) {
        const FunctionParamFlowIndexClaim *parent = &claims->rows[p];
        if (direct_only && parent->private_array_push) return false;
        if (direct_only && parent->shape == AST_CALL && parent->value_type == TYPE_STRING) return false;
        if (direct_only && (parent->shape == AST_LET_DECL || parent->shape == AST_ASSIGNMENT)) {
            ASTNode *value = parent->shape == AST_LET_DECL ? ast_let_initializer(parent->node) :
                ast_assignment_value(parent->node);
            if (semantic_param_publication_value(ctx, value).type == TYPE_STRING) return false;
        }
        for (size_t c = 0; c < parent->child_count; c++) {
            ASTNode *child = parent->children[c], *caller = NULL, *root = NULL;
            if (child == NULL || (child->type != AST_IDENTIFIER && child->type != AST_MEMBER_ACCESS &&
                child->type != AST_ARRAY_ACCESS)) continue;
            bool path = semantic_param_publication_projection_root_current(ctx, child, &caller, &root);
            if (!path) {
                if (child->type == AST_IDENTIFIER && ast_identifier_binding_syntax_id(child) == binding)
                    return false;
                continue;
            }
            uint32_t root_binding = ast_identifier_binding_syntax_id(root);
            if (caller != routine) {
                if (root_binding == binding) return false;
                continue;
            }
            bool related = root_binding == binding;
            SemanticPublishedValue root_value = semantic_param_publication_value(ctx, root);
            if (!related && frame != NULL && root_value.ok && !root_value.meta &&
                (type_equals(root_value.type, TYPE_STRING) ||
                 semantic_param_publication_value_is_physical_scalar(ctx, root)))
                for (size_t b = 0; b < frame->binding_count; b++)
                    if (frame->bindings[b].binding == root_binding && frame->bindings[b].origins != NULL &&
                        (frame->bindings[b].origins[0] & UINT64_C(1)) != 0) related = true;
            if (!related) continue;
            SemanticPublishedValue value = semantic_param_publication_value(ctx, child);
            bool leaf = value.ok && !value.meta && (type_equals(value.type, TYPE_STRING) ||
                semantic_param_publication_value_is_physical_scalar(ctx, child));
            ASTNode *node = parent->node;
            if ((node->type == AST_MEMBER_ACCESS && ast_member_object(node) == child) ||
                (node->type == AST_ARRAY_ACCESS && ast_array_access_array(node) == child)) {
                ASTNode *next_caller = NULL, *next_root = NULL;
                if (!semantic_param_publication_projection_root_current(ctx, node, &next_caller, &next_root) ||
                    next_caller != routine || next_root != root) return false;
                continue;
            }
            if (node->type == AST_CALL) {
                if (!function_param_flow_nonlocal_call(ctx, routine, node, child, &active)) return false;
                continue;
            }
            if (!leaf) return false;
            switch (node->type) {
            case AST_LET_DECL:
                if (ast_let_is_alias(node)) return false;
                break;
            case AST_ASSIGNMENT:
                if (ast_assignment_target(node) == child) return false;
                break;
            case AST_UNARY:
                if (ast_unary_operator(node).type != TOKEN_NOT &&
                    ast_unary_operator(node).type != TOKEN_MINUS &&
                    ast_unary_operator(node).type != TOKEN_PLUS) return false;
                break;
            case AST_RETURN: case AST_BINARY: case AST_CAST: case AST_TYPE_TEST:
            case AST_IF_STMT: case AST_WHILE_LOOP: case AST_FOR_LOOP:
            case AST_ARRAY_ACCESS: case AST_ARRAY_LITERAL: case AST_TUPLE_LITERAL:
                break;
            default: return false;
            }
        }
    }
    if (active.saw_private_array_push && (frame == NULL || !frame->private_stores_closed)) return false;
    if (!function_param_flow_no_store_graph(store, routine)) return false;
    index = NULL;
    for (size_t i = 0; i < store->program_point_index_count; i++)
        if (store->program_point_indexes[i]->function_decl == routine)
            index = store->program_point_indexes[i];
    return index != NULL && function_param_flow_index_claims_current(ctx, index);
}

bool function_param_flow_nonlocal_input_current(SemanticContext *ctx,
    ASTNode *routine, size_t formal_ordinal)
{
    return ctx != NULL && !ctx->has_error && semantic_param_publication_inputs_ready(ctx) &&
        ctx->function_param_flow_summaries != NULL && !ctx->function_param_flow_summaries->failed &&
        !ctx->function_param_flow_summaries->solving &&
        function_param_flow_nonlocal_read(ctx, routine, formal_ordinal, NULL);
}

bool function_param_flow_place_path_current(SemanticContext *ctx,
    ASTNode *routine, const ASTNode *place, uint32_t binding,
    FunctionParamFlowResultPath *path)
{
    if (path != NULL) memset(path, 0, sizeof(*path));
    if (ctx == NULL || routine == NULL || place == NULL || binding == 0 ||
        path == NULL) return false;
    const ASTNode *at = place;
    uint32_t reverse[FUNCTION_PARAM_FLOW_RESULT_PATH_LIMIT];
    size_t count = 0;
    while (at != NULL && at->type == AST_MEMBER_ACCESS) {
        ASTNode *published_caller = NULL, *receiver = NULL, *root = NULL;
        SemanticPublishedSelectedField selected = {0};
        if (count == FUNCTION_PARAM_FLOW_RESULT_PATH_LIMIT ||
            !semantic_param_publication_member_projection_field_current(ctx,
                at, &published_caller, &receiver, &root, &selected) ||
            published_caller != routine || selected.field_id == 0 ||
            receiver == NULL || root == NULL) return false;
        reverse[count++] = selected.field_id;
        at = receiver;
    }
    if (at == NULL || at->type != AST_IDENTIFIER ||
        semantic_param_publication_binding(ctx, at) != binding) return false;
    ASTNode *published_caller = NULL, *root = NULL;
    if (!semantic_param_publication_projection_root_current(ctx, place,
            &published_caller, &root) || published_caller != routine ||
        root != at) return false;
    path->present = true;
    path->count = count;
    for (size_t i = 0; i < count; i++)
        path->fields[i] = reverse[count - i - 1];
    return true;
}

bool function_param_flow_value_backing_formal_current(SemanticContext *ctx,
    ASTNode *routine, const ASTNode *value, size_t *formal_ordinal)
{
    if (formal_ordinal != NULL) *formal_ordinal = SIZE_MAX;
    /* A prior diagnostic does not retire the sealed typed generation. Every
     * frame, claim and identity below must still replay as current. */
    if (ctx == NULL || routine == NULL ||
        routine->type != AST_FUNC_DECL || value == NULL ||
        formal_ordinal == NULL ||
        !semantic_param_publication_inputs_ready(ctx) ||
        !semantic_param_publication_routine_inputs_current(ctx, routine, true))
        return false;
    FunctionParamFlowSummaryStore *store = ctx->function_param_flow_summaries;
    FunctionParamFlowProgramPointIndex *index = NULL;
    if (store == NULL || store->failed || store->solving ||
        store->validating_current ||
        !function_param_flow_backing_rows_current(store, routine) ||
        !function_param_flow_program_point_index_build(store, routine, &index) ||
        index == NULL)
        return false;
    ASTNode *value_caller = NULL, *value_root = NULL;
    uint32_t binding = 0;
    if (semantic_param_publication_projection_root_current(ctx, value,
            &value_caller, &value_root) && value_caller == routine &&
        value_root != NULL && value_root->type == AST_IDENTIFIER)
        binding = semantic_param_publication_binding(ctx, value_root);
    if (binding == 0) return false;
    bool local = false;
    for (size_t i = 0; i < index->local_count; i++)
        if (index->local_ids[i] == binding && index->local_definitions[i] != NULL &&
            ast_node_stable_id(index->local_definitions[i]) == binding) {
            if (local) return false;
            local = true;
        }
    if (!local) return false;
    bool matched = false;
    for (size_t p = 0; p < ast_func_param_count(routine); p++) {
        FuncParam *formal = ast_func_param(routine, p);
        if (formal == NULL ||
            index->backing_frames == NULL || p >= index->backing_frame_count)
            continue;
        const FunctionParamFlowBackingFact *frame = index->backing_frames[p];
        if (frame == NULL) continue;
        if (frame->epoch == 0 || !frame->complete || frame->building ||
            frame->pending || frame->analysis_unsupported ||
            frame->input_ordinal != p || frame->input_id == 0 ||
            frame->input_id != ast_func_param_stable_id(formal) ||
            frame->origin_count != 1 || frame->origin_words != 1 ||
            frame->claims != index->claims)
            return false;

        if (value->type == AST_IDENTIFIER) {
            const FunctionParamFlowBackingBinding *found = NULL;
            for (size_t b = 0; b < frame->binding_count; b++)
                if (frame->bindings[b].binding == binding) {
                    if (found != NULL) return false;
                    found = &frame->bindings[b];
                }
            if (found != NULL && found->local && found->origins != NULL &&
                (found->origins[0] & UINT64_C(1)) != 0) {
                if (matched) return false;
                matched = true;
                *formal_ordinal = p;
            }
            continue;
        }

        uint32_t value_id = ast_node_stable_id(value);
        const FunctionParamFlowBackingNode *found = NULL;
        for (size_t n = 0; value_id != 0 && n < frame->node_count; n++)
            if (frame->nodes[n].node == value && frame->nodes[n].id == value_id) {
                if (found != NULL) return false;
                found = &frame->nodes[n];
            }
        bool carries = found != NULL && found->origins != NULL &&
            (found->origins[0] & UINT64_C(1)) != 0;
        if (found == NULL) {
            FunctionParamFlowResultPath carrier_path, value_path;
            bool carrier_current =
                function_param_flow_backing_binding_path_current(store,
                    routine, (FunctionParamFlowBackingFact *)frame, binding,
                    NULL, NULL, &carrier_path);
            bool value_current = function_param_flow_place_path_current(ctx,
                routine, value, binding, &value_path);
            carries = carrier_current && carrier_path.present && value_current &&
                value_path.present && value_path.count <= carrier_path.count;
            for (size_t i = 0; carries && i < value_path.count; i++)
                carries = value_path.fields[i] == carrier_path.fields[i];
        }
        if (carries) {
            if (matched) return false;
            matched = true;
            *formal_ordinal = p;
        }
    }
    return matched;
}

bool function_param_flow_value_borrows_ref_formal_current(SemanticContext *ctx,
    ASTNode *routine, const ASTNode *value)
{
    /* A negative answer needs no backing replay when the declared
     * signature cannot supply a ref origin. A candidate still needs
     * uniqueness across every formal, including non-ref formals. */
    if (routine == NULL || routine->type != AST_FUNC_DECL) return false;
    size_t count = ast_func_param_count(routine);
    size_t i = 0;
    for (; i < count; i++) {
        const FuncParam *formal = ast_func_param(routine, i);
        if (formal != NULL && formal->mode == PARAM_MODE_REF) break;
    }
    if (i == count) return false;
    size_t formal_ordinal = SIZE_MAX;
    return function_param_flow_value_backing_formal_current(ctx, routine,
            value, &formal_ordinal) &&
        formal_ordinal < ast_func_param_count(routine) &&
        ast_func_param(routine, formal_ordinal) != NULL &&
        ast_func_param(routine, formal_ordinal)->mode == PARAM_MODE_REF;
}

const ASTNode *function_param_flow_local_ref_carrier_copy_source_current(
    SemanticContext *ctx, ASTNode *routine, const ASTNode *value)
{
    if (value == NULL || value->type != AST_IDENTIFIER ||
        !function_param_flow_value_borrows_ref_formal_current(
            ctx, routine, value))
        return NULL;
    FunctionParamFlowSummaryStore *store = ctx->function_param_flow_summaries;
    FunctionParamFlowProgramPointIndex *index = NULL;
    if (store == NULL || store->failed || store->solving ||
        store->validating_current ||
        !function_param_flow_program_point_index_build(store, routine, &index) ||
        index == NULL)
        return NULL;
    uint32_t binding = semantic_param_publication_binding(ctx, value);
    const ASTNode *definition = NULL;
    for (size_t i = 0; i < index->local_count; i++) {
        ASTNode *candidate = index->local_definitions[i];
        if (index->local_ids[i] != binding || candidate == NULL ||
            candidate->type != AST_LET_DECL ||
            ast_node_stable_id(candidate) != binding)
            continue;
        if (definition != NULL || ast_let_is_mutable(candidate) ||
            ast_let_is_alias(candidate))
            return NULL;
        definition = candidate;
    }
    return definition != NULL ? ast_let_initializer(definition) : NULL;
}

void function_param_flow_result_path_clear(FunctionParamFlowResultPath *path)
{
    if (path != NULL) memset(path, 0, sizeof(*path));
}

bool function_param_flow_result_path_valid(
    const FunctionParamFlowResultPath *path)
{
    if (path == NULL || path->count > FUNCTION_PARAM_FLOW_RESULT_PATH_LIMIT ||
        path->branch_count > FUNCTION_PARAM_FLOW_RESULT_BRANCH_LIMIT)
        return false;
    if (!path->present)
        return path->count == 0 && path->branch_count == 0;
    for (size_t i = 0; i < path->count; i++)
        if (path->fields[i] == 0) return false;
    for (size_t i = 0; i < path->branch_count; i++) {
        if (path->branch_fields[i] == 0 ||
            (i != 0 && path->branch_fields[i - 1] >=
                path->branch_fields[i]))
            return false;
    }
    return true;
}

bool function_param_flow_result_path_equal(const FunctionParamFlowResultPath *left,
    const FunctionParamFlowResultPath *right)
{
    if (left == NULL || right == NULL || left->present != right->present ||
        left->count != right->count ||
        left->branch_count != right->branch_count) return false;
    for (size_t i = 0; i < left->count; i++)
        if (left->fields[i] != right->fields[i]) return false;
    for (size_t i = 0; i < left->branch_count; i++)
        if (left->branch_fields[i] != right->branch_fields[i]) return false;
    return true;
}

/* Add one immediate subtree below the current prefix. The branch set is
 * canonical and sorted so fixed-point equality is independent of visit
 * order. If it exceeds the bounded representation, collapse to the whole
 * prefix: that loses precision but cannot hide an origin. */
static bool result_path_add_branch(FunctionParamFlowResultPath *path,
    uint32_t field)
{
    if (path == NULL || field == 0 || !path->present) return false;
    size_t at = 0;
    while (at < path->branch_count && path->branch_fields[at] < field) at++;
    if (at < path->branch_count && path->branch_fields[at] == field)
        return true;
    if (path->branch_count == FUNCTION_PARAM_FLOW_RESULT_BRANCH_LIMIT) {
        memset(path->branch_fields, 0, sizeof(path->branch_fields));
        path->branch_count = 0;
        return true;
    }
    if (at < path->branch_count)
        memmove(&path->branch_fields[at + 1], &path->branch_fields[at],
            (path->branch_count - at) * sizeof(*path->branch_fields));
    path->branch_fields[at] = field;
    path->branch_count++;
    return true;
}

bool result_path_contributes_whole_prefix(
    const FunctionParamFlowResultPath *path, size_t prefix_count)
{
    return path->count == prefix_count && path->branch_count == 0;
}

bool result_path_add_below_prefix(FunctionParamFlowResultPath *result,
    const FunctionParamFlowResultPath *source, size_t prefix_count)
{
    if (source->count > prefix_count)
        return result_path_add_branch(result, source->fields[prefix_count]);
    for (size_t i = 0; i < source->branch_count; i++) {
        if (!result_path_add_branch(result, source->branch_fields[i]))
            return false;
        if (result->branch_count == 0) return true;
    }
    return true;
}
