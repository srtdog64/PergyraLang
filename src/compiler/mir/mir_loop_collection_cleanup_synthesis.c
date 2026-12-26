#include "mir_loop_collection_cleanup_shared.h"
#include "mir_branch_collection_transitions_shared.h"
#include "mir_resource_runtime_population.h"
#include "mir_string_result.h"

static bool uses_value(const MIRInstruction *inst, const char *value)
{
    for (size_t u = 0; u < inst->use_count; u++)
        if (inst->uses[u] != NULL && strcmp(inst->uses[u], value) == 0) return true;
    return false;
}

static const MIRInstruction *unique_definition(const MIRRoutine *r,
    uint32_t binding, size_t *birth)
{
    const MIRInstruction *found = NULL;
    if (binding == 0) return NULL;
    for (size_t b = 0; b < r->block_count; b++)
        for (size_t i = 0; i < r->blocks[b].instruction_count; i++) {
            const MIRInstruction *inst = &r->blocks[b].instructions[i];
            if (inst->kind != MIR_INST_DEF || inst->binding_syntax_id != binding) continue;
            if (found != NULL) return NULL;
            found = inst;
            *birth = b;
        }
    return found;
}

/* Only the canonical typed Array.Slice operation creates an alias here.
 * Source spelling is never an origin: the receiver must carry the owner's
 * binding ID, and the result must have the corresponding admitted Slice ABI. */
static bool scalar_slice_origin(const MIRJsonExpressionGraph *g, int root,
    uint32_t binding)
{
    size_t arity = 0;
    while (root >= 0 && (size_t)root < g->count &&
        strcmp(g->nodes[root].kind, "call_argument") == 0) {
        arity++;
        root = g->nodes[root].left;
    }
    if (arity != 2 || root < 0 || (size_t)root >= g->count) return false;
    const MIRJsonExpressionGraphNode *call = &g->nodes[root];
    if (strcmp(call->kind, "call") != 0 ||
        strcmp(call->call_target_kind, "member") != 0 ||
        strcmp(call->call_target_name, "Slice") != 0 ||
        call->call_target_syntax_id != 0 || call->left < 0 ||
        (size_t)call->left >= g->count) return false;
    const MIRJsonExpressionGraphNode *member = &g->nodes[call->left];
    return strcmp(member->kind, "member_access") == 0 && member->left >= 0 &&
        (size_t)member->left < g->count &&
        strcmp(g->nodes[member->left].kind, "leaf") == 0 &&
        g->nodes[member->left].source_binding_syntax_id == binding;
}

