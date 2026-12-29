#include "../rir.h"
#include "rir_internal.h"
#include "rir_intent_projection.h"

#include <string.h>
#include <stdlib.h>

#include "../dir.h"
#include "parser/ast_api.h"
#include "../../common/string_compat.h"

static bool
intent_zone_node(const DIRProgram *dir, size_t index, uint32_t id)
{
    if (index >= dir->node_count || !id) return false;
    const DIRNode *node = &dir->nodes[index];
    return node->id == index && node->kind == DIR_NODE_ZONE &&
        node->source_syntax_id == id && node->ast &&
        node->ast->type == AST_ZONE_DECL && ast_node_stable_id(node->ast) == id &&
        node->name && ast_zone_name(node->ast) &&
        !strcmp(node->name, ast_zone_name(node->ast));
}

static bool
participants_match(const RIRScope *scope, const DIRIntentInfo *info,
                   const DIRProgram *dir, const PgyUsingSnapshot *snapshot)
{
    if (info->has_typed_result != ast_intent_decl_has_typed_result(scope->ast)) return false;
    if (info->has_typed_result) return true;
    size_t n = 0, values = 0;
    ASTNode **params = ast_intent_decl_involves(scope->ast, &n);
    ASTNode **args = ast_intent_decl_values(scope->ast, &values);
    if (n > info->participant_count || info->participant_count - n != values ||
        (n && !params) || (values && !args)) return false;
    for (size_t i = 0; i < info->participant_count; ++i) {
        const DIRIntentParticipant *p = &info->participants[i];
        if (p->ordinal != i || p->is_value_binding != (i >= n)) return false;
        if (i >= n) {
            /* Value bindings occupy the tail but never establish involves ownership. */
            ASTNode *arg = args[i - n];
            if (!arg || p->declaration_id != ast_node_stable_id(arg) ||
                p->type_ref_id != ast_node_stable_id(ast_intent_value_type(arg))) return false;
            continue;
        }
        const PgyIntentParticipant *row =
            pgy_using_participant(snapshot, scope->source_syntax_id, i);
        if (!row || p->checked_target_id != row->target_decl_id ||
            p->declaration_id != row->declaration_id ||
            p->type_ref_id != row->type_ref_id || p->subject_type_node_id >= dir->node_count)
            return false;
        size_t index = p->subject_type_node_id;
        const DIRNode *target = &dir->nodes[index];
        const char *alias = ast_intent_involves_alias(params[i]);
        const char *type = rir_type_name(ast_intent_involves_subject_type(params[i]));
        if (!alias || !type || !p->alias || strcmp(p->alias, alias) ||
            !p->subject_type_name || strcmp(p->subject_type_name, type) ||
            !row->target_decl_id || target->id != index || !target->ast ||
            target->ast != row->target || target->source_syntax_id != row->target_decl_id ||
            ast_node_stable_id(target->ast) != row->target_decl_id ||
            (target->kind == DIR_NODE_ZONE) != (row->classification == PGY_INVOLVES_ZONE) ||
            (target->ast->type == AST_ZONE_DECL) != (row->classification == PGY_INVOLVES_ZONE) ||
            (row->classification == PGY_INVOLVES_ZONE &&
             !intent_zone_node(dir, index, row->target_decl_id))) return false;
    }
    return true;
}

static bool
intent_dir_reads_match(const RIRScope *scope, const DIRIntentInfo *info,
                       const DIRProgram *dir)
{
    if (scope->ast != info->ast || info->node_id >= dir->node_count ||
        dir->nodes[info->node_id].kind != DIR_NODE_INTENT ||
        dir->nodes[info->node_id].ast != scope->ast ||
        dir->nodes[info->node_id].source_syntax_id != scope->source_syntax_id ||
        info->step_count > info->step_capacity || (info->step_count && !info->steps) ||
        info->participant_count > info->participant_capacity ||
        (info->participant_count && !info->participants)) return false;
    for (size_t i = 0; i < scope->op_count; ++i) {
        const RIROp *op = &scope->ops[i];
        const PgyIntentUsingFact *event = &op->intent_read;
        if (event->kind != PGY_USING_EXPLICIT_ZONE_READ) continue;
        if (info->has_typed_result || event->step_count != info->step_count ||
            event->step_index >= info->step_count ||
            event->participant_index >= info->participant_count) return false;
        const DIRIntentStep *step = &info->steps[event->step_index];
        const DIRIntentParticipant *p = &info->participants[event->participant_index];
        if (step->index != event->step_index || step->ast != op->ast ||
            step->syntax_id != event->step_id || step->using_derived_from_transfer ||
            step->using_derived_from_where || !step->using_alias || !p->alias ||
            p->is_value_binding || strcmp(step->using_alias, op->subject) ||
            strcmp(p->alias, op->subject) || !step->name || !op->arg0 ||
            strcmp(step->name, op->arg0) ||
            (step->where_type_name == NULL) != (op->arg1 == NULL) ||
            (op->arg1 && strcmp(step->where_type_name, op->arg1)) ||
            !intent_zone_node(dir, p->subject_type_node_id, event->zone_decl_id) ||
            (op->arg1 && !intent_zone_node(dir, step->where_type_node_id,
                                            event->zone_decl_id))) return false;
    }
    return true;
}

