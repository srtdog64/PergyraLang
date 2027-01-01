#include "mir_loop_collection_cleanup_shared.h"
#include "mir_string_result.h"
#include "../../semantic/builtin_kind.h"
static const BorrowRow borrow_rows[] = {
#include "../../semantic/builtin_argument_retention_registry.def"
};
#undef PGY_STDLIB_ARGUMENT_RETENTION
#undef PGY_BUILTIN_ARGUMENT_RETENTION
#undef PGY_RETENTION_ARGUMENT_ANY

/* The exact name/ordinal/arity row is the retention authority for a stdlib or
 * builtin call. Do not re-derive the same fact from its return type: allocating
 * readers such as StringJoin return a String while retaining neither input.
 * Missing rows still fail closed. */
bool mir_builtin_borrows_argument(const char *name, size_t ordinal, size_t arity)
{
    for (size_t row = 0; row < sizeof(borrow_rows) / sizeof(borrow_rows[0]); row++)
        if (strcmp(borrow_rows[row].name, name) == 0 &&
            (borrow_rows[row].argument == SIZE_MAX || borrow_rows[row].argument == ordinal) &&
            (borrow_rows[row].arity == SIZE_MAX || borrow_rows[row].arity == arity)) return true;
    return false;
}

static bool declared_cleanup_argument(const MIRRoutine *caller,
    uint32_t identity, size_t ordinal, size_t arity,
    bool require_string_array, bool allow_value_result)
{
    const MIRProgram *program = caller->program;
    const MIRRoutine *callee = NULL;
    if (program == NULL || program->routine_count > program->routine_capacity ||
        (program->routine_count > 0 && program->routines == NULL)) return false;
    for (size_t r = 0; r < program->routine_count; r++)
        if (program->routines[r].source_syntax_id == identity) {
            if (callee != NULL) return false;
            callee = &program->routines[r];
        }
    if (callee == NULL || callee->hir_routine == NULL || callee->kind != MIR_SCOPE_FUNCTION ||
        callee->is_action_like || callee->owner_name != NULL || !callee->has_signature ||
        callee->generic_param_count != 0 || callee->param_count != arity || ordinal >= arity ||
        callee->param_type_names == NULL || callee->param_type_names[ordinal] == NULL ||
        (require_string_array &&
            strcmp(callee->param_type_names[ordinal], "Array<String>") != 0) ||
        callee->param_abi_facts == NULL ||
        callee->return_type_name == NULL || callee->return_callable_sig.is_callable ||
        !mir_validate_function_param_flow_summaries(callee, NULL)) return false;
    const MIRParamAbiFact *abi = &callee->param_abi_facts[ordinal];
    bool restored_value_result = allow_value_result && require_string_array
        && abi->carriage == MIR_PARAM_CARRIAGE_VALUE_RESULT;
    if ((abi->carriage != MIR_PARAM_CARRIAGE_VALUE
            && abi->carriage != MIR_PARAM_CARRIAGE_READONLY_REF
            && !restored_value_result) ||
        abi->resource_kind != MIR_PARAM_RESOURCE_NONE) return false;
    for (size_t p = 0; p < callee->function_param_flow_summary_count; p++) {
        const MIRFunctionParamFlowSummary *row = &callee->function_param_flow_summaries[p];
        if (row->parameter_index == ordinal) {
            /* Own/async formals have no preservation grant from the producer.
             * A ref formal may hand the borrow through further synchronous
             * ref calls; its ABI still forbids mutation or retention beyond
             * this call. An exact value-result Array formal may read or write
             * only when the summary proves that the descriptor and all
             * elements return to this caller and publishes no outward effect.
             * The loop-local cleanup then keeps the sole retirement
             * responsibility after the call. */
            if (restored_value_result)
                return row->array_preserved
                        == PGY_FUNCTION_PARAM_ARRAY_PRESERVED_ALL
                    && row->mask == SLOT_PARAM_SUMMARY_NONE;
            unsigned allowed = SLOT_PARAM_SUMMARY_READ;
            if (abi->carriage == MIR_PARAM_CARRIAGE_READONLY_REF)
                allowed |= SLOT_PARAM_SUMMARY_CALL_ESCAPE;
            return (!require_string_array ||
                    row->array_preserved ==
                        PGY_FUNCTION_PARAM_ARRAY_PRESERVED_ALL) &&
                (row->mask & ~allowed) == 0;
        }
    }
    return false;
}