static bool scalar_private_uses(const MIRRoutine *r, uint32_t binding,
    const char *value, const char *type, const bool *region, bool scalar_map, bool transfers)
{
    const MIRResourceRuntimeRow *abi = scalar_map ?
        mir_abi_resource_runtime_row_for_type_name(type, "ReleaseStorage") : NULL;
    MIRLocalUse use = abi && !strcmp(abi->call_shape, "owned_string_map_ptr_to_void")
        ? MAP_STRING : MAP_SCALAR;
    ScalarView *views = calloc(scalar_map ? 1 : r->source_local_type_count + 1, sizeof(*views));
    if (views == NULL) return false;
    size_t count = 1;
    views[0] = (ScalarView){binding, value};
    bool valid = true;
    for (size_t l = 0; !scalar_map && valid && l < r->source_local_type_count; l++) {
        const MIRSourceLocalType *local = &r->source_local_types[l];
        if (local->type_name == NULL || strncmp(local->type_name, "Slice<", 6) != 0 ||
            strcmp(local->type_name + 5, type + 5) != 0) continue;
        size_t birth = SIZE_MAX;
        const MIRInstruction *def = unique_definition(r, local->binding_syntax_id, &birth);
        if (def == NULL || !uses_value(def, value)) continue;
        MIRJsonExpressionGraph g = {0};
        int root = mir_json_expression_graph_build_for_routine(&g, def->expr0, r);
        valid = region[birth] && def->result_name != NULL &&
            def->abi_type_name != NULL && strcmp(def->abi_type_name, local->type_name) == 0 &&
            scalar_slice_origin(&g, root, binding);
        mir_json_expression_graph_dispose(&g);
        if (valid) views[count++] = (ScalarView){local->binding_syntax_id, def->result_name};
    }
    for (size_t b = 0; valid && b < r->block_count; b++) {
        const MIRBasicBlock *block = &r->blocks[b];
        if (!block->is_reachable) continue;
        for (size_t i = 0; valid && i < block->instruction_count; i++) {
            const MIRInstruction *inst = &block->instructions[i];
            if (inst->kind == MIR_INST_CLEANUP_EDGE) continue;
            bool relevant = false;
            for (size_t v = 0; v < count; v++) relevant |= uses_value(inst, views[v].value);
            if (!relevant) continue;
            if (!region[b] || mir_instruction_source_is_defer_stmt(inst)) { valid = false; break; }
            /* The producer proof checks every reachable return separately. */
            if (transfers && inst->kind == MIR_INST_RETURN) continue;
            ASTNode *roots[2];
            if (!mir_instruction_evaluation_roots(r, inst, roots)) { valid = false; break; }
            bool *seen = calloc(count, sizeof(*seen));
            if (seen == NULL) { valid = false; break; }
            for (size_t e = 0; valid && e < 2; e++) {
                if (roots[e] == NULL) continue;
                MIRJsonExpressionGraph g = {0};
                int root = mir_json_expression_graph_build_for_routine(&g, roots[e], r);
                valid = root >= 0;
                for (size_t n = 0; valid && n < g.count; n++) {
                    if (strcmp(g.nodes[n].kind, "leaf") != 0) continue;
                    for (size_t v = 0; valid && v < count; v++) {
                        if (g.nodes[n].source_binding_syntax_id != views[v].binding) continue;
                        seen[v] = true;
                        size_t consumers = 0;
                        bool indexed = false;
                        for (size_t p = n + 1; p < g.count; p++)
                            if (g.nodes[p].left == (int)n || g.nodes[p].right == (int)n) {
                                consumers++;
                                indexed = strcmp(g.nodes[p].kind, "index") == 0 &&
                                    g.nodes[p].left == (int)n;
                            }
                        if (scalar_map) {
                            valid = consumers == 1 && mir_loop_cleanup_borrowed_argument(r, &g, n, use, inst, region);
                            continue;
                        }
                        bool slice_birth = false;
                        for (size_t a = 1; a < count; a++)
                            slice_birth |= inst->kind == MIR_INST_DEF &&
                                inst->binding_syntax_id == views[a].binding;
                        valid = consumers == 1 && (indexed || (v == 0 && e == 0 &&
                            slice_birth && scalar_slice_origin(&g, root, binding)) ||
                            (v == 0 && e == 0 && mir_local_array_store(r, inst, binding)));
                    }
                }
                mir_json_expression_graph_dispose(&g);
            }
            for (size_t v = 0; v < count; v++)
                if (uses_value(inst, views[v].value) && !seen[v]) valid = false;
            free(seen);
        }
    }
    free(views);
    return valid;
}

static bool map_local_init(const MIRInstruction *def)
{
    return def && def->ast && def->ast->type == AST_LET_DECL &&
        !ast_let_is_alias(def->ast) && ast_node_stable_id(def->ast) == def->binding_syntax_id &&
        ast_let_initializer(def->ast) == def->expr0 && def->expr0 && def->expr0->type == AST_CALL;
}

static bool map_new(const MIRInstruction *def)
{
    return mir_checked_stdlib_call(def->expr0) && ast_call_arg_count(def->expr0) == 0 &&
        ast_identifier_name(ast_call_callee(def->expr0)) &&
        strcmp(ast_identifier_name(ast_call_callee(def->expr0)), "MapNew") == 0;
}

bool mir_private_map_birth(const MIRInstruction *def)
{
    return def && def->kind == MIR_INST_DEF && map_local_init(def) && map_new(def);
}

/* The caller still has to prove that no dependent value escapes. Never
 * accept a store into a map parameter or one received through an alias. */
