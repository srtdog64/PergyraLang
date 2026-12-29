#include "../rir.h"
#include "rir_internal.h"
#include "../hir/hir_intent_using.h"
#include "../hir/hir_cfg.h"
#include "../../semantic/semantic.h"

#include <stdlib.h>
#include <string.h>

#define type_name rir_type_name
#define expr_name rir_expr_name
#define call_name rir_call_name
#define rollback_policy_name rir_rollback_policy_name

static ASTNode *
find_top_level_zone_named(ASTNode *program, const char *zone_name)
{
    if (program == NULL
        || program->type != AST_PROGRAM
        || zone_name == NULL) {
        return NULL;
    }
    for (size_t i = 0; i < ast_program_statement_count(program); i++) {
        ASTNode *node = ast_program_statement(program, i);
        if (node != NULL
            && node->type == AST_ZONE_DECL
            && ast_zone_name(node) != NULL
            && strcmp(ast_zone_name(node), zone_name) == 0) {
            return node;
        }
    }
    return NULL;
}

static const char *
unique_effect_slot_for_type(ASTNode *program_root,
                            const char *zone_name,
                            const char *effect_type_name)
{
    ASTNode *zone = find_top_level_zone_named(program_root, zone_name);
    const char *slot_name = NULL;
    if (zone == NULL || effect_type_name == NULL)
        return NULL;
    size_t layer_slot_count = 0;
    ASTNode **layer_slots = ast_zone_layer_slots(zone, &layer_slot_count);
    for (size_t i = 0; i < layer_slot_count; i++) {
        ASTNode *slot = layer_slots[i];
        if (slot == NULL
            || slot->type != AST_ZONE_LAYER_SLOT
            || ast_zone_layer_slot_is_relation(slot)
            || ast_zone_layer_slot_layer_type(slot) == NULL
            || strcmp(ast_zone_layer_slot_layer_type(slot), effect_type_name) != 0) {
            continue;
        }
        if (slot_name != NULL)
            return NULL;
        slot_name = ast_zone_layer_slot_name(slot);
    }
    return slot_name;
}

