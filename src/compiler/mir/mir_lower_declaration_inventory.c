#include "mir_lower_declaration_inventory.h"
#include "mir_decl_headers.h"
#include "mir_domain_topology.h"
#include "mir_domain_runtime.h"
#include "mir_surface_usage.h"
#include "mir_nominal_abi_layout.h"
#include "../../common/string_compat.h"
#include "../../parser/ast_api.h"
#include <stdlib.h>
#include <string.h>

bool mir_lower_declaration_inventory(MIRProgram *mir, const HIRProgram *hir,
    const DIRProgram *dir, char **error_message)
{
#define MIR_COPY_AST_LIST(field, count_field) \
    do { \
        mir->count_field = hir->count_field; \
        if (hir->count_field > 0) { \
            mir->field = calloc(hir->count_field, sizeof(ASTNode *)); \
            if (mir->field == NULL) { \
                if (error_message != NULL) \
                    *error_message = pergyra_strdup("out of memory"); \
                return false; \
            } \
            memcpy(mir->field, hir->field, hir->count_field * sizeof(ASTNode *)); \
        } \
    } while (0)

    MIR_COPY_AST_LIST(externs, extern_count);
    MIR_COPY_AST_LIST(types, type_count);
    MIR_COPY_AST_LIST(abilities, ability_count);
    MIR_COPY_AST_LIST(roles, role_count);
    MIR_COPY_AST_LIST(parties, party_count);
    MIR_COPY_AST_LIST(rosters, roster_count);
    MIR_COPY_AST_LIST(worlds, world_count);
    MIR_COPY_AST_LIST(relations, relation_count);
    MIR_COPY_AST_LIST(effects, effect_count);
    MIR_COPY_AST_LIST(zones, zone_count);
    MIR_COPY_AST_LIST(events, event_count);
    MIR_COPY_AST_LIST(intents, intent_count);
    MIR_COPY_AST_LIST(functions, function_count);
    mir->has_top_level_exec = false;
    mir->has_main_function = false;
    mir->main_function_name = NULL;
    for (size_t i = 0; i < mir->function_count; i++) {
        ASTNode *fn = mir->functions[i];
        const char *fn_name = ast_declaration_name(fn);
        if (fn == NULL || fn->type != AST_FUNC_DECL
            || fn_name == NULL) {
            continue;
        }
        if (strcmp(fn_name, "__pgy_top_level_exec") == 0)
            mir->has_top_level_exec = true;
        if (strcmp(fn_name, "Main") == 0) {
            mir->has_main_function = true;
            mir->main_function_name = fn_name;
        } else if (strcmp(fn_name, "main") == 0) {
            mir->has_main_function = true;
            if (mir->main_function_name == NULL)
                mir->main_function_name = fn_name;
        }
    }
    mir_program_record_inventory_surface_usage(mir);

    if (dir != NULL
        && !mir_domain_topology_project_from_dir(
            mir, dir, error_message)) {
        return false;
    }
    if (dir != NULL
        && !mir_domain_runtime_project_from_dir(
            mir, dir, error_message)) {
        return false;
    }

#undef MIR_COPY_AST_LIST

    /* Declaration headers are appended in this fixed source-kind order. */
    const struct { ASTNode *const *decls; size_t count; } decl_lists[] = {
        {hir->functions, hir->function_count},
        {hir->types, hir->type_count},
        {hir->abilities, hir->ability_count},
        {hir->intents, hir->intent_count},
        {hir->parties, hir->party_count},
        {hir->roles, hir->role_count},
        {hir->rosters, hir->roster_count},
        {hir->worlds, hir->world_count},
        {hir->relations, hir->relation_count},
        {hir->effects, hir->effect_count},
        {hir->zones, hir->zone_count},
        {hir->events, hir->event_count}
    };
    for (size_t l = 0; l < sizeof(decl_lists) / sizeof(decl_lists[0]); l++)
        for (size_t i = 0; i < decl_lists[l].count; i++)
            if (!mir_record_decl_header_checked(mir, decl_lists[l].decls[i],
                    hir->nominal_layer_snapshot)) {
                if (error_message != NULL)
                    *error_message = pergyra_strdup(
                        decl_lists[l].decls[i]->type == AST_ZONE_DECL
                            ? "MIR zone field metadata or checked capacity projection failed"
                            : "out of memory");
                return false;
            }
    if (!mir_nominal_abi_layouts_capture(mir, error_message)) {
        return false;
    }
    return true;
}