bool mir_private_map_effect(const MIRRoutine *r, const MIRInstruction *inst)
{
    if (inst->kind != MIR_INST_STMT || inst->defer_part_count || !mir_checked_stdlib_call(inst->expr0))
        return false;
    const ASTNode *call = inst->expr0;
    const char *name = ast_identifier_name(ast_call_callee(call));
    if (!name || !((ast_call_arg_count(call) == 3 && !strcmp(name, "MapSet")) ||
                   (ast_call_arg_count(call) == 2 && !strcmp(name, "MapRemove")))) return false;
    const ASTNode *receiver = ast_call_argument(call, 0);
    if (!receiver || receiver->type != AST_IDENTIFIER) return false;
    size_t birth;
    const MIRInstruction *def = unique_definition(r, ast_identifier_binding_syntax_id(receiver), &birth);
    if (!mir_private_map_birth(def) || !def->result_name || !uses_value(inst, def->result_name))
        return false;
    /* Repeated String producers can transfer their previous allocation
     * to the function's release list. Array descriptors need their own
     * owner and cannot use that list. */
    if (r->loop_flow_summary_count && ast_call_arg_count(call) == 3) {
        const ASTNode *value = ast_call_argument(call, 2);
        const char *type = value && value->type == AST_CALL ? ast_call_semantic_value_type_name(value) : NULL;
        if (type && !strncmp(type, "Array<", 6)) return false;
    }
    return true;
}

bool mir_local_array_store(const MIRRoutine *r, const MIRInstruction *inst, uint32_t binding)
{
    if (r->loop_flow_summary_count || !mir_private_map_effect(r, inst) || ast_call_arg_count(inst->expr0) != 3)
        return false;
    const ASTNode *value = ast_call_argument(inst->expr0, 2);
    if (value && value->type == AST_CALL &&
        (pgy_string_site(r->program->string_lifetime, ast_node_stable_id(value)) &
         PGY_STRING_INDEPENDENT_CLONE)) value = ast_call_argument(value, 0);
    return value && value->type == AST_IDENTIFIER &&
        ast_identifier_binding_syntax_id(value) == binding && mir_local_value_reader(r);
}

static const MIRRoutine *map_function(const MIRRoutine *r, const ASTNode *call, const char *type)
{
    /* The program-wide flow flag is false when no function has a
     * tracked formal. Require the actual callee's rows, including the
     * valid empty set, and prove its local origin and all exits below. */
    const MIRRoutine *fn = mir_direct_callee(r, call);
    if (!fn || !fn->ast || fn->ast->type != AST_FUNC_DECL || fn->ast->is_async_decl ||
        fn->kind != MIR_SCOPE_FUNCTION || !fn->has_signature || fn->generic_param_count ||
        fn->owner_name || fn->is_action_like || fn->used_non_cfg_body_fallback ||
        fn->param_count != ast_call_arg_count(call) || !fn->return_type_name ||
        strcmp(fn->return_type_name, type) || !fn->hir_routine || !fn->hir_routine->has_cfg ||
        (fn->function_param_flow_summary_count && !r->program->has_function_param_flow_facts) ||
        !mir_validate_function_param_flow_summaries(fn, NULL))
        return NULL;
    return fn;
}

/* A return-escape bit alone doesn't imply identity. A forwarding body must
 * consist solely of returning this exact formal, with no other effects. */
static uint32_t returned_map_binding(const MIRRoutine *r, const ASTNode *expr, const char *type)
{
    if (expr && expr->type == AST_CALL) {
        const MIRRoutine *fn = map_function(r, expr, type);
        if (!fn || fn->param_count != 1 || !fn->param_type_names || !fn->param_type_names[0] ||
            strcmp(fn->param_type_names[0], type) || !fn->param_abi_facts ||
            fn->param_abi_facts[0].carriage != MIR_PARAM_CARRIAGE_VALUE ||
            fn->param_abi_facts[0].resource_kind != MIR_PARAM_RESOURCE_NONE ||
            fn->function_param_flow_summary_count != 1 ||
            fn->function_param_flow_summaries[0].mask != SLOT_PARAM_SUMMARY_RETURN_ESCAPE ||
            fn->block_count != 1 || !fn->blocks || fn->blocks[0].instruction_count != 1 ||
            !fn->blocks[0].instructions) return 0;
        const MIRInstruction *ret = &fn->blocks[0].instructions[0];
        FuncParam *param = mir_routine_param(fn, 0);
        if (!param || ret->kind != MIR_INST_RETURN || !ret->expr0 ||
            ret->expr0->type != AST_IDENTIFIER || !ast_func_param_stable_id(param) ||
            ast_identifier_binding_syntax_id(ret->expr0) != ast_func_param_stable_id(param)) return 0;
        expr = ast_call_argument(expr, 0);
    }
    return expr && expr->type == AST_IDENTIFIER ? ast_identifier_binding_syntax_id(expr) : 0;
}