bool
rir_intent_projection_current(const RIRProgram *rir, const HIRProgram *hir,
                              const DIRProgram *dir, const struct SemanticResult *sem)
{
    if (!rir_intent_inputs_current(rir, hir, sem)) return false;
    if (!hir->intent_count) return !dir || !dir->intent_count;
    if (!dir || !dir_source_program_current(dir, rir->program_root) ||
        dir->intent_count != hir->intent_count || !dir->intents ||
        dir->intent_count > dir->intent_capacity || !dir->nodes ||
        dir->node_count > dir->node_capacity) return false;
    size_t next = 0;
    for (size_t i = 0; i < rir->scope_count; ++i) {
        const RIRScope *scope = &rir->scopes[i];
        if (scope->kind != RIR_SCOPE_INTENT) continue;
        if (next >= dir->intent_count ||
            !intent_dir_reads_match(scope, &dir->intents[next], dir) ||
            !participants_match(scope, &dir->intents[next], dir, hir->intent_using_snapshot))
            return false;
        ++next;
    }
    return next == dir->intent_count;
}

struct RIRIntentReceipt {
    PgyUsingSnapshot *snapshot;
    size_t count;
    RIRIntentCleanup cleanups[];
};

const PgyUsingSnapshot *
rir_intent_snapshot(const RIRIntentReceipt *receipt)
{
    return receipt ? receipt->snapshot : NULL;
}

const RIRIntentCleanup *
rir_intent_cleanups(const RIRIntentReceipt *receipt, size_t *count)
{
    *count = receipt ? receipt->count : 0;
    return receipt ? receipt->cleanups : NULL;
}

void
rir_intent_receipt_destroy(RIRIntentReceipt *receipt)
{
    if (!receipt) return;
    pgy_using_drop(receipt->snapshot);
    free(receipt);
}

bool
rir_intent_receipts_match(const RIRIntentReceipt *a, const RIRIntentReceipt *b,
                          const ASTNode *source)
{
    if (!a || !b) return !a && !b;
    if (a->count != b->count ||
        !pgy_using_snapshots_match(a->snapshot, b->snapshot, source)) return false;
    for (size_t i = 0; i < a->count; ++i) {
        const RIRIntentCleanup *x = &a->cleanups[i], *y = &b->cleanups[i];
        if (x->intent_id != y->intent_id || x->participant_id != y->participant_id ||
            x->participant_index != y->participant_index || x->zone_id != y->zone_id ||
            x->participant != y->participant) return false;
    }
    return true;
}

/* Scope stays explicit-read only. The already validated inventory, including
 * unread peers, is the sole authority for which zones need retirement. */
static bool
capture_cleanups(RIRIntentReceipt *receipt, const RIRScope *scope, size_t capacity)
{
    bool explicit_read = false;
    for (size_t i = 0; i < scope->op_count; ++i)
        if (scope->ops[i].intent_read.kind == PGY_USING_EXPLICIT_ZONE_READ)
            explicit_read = true;
    if (!explicit_read) return true;
    size_t n = 0, first = receipt->count;
    ASTNode **params = ast_intent_decl_involves(scope->ast, &n);
    if (!params) return false;
    for (size_t i = 0; i < n; ++i) {
        const PgyIntentParticipant *row =
            pgy_using_participant(receipt->snapshot, scope->source_syntax_id, i);
        if (!row || row->declaration_id != ast_node_stable_id(params[i])) return false;
        if (row->classification == PGY_INVOLVES_NONZONE) continue;
        if (!row->target_decl_id || receipt->count >= capacity) return false;
        receipt->cleanups[receipt->count++] = (RIRIntentCleanup){
            row->intent_id, row->declaration_id, row->target_decl_id, row->ordinal, params[i]
        };
    }
    return receipt->count > first;
}