static bool declared_argument(const MIRRoutine *caller, uint32_t identity,
    size_t ordinal, size_t arity)
{
    return declared_cleanup_argument(
        caller, identity, ordinal, arity, true, true);
}

static bool local_string_view(const MIRRoutine *r, const MIRInstruction *def,
    const bool *region, const MIRJsonExpressionGraph *g, size_t value);
static bool view_observed(const MIRRoutine *r, const MIRJsonExpressionGraph *g, size_t value)
{
    for (size_t i = value + 1; i < g->count; i++) {
        const MIRJsonExpressionGraphNode *parent = &g->nodes[i];
        if (parent->left != (int)value && parent->right != (int)value) continue;
        if (!strcmp(parent->kind, "equality") || !strcmp(parent->kind, "inequality")) return true;
        return mir_loop_cleanup_borrowed_argument(r, g, value, MAP_STRING_VIEW, NULL, NULL);
    }
    return false;
}

bool mir_loop_cleanup_borrowed_argument(const MIRRoutine *r,
    const MIRJsonExpressionGraph *g, size_t value, MIRLocalUse use,
    const MIRInstruction *definition, const bool *region)
{
    for (size_t p = value + 1; p < g->count; p++) {
        const MIRJsonExpressionGraphNode *arg = &g->nodes[p];
        if (strcmp(arg->kind, "call_argument") != 0 || arg->right != (int)value) continue;
        int call = arg->left;
        size_t ordinal = 0;
        while (call >= 0 && (size_t)call < g->count &&
               strcmp(g->nodes[call].kind, "call_argument") == 0) {
            ordinal++;
            call = g->nodes[call].left;
        }
        if (call < 0 || (size_t)call >= g->count) return false;
        const MIRJsonExpressionGraphNode *node = &g->nodes[call];
        if (strcmp(node->kind, "call") != 0 || strcmp(node->call_target_kind, "direct") != 0 ||
            node->left < 0 || (size_t)node->left >= g->count) return false;
        size_t arity = ordinal + 1;
        for (size_t q = p + 1; q < g->count; q++)
            if (strcmp(g->nodes[q].kind, "call_argument") == 0 && g->nodes[q].left == (int)p) {
                arity++;
                p = q;
            }
        const ASTNode *source = node->source_call;
        unsigned facts = source ? pgy_string_site(r->program->string_lifetime, ast_node_stable_id(source)) : 0;
        if (source && ordinal == 0 && arity == 1 && (facts & PGY_STRING_INDEPENDENT_CLONE) &&
            use != COLLECTION_BORROW) return true;
        if (use == MAP_STRING_VIEW && ordinal == 2 && arity == 3 && (facts & PGY_STRING_MAP_COPY))
            return true;
        if (use == MAP_SCALAR || use == MAP_STRING) {
            if (!node->checked_stdlib_call || ordinal != 0 || !source) return false;
            const char *name = node->call_target_name;
            if (arity == 3 && strcmp(name, "MapSet") == 0) return true;
            if (arity == 2 && strcmp(name, "MapRemove") == 0) return true;
            if (arity == 2 && strcmp(name, "MapGet") == 0)
                return use == MAP_SCALAR || view_observed(r, g, p) ||
                    (definition && source == definition->expr0 &&
                     mir_string_return_map_binding(r, definition) != 0) ||
                    local_string_view(r, definition, region, g, p);
            if (strcmp(name, "MapSize") != 0 && strcmp(name, "MapHas") != 0 &&
                strcmp(name, "MapKeys") != 0) return false;
        }
        if (use == MAP_STRING_VIEW) {
            if (!source || !ast_call_callee(source) || ast_call_callee(source)->type != AST_IDENTIFIER ||
                ast_call_arg_count(source) != arity) return false;
            for (size_t i = 0; i < arity; i++)
                if (ast_call_argument_name(source, i)) return false;
            if (node->call_target_syntax_id)
                return declared_cleanup_argument(r, node->call_target_syntax_id, ordinal, arity, false, false);
            uint32_t builtin;
            if (!ast_call_semantic_callee_builtin_kind(source, &builtin) ||
                (builtin == BUILTIN_NOT_BUILTIN && !node->checked_stdlib_call) ||
                ast_call_semantic_callee_value_binding_id(source) ||
                ast_call_semantic_callee_declared_callable(source)) return false;
        }
        if (node->call_target_syntax_id != 0)
            return declared_argument(
                r, node->call_target_syntax_id, ordinal, arity);
        if (g->nodes[node->left].binding_syntax_id != 0 ||
            g->nodes[node->left].source_binding_syntax_id != 0) return false;
        return mir_builtin_borrows_argument(node->call_target_name, ordinal, arity);
    }
    return false;
}