/* Transfer retirement only when every normal exit carries one dominating
 * independent allocation. Recheck the producer on validation, even if the
 * caller precedes it in the routine inventory. */
uint32_t mir_private_returned_map(const MIRRoutine *fn, const char *type)
{
    if (!fn || !fn->hir_routine || !fn->hir_routine->has_cfg || !fn->blocks ||
        fn->block_count > fn->block_capacity ||
        fn->hir_routine->cfg.block_count > fn->block_count ||
        !hir_cfg_execution_current(fn->hir_routine)) return 0;
    uint32_t binding = 0;
    for (size_t b = 0; b < fn->block_count; b++) {
        const MIRBasicBlock *block = &fn->blocks[b];
        if (!block->is_reachable) continue;
        if (block->instruction_count > block->instruction_capacity ||
            (block->instruction_count && !block->instructions)) return 0;
        for (size_t i = 0; i < block->instruction_count; i++) {
            const MIRInstruction *inst = &block->instructions[i];
            if (inst->use_count > inst->use_capacity || (inst->use_count && !inst->uses)) return 0;
            if (inst->kind != MIR_INST_RETURN) continue;
            uint32_t result = returned_map_binding(fn, inst->expr0, type);
            if (!result || (binding && result != binding)) return 0;
            binding = result;
        }
    }
    size_t birth = SIZE_MAX;
    const MIRInstruction *def = unique_definition(fn, binding, &birth);
    if (!map_local_init(def) || !map_new(def) || !def->abi_type_name || !def->result_name ||
        strcmp(def->abi_type_name, type) || birth >= fn->hir_routine->cfg.block_count ||
        !fn->blocks[birth].is_reachable) return 0;
    bool *region = calloc(fn->block_count, sizeof(*region));
    if (!region) return 0;
    bool valid = true;
    for (size_t b = 0; b < fn->block_count && valid; b++) {
        const MIRBasicBlock *block = &fn->blocks[b];
        if (!block->is_reachable) continue;
        region[b] = mir_loop_cleanup_dominates(fn->hir_routine, birth, b);
        for (size_t i = 0; i < block->instruction_count; i++) {
            const MIRInstruction *inst = &block->instructions[i];
            if (inst->kind == MIR_INST_RETURN && (!region[b] || !uses_value(inst, def->result_name)))
                valid = false;
            if (inst->kind == MIR_INST_CLEANUP_EDGE && inst->binding_syntax_id == binding)
                valid = false;
        }
    }
    valid = valid && scalar_private_uses(fn, binding, def->result_name, type, region, true, true);
    free(region);
    return valid ? binding : 0;
}

const MIRResourceRuntimeRow *mir_collection_retirement_runtime_row(const MIRInstruction *inst)
{
    return inst != NULL && inst->kind == MIR_INST_CLEANUP_EDGE &&
        inst->collection_cleanup_kind == 3 && inst->resource_runtime_fact_present
        ? &inst->resource_runtime_fact : NULL;
}

static bool cleanup_matches(const MIRInstruction *inst, uint32_t binding,
    const char *value, uint32_t kind, size_t target, const MIRResourceRuntimeRow *runtime)
{
    const MIRResourceRuntimeRow *carried = mir_collection_retirement_runtime_row(inst);
    if (runtime != NULL && (carried == NULL ||
        carried->runtime_call_abi_id != mir_abi_resource_runtime_row_id(runtime) ||
        carried->abi_type_name == NULL || strcmp(carried->abi_type_name, runtime->abi_type_name) != 0 ||
        !mir_abi_resource_runtime_row_matches_owner(carried))) return false;
    return inst->kind == MIR_INST_CLEANUP_EDGE && inst->name != NULL &&
        strcmp(inst->name, LOOP_RETIRE) == 0 && inst->binding_syntax_id == binding &&
        inst->collection_cleanup_kind == kind && inst->collection_cleanup_target == target &&
        inst->arg0 != NULL && strcmp(inst->arg0, value) == 0 &&
        inst->use_count == 1 && inst->uses != NULL && inst->uses[0] != NULL &&
        strcmp(inst->uses[0], value) == 0 &&
        inst->ast == NULL && inst->expr0 == NULL && inst->expr1 == NULL &&
        !inst->has_collection_ownership_receipt;
}