bool
rir_collect_intent_scope(RIRProgram *rir, ASTNode *node, const HIRRoutine *routine,
                         const PgyUsingSnapshot *snapshot)
{
    RIRScope scope;
    ASTNode **involves_nodes;
    ASTNode **steps;
    size_t involve_count;
    size_t step_count;
    const char *intent_name;
    IntentRollbackPolicy rollback_policy;
    memset(&scope, 0, sizeof(scope));
    intent_name = ast_intent_decl_name(node);
    rollback_policy = ast_intent_decl_rollback_policy(node);
    involves_nodes = ast_intent_decl_involves(node, &involve_count);
    steps = ast_intent_decl_steps(node, &step_count);
    scope.id = rir->scope_count;
    scope.kind = RIR_SCOPE_INTENT;
    scope.source_syntax_id = ast_node_stable_id(node);
    scope.name = intent_name;
    scope.ast = node;
    scope.program_root = rir->program_root;

    if (!add_intent_policy_fact(&scope,
                                "concurrency",
                                ast_intent_decl_is_concurrent(node) ? "concurrent" : "exclusive",
                                node))
        goto oom;
    if (!add_intent_policy_fact(&scope,
                                "rollback",
                                rollback_policy_name(rollback_policy),
                                node))
        goto oom;

    for (size_t i = 0; i < involve_count; i++) {
        ASTNode *involves = involves_nodes[i];
        if (involves == NULL || involves->type != AST_INTENT_INVOLVES)
            continue;
        if (routine && routine->ordinary_intent_checked) {
            const PgyIntentParticipant *row =
                pgy_using_participant(snapshot, scope.source_syntax_id, i);
            if (!row || row->declaration_id != ast_node_stable_id(involves)) goto oom;
            if (row->classification == PGY_INVOLVES_ZONE) {
                if (!rir_add_typed_param_resource_fact(&scope, ast_intent_involves_alias(involves),
                        type_name(ast_intent_involves_subject_type(involves)),
                        PARAM_MODE_DEFAULT, RIR_RESOURCE_ZONE_HANDLE, involves)) goto oom;
                scope.facts[scope.fact_count - 1].declaration_syntax_id = row->declaration_id;
                continue;
            }
        }
        if (!add_param_resource_fact(&scope,
                                     ast_intent_involves_alias(involves),
                                     ast_intent_involves_subject_type(involves),
                                     PARAM_MODE_DEFAULT,
                                     involves))
            goto oom;
    }

    size_t ordinal = 0;
    bool checked = routine && routine->ordinary_intent_checked;
    if (checked && routine->intent_using_count != step_count) goto oom;
    for (size_t i = 0; i < step_count; i++) {
        ASTNode *step = steps[i];
        const PgyIntentUsingFact *read = checked ? &routine->intent_using[i] : NULL;
        if (read && read->kind == PGY_USING_EXPLICIT_ZONE_READ) {
            /* Only display text is taken from syntax. Selection, identity and
             * ordinal are the sealed step and participant, never a name lookup. */
            if (read->participant_index >= involve_count) goto oom;
            ASTNode *param = involves_nodes[read->participant_index];
            RIROp op = {
                .kind = RIR_OP_READ, .ast = step,
                .subject = ast_intent_involves_alias(param),
                .slot_anchor = ast_intent_involves_alias(param),
                .arg0 = ast_intent_step_name(step),
                .arg1 = type_name(ast_intent_step_where_type(step)),
                .has_source_statement_syntax_id = true,
                .source_statement_syntax_id = read->step_id,
                .intent_read = *read, .intent_read_ordinal = ordinal++
            };
            if (!scope_add_op(&scope, op)) goto oom;
        } else if (ast_intent_step_using_expr(step) != NULL) {
            if (!add_op(&scope,
                        RIR_OP_READ,
                        expr_name(ast_intent_step_using_expr(step)),
                        ast_intent_step_name(step),
                        ast_intent_step_where_type(step) != NULL
                            ? type_name(ast_intent_step_where_type(step)) : NULL,
                        step))
                goto oom;
        }
        if (ast_intent_step_transfer_from_alias(step) != NULL) {
            if (!add_op(&scope,
                        RIR_OP_MOVE,
                        ast_intent_step_transfer_from_alias(step),
                        ast_intent_step_transfer_to_alias(step),
                        ast_intent_step_name(step),
                        step))
                goto oom;
        }
        if (ast_intent_step_transfer_to_alias(step) != NULL) {
            if (!add_op(&scope,
                        RIR_OP_CLAIM,
                        ast_intent_step_transfer_to_alias(step),
                        ast_intent_step_transfer_from_alias(step),
                        ast_intent_step_name(step),
                        step))
                goto oom;
        }
        for (size_t j = 0; j < ast_intent_step_required_ability_count(step); j++) {
            ASTNode *ability_ref = ast_intent_step_required_abilities(step, NULL)[j];
            const char *ability_name = (ability_ref != NULL && ability_ref->type == AST_TYPE)
                ? ast_type_name(ability_ref) : NULL;
            if (ability_name == NULL)
                continue;
            if (!add_authority_fact(&scope, ast_intent_step_name(step),
                                    ability_name,
                                    step))
                goto oom;
        }
        if (ast_intent_step_causes_effect(step) != NULL) {
            const char *where_name = ast_intent_step_where_type(step) != NULL
                ? type_name(ast_intent_step_where_type(step)) : NULL;
            const char *effect_slot_name =
                unique_effect_slot_for_type(rir->program_root,
                                            where_name,
                                            ast_intent_step_causes_effect(step));
            const char *effect_anchor = effect_slot_name != NULL
                ? effect_slot_name : ast_intent_step_causes_effect(step);
            if (!add_named_resource_fact(&scope,
                                         effect_anchor,
                                         ast_intent_step_causes_effect(step),
                                         RIR_RESOURCE_EFFECT_INSTANCE,
                                         RIR_STATE_DETACHED,
                                         step))
                goto oom;
            if (!add_op(&scope,
                        RIR_OP_ATTACH_EFFECT,
                        effect_anchor,
                        ast_intent_step_name(step),
                        where_name,
                        step))
                goto oom;
        }
        for (size_t j = 0; j < ast_intent_step_authorized_by_count(step); j++) {
            if (!add_op(&scope, RIR_OP_AUTHORIZE,
                        ast_intent_step_authorized_by(step, NULL)[j],
                        ast_intent_step_name(step),
                        ast_intent_step_where_type(step) != NULL
                            ? type_name(ast_intent_step_where_type(step)) : NULL,
                        step))
                goto oom;
        }
        for (size_t j = 0; j < ast_intent_step_on_expr_count(step); j++) {
            if (!rir_walk_node(&scope, ast_intent_step_on_exprs(step, NULL)[j]))
                goto oom;
        }
        for (size_t j = 0; j < ast_intent_step_compensate_expr_count(step); j++) {
            const char *comp_name = expr_name(ast_intent_step_compensate_exprs(step, NULL)[j]);
            if (comp_name == NULL
                && ast_intent_step_compensate_exprs(step, NULL)[j] != NULL
                && ast_intent_step_compensate_exprs(step, NULL)[j]->type == AST_CALL) {
                comp_name = call_name(ast_intent_step_compensate_exprs(step, NULL)[j]);
            }
            if (!add_op(&scope, RIR_OP_COMPENSATE_INTENT_STEP,
                        ast_intent_step_name(step),
                        comp_name,
                        NULL,
                        ast_intent_step_compensate_exprs(step, NULL)[j]))
                goto oom;
            if (!rir_walk_node(&scope, ast_intent_step_compensate_exprs(step, NULL)[j]))
                goto oom;
        }
    }

    if (!add_op(&scope, RIR_OP_ABORT_INTENT,
                intent_name,
                rollback_policy_name(rollback_policy),
                NULL,
                node))
        goto oom;
    if (!add_op(&scope, RIR_OP_COMMIT_INTENT, intent_name, NULL, NULL, node))
        goto oom;

    if (!rir_normalize_scope_shared(&scope))
        goto oom;

    return append_scope(rir, scope);

oom:
    free(scope.facts);
    free(scope.ops);
    free(scope.state_summaries);
    return false;
}

