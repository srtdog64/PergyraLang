#include "../rir.h"
#include "rir_internal.h"
#include "../decl_field_model.h"
#include "../hir/hir_cfg.h"
#include "../hir/hir_intent_using.h"

#include <stdlib.h>
#include <string.h>

#include "../../common/string_compat.h"
#include "../../parser/ast_api.h"

typedef struct {
    HIRRoutineInventory inventory;
    const PgyUsingSnapshot *intent_snapshot;
    size_t next;
    bool strict, intent_only, identity_error;
} RIRRoutineCursor;

/* A linear source-order join. The HIR program witness has already been
 * admitted; no name lookup, no second census and no fallback for stale rows. */
static const HIRRoutine *
rir_take_current_routine(RIRRoutineCursor *cursor, ASTNode *decl, ASTNode *routine)
{
    const HIRRoutine *row = hir_routine_inventory_get(&cursor->inventory, cursor->next);
    if (row == NULL || row->ast != routine || row->declaration_ast != decl ||
        row->source_syntax_id == 0 ||
        row->source_syntax_id != ast_node_stable_id(routine) ||
        (routine->type == AST_FUNC_DECL && row->kind != HIR_TOPLEVEL_FUNCTION) ||
        (routine->type == AST_INTENT_DECL && row->kind != HIR_TOPLEVEL_INTENT)) {
        cursor->identity_error = true;
        return NULL;
    }
    cursor->next++;
    return row;
}

static bool
rir_collect_func_scope(RIRProgram *rir, RIRRoutineCursor *cursor,
                       RIRScopeKind kind,
                       const char *owner_name,
                       ASTNode *owner_decl,
                       ASTNode *func)
{
    const HIRRoutine *routine = NULL;
    if (cursor->strict) {
        routine = rir_take_current_routine(cursor, owner_decl != NULL ? owner_decl : func, func);
        if (routine == NULL) return false;
    }
    RIRScope scope;
    memset(&scope, 0, sizeof(scope));
    scope.id = rir->scope_count;
    scope.kind = routine != NULL
        ? ((routine->owner_name != NULL || routine->is_action_like) ? RIR_SCOPE_METHOD : RIR_SCOPE_FUNCTION)
        : kind;
    scope.source_syntax_id = routine != NULL ? routine->source_syntax_id : ast_node_stable_id(func);
    scope.parameter_count = routine != NULL ? routine->parameter_count : ast_func_param_count(func);
    scope.owner_name = routine != NULL ? routine->owner_name : owner_name;
    scope.name = routine != NULL ? routine->name : ast_declaration_name(func);
    scope.ast = routine != NULL ? routine->ast : func;
    scope.program_root = rir->program_root;
    size_t resource_parameter_index = 0;
    for (size_t i = 0; i < scope.parameter_count; i++) {
        size_t fact_count_before = scope.fact_count;
        if (routine != NULL) {
            const HIRRoutineParameter *param = hir_cfg_parameter_from_current(routine, i);
            if (param == NULL) { cursor->identity_error = true; goto oom; }
            if (!param->present) continue;
            if (param->parameter_source_id == 0 || (param->type_name != NULL && param->type_source_id == 0)) {
                cursor->identity_error = true; goto oom;
            }
            if (!add_hir_param_resource_fact(rir, &scope, param->name, param->type_name,
                                             param->mode, scope.ast)) goto oom;
        } else {
            FuncParam *param = ast_func_param(func, i);
            if (param == NULL) continue;
            if (!add_param_resource_fact(&scope, param->name, param->type, param->mode, func)) goto oom;
        }
        for (size_t fact_i = fact_count_before;
             fact_i < scope.fact_count;
             fact_i++) {
            scope.facts[fact_i].is_parameter = true;
            scope.facts[fact_i].parameter_index = resource_parameter_index;
        }
        if (scope.fact_count > fact_count_before)
            resource_parameter_index++;
    }

    /* Seed resource facts for the enclosing class's owning slot fields so a
     * method body's Write / Read / Release on `self->_slot` finds the same
     * runtime ABI layout that a function-local slot binding would. Non-slot
     * fields produce no fact (add_resource_fact skips unknown kinds). */
    if (owner_decl != NULL && owner_decl->type == AST_CLASS_DECL) {
        PgyDeclField *fields = NULL;
        size_t field_count =
            pgy_class_decl_field_model_build(owner_decl, &fields);
        for (size_t i = 0; i < field_count; i++) {
            PgyDeclField *field = fields != NULL ? &fields[i] : NULL;
            if (field == NULL || field->name == NULL
                || field->type_ast == NULL)
                continue;
            if (!add_resource_fact(&scope, field->name, field->type_ast,
                                   RIR_STATE_OWNED,
                                   field->declaration_syntax_id,
                                   owner_decl)) {
                pgy_decl_field_model_free(fields, field_count);
                goto oom;
            }
        }
        pgy_decl_field_model_free(fields, field_count);
    }

    if (!rir_walk_node(&scope, routine != NULL ? routine->body : ast_func_body(func)) ||
        !rir_normalize_scope_shared(&scope) || !append_scope(rir, scope))
        goto oom;
    return true;

oom:
    rir_scope_discard_storage(&scope);
    /* Program-owned parameter text survives this storage discard; the
     * outer failed lower destroys the program and releases the arena. */
    return false;
}