/* A String MapGet lends storage until the map retires. A named view
 * needs a closed set of readers in the very same iteration. Unknown users,
 * phi joins and outward transfers keep the map alive. */
static bool local_string_view(const MIRRoutine *r, const MIRInstruction *def,
    const bool *region, const MIRJsonExpressionGraph *g, size_t value)
{
    if (!def || !region || value + 1 != g->count || def->kind != MIR_INST_DEF ||
        !def->binding_syntax_id || !def->result_name || !def->ast ||
        def->ast->type != AST_LET_DECL || ast_let_is_mutable(def->ast) ||
        ast_let_is_alias(def->ast) || !def->abi_type_name || strcmp(def->abi_type_name, "String"))
        return false;
    for (size_t b = 0; b < r->block_count; b++) {
        const MIRBasicBlock *block = &r->blocks[b];
        if (!block->is_reachable) continue;
        for (size_t i = 0; i < block->instruction_count; i++) {
            const MIRInstruction *inst = &block->instructions[i];
            bool used = false;
            for (size_t u = 0; u < inst->use_count; ++u)
                used |= inst->uses[u] && !strcmp(inst->uses[u], def->result_name);
            if (!used) continue;
            ASTNode *roots[2];
            if (!region[b] || mir_instruction_source_is_defer_stmt(inst) ||
                !mir_instruction_evaluation_roots(r, inst, roots)) return false;
            bool accounted = false;
            for (size_t e = 0; e < 2; e++) {
                if (!roots[e]) continue;
                MIRJsonExpressionGraph graph = {0};
                bool valid = mir_json_expression_graph_build_for_routine(&graph, roots[e], r) >= 0;
                for (size_t n = 0; valid && n < graph.count; n++) {
                    if (graph.nodes[n].source_binding_syntax_id != def->binding_syntax_id ||
                        strcmp(graph.nodes[n].kind, "leaf")) continue;
                    accounted = true;
                    valid = view_observed(r, &graph, n) ||
                        (inst->kind == MIR_INST_RETURN && mir_immediate_return_binding(r, inst) == def &&
                         mir_string_return_map_binding(r, inst));
                }
                mir_json_expression_graph_dispose(&graph);
                if (!valid) return false;
            }
            if (!accounted) return false;
        }
    }
    return true;
}

/* A checked independent String Clone can retain its result without
 * retaining the indexed element. Require its exact graph and source binding. */