RIRIntentReceipt *
rir_intent_receipt_create(const RIRProgram *rir, const HIRProgram *hir,
                          const DIRProgram *dir)
{
    if (!hir || !dir || !hir->intent_count || hir->intent_count != dir->intent_count ||
        !dir->intents || !hir->intent_using_snapshot || !dir->program_root) return NULL;
    size_t capacity = 0, limit = (SIZE_MAX - sizeof(RIRIntentReceipt)) / sizeof(RIRIntentCleanup);
    if (rir) {
        if (!rir_intent_projection_current(rir, hir, dir, NULL)) return NULL;
        for (size_t i = 0; i < dir->intent_count; ++i) {
            if (dir->intents[i].participant_count > limit - capacity) return NULL;
            capacity += dir->intents[i].participant_count;
        }
    } else {
        size_t n = 0;
        const PgyIntentUsingFact *rows = pgy_using_rows(hir->intent_using_snapshot, &n);
        for (size_t i = 0; i < n; ++i)
            if (rows[i].kind == PGY_USING_EXPLICIT_ZONE_READ) return NULL;
    }
    RIRIntentReceipt *result = calloc(1, sizeof(*result) + capacity * sizeof(RIRIntentCleanup));
    if (!result) return NULL;
    result->snapshot = pgy_using_clone_current(hir->intent_using_snapshot, dir->program_root);
    if (!result->snapshot) { free(result); return NULL; }
    for (size_t i = 0; rir && i < rir->scope_count; ++i) {
        const RIRScope *scope = &rir->scopes[i];
        if (scope->kind != RIR_SCOPE_INTENT) continue;
        if (!capture_cleanups(result, scope, capacity)) {
            rir_intent_receipt_destroy(result);
            return NULL;
        }
    }
    return result;
}

static const RIRScope *
rir_find_domain_scope_for_source_id(const RIRProgram *rir,
                                    uint32_t owner_source_syntax_id)
{
    RIRScopeInventory inventory;
    rir_scope_inventory_from_program(rir, &inventory);
    if (owner_source_syntax_id == 0)
        return NULL;
    for (size_t i = 0; i < inventory.count; i++) {
        const RIRScope *scope = rir_scope_inventory_get(&inventory, i);
        if (scope == NULL)
            continue;
        if ((rir_scope_kind(scope) == RIR_SCOPE_ZONE
             || rir_scope_kind(scope) == RIR_SCOPE_RELATION
             || rir_scope_kind(scope) == RIR_SCOPE_EFFECT)
            && scope->source_syntax_id == owner_source_syntax_id) {
            return scope;
        }
    }

    return NULL;
}