static bool
rir_collect_zone_like_scope(RIRProgram *rir, RIRRoutineCursor *cursor,
                            ASTNode *node, RIRScopeKind kind, const char *name)
{
    RIRScope scope;
    memset(&scope, 0, sizeof(scope));
    scope.id = rir->scope_count;
    scope.kind = kind;
    scope.source_syntax_id = ast_node_stable_id(node);
    scope.name = name;
    scope.ast = node;
    scope.program_root = rir->program_root;

    ASTNode **refreshes = NULL;
    size_t refresh_count = 0;
    ASTNode **methods = NULL;
    size_t method_count = 0;

    if (node->type == AST_ZONE_DECL) {
        size_t slot_count = 0;
        ASTNode **slots = ast_zone_slots(node, &slot_count);
        for (size_t i = 0; i < slot_count; i++) {
            if (!add_domain_slot_fact(&scope, slots[i]))
                goto oom;
        }
        size_t layer_slot_count = 0;
        ASTNode **layer_slots = ast_zone_layer_slots(node, &layer_slot_count);
        for (size_t i = 0; i < layer_slot_count; i++) {
            ASTNode *slot = layer_slots[i];
            if (!add_named_resource_fact(&scope,
                                         ast_zone_layer_slot_name(slot),
                                         ast_zone_layer_slot_layer_type(slot),
                                         ast_zone_layer_slot_is_relation(slot)
                                             ? RIR_RESOURCE_RELATION_INSTANCE
                                             : RIR_RESOURCE_EFFECT_INSTANCE,
                                         RIR_STATE_DETACHED,
                                         slot))
                goto oom;
        }
        size_t authority_count = 0;
        ASTNode **authorities = ast_zone_authorities(node, &authority_count);
        for (size_t i = 0; i < authority_count; i++) {
            ASTNode *auth = authorities[i];
            const char *subject_slot =
                ast_zone_authority_subject_slot_name(auth);
            if (!add_authority_fact(&scope, subject_slot, NULL, auth))
                goto oom;
            for (size_t j = 0; j < ast_zone_authority_ability_count(auth); j++) {
                ASTNode *ability_ref = ast_zone_authority_required_ability(auth, j);
                const char *ability_name = (ability_ref != NULL && ability_ref->type == AST_TYPE)
                    ? ast_type_name(ability_ref) : NULL;
                if (ability_name == NULL)
                    continue;
                if (!add_authority_fact(&scope,
                                        subject_slot,
                                        ability_name,
                                        auth))
                    goto oom;
            }
        }

        refreshes = ast_zone_refreshes(node, &refresh_count);
        methods = ast_zone_methods(node, &method_count);

        size_t apply_count = 0;
        ASTNode **applies = ast_zone_applies(node, &apply_count);
        for (size_t i = 0; i < apply_count; i++) {
            ASTNode *apply = applies[i];
            if (!add_op(&scope, RIR_OP_ATTACH_EFFECT,
                        ast_zone_effect_slot_name(apply),
                        ast_zone_effect_target_slot_name(apply),
                        ast_zone_directive_participant_slot_name(apply),
                        apply))
                goto oom;
        }
        size_t link_count = 0;
        ASTNode **links = ast_zone_links(node, &link_count);
        for (size_t i = 0; i < link_count; i++) {
            ASTNode *link = links[i];
            if (!add_op(&scope, RIR_OP_LINK_RELATION,
                        ast_zone_relation_slot_name(link),
                        ast_zone_relation_left_slot_name(link),
                        ast_zone_relation_right_slot_name(link),
                        link))
                goto oom;
        }
        size_t detach_count = 0;
        ASTNode **detaches = ast_zone_detaches(node, &detach_count);
        for (size_t i = 0; i < detach_count; i++) {
            ASTNode *detach = detaches[i];
            if (!add_op(&scope, RIR_OP_DETACH_EFFECT,
                        ast_zone_effect_slot_name(detach),
                        ast_zone_effect_target_slot_name(detach),
                        ast_zone_directive_participant_slot_name(detach),
                        detach))
                goto oom;
        }
        size_t unlink_count = 0;
        ASTNode **unlinks = ast_zone_unlinks(node, &unlink_count);
        for (size_t i = 0; i < unlink_count; i++) {
            ASTNode *unlink = unlinks[i];
            if (!add_op(&scope, RIR_OP_UNLINK_RELATION,
                        ast_zone_relation_slot_name(unlink),
                        ast_zone_relation_left_slot_name(unlink),
                        ast_zone_relation_right_slot_name(unlink),
                        unlink))
                goto oom;
        }
    } else if (node->type == AST_RELATION_DECL) {
        size_t slot_count = 0;
        ASTNode **slots = ast_relation_slots(node, &slot_count);
        for (size_t i = 0; i < slot_count; i++) {
            if (!add_domain_slot_fact(&scope, slots[i]))
                goto oom;
        }
        refreshes = ast_relation_refreshes(node, &refresh_count);
        methods = ast_relation_methods(node, &method_count);
    } else if (node->type == AST_EFFECT_DECL) {
        size_t slot_count = 0;
        ASTNode **slots = ast_effect_slots(node, &slot_count);
        for (size_t i = 0; i < slot_count; i++) {
            if (!add_domain_slot_fact(&scope, slots[i]))
                goto oom;
        }
        refreshes = ast_effect_refreshes(node, &refresh_count);
        methods = ast_effect_methods(node, &method_count);
    } else if (node->type == AST_WORLD_DECL) {
        size_t zone_count = 0;
        ASTNode **zones = ast_world_zones(node, &zone_count);
        for (size_t i = 0; i < zone_count; i++) {
            ASTNode *slot = zones[i];
            if (!add_named_resource_fact(&scope,
                                         ast_world_zone_slot_name(slot),
                                         ast_world_zone_type_name(slot),
                                         RIR_RESOURCE_ZONE_HANDLE,
                                         RIR_STATE_OWNED,
                                         slot))
                goto oom;
        }
        methods = ast_world_methods(node, &method_count);
    }

    for (size_t i = 0; i < refresh_count; i++) {
        ASTNode *refresh = refreshes[i];
        ASTNode *target_slot = rir_find_domain_slot_in_owner(
            node, ast_zone_refresh_object_slot_name(refresh));
        bool tobject =
            ast_zone_refresh_requires_dto(refresh)
            || (ast_zone_refresh_derives_target_kind(refresh)
                && target_slot != NULL
                && ast_domain_slot_is_tobject(target_slot));

        if (!add_projection_fact(&scope,
                                 ast_zone_refresh_object_slot_name(refresh),
                                 ast_zone_refresh_source_slot_name(refresh),
                                 tobject ? "publish" : (ast_zone_refresh_derives_target_kind(refresh) ? "bind" : "refresh"),
                                 tobject ? RIR_STATE_PUBLISHED
                                     : (ast_zone_refresh_derives_target_kind(refresh) ? RIR_STATE_DIRTY : RIR_STATE_SYNCED),
                                 tobject ? RIR_RESOURCE_PROJECTION_TOBJECT : RIR_RESOURCE_PROJECTION_OBJECT,
                                 refresh))
            goto oom;
        if (!add_op(&scope,
                    tobject ? RIR_OP_PROJECT_PUBLISH : RIR_OP_PROJECT_REFRESH,
                    ast_zone_refresh_object_slot_name(refresh),
                    ast_zone_refresh_source_slot_name(refresh),
                    ast_zone_refresh_participant_slot_name(refresh),
                    refresh))
            goto oom;
    }

    if (!rir_normalize_scope_shared(&scope))
        goto oom;

    if (!append_scope(rir, scope))
        goto oom_no_scope;

    for (size_t i = 0; i < method_count; i++) {
        if (!rir_collect_func_scope(rir, cursor, RIR_SCOPE_METHOD, name, node, methods[i]))
            return false;
    }
    return true;

oom:
    free(scope.facts);
    free(scope.ops);
    free(scope.state_summaries);
oom_no_scope:
    return false;
}