static bool
same_display(const char *a, const char *b)
{
    return a == b || (a && b && strcmp(a, b) == 0);
}

/* The checked declaration key selects the resource. Syntax at sealed positions
 * checks epoch and display consistency only, never resolves a name. */
const RIRFact *
rir_explicit_zone_for_read(const RIRScope *scope, const RIROp *op)
{
    if (!scope || scope->kind != RIR_SCOPE_INTENT || !scope->ast ||
        scope->ast->type != AST_INTENT_DECL || !op || op->kind != RIR_OP_READ ||
        scope->fact_count > scope->fact_capacity || !scope->facts) return NULL;
    const PgyIntentUsingFact *row = &op->intent_read;
    if (row->kind != PGY_USING_EXPLICIT_ZONE_READ || !row->participant_decl_id ||
        !row->zone_decl_id || row->intent_id != scope->source_syntax_id ||
        !op->has_source_statement_syntax_id ||
        row->step_id != op->source_statement_syntax_id) return NULL;
    size_t n = 0, count = 0;
    ASTNode **params = ast_intent_decl_involves(scope->ast, &n);
    ASTNode **steps = ast_intent_decl_steps(scope->ast, &count);
    if (!params || !steps || n != row->participant_count || count != row->step_count ||
        row->participant_index >= n || row->step_index >= count ||
        !op->ast || steps[row->step_index] != op->ast) return NULL;
    ASTNode *param = params[row->participant_index];
    if (!param || ast_node_stable_id(param) != row->participant_decl_id) return NULL;
    const char *alias = ast_intent_involves_alias(param);
    const char *type = type_name(ast_intent_involves_subject_type(param));
    if (!alias || !type || !same_display(op->subject, alias) ||
        !same_display(op->slot_anchor, alias) ||
        !same_display(op->arg0, ast_intent_step_name(op->ast)) ||
        !same_display(op->arg1, type_name(ast_intent_step_where_type(op->ast)))) return NULL;
    const RIRFact *found = NULL;
    for (size_t i = 0; i < scope->fact_count; ++i) {
        const RIRFact *fact = &scope->facts[i];
        if (fact->kind != RIR_FACT_RESOURCE) continue;
        if (fact->declaration_syntax_id != row->participant_decl_id &&
            fact->ast != param) continue;
        if (found || fact->declaration_syntax_id != row->participant_decl_id ||
            fact->ast != param || fact->resource_kind != RIR_RESOURCE_ZONE_HANDLE ||
            fact->state != RIR_STATE_OWNED || !same_display(fact->name, alias) ||
            !same_display(fact->slot_anchor, alias) || !same_display(fact->arg0, type) ||
            fact->arg1) return NULL;
        found = fact;
    }
    return found;
}