static bool issue_or_check(MIRRoutine *r, size_t b, uint32_t binding,
    const char *value, uint32_t kind, size_t target, bool issue, size_t *expected,
    const MIRResourceRuntimeRow *runtime)
{
    MIRBasicBlock *block = &r->blocks[b];
    (*expected)++;
    if (!issue) {
        size_t found = 0;
        for (size_t i = 0; i < block->instruction_count; i++)
            found += cleanup_matches(&block->instructions[i], binding, value, kind, target, runtime);
        return found == 1;
    }
    MIRInstruction inst = {0};
    inst.kind = MIR_INST_CLEANUP_EDGE;
    inst.name = LOOP_RETIRE;
    inst.binding_syntax_id = binding;
    inst.arg0 = value;
    inst.collection_cleanup_kind = kind;
    inst.collection_cleanup_target = target;
    if (runtime != NULL) {
        if (!mir_materialize_resource_runtime_row(r, runtime->abi_type_name,
                "ReleaseStorage", &inst.resource_runtime_fact) ||
            !inst.resource_runtime_fact.runtime_call_abi_id) return false;
        inst.resource_runtime_fact_present = true;
    }
    char *use = pergyra_strdup(value);
    if (use == NULL || !append_owned_name(&inst.uses, &inst.use_count, &inst.use_capacity, use)) return false;
    if (mir_commit_instruction(r, block, &inst)) {
        r->cleanup_instruction_count++;
        return true;
    }
    free((void *)inst.uses[0]);
    free((void *)inst.uses);
    return false;
}

static bool local_array_origin(const MIRCollectionOwnershipFact *fact)
{
    return fact->origin == PGY_COLLECTION_ORIGIN_EMPTY_LITERAL ||
        fact->origin == PGY_COLLECTION_ORIGIN_CALL_RESULT ||
        fact->origin == PGY_COLLECTION_ORIGIN_OWNED_LITERAL ||
        (fact->origin == PGY_COLLECTION_ORIGIN_MAP_KEYS &&
            fact->element_ownership == PGY_STRING_ARRAY_MAP_KEYS_SNAPSHOT);
}