static bool
rir_collect_hosted_method_scopes(RIRProgram *rir, RIRRoutineCursor *cursor,
                                 const char *owner_name,
                                 ASTNode *owner_decl,
                                 ASTNode **methods,
                                 size_t method_count)
{
    for (size_t i = 0; i < method_count; i++) {
        ASTNode *method = methods != NULL ? methods[i] : NULL;

        if (method == NULL)
            continue;
        if (!rir_collect_func_scope(rir, cursor, RIR_SCOPE_METHOD, owner_name,
                                    owner_decl, method))
            return false;
    }
    return true;
}

static RIRProgram *
rir_lower_with_cursor(ASTNode *annotated_ast, RIRRoutineCursor *cursor,
                      char **error_message)
{
    RIRProgram *rir;
    if (error_message != NULL)
        *error_message = NULL;
    if (annotated_ast == NULL || annotated_ast->type != AST_PROGRAM) {
        if (error_message != NULL)
            *error_message = pergyra_strdup("RIR lowering requires AST_PROGRAM");
        return NULL;
    }

    rir = calloc(1, sizeof(RIRProgram));
    if (rir == NULL) {
        if (error_message != NULL)
            *error_message = pergyra_strdup("out of memory");
        return NULL;
    }
    rir->program_root = annotated_ast;

    for (size_t i = 0; i < ast_program_statement_count(annotated_ast); i++) {
        ASTNode *node = ast_program_statement(annotated_ast, i);
        bool ok = true;
        switch (node->type) {
            case AST_FUNC_DECL:
                ok = rir_collect_func_scope(rir, cursor,
                                            ast_func_is_action(node) ? RIR_SCOPE_METHOD : RIR_SCOPE_FUNCTION,
                                            NULL,
                                            NULL,
                                            node);
                break;
            case AST_CLASS_DECL:
            {
                size_t method_count = 0;
                ASTNode **methods = ast_class_methods(node, &method_count);
                ok = rir_collect_hosted_method_scopes(
                    rir, cursor, ast_class_name(node), node, methods, method_count);
                break;
            }
            case AST_ENUM_DECL:
            {
                size_t method_count = 0;
                ASTNode **methods = ast_enum_methods(node, &method_count);
                ok = rir_collect_hosted_method_scopes(
                    rir, cursor, ast_enum_name(node), node, methods, method_count);
                break;
            }
            case AST_PARTY_DECL:
            {
                size_t method_count = ast_party_method_count(node);
                ASTNode **methods = ast_party_methods(node, NULL);
                ok = rir_collect_hosted_method_scopes(
                    rir, cursor, ast_party_name(node), node, methods, method_count);
                break;
            }
            case AST_ROSTER_DECL:
            {
                size_t method_count = ast_roster_method_count(node);
                ASTNode **methods = ast_roster_methods(node, NULL);
                ok = rir_collect_hosted_method_scopes(
                    rir, cursor, ast_roster_name(node), node, methods, method_count);
                break;
            }
            case AST_ROLE_DECL:
                for (size_t j = 0; ok && j < ast_role_impl_count(node); j++) {
                    ASTNode *impl = ast_role_impl(node, j);
                    if (impl == NULL)
                        continue;
                    if (impl->type == AST_OVERRIDE_FUNC) {
                        ASTNode *override_func = ast_override_func_decl(impl);
                        if (override_func != NULL
                            && override_func->type == AST_FUNC_DECL) {
                            ok = rir_collect_func_scope(
                                rir, cursor, RIR_SCOPE_METHOD, ast_role_name(node),
                                node, override_func);
                        }
                        continue;
                    }
                    if (impl->type != AST_IMPL_ABILITY)
                        continue;
                    for (size_t k = 0;
                         ok && k < ast_impl_ability_method_count(impl);
                         k++) {
                        ok = rir_collect_func_scope(
                            rir, cursor, RIR_SCOPE_METHOD, ast_role_name(node), node,
                            ast_impl_ability_method(impl, k));
                    }
                }
                break;
            case AST_ZONE_DECL:
                ok = rir_collect_zone_like_scope(rir, cursor, node, RIR_SCOPE_ZONE, ast_zone_name(node));
                break;
            case AST_RELATION_DECL:
                ok = rir_collect_zone_like_scope(rir, cursor, node, RIR_SCOPE_RELATION, ast_relation_name(node));
                break;
            case AST_EFFECT_DECL:
                ok = rir_collect_zone_like_scope(rir, cursor, node, RIR_SCOPE_EFFECT, ast_effect_name(node));
                break;
            case AST_WORLD_DECL:
                ok = rir_collect_zone_like_scope(rir, cursor, node, RIR_SCOPE_WORLD, ast_world_name(node));
                break;
            case AST_INTENT_DECL: {
                bool checked = cursor->strict || cursor->intent_only;
                if (cursor->intent_only) {
                    while (cursor->next < cursor->inventory.count) {
                        const HIRRoutine *row = hir_routine_inventory_get(
                            &cursor->inventory, cursor->next);
                        if (!row || row->kind == HIR_TOPLEVEL_INTENT) break;
                        ++cursor->next;
                    }
                }
                const HIRRoutine *intent = checked
                    ? rir_take_current_routine(cursor, node, node) : NULL;
                ok = (!checked || intent) && rir_collect_intent_scope(rir, node, intent, cursor->intent_snapshot);
                break;
            }
            default:
                break;
        }
        if (!ok) {
            if (error_message != NULL)
                *error_message = pergyra_strdup(cursor->identity_error
                    ? "RIR routine has no current HIR source row" : "out of memory");
            rir_destroy(rir);
            return NULL;
        }
    }

    if (cursor->strict && cursor->next != cursor->inventory.count) {
        if (error_message != NULL)
            *error_message = pergyra_strdup("RIR/HIR routine source order differs");
        rir_destroy(rir);
        return NULL;
    }
    return rir;
}