/* A missing unused handle is as stale as a missing read. Check ownership
 * independently of DIR classification before either projection can proceed. */
static bool
participant_resources_match(const RIRScope *scope, const PgyUsingSnapshot *snapshot)
{
    if (ast_intent_decl_has_typed_result(scope->ast)) return true;
    size_t count = 0, zones = 0, handles = 0;
    ASTNode **params = ast_intent_decl_involves(scope->ast, &count);
    if ((count && !params) || scope->fact_count > scope->fact_capacity ||
        (scope->fact_count && !scope->facts)) return false;
    for (size_t i = 0; i < count; ++i) {
        const PgyIntentParticipant *row =
            pgy_using_participant(snapshot, scope->source_syntax_id, i);
        if (!row || !params[i] || row->declaration_id != ast_node_stable_id(params[i]))
            return false;
        if (row->classification != PGY_INVOLVES_ZONE) continue;
        ++zones;
        const char *alias = ast_intent_involves_alias(params[i]);
        const char *type = type_name(ast_intent_involves_subject_type(params[i]));
        size_t hits = 0;
        for (size_t j = 0; j < scope->fact_count; ++j) {
            const RIRFact *f = &scope->facts[j];
            if (f->kind != RIR_FACT_RESOURCE ||
                (f->declaration_syntax_id != row->declaration_id && f->ast != params[i])) continue;
            if (++hits != 1 || f->declaration_syntax_id != row->declaration_id ||
                f->ast != params[i] || f->resource_kind != RIR_RESOURCE_ZONE_HANDLE ||
                f->state != RIR_STATE_OWNED || !alias || !type || f->arg1 ||
                !same_display(f->name, alias) || !same_display(f->slot_anchor, alias) ||
                !same_display(f->arg0, type)) return false;
        }
        if (hits != 1) return false;
    }
    for (size_t j = 0; j < scope->fact_count; ++j)
        if (scope->facts[j].kind == RIR_FACT_RESOURCE &&
            scope->facts[j].resource_kind == RIR_RESOURCE_ZONE_HANDLE) ++handles;
    return zones == handles;
}