static bool copied_indexed_string_argument(const MIRRoutine *r,
    const MIRJsonExpressionGraph *g, size_t value, size_t index)
{
    const MIRJsonExpressionGraphNode *arg = NULL;
    size_t uses = 0, array_uses = 0;
    for (size_t p = value + 1; p < g->count; p++) {
        const MIRJsonExpressionGraphNode *node = &g->nodes[p];
        if (node->left == (int)value || node->right == (int)value)
            array_uses++;
        if (node->left != (int)index && node->right != (int)index) continue;
        uses++;
        if (strcmp(node->kind, "call_argument") == 0 && node->right == (int)index)
            arg = node;
    }
    if (array_uses != 1 || uses != 1 || !arg || arg->left < 0 ||
        (size_t)arg->left >= g->count)
        return false;
    const MIRJsonExpressionGraphNode *call = &g->nodes[arg->left];
    const ASTNode *source = call->source_call;
    uint32_t builtin;
    if (strcmp(call->kind, "call") != 0 ||
        strcmp(call->call_target_kind, "direct") != 0 ||
        call->call_target_syntax_id != 0 || !source ||
        !ast_call_semantic_callee_builtin_kind(source, &builtin) ||
        builtin != BUILTIN_CLONE || ast_call_semantic_callee_decl_id(source) ||
        ast_call_semantic_callee_declared_callable(source) ||
        ast_call_semantic_callee_value_binding_id(source) ||
        ast_call_arg_count(source) != 1 ||
        !(pgy_string_site(r->program->string_lifetime, ast_node_stable_id(source)) &
          PGY_STRING_INDEPENDENT_CLONE))
        return false;
    const char *type = ast_call_semantic_value_type_name(source);
    const ASTNode *actual = ast_call_argument(source, 0);
    const ASTNode *array = actual && actual->type == AST_ARRAY_ACCESS
        ? ast_array_access_array(actual) : NULL;
    return type && strcmp(type, "String") == 0 && array &&
        array->type == AST_IDENTIFIER &&
        ast_identifier_binding_syntax_id(array) ==
            g->nodes[value].source_binding_syntax_id;
}

/* Array<String> indexing materializes a temporary String descriptor.  It is
 * still a synchronous read when that exact descriptor flows directly into an
 * argument whose retention contract ends with the call.  Any stored, returned,
 * deferred, multiply-used, or otherwise transformed indexed value remains
 * outside this permission. */
static bool borrowed_indexed_argument(const MIRRoutine *r,
    const MIRJsonExpressionGraph *g, size_t value)
{
    size_t index_node = SIZE_MAX;
    size_t matches = 0;

    for (size_t p = value + 1; p < g->count; p++) {
        const MIRJsonExpressionGraphNode *node = &g->nodes[p];
        if (strcmp(node->kind, "index") != 0 || node->left != (int)value)
            continue;
        index_node = p;
        matches++;
    }
    return matches == 1 &&
        (mir_loop_cleanup_borrowed_argument(r, g, index_node, COLLECTION_BORROW, NULL, NULL) ||
         copied_indexed_string_argument(r, g, value, index_node));
}

/* Reading one String element for an immediate Bool comparison does not
 * publish its descriptor. The collection fact fixes the source as this
 * Array<String>; the graph must show one exact index and one scalar consumer.
 * Stored, returned, called, or otherwise transformed indexed values remain
 * outside this permission. */
static bool borrowed_indexed_scalar_observation(
    const MIRJsonExpressionGraph *g, size_t value)
{
    size_t index_node = SIZE_MAX;
    size_t index_count = 0;
    size_t consumer_count = 0;
    bool scalar_consumer = false;

    for (size_t p = value + 1; p < g->count; p++) {
        const MIRJsonExpressionGraphNode *node = &g->nodes[p];
        if (strcmp(node->kind, "index") != 0 || node->left != (int)value)
            continue;
        index_node = p;
        index_count++;
    }
    if (index_count != 1)
        return false;
    for (size_t p = index_node + 1; p < g->count; p++) {
        const MIRJsonExpressionGraphNode *node = &g->nodes[p];
        if (node->left != (int)index_node && node->right != (int)index_node)
            continue;
        consumer_count++;
        scalar_consumer = strcmp(node->kind, "equality") == 0
            || strcmp(node->kind, "inequality") == 0;
    }
    return consumer_count == 1 && scalar_consumer;
}

/* A local nominal carrier may hold one loop-local Array descriptor until the
 * end of the same iteration.  Every use of that carrier must stay in the
 * cleanup region and flow directly to a declared read-only formal.  A ref
 * formal may forward the borrow through other synchronous ref calls; RETURN,
 * channel escape, mutation, field extraction and untyped uses remain
 * fail-closed through the existing per-formal summary. */