RIRProgram *
rir_lower(ASTNode *annotated_ast, char **error_message)
{
    RIRRoutineCursor cursor = {0};
    return rir_lower_with_cursor(annotated_ast, &cursor, error_message);
}

RIRProgram *
rir_lower_with_hir_facts(ASTNode *annotated_ast, const HIRProgram *hir,
                         char **error_message)
{
    if (error_message != NULL) *error_message = NULL;
    if (annotated_ast == NULL || !hir_cfg_program_execution_current(hir, annotated_ast)) {
        if (error_message != NULL)
            *error_message = pergyra_strdup("RIR lowering requires current HIR source-program identity");
        return NULL;
    }
    if (hir->intent_count && !hir_intent_using_current(hir, annotated_ast)) {
        if (error_message != NULL)
            *error_message = pergyra_strdup("RIR requires current checked intent identities");
        return NULL;
    }
    /* Synthetic executable ownership is not yet joined to RIR. Preserve
     * legacy collection here rather than claiming HIR-driven scope closure. */
    RIRRoutineCursor cursor = {0};
    cursor.intent_snapshot = hir->intent_using_snapshot;
    hir_routine_inventory_from_program(hir, &cursor.inventory);
    if (hir->synthetic_executable_func != NULL) {
        const HIRRoutine *last = cursor.inventory.count == 0 ? NULL :
            hir_routine_inventory_get(&cursor.inventory, cursor.inventory.count - 1);
        if (last == NULL || last->kind != HIR_TOPLEVEL_EXECUTABLE ||
            last->ast != hir->synthetic_executable_func || last->declaration_ast != last->ast ||
            last->source_syntax_id != ast_node_stable_id(annotated_ast) ||
            last->name == NULL || strcmp(last->name, "__pgy_top_level_exec") != 0) {
            if (error_message != NULL)
                *error_message = pergyra_strdup("RIR synthetic executable has no sealed HIR row");
            return NULL;
        }
        cursor.intent_only = true;
    } else {
        cursor.strict = true;
    }
    RIRProgram *rir = rir_lower_with_cursor(annotated_ast, &cursor, error_message);
    if (rir && hir->intent_count && !rir_intent_events_consistent(rir, hir)) {
        if (error_message != NULL)
            *error_message = pergyra_strdup("RIR intent read identity mismatch");
        rir_destroy(rir);
        return NULL;
    }
    return rir;
}