/* No resource_identity_verified promotion. This covers explicit reads only. */
static bool
intent_reads_match(const RIRScope *scope, const HIRRoutine *routine)
{
    if (scope->ast != routine->ast || scope->source_syntax_id != routine->source_syntax_id ||
        (scope->resource_identity_verified && !routine->resource_flow_symbol_count) ||
        scope->op_count > scope->op_capacity ||
        (scope->op_count && !scope->ops)) return false;
    size_t step = 0, ordinal = 0;
    for (size_t i = 0; i < scope->op_count; ++i) {
        const RIROp *op = &scope->ops[i];
        /* A call to an action named Read in `on:` or `compensate:` is a READ
         * of its call node. Only a READ of the step itself is a using event. */
        if (!routine->ordinary_intent_checked || op->kind != RIR_OP_READ ||
            !op->ast || op->ast->type != AST_INTENT_STEP) {
            if (op->intent_read.kind != PGY_USING_NONE) return false;
            continue;
        }
        while (step < routine->intent_using_count &&
               routine->intent_using[step].kind == PGY_USING_NONE) ++step;
        if (step == routine->intent_using_count) return false;
        const PgyIntentUsingFact *row = &routine->intent_using[step++];
        if (!op->has_source_statement_syntax_id || op->source_statement_syntax_id != row->step_id ||
            row->step_id != ast_node_stable_id(op->ast)) return false;
        if (row->kind == PGY_USING_EXPLICIT_ZONE_READ) {
            if (op->intent_read_ordinal != ordinal++ ||
                !pgy_using_same(row, &op->intent_read) ||
                !rir_explicit_zone_for_read(scope, op)) return false;
        } else if (op->intent_read.kind != PGY_USING_NONE) return false;
    }
    while (step < routine->intent_using_count)
        if (routine->intent_using[step++].kind != PGY_USING_NONE) return false;
    return true;
}

bool
rir_intent_events_consistent(const RIRProgram *rir, const HIRProgram *hir)
{
    if (!rir || !rir->program_root ||
        !hir_cfg_program_execution_current(hir, rir->program_root) ||
        !hir_intent_using_current(hir, rir->program_root) ||
        !hir->intent_count || rir->scope_count > rir->scope_capacity ||
        (rir->scope_count && !rir->scopes)) return false;
    size_t routine = 0, scopes = 0;
    for (size_t i = 0; i < rir->scope_count; ++i) {
        const RIRScope *scope = &rir->scopes[i];
        if (scope->kind != RIR_SCOPE_INTENT) continue;
        if (scope->program_root != rir->program_root) return false;
        while (routine < hir->routine_count &&
               hir->routines[routine].kind != HIR_TOPLEVEL_INTENT) ++routine;
        if (routine == hir->routine_count ||
            !intent_reads_match(scope, &hir->routines[routine++]) ||
            !participant_resources_match(scope, hir->intent_using_snapshot)) return false;
        ++scopes;
    }
    return scopes == hir->intent_count;
}

/* Empty, typed-only and derived-only families cannot witness an explicit read. */
bool
rir_intent_reads_current(const RIRProgram *rir, const HIRProgram *hir)
{
    if (!rir_intent_events_consistent(rir, hir)) return false;
    size_t count = 0;
    const PgyIntentUsingFact *rows = pgy_using_rows(hir->intent_using_snapshot, &count);
    for (size_t i = 0; i < count; ++i)
        if (rows[i].kind == PGY_USING_EXPLICIT_ZONE_READ) return true;
    return false;
}

bool
rir_intent_inputs_current(const RIRProgram *rir, const HIRProgram *hir,
                          const SemanticResult *semantic)
{
    const ASTNode *program = semantic ? semantic->annotated_ast :
        (rir ? rir->program_root : NULL);
    if (!hir || !program || !hir_cfg_program_execution_current(hir, program)) return false;
    /* No intents is a census result. A missing receipt never proves this. */
    if (!hir->intent_count) {
        if (!rir) return true;
        if (rir->scope_count > rir->scope_capacity || (rir->scope_count && !rir->scopes))
            return false;
        for (size_t i = 0; i < rir->scope_count; ++i)
            if (rir->scopes[i].kind == RIR_SCOPE_INTENT) return false;
        return true;
    }
    if (!rir || rir->program_root != program || !rir_intent_events_consistent(rir, hir))
        return false;
    return !semantic || (pgy_using_semantic_current(semantic) &&
        pgy_using_snapshots_match(semantic->intent_using_snapshot,
                                  hir->intent_using_snapshot, program));
}