static bool readonly_carrier_argument(const MIRRoutine *r,
    const MIRJsonExpressionGraph *g, size_t value)
{
    for (size_t p = value + 1; p < g->count; p++) {
        const MIRJsonExpressionGraphNode *arg = &g->nodes[p];
        if (strcmp(arg->kind, "call_argument") != 0 ||
            arg->right != (int)value)
            continue;
        int call = arg->left;
        size_t ordinal = 0;
        while (call >= 0 && (size_t)call < g->count &&
               strcmp(g->nodes[call].kind, "call_argument") == 0) {
            ordinal++;
            call = g->nodes[call].left;
        }
        if (call < 0 || (size_t)call >= g->count)
            return false;
        const MIRJsonExpressionGraphNode *node = &g->nodes[call];
        if (strcmp(node->kind, "call") != 0 ||
            strcmp(node->call_target_kind, "direct") != 0 ||
            node->call_target_syntax_id == 0)
            return false;
        size_t arity = ordinal + 1;
        for (size_t q = p + 1; q < g->count; q++) {
            if (strcmp(g->nodes[q].kind, "call_argument") == 0 &&
                g->nodes[q].left == (int)p) {
                arity++;
                p = q;
            }
        }
        return declared_cleanup_argument(r, node->call_target_syntax_id,
            ordinal, arity, false, false);
    }
    return false;
}

static bool local_nominal_carrier_uses(const MIRRoutine *r,
    const MIRInstruction *definition, const bool *region)
{
    if (r == NULL || definition == NULL || region == NULL ||
        definition->kind != MIR_INST_DEF || definition->result_name == NULL ||
        definition->binding_syntax_id == 0)
        return false;
    for (size_t b = 0; b < r->block_count; b++) {
        const MIRBasicBlock *block = &r->blocks[b];
        if (!block->is_reachable)
            continue;
        for (size_t i = 0; i < block->instruction_count; i++) {
            const MIRInstruction *inst = &block->instructions[i];
            bool uses_carrier = false;
            for (size_t u = 0; u < inst->use_count; u++)
                uses_carrier |= inst->uses[u] != NULL &&
                    strcmp(inst->uses[u], definition->result_name) == 0;
            if (!uses_carrier)
                continue;
            if (!region[b] || mir_instruction_source_is_defer_stmt(inst))
                return false;
            ASTNode *roots[2];
            if (!mir_instruction_evaluation_roots(r, inst, roots))
                return false;
            bool accounted = false;
            for (size_t e = 0; e < 2; e++) {
                if (roots[e] == NULL)
                    continue;
                MIRJsonExpressionGraph graph = {0};
                bool valid = mir_json_expression_graph_build_for_routine(
                    &graph, roots[e], r) >= 0;
                for (size_t n = 0; valid && n < graph.count; n++) {
                    if (strcmp(graph.nodes[n].kind, "leaf") != 0 ||
                        graph.nodes[n].source_binding_syntax_id !=
                            definition->binding_syntax_id)
                        continue;
                    if (accounted || !readonly_carrier_argument(r, &graph, n))
                        valid = false;
                    else
                        accounted = true;
                }
                mir_json_expression_graph_dispose(&graph);
                if (!valid)
                    return false;
            }
            if (!accounted)
                return false;
        }
    }
    return true;
}

static bool nominal_constructor_target(const MIRRoutine *r,
    const MIRJsonExpressionGraphNode *call)
{
    if (r == NULL || r->program == NULL || call == NULL ||
        strcmp(call->kind, "call") != 0 ||
        strcmp(call->call_target_kind, "direct") != 0 ||
        call->call_target_syntax_id == 0 || r->program->types == NULL)
        return false;
    size_t matches = 0;
    for (size_t i = 0; i < r->program->type_count; i++) {
        const ASTNode *type = r->program->types[i];
        if (type == NULL ||
            ast_node_stable_id(type) != call->call_target_syntax_id)
            continue;
        if (++matches != 1 || type->type != AST_CLASS_DECL ||
            ast_class_nominal_kind(type) != NOMINAL_DECL_STRUCT)
            return false;
    }
    return matches == 1;
}