static bool loop_cleanup(MIRRoutine *r, bool issue, char **error)
{
    size_t expected = 0, actual = 0;
    const HIRRoutine *hir = r->hir_routine;
    if (r->block_count > r->block_capacity || (r->block_count > 0 && r->blocks == NULL) ||
        r->collection_ownership_fact_count > r->collection_ownership_fact_capacity ||
        (r->collection_ownership_fact_count > 0 && r->collection_ownership_facts == NULL) ||
        r->source_local_type_count > r->source_local_type_capacity ||
        (r->source_local_type_count > 0 && r->source_local_types == NULL)) goto invalid;
    for (size_t b = 0; b < r->block_count; b++) {
        if (r->blocks[b].instruction_count > r->blocks[b].instruction_capacity ||
            (r->blocks[b].instruction_count > 0 && r->blocks[b].instructions == NULL)) goto invalid;
        for (size_t i = 0; i < r->blocks[b].instruction_count; i++) {
            const MIRInstruction *inst = &r->blocks[b].instructions[i];
            if (inst->use_count > inst->use_capacity ||
                (inst->use_count > 0 && inst->uses == NULL)) goto invalid;
            actual += inst->collection_cleanup_kind != 0;
        }
    }
    if (issue && actual != 0) goto invalid;
    bool candidates = false;
    for (size_t f = 0; f < r->collection_ownership_fact_count; f++)
        candidates |= local_array_origin(&r->collection_ownership_facts[f]);
    for (size_t l = 0; l < r->source_local_type_count; l++)
        candidates |= mir_abi_resource_runtime_row_for_type_name(
            r->source_local_types[l].type_name, "ReleaseStorage") != NULL;
    if (!candidates) {
        if (actual != 0) goto invalid;
        return true;
    }
    if (hir == NULL || !hir->has_cfg) {
        if (actual != 0) goto invalid;
        return true;
    }
    if (hir->cfg.block_count > r->block_count || !hir_cfg_execution_current(hir)) goto invalid;
    for (size_t f = 0; f < r->collection_ownership_fact_count + r->source_local_type_count; f++) {
        const MIRCollectionOwnershipFact *fact = f < r->collection_ownership_fact_count
            ? &r->collection_ownership_facts[f] : NULL;
        const MIRSourceLocalType *local = fact == NULL
            ? &r->source_local_types[f - r->collection_ownership_fact_count] : NULL;
        const MIRResourceRuntimeRow *runtime = local != NULL
            ? mir_abi_resource_runtime_row_for_type_name(local->type_name, "ReleaseStorage") : NULL;
        /* Validation and use analysis can perform another ABI lookup.
         * Keep this binding's type and shape across those lookups. */
        MIRResourceRuntimeRow selected;
        if (runtime) {
            selected = *runtime;
            runtime = &selected;
        }
        if (fact != NULL && !local_array_origin(fact)) continue;
        if (local != NULL && runtime == NULL) continue;
        uint32_t binding = fact != NULL ? fact->binding_syntax_id : local->binding_syntax_id;
        size_t birth = SIZE_MAX;
        const MIRInstruction *definition = unique_definition(r, binding, &birth);
        const char *value = definition != NULL ? definition->result_name : NULL;
        if (value == NULL || birth >= hir->cfg.block_count ||
            !r->blocks[birth].is_reachable) continue;
        if (fact && fact->origin == PGY_COLLECTION_ORIGIN_MAP_KEYS &&
            (!mir_checked_stdlib_call(definition->expr0) ||
             !mir_collection_owned_birth_ready(r, definition, fact))) goto invalid;
        bool scalar_map = runtime && (!strcmp(runtime->call_shape, "map_ptr_to_void") ||
            !strcmp(runtime->call_shape, "owned_string_map_ptr_to_void"));
        if (runtime != NULL) {
            if (definition->abi_type_name == NULL ||
                strcmp(definition->abi_type_name, local->type_name) != 0) continue;
            bool fresh;
            if (scalar_map) {
                fresh = map_local_init(definition) && (map_new(definition) ||
                    (pgy_string_site(r->program->string_lifetime, ast_node_stable_id(definition->expr0))
                        & PGY_STRING_INDEPENDENT_CLONE) ||
                    mir_private_returned_map(map_function(r, definition->expr0, local->type_name),
                        local->type_name));
            } else {
                MIRJsonExpressionGraph graph = {0};
                int root = mir_json_expression_graph_build_for_routine(&graph, definition->expr0, r);
                const MIRJsonExpressionGraphNode *init = root >= 0 ? &graph.nodes[root] : NULL;
                fresh = init && (strcmp(init->kind, "array_literal") == 0 ||
                                 strcmp(init->kind, "array_element") == 0);
                mir_json_expression_graph_dispose(&graph);
            }
            if (!fresh) continue;
        }
        size_t header = SIZE_MAX;
        for (size_t h = 0; h < hir->cfg.block_count; h++)
            if (h != birth && hir->cfg.blocks[h].source_loop_syntax_id != 0 &&
                hir->cfg.blocks[h].source_loop_exit < hir->cfg.block_count &&
                !mir_loop_cleanup_dominates(hir, hir->cfg.blocks[h].source_loop_exit, birth) &&
                mir_loop_cleanup_dominates(hir, h, birth) && (header == SIZE_MAX || mir_loop_cleanup_dominates(hir, header, h))) header = h;
        size_t exit = header == SIZE_MAX
            ? SIZE_MAX : hir->cfg.blocks[header].source_loop_exit;
        if (header != SIZE_MAX && exit >= hir->cfg.block_count) goto invalid;
        bool *region = calloc(r->block_count, sizeof(*region));
        size_t *queue = calloc(r->block_count, sizeof(*queue));
        if (region == NULL || queue == NULL) { free(region); free(queue); goto invalid; }
        size_t count = 0;
        if (header == SIZE_MAX) {
            /* A fresh local outside a loop owns one function-scope lifetime.
             * Its region is every reachable block dominated by its exact
             * birth.  A use after a non-dominated join is rejected by
             * mir_loop_cleanup_private_uses rather than being cleaned on only one path. */
            for (size_t b = 0; b < r->block_count; b++)
                if (r->blocks[b].is_reachable && mir_loop_cleanup_dominates(hir, birth, b)) {
                    region[b] = true;
                    queue[count++] = b;
                }
        } else {
            /* A birth inside a loop owns one iteration.  Do not carry it
             * across the backedge or the loop exit. */
            queue[count++] = birth;
            region[birth] = true;
            for (size_t q = 0; q < count; q++) {
                const MIRBasicBlock *block = &r->blocks[queue[q]];
                size_t targets[2] = {block->has_succ_true ? block->succ_true : SIZE_MAX,
                                     block->has_succ_false ? block->succ_false : SIZE_MAX};
                for (size_t s = 0; s < 2; s++) {
                    size_t target = targets[s];
                    if (target >= hir->cfg.block_count || target == header || target == exit ||
                        region[target] || !r->blocks[target].is_reachable ||
                        !mir_loop_cleanup_dominates(hir, birth, target)) continue;
                    region[target] = true;
                    queue[count++] = target;
                }
            }
        }
        uint32_t kind = 0;
        bool valid = true;
        bool private = runtime != NULL
            ? scalar_private_uses(r, binding, value, local->type_name, region, scalar_map, false)
            : mir_loop_cleanup_private_uses(r, binding, value, region,
                fact->element_ownership == PGY_STRING_ARRAY_OWNED_ELEMENTS ||
                fact->element_ownership == PGY_STRING_ARRAY_MAP_KEYS_SNAPSHOT, &kind);
        if (runtime != NULL) kind = 3;
        if (private)
            for (size_t q = 0; valid && q < count; q++) {
                size_t b = queue[q];
                MIRBasicBlock *block = &r->blocks[b];
                size_t targets[2] = {block->has_succ_true ? block->succ_true : SIZE_MAX,
                                     block->has_succ_false ? block->succ_false : SIZE_MAX};
                if (!block->has_succ_true && !block->has_succ_false) {
                    /* Abort/unreachable is not a continuing cleanup exit. */
                    for (size_t i = 0; i < block->instruction_count; i++)
                        if (block->instructions[i].kind == MIR_INST_RETURN)
                            valid = issue_or_check(r, b, binding, value,
                                kind, SIZE_MAX, issue, &expected, runtime);
                } else for (size_t s = 0; valid && s < 2; s++)
                    if (targets[s] < r->block_count && !region[targets[s]] &&
                        (s == 0 || targets[s] != targets[0]))
                        valid = issue_or_check(r, b, binding, value,
                            kind, targets[s], issue, &expected, runtime);
            }
        free(region);
        free(queue);
        if (!valid) goto invalid;
    }
    if (!issue && expected != actual) goto invalid;
    return true;
invalid:
    if (error != NULL && *error == NULL)
        *error = pergyra_strdup("MIR loop-local collection cleanup is missing, stale, or inconsistent");
    return false;
}

bool mir_synthesize_loop_collection_cleanup(MIRRoutine *r, char **error)
{
    return r != NULL && loop_cleanup(r, true, error);
}

bool mir_validate_loop_collection_cleanup(const MIRRoutine *r, char **error)
{
    return r != NULL && loop_cleanup((MIRRoutine *)r, false, error);
}

bool mir_loop_collection_cleanup_edge(const MIRBasicBlock *block, uint32_t binding, size_t target)
{
    for (size_t i = 0; i < block->instruction_count; i++) {
        const MIRInstruction *inst = &block->instructions[i];
        if (inst->collection_cleanup_kind != 0 && inst->binding_syntax_id == binding &&
            inst->collection_cleanup_target == target) return true;
    }
    return false;
}