bool
rir_validate_against_dir(const RIRProgram *rir,
                         const DIRProgram *dir,
                         char **error_message)
{
    if (error_message != NULL)
        *error_message = NULL;
    if (rir == NULL || dir == NULL) {
        if (error_message != NULL)
            *error_message =
                pergyra_strdup("RIR/DIR validation requires both programs");
        return false;
    }

    /* Source-backed DIR facts must originate from this RIR's exact program,
     * even when no domain slot row happens to need validation below. */
    bool native_source = dir->source_program_syntax_id != 0 ||
        dir->program_root != NULL || dir->source_origin != NULL ||
        rir->program_root != NULL;
    if (native_source &&
        (rir->program_root == NULL ||
         !dir_source_program_current(dir, rir->program_root))) {
        if (error_message != NULL)
            *error_message = pergyra_strdup(
                "RIR/DIR validation lacks one original source program");
        return false;
    }

    for (size_t i = 0; i < dir->node_count; i++) {
        const DIRNode *node = &dir->nodes[i];
        const char *local_name = NULL;
        const RIRScope *scope;
        const RIRFact *fact;
        const RIRStateSummary *summary;
        RIRResourceKind expected_kind = RIR_RESOURCE_UNKNOWN;

        if (node->kind != DIR_NODE_ZONE_SLOT
            && node->kind != DIR_NODE_PROJECTION_SLOT
            && node->kind != DIR_NODE_AUTHORITY_SLOT) {
            continue;
        }

        if (node->name == NULL || node->owner_source_syntax_id == 0) {
            if (error_message != NULL) {
                *error_message = rir_strdup_fmt(
                    "DIR slot-contract node '%s' is missing owner source identity",
                    node->name != NULL ? node->name : "(unnamed)");
            }
            return false;
        }

        local_name = strrchr(node->name, '.');
        if (local_name == NULL || local_name[1] == '\0') {
            if (error_message != NULL) {
                *error_message = rir_strdup_fmt(
                    "DIR slot-contract node '%s' is not owner-qualified",
                    node->name);
            }
            return false;
        }
        local_name++;

        scope = rir_find_domain_scope_for_source_id(
            rir, node->owner_source_syntax_id);
        if (scope == NULL) {
            if (error_message != NULL) {
                *error_message = rir_strdup_fmt(
                    "DIR slot-contract '%s' has no RIR domain scope for owner source identity %u",
                    node->name,
                    (unsigned)node->owner_source_syntax_id);
            }
            return false;
        }

        if (node->kind == DIR_NODE_AUTHORITY_SLOT) {
            const char *scope_name = rir_scope_display_name(scope);
            fact = rir_scope_find_fact_by_name_kind(scope,
                                                    RIR_FACT_AUTHORITY,
                                                    local_name);
            if (fact == NULL) {
                if (error_message != NULL) {
                    *error_message = rir_strdup_fmt(
                        "RIR scope '%s' is missing authority fact for DIR authority-slot '%s'",
                        scope_name,
                        node->name != NULL ? node->name : "(unnamed)");
                }
                return false;
            }

            for (size_t edge_i = 0; edge_i < dir->edge_count; edge_i++) {
                const DIREdge *edge = &dir->edges[edge_i];
                if (edge->kind != DIR_EDGE_ZONE_AUTHORITY_ABILITY
                    || edge->from_node_id != node->id
                    || edge->target_name == NULL) {
                    continue;
                }
                if (!rir_scope_has_capability_fact(scope,
                                                   local_name,
                                                   edge->target_name)) {
                    if (error_message != NULL) {
                        *error_message = rir_strdup_fmt(
                            "RIR scope '%s' is missing capability fact '%s' for DIR authority-slot '%s'",
                            scope_name,
                            edge->target_name,
                            node->name != NULL ? node->name : "(unnamed)");
                    }
                    return false;
                }
            }
            continue;
        }

        fact = rir_scope_find_fact_by_name_kind(scope,
                                                RIR_FACT_RESOURCE,
                                                local_name);
        summary = rir_scope_find_state_summary(scope, local_name);

        if (node->ast != NULL && node->ast->type == AST_DOMAIN_SLOT) {
            if (ast_domain_slot_is_subject(node->ast))
                expected_kind = RIR_RESOURCE_SUBJECT_SLOT;
            else if (ast_domain_slot_is_vessel(node->ast))
                expected_kind = RIR_RESOURCE_VESSEL_SLOT;
            else if (ast_domain_slot_is_tobject(node->ast))
                expected_kind = RIR_RESOURCE_TOBJECT_SLOT;
            else
                expected_kind = RIR_RESOURCE_OBJECT_SLOT;
        }

        if (fact == NULL || summary == NULL) {
            if (error_message != NULL) {
                *error_message = rir_strdup_fmt(
                    "RIR scope '%s' is missing resource fact/state for DIR slot-contract '%s'",
                    rir_scope_display_name(scope),
                    node->name != NULL ? node->name : "(unnamed)");
            }
            return false;
        }

        if (expected_kind != RIR_RESOURCE_UNKNOWN
            && (fact->resource_kind != expected_kind
                || summary->resource_kind != expected_kind)) {
            if (error_message != NULL) {
                *error_message = rir_strdup_fmt(
                    "RIR scope '%s' kind mismatch for DIR slot-contract '%s'",
                    rir_scope_display_name(scope),
                    node->name != NULL ? node->name : "(unnamed)");
            }
            return false;
        }

        if (node->kind == DIR_NODE_PROJECTION_SLOT) {
            const RIRFact *projection =
                rir_scope_find_projection_fact(scope, local_name);
            bool has_projection_source = false;
            for (size_t edge_i = 0; edge_i < dir->edge_count; edge_i++) {
                const DIREdge *edge = &dir->edges[edge_i];
                if (edge->kind == DIR_EDGE_PROJECTION_SLOT_SOURCE
                    && edge->from_node_id == node->id) {
                    has_projection_source = true;
                    break;
                }
            }
            if (has_projection_source && projection == NULL) {
                if (error_message != NULL) {
                    *error_message = rir_strdup_fmt(
                        "RIR scope '%s' is missing projection fact for DIR projection-slot '%s'.\n"
                        "Reason:\n"
                        "- DIR declared a projection slot/source edge for '%s'\n"
                        "- RIR lowering did not materialize the corresponding projection fact\n"
                        "Fix:\n"
                        "- lower DIR projection-slot contracts into RIR facts before validation\n"
                        "- or remove the stale DIR projection edge",
                        rir_scope_display_name(scope),
                        node->name != NULL ? node->name : "(unnamed)",
                        node->name != NULL ? node->name : "(unnamed)");
                }
                return false;
            }
        }
    }

    return true;
}