static bool local_nominal_carrier_argument(const MIRRoutine *r,
    const MIRInstruction *definition, const MIRJsonExpressionGraph *g,
    size_t value, const bool *region)
{
    if (definition == NULL || definition->kind != MIR_INST_DEF ||
        definition->result_name == NULL || definition->binding_syntax_id == 0)
        return false;
    for (size_t p = value + 1; p < g->count; p++) {
        const MIRJsonExpressionGraphNode *arg = &g->nodes[p];
        if (strcmp(arg->kind, "call_argument") != 0 ||
            arg->right != (int)value || arg->left < 0 ||
            (size_t)arg->left >= g->count)
            continue;
        int call_index = arg->left;
        while (call_index >= 0 && (size_t)call_index < g->count &&
               strcmp(g->nodes[call_index].kind, "call_argument") == 0)
            call_index = g->nodes[call_index].left;
        if (call_index < 0 || (size_t)call_index >= g->count)
            return false;
        const MIRJsonExpressionGraphNode *call = &g->nodes[call_index];
        return nominal_constructor_target(r, call) &&
            local_nominal_carrier_uses(r, definition, region);
    }
    return false;
}

bool mir_loop_cleanup_dominates(const HIRRoutine *hir, size_t dom, size_t block)
{
    for (size_t fuel = 0; fuel < hir->cfg.block_count; fuel++) {
        if (block == dom) return true;
        if (block >= hir->cfg.block_count || !hir->cfg.blocks[block].has_immediate_dominator) return false;
        size_t next = hir->cfg.blocks[block].immediate_dominator;
        if (next == block) return false;
        block = next;
    }
    return false;
}

bool mir_loop_cleanup_private_uses(const MIRRoutine *r, uint32_t binding, const char *value, const bool *region,
    bool owned_elements, uint32_t *kind)
{
    bool owned = owned_elements, borrowed = false;
    for (size_t b = 0; b < r->block_count; b++) {
        const MIRBasicBlock *block = &r->blocks[b];
        if (!block->is_reachable) continue;
        for (size_t i = 0; i < block->instruction_count; i++) {
            const MIRInstruction *inst = &block->instructions[i];
            if (inst->kind == MIR_INST_CLEANUP_EDGE) continue;
            if (inst->has_collection_ownership_receipt &&
                inst->collection_ownership_receiver_binding_id == binding) {
                if (inst->collection_ownership_effect_kind == PGY_COLLECTION_EFFECT_DROP) return false;
                owned |= inst->collection_ownership_effect_kind ==
                        PGY_COLLECTION_EFFECT_OWNED_STRING_PUSH
                    || inst->collection_ownership_effect_kind ==
                        PGY_COLLECTION_EFFECT_OWNED_STRING_SET
                    || inst->collection_ownership_effect_kind ==
                        PGY_COLLECTION_EFFECT_OWNED_STRING_POP;
                borrowed |= inst->collection_ownership_effect_kind == PGY_COLLECTION_EFFECT_SHALLOW_MUTATION;
            }
            ASTNode *roots[2];
            if (!mir_instruction_evaluation_roots(r, inst, roots)) return false;
            bool source_use = false;
            for (size_t e = 0; e < 2; e++) {
                if (roots[e] == NULL) continue;
                MIRJsonExpressionGraph graph = {0};
                bool valid = mir_json_expression_graph_build_for_routine(&graph, roots[e], r) >= 0;
                for (size_t n = 0; valid && n < graph.count; n++)
                    if (strcmp(graph.nodes[n].kind, "leaf") == 0 &&
                        graph.nodes[n].source_binding_syntax_id == binding) {
                        source_use = true;
                        if (!region[b] || mir_instruction_source_is_defer_stmt(inst) ||
                            (!mir_loop_cleanup_borrowed_argument(r, &graph, n, COLLECTION_BORROW, NULL, NULL) &&
                             !mir_local_array_store(r, inst, binding) &&
                             !borrowed_indexed_argument(r, &graph, n) &&
                             !borrowed_indexed_scalar_observation(&graph, n) &&
                             !local_nominal_carrier_argument(
                                 r, inst, &graph, n, region))) {
                            valid = false;
                        }
                    }
                mir_json_expression_graph_dispose(&graph);
                if (!valid) return false;
            }
            for (size_t u = 0; u < inst->use_count; u++)
                if (inst->uses[u] != NULL && strcmp(inst->uses[u], value) == 0 && !source_use)
                    return false;
        }
    }
    if (owned && borrowed) return false;
    *kind = owned ? 2u : 1u;
    return true;
}
