/*
 * Copyright (c) 2025 Pergyra Language Project
 * All rights reserved.
 *
 * C backend implementation
 */

#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <stdarg.h>
#include <assert.h>
#include <limits.h>
#include <inttypes.h>

#include "transpiler.h"
#include "c/transpiler_context.h"
#include "c/transpiler_decl_lookup.h"
#include "c/transpiler_enum.h"
#include "c/transpiler_extern.h"
#include "c/transpiler_func_forward_helpers.h"
#include "c/transpiler_func_forward_policy.h"
#include "c/transpiler_inventory_view.h"
#include "c/transpiler_log_normalize.h"
#include "c/transpiler_mangled_name.h"
#include "c/transpiler_mir_signature.h"
#include "c/transpiler_nominal.h"
#include "c/transpiler_operator.h"
#include "c/transpiler_program.h"
#include "c/transpiler_specialization_registry.h"
#include "c/transpiler_projection.h"
#include "c/transpiler_release_value_emit.h"
#include "c/transpiler_symbols.h"
#include "c/transpiler_thread_pool.h"
#include "c/transpiler_type_alias.h"
#include "c/transpiler_type_declarator.h"
#include "c/transpiler_type_require.h"
#include "c/transpiler_type_render.h"
#include "c/transpiler_type_decl_schedule.h"
#include "c/transpiler_class_decl_emit.h"
#include "c/transpiler_mir_ssa_entry.h"
#include "c/transpiler_mir_ssa_map.h"
#include "c/transpiler_mir_ssa_names.h"
#include "c/transpiler_mir_ssa_utils.h"
#include "c/transpiler_world_select_event_emit.h"
#include "c/transpiler_zone_decl_emit.h"
#include "../compiler/mir/mir_decl_headers.h"
#include "c/transpiler_domain_nominal_emit.h"
#include "c/transpiler_relation_effect_emit.h"
#include "c/transpiler_roster_decl_emit.h"
#include "../common/string_compat.h"
#include "../semantic/builtin_kind.h"
#include "../semantic/diag_codes.h"

/* Forward declarations for emitters defined later */
void emit_ability_decl(ASTNode *node, TranspilerCtx *ctx);
void emit_role_decl(ASTNode *node, TranspilerCtx *ctx);
void emit_party_decl(ASTNode *node, TranspilerCtx *ctx);
void emit_roster_decl(ASTNode *node, TranspilerCtx *ctx);
void emit_relation_decl(ASTNode *node, TranspilerCtx *ctx);
void emit_effect_decl(ASTNode *node, TranspilerCtx *ctx);
void emit_zone_decl(ASTNode *node, TranspilerCtx *ctx);
void emit_world_decl(ASTNode *node, TranspilerCtx *ctx);
#include "c/transpiler_helpers.h"
#include "c/transpiler_defer_emit.h"
#include "../compiler/verified_projection_plan.h"
#include "c/transpiler_base_a_emitters.h"
#include "c/transpiler_base_b_emitters.h"
#include "c/transpiler_intent_emit.h"

static void
emit_c_nominal_forward_typedef(CodeBuf *out, const char *name)
{
    if (out == NULL || name == NULL || name[0] == '\0')
        return;
    codebuf_write(out, "typedef struct %s %s;\n", name, name);
}

/* An enum with a payload is a struct, which a container may hold before its
 * body is written; one without is a plain C enum. */
static bool
c_enum_header_has_payload(const MIRDeclHeader *header)
{
    for (size_t i = 0; i < mir_decl_header_enum_variant_count(header); i++) {
        if (mir_decl_enum_variant_param_count(
                mir_decl_header_enum_variant(header, i)) > 0)
            return true;
    }
    return false;
}

static bool
emit_c_nominal_forward_decls_for_kind(
    TranspilerCtx *ctx,
    const MIRDeclHeaderInventory *inventory,
    ASTNodeType decl_type)
{
    CodeBuf *out = ctx != NULL ? ctx->out : NULL;

    if (out == NULL || inventory == NULL)
        return false;
    for (size_t i = 0; i < inventory->count; i++) {
        const MIRDeclHeader *header =
            mir_decl_header_inventory_get(inventory, i);
        ASTNodeType header_type = mir_decl_header_ast_type_or(
            header, AST_PROGRAM);
        const char *name;

        if (header == NULL || header_type != decl_type)
            continue;
        if (decl_type == AST_ENUM_DECL && !c_enum_header_has_payload(header))
            continue;
        name = mir_decl_header_name(header);
        if (name == NULL || name[0] == '\0') {
            transpiler_set_mir_inventory_missing(
                ctx,
                "MIR nominal declaration header is missing its name for type %d",
                (int)decl_type);
            return false;
        }
        emit_c_nominal_forward_typedef(out, name);
    }
    return true;
}

/* Spellings the runtime and libc headers of the emitted file already use. */
static bool
c_header_declares_name(const char *name)
{
    static const char *const names[] = {
        "FILE", "DIR",
#define PGY_BUILTIN_NAME_RESERVED(family, source_name) source_name,
#include "../semantic/builtin_name_reservation.def"
#undef PGY_BUILTIN_NAME_RESERVED
#define PGY_BUILTIN_CAPABILITY(identity, stable_id, source_name, primary, \
                               secondary, policy) source_name,
#include "../semantic/builtin_capability_registry.def"
#undef PGY_BUILTIN_CAPABILITY
    };

    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        if (strcmp(names[i], name) == 0)
            return true;
    }
    return false;
}

/* A program may give a type such a spelling, as in `struct Floor`. The headers
 * are then read with their own use of it renamed, which leaves the spelling to
 * the program. */
static void
emit_c_header_name_guards(TranspilerCtx *ctx, bool before_headers)
{
    MIRDeclHeaderInventory inventory;

    transpiler_active_decl_header_inventory(ctx, &inventory);
    for (size_t i = 0; i < inventory.count; i++) {
        const MIRDeclHeader *header =
            mir_decl_header_inventory_get(&inventory, i);
        ASTNodeType type = mir_decl_header_ast_type_or(header, AST_PROGRAM);
        const char *name = header != NULL ? mir_decl_header_name(header) : NULL;

        if (name == NULL || type == AST_PROGRAM || type == AST_FUNC_DECL
            || type == AST_TYPE_ALIAS || type == AST_ABILITY_DECL
            || !c_header_declares_name(name))
            continue;
        if (before_headers)
            codebuf_write(ctx->out, "#define %s PgyHeader_%s\n", name, name);
        else
            codebuf_write(ctx->out, "#undef %s\n", name);
    }
}

static bool
emit_c_nominal_forward_decls(TranspilerCtx *ctx)
{
    MIRDeclHeaderInventory inventory;

    if (ctx == NULL || ctx->out == NULL)
        return false;
    transpiler_active_decl_header_inventory(ctx, &inventory);
    /* Keep the historical category order, but source every name and kind
     * from the MIR declaration-header owner. No AST declaration payload is
     * needed for this pass. */
    if (!emit_c_nominal_forward_decls_for_kind(
            ctx, &inventory, AST_CLASS_DECL)
        || !emit_c_nominal_forward_decls_for_kind(
            ctx, &inventory, AST_ENUM_DECL)
        || !emit_c_nominal_forward_decls_for_kind(
            ctx, &inventory, AST_PARTY_DECL)
        || !emit_c_nominal_forward_decls_for_kind(
            ctx, &inventory, AST_ROSTER_DECL)
        || !emit_c_nominal_forward_decls_for_kind(
            ctx, &inventory, AST_RELATION_DECL)
        || !emit_c_nominal_forward_decls_for_kind(
            ctx, &inventory, AST_EFFECT_DECL)
        || !emit_c_nominal_forward_decls_for_kind(
            ctx, &inventory, AST_ZONE_DECL)
        || !emit_c_nominal_forward_decls_for_kind(
            ctx, &inventory, AST_WORLD_DECL)) {
        return false;
    }
    codebuf_write(ctx->out, "\n");
    return true;
}

static bool
transpiler_is_synthetic_executable_func(ASTNode *fn)
{
    const char *name;

    if (fn == NULL || fn->type != AST_FUNC_DECL)
        return false;
    name = ast_declaration_name(fn);
    return name != NULL && strcmp(name, "__pgy_top_level_exec") == 0;
}

/* Emit the prototypes whose first nameable stage is `stage`; the synthetic
 * top-level executable keeps its place after the named functions. */
static void
emit_c_function_forwards_at_stage(TranspilerCtx *ctx,
                                  ASTNode **functions,
                                  size_t function_count,
                                  const TranspilerFuncForwardStage *stages,
                                  TranspilerFuncForwardStage stage)
{
    ASTNode *synthetic = NULL;

    for (size_t i = 0; stages != NULL && i < function_count; i++) {
        if (stages[i] != stage)
            continue;
        if (transpiler_is_synthetic_executable_func(functions[i])) {
            synthetic = functions[i];
            continue;
        }
        emit_func_forward_decl_named(functions[i],
            transpiler_c_user_callable_symbol(ctx,
                ast_declaration_name(functions[i])),
            ctx->out, ctx);
    }
    if (synthetic != NULL)
        emit_func_forward_decl(synthetic, ctx->out, ctx);
}

/* -----------------------------------------------------------------
 * Program emitter
 * ----------------------------------------------------------------- */

static void
transpiler_emit_machine_layer_runtime_bind(TranspilerCtx *ctx)
{
    const PgyVerifiedProjectionPlanRow *plan;

    if (!transpiler_machine_layer_projection_is_bound(ctx))
        return;
    plan = ctx->projection_plan;
    write_indent(ctx);
    codebuf_write(ctx->out,
        "if (!pgy_machine_layer_runtime_bind_mapping_export(UINT64_C(%" PRIu64
        "), UINT64_C(%" PRIu64 "), UINT64_C(%" PRIu64
        "), UINT64_C(%" PRIu64 "), UINT32_C(%" PRIu32
        "), UINT32_C(%" PRIu32 "))) {\n",
        plan->machine_layer_manifest_fingerprint,
        plan->machine_layer_physical_manifest_fingerprint,
        plan->machine_layer_physical_grant_base,
        plan->machine_layer_physical_grant_size,
        plan->machine_layer_physical_grant_mode,
        plan->machine_layer_runtime_provider_required ? 1u : 0u);
    ctx->indent++;
    write_indent(ctx);
    codebuf_write(ctx->out,
        "fputs(\"machine-layer runtime bind rejected\\n\", stderr);\n");
    write_indent(ctx);
    codebuf_write(ctx->out, "return 1;\n");
    ctx->indent--;
    write_indent(ctx);
    codebuf_write(ctx->out, "}\n");
}

void
emit_program(TranspilerCtx *ctx)
{
    ASTNode *synthetic_executable_func = NULL;
    ASTNode **abilities = NULL;
    ASTNode **types = NULL;
    ASTNode **externs = NULL;
    ASTNode **functions = NULL;
    ASTNode **intents = NULL;
    ASTNode **roles = NULL;
    ASTNode **parties = NULL;
    ASTNode **rosters = NULL;
    ASTNode **relations = NULL;
    ASTNode **effects = NULL;
    ASTNode **zones = NULL;
    ASTNode **worlds = NULL;
    ASTNode **events = NULL;
    size_t ability_count = 0;
    size_t type_count = 0;
    size_t exten_count = 0;
    size_t function_count = 0;
    size_t intent_count = 0;
    size_t role_count = 0;
    size_t party_count = 0;
    size_t roster_count = 0;
    size_t relation_count = 0;
    size_t effect_count = 0;
    size_t zone_count = 0;
    size_t world_count = 0;
    size_t event_count = 0;
    bool has_main_function = false;
    bool has_top_level_exec = false;
    const char *main_function_name = NULL;
    TranspilerFuncForwardStage *forward_stages = NULL;

    if (!transpiler_active_has_mir(ctx))
        return;

    has_main_function = transpiler_active_has_main_function(ctx);
    main_function_name = transpiler_active_main_function_name(ctx);
    has_top_level_exec = transpiler_active_has_top_level_exec(ctx);
    transpiler_active_inventory(ctx, AST_ABILITY_DECL, &abilities, &ability_count);
    transpiler_active_inventory(ctx, AST_CLASS_DECL, &types, &type_count);
    transpiler_active_externs(ctx, &externs, &exten_count);
    transpiler_active_inventory(ctx, AST_FUNC_DECL, &functions, &function_count);
    transpiler_active_inventory(ctx, AST_INTENT_DECL, &intents, &intent_count);
    transpiler_active_inventory(ctx, AST_ROLE_DECL, &roles, &role_count);
    transpiler_active_inventory(ctx, AST_PARTY_DECL, &parties, &party_count);
    transpiler_active_inventory(ctx, AST_ROSTER_DECL, &rosters, &roster_count);
    transpiler_active_inventory(ctx, AST_RELATION_DECL, &relations, &relation_count);
    transpiler_active_inventory(ctx, AST_EFFECT_DECL, &effects, &effect_count);
    transpiler_active_inventory(ctx, AST_ZONE_DECL, &zones, &zone_count);
    transpiler_active_inventory(ctx, AST_WORLD_DECL, &worlds, &world_count);
    transpiler_active_inventory(ctx, AST_EVENT_DECL, &events, &event_count);
    for (size_t i = 0; i < function_count; i++) {
        if (transpiler_is_synthetic_executable_func(functions[i])) {
            synthetic_executable_func = functions[i];
            break;
        }
    }
    if (has_top_level_exec && synthetic_executable_func == NULL) {
        transpiler_set_mir_inventory_missing(ctx,
            "MIR-only C path missing synthetic top-level executable function '__pgy_top_level_exec'");
        return;
    }
    if (has_main_function
        && (main_function_name == NULL
            || transpiler_active_decl_header_of_type(
                   ctx, AST_FUNC_DECL, main_function_name) == NULL)) {
        transpiler_set_mir_inventory_missing(ctx,
            "MIR-only C path missing registered executable function '%s'",
            main_function_name != NULL ? main_function_name : "Main");
        return;
    }
    MIRMainExitKind main_exit_kind = mir_program_main_exit_kind(
        transpiler_active_mir_identity(ctx));
    if (has_main_function
        && main_exit_kind != MIR_MAIN_EXIT_ZERO
        && main_exit_kind != MIR_MAIN_EXIT_INT_RESULT) {
        transpiler_set_mir_inventory_missing(ctx,
            "MIR-only C path has no process exit status for entrypoint '%s'",
            main_function_name);
        return;
    }

    /* File header */
    codebuf_write(ctx->out,
        "/*\n"
        " * Generated by the Pergyra compiler C backend\n"
        " * Do not edit manually.\n"
        " *\n"
        " * Build contract (the pgy driver passes these automatically):\n"
        " *   -fwrapv               signed Int/Long arithmetic is defined as\n"
        " *                         two's-complement wrap, matching the LLVM leg\n"
        " *   -fno-strict-aliasing  runtime containers rely on byte-level views\n"
        " * Recompiling this file without those flags reopens undefined\n"
        " * behavior that the Pergyra toolchain has closed.\n"
        " */\n"
        "#if !defined(__GNUC__) && !defined(__clang__)\n"
        "#error \"Pergyra emitted C requires a compiler honoring -fwrapv and -fno-strict-aliasing (GCC or Clang)\"\n"
        "#endif\n");
    emit_c_header_name_guards(ctx, true);
    codebuf_write(ctx->out,
        "#include <stdint.h>\n"
        "#include <stdbool.h>\n"
        "#include <stdatomic.h>\n"
        "#include <stdio.h>\n"
        "#include <stdlib.h>\n");
    codebuf_write(ctx->out,
        "#ifndef PGY_INTENT_OBSERVABILITY_ENABLED\n"
        "#define PGY_INTENT_OBSERVABILITY_ENABLED %d\n"
        "#endif\n",
        ctx->uses_intent_observability ? 1 : 0);
    codebuf_write(ctx->out,
        "#include \"pgy_runtime.h\"\n"
        "#include \"pgy_parallel.h\"\n"
        "#include \"pgy_lane_scheduler.h\"\n"
        "#include \"pgy_channel.h\"\n"
        "#ifndef PGY_EVENT_MAX_HANDLERS\n"
        "#define PGY_EVENT_MAX_HANDLERS 16\n"
        "#endif\n\n");
    emit_c_header_name_guards(ctx, false);

    /*
     * Multi-pass strategy for valid C output:
     *   Pass 1: ability declarations (vtable typedefs)
     *   Pass 1.5: owner-scheduled enum/class value declarations
     *   Pass 3: role declarations (vtable instances + methods)
     *   Pass 4: function declarations (file scope)
     *   Pass 5: remaining top-level statements wrapped in main()
     */

    /* Pass 0.5: nominal forward typedefs used by ability signatures. */
    if (!emit_c_nominal_forward_decls(ctx))
        return;

    /* Pass 1: abilities (vtable typedefs) */
    for (size_t i = 0; i < ability_count; i++)
        emit_ability_decl(abilities[i], ctx);

    /* Type aliases do not own nominal/enum by-value layout dependencies. */
    for (size_t i = 0; i < type_count; i++) {
        ASTNode *type_decl = types[i];
        if (type_decl != NULL && type_decl->type == AST_TYPE_ALIAS)
            emit_statement(type_decl, ctx);
    }

    /* Pass 1.4: staged function prototypes. Each one is emitted at the first
     * stage whose declarations name its signature, so every hosted body
     * emitted after that stage can call it. */
    forward_stages = transpiler_func_forward_stages_create(
        ctx, functions, function_count);
    if (function_count > 0 && forward_stages == NULL)
        return;
    emit_c_function_forwards_at_stage(ctx, functions, function_count,
        forward_stages, TRANSPILER_FUNC_FORWARD_STAGE_EARLY);
    for (size_t i = 0; i < intent_count; i++) {
        if (transpiler_can_forward_declare_intent_early(ctx, intents[i]))
            emit_intent_forward_decl(intents[i], ctx->out, ctx);
    }

    /* Semantic MIR field/payload rows own the by-value dependency schedule. */
    if (!transpiler_emit_mir_type_declarations(ctx, types, type_count)) {
        free(forward_stages);
        return;
    }
    /* TryReadFile/TryWriteFile build Result<_, IoError> values in any body,
     * hosted method bodies included, so once the IoError enum is laid out
     * both specializations precede the first hosted body. */
    for (size_t i = 0; i < type_count; i++) {
        const char *type_name = types[i] != NULL
            && types[i]->type == AST_ENUM_DECL
            ? ast_declaration_name(types[i]) : NULL;
        if (type_name != NULL && strcmp(type_name, "IoError") == 0) {
            ensure_result_specialization_to(ctx, ctx->out, "String", "IoError");
            ensure_result_specialization_to(ctx, ctx->out, "Bool", "IoError");
            break;
        }
    }

    /* Pass 2.5: extern declarations */
    for (size_t i = 0; i < exten_count; i++)
        emit_extern_block(externs[i], ctx);

    /* Class/enum layouts are complete: prototypes over them and their
     * container specializations precede the first hosted body. */
    emit_c_function_forwards_at_stage(ctx, functions, function_count,
        forward_stages, TRANSPILER_FUNC_FORWARD_STAGE_NOMINAL_LAYOUTS);

    if (!transpiler_define_method_releases(ctx, NULL, false)) {
        free(forward_stages);
        return;
    }

    /* Pass 3: roles (vtable instances + free functions) */
    for (size_t i = 0; i < role_count; i++)
        emit_role_decl(roles[i], ctx);

    /* Pass 3.5/3.7: parties and rosters (struct + methods). Active MIR
     * selects the header identity directly; the AST inventory remains only
     * for the legacy non-MIR path. */
    if (transpiler_active_has_mir(ctx)) {
        MIRDeclHeaderInventory header_inventory;
        transpiler_active_decl_header_inventory(ctx, &header_inventory);
        for (size_t i = 0; i < header_inventory.count; i++) {
            const MIRDeclHeader *header =
                mir_decl_header_inventory_get(&header_inventory, i);
            if (header != NULL
                && mir_decl_header_ast_type_or(header, AST_PROGRAM)
                    == AST_PARTY_DECL)
                emit_party_decl_from_mir_header(header, ctx);
        }
        for (size_t i = 0; i < header_inventory.count; i++) {
            const MIRDeclHeader *header =
                mir_decl_header_inventory_get(&header_inventory, i);
            if (header != NULL
                && mir_decl_header_ast_type_or(header, AST_PROGRAM)
                    == AST_ROSTER_DECL)
                emit_roster_decl_from_mir_header(header, ctx);
        }
    } else {
        for (size_t i = 0; i < party_count; i++)
            emit_party_decl(parties[i], ctx);
        for (size_t i = 0; i < roster_count; i++)
            emit_roster_decl(rosters[i], ctx);
    }

    /* Pass 3.75: relations and effects (must precede zones that reference
     * them). Active MIR selects the declaration header directly; the AST
     * inventory remains only for the legacy non-MIR path. */
    if (transpiler_active_has_mir(ctx)) {
        MIRDeclHeaderInventory header_inventory;
        transpiler_active_decl_header_inventory(ctx, &header_inventory);
        for (size_t i = 0; i < header_inventory.count; i++) {
            const MIRDeclHeader *header =
                mir_decl_header_inventory_get(&header_inventory, i);
            if (header == NULL)
                continue;
            if (mir_decl_header_ast_type_or(header, AST_PROGRAM)
                    == AST_RELATION_DECL)
                emit_relation_decl_from_mir_header(header, ctx);
        }
        for (size_t i = 0; i < header_inventory.count; i++) {
            const MIRDeclHeader *header =
                mir_decl_header_inventory_get(&header_inventory, i);
            if (header == NULL)
                continue;
            if (mir_decl_header_ast_type_or(header, AST_PROGRAM)
                    == AST_EFFECT_DECL)
                emit_effect_decl_from_mir_header(header, ctx);
        }
    } else {
        for (size_t i = 0; i < relation_count; i++)
            emit_relation_decl(relations[i], ctx);
        for (size_t i = 0; i < effect_count; i++)
            emit_effect_decl(effects[i], ctx);
    }

    /* Pass 3.8: zones (struct + methods + sync helpers). Active MIR selects
     * the declaration header directly; AST payloads remain only for the
     * legacy path and explicit compatibility surfaces inside the emitter. */
    if (transpiler_active_has_mir(ctx)) {
        MIRDeclHeaderInventory header_inventory;
        transpiler_active_decl_header_inventory(ctx, &header_inventory);
        for (size_t i = 0; i < header_inventory.count; i++) {
            const MIRDeclHeader *header =
                mir_decl_header_inventory_get(&header_inventory, i);
            if (header != NULL
                && mir_decl_header_ast_type_or(header, AST_PROGRAM)
                    == AST_ZONE_DECL)
                emit_zone_decl_from_mir_header(header, ctx);
        }
    } else {
        for (size_t i = 0; i < zone_count; i++)
            emit_zone_decl(zones[i], ctx);
    }

    /* Pass 3.85: now that zones are declared, emit intent prototypes that
     * depend on zone types before world methods are emitted. */
    for (size_t i = 0; i < intent_count; i++) {
        if (!transpiler_can_forward_declare_intent_early(ctx, intents[i]))
            emit_intent_forward_decl(intents[i], ctx->out, ctx);
    }
    emit_c_function_forwards_at_stage(ctx, functions, function_count,
        forward_stages, TRANSPILER_FUNC_FORWARD_STAGE_AFTER_ZONES);

    /* Pass 3.9: worlds (struct + methods). Active MIR selects the
     * declaration header directly; world state and command rows are consumed
     * from that header and fail closed when incomplete. */
    if (transpiler_active_has_mir(ctx)) {
        MIRDeclHeaderInventory header_inventory;
        transpiler_active_decl_header_inventory(ctx, &header_inventory);
        for (size_t i = 0; i < header_inventory.count; i++) {
            const MIRDeclHeader *header =
                mir_decl_header_inventory_get(&header_inventory, i);
            if (header != NULL
                && mir_decl_header_ast_type_or(header, AST_PROGRAM)
                    == AST_WORLD_DECL)
                emit_world_decl_from_mir_header(header, ctx);
        }
    } else {
        for (size_t i = 0; i < world_count; i++)
            emit_world_decl(worlds[i], ctx);
    }

    /* Pass 3.95: class/subject layouts and forwards are emitted in the
     * owner-scheduled type pass, but their MIR bodies wait until every domain
     * value type is complete.  A hosted method may take a later object/zone
     * by value, so defining it during the class layout pass would expose an
     * incomplete C parameter type. Every layout is complete here, so the
     * remaining staged prototypes go out first. */
    emit_c_function_forwards_at_stage(ctx, functions, function_count,
        forward_stages, TRANSPILER_FUNC_FORWARD_STAGE_HOSTED_BODIES);
    free(forward_stages);
    if (!transpiler_define_method_releases(ctx, NULL, true)
        || !transpiler_emit_class_method_bodies_from_inventory(ctx))
        return;

    for (size_t i = 0; i < event_count; i++)
        emit_event_decl(events[i], ctx);

    for (size_t i = 0; i < function_count; i++) {
        if (!transpiler_mir_or_ast_function_is_generic(
                transpiler_find_mir_function(ctx, functions[i]), functions[i]))
            emit_func_forward_decl_named(
                functions[i],
                transpiler_c_user_callable_symbol(ctx,
                    ast_declaration_name(functions[i])),
                ctx->decls,
                ctx);
    }
    if (synthetic_executable_func != NULL)
        emit_func_forward_decl(synthetic_executable_func, ctx->decls, ctx);
    for (size_t i = 0; i < intent_count; i++)
        emit_intent_forward_decl(intents[i], ctx->decls, ctx);

    /* Pass 4: functions. Emit in two sub-passes so that helpers
     * (parallel context structs, wrapper functions) generated during
     * function emission are available.  First pass: emit all functions
     * into a temporary buffer. */
    {
        CodeBuf *func_buf = codebuf_create();
        CodeBuf *saved_out = ctx->out;
        ctx->out = func_buf;
        for (size_t i = 0; i < function_count; i++) {
            if (transpiler_is_synthetic_executable_func(functions[i]))
                continue;
            if (!transpiler_mir_or_ast_function_is_generic(
                    transpiler_find_mir_function(ctx, functions[i]),
                    functions[i]))
                emit_func_decl_named(
                    functions[i],
                    transpiler_c_user_callable_symbol(ctx,
                        ast_declaration_name(functions[i])),
                    ctx->out,
                    ctx);
        }
        if (synthetic_executable_func != NULL)
            emit_func_decl(synthetic_executable_func, ctx);
        for (size_t i = 0; i < intent_count; i++)
            emit_intent_decl(intents[i], func_buf, ctx);
        ctx->out = saved_out;

        /* Emit forward declarations after function emission so late-added
         * helper declarations, including generic specializations, are visible. */
        if (ctx->decls->len > 0) {
            codebuf_write(ctx->out, "\n");
            codebuf_write_raw(ctx->out, ctx->decls->data, ctx->decls->len);
        }

        /* Parallel/async wrappers precede the helpers: helper-resident
         * functions (generic specializations) reference the wrappers by
         * name, and the wrappers' own callees are already covered by the
         * forward declarations above. */
        if (ctx->wrappers->len > 0) {
            codebuf_write(ctx->out, "\n");
            codebuf_write_raw(ctx->out, ctx->wrappers->data,
                              ctx->wrappers->len);
        }

        /* Emit helpers (generic specializations and other late defs) */
        if (ctx->helpers->len > 0) {
            codebuf_write(ctx->out, "\n");
            codebuf_write_raw(ctx->out, ctx->helpers->data, ctx->helpers->len);
        }

        /* Then emit the function bodies */
        if (func_buf->len > 0) {
            codebuf_write_raw(ctx->out, func_buf->data, func_buf->len);
        }
        codebuf_destroy(func_buf);
    }

    /* Check if a Main() function exists */
    /* Generate int main(int argc, char **argv) { ... } */
    if (has_top_level_exec || has_main_function) {
        bool needs_thread_pool = transpiler_requires_thread_pool(ctx);
        codebuf_write(ctx->out, "\nint\nmain(int argc, char **argv)\n{\n");
        ctx->indent++;

        /* Arm the resource-budget wall-clock deadline first, so the host's
         * PGY_BUDGET_WALL_MS bounds the whole run (no-op unless set). */
        write_indent(ctx);
        codebuf_write(ctx->out, "pgy_budget_wall_arm_export();\n");

        /* Initialize runtime */
        write_indent(ctx);
        codebuf_write(ctx->out, "pgy_args_init(argc, argv);\n");
        transpiler_emit_machine_layer_runtime_bind(ctx);
        if (needs_thread_pool) {
            write_indent(ctx);
            codebuf_write(ctx->out, "pgy_pool_init(0);\n");
        }
        codebuf_write(ctx->out, "\n");

        /* Emit top-level statements inside main() */
        if (synthetic_executable_func != NULL) {
            write_indent(ctx);
            codebuf_write(ctx->out, "__pgy_top_level_exec();\n");
        }

        /* An Int result of Main is the process exit status; it is returned
         * after the runtime below has drained and shut down. */
        bool main_status = has_main_function
            && main_exit_kind == MIR_MAIN_EXIT_INT_RESULT;
        if (main_status) {
            write_indent(ctx);
            codebuf_write(ctx->out, "int32_t pgy_main_status = %s();\n",
                transpiler_c_user_callable_symbol(ctx, main_function_name));
        } else if (has_main_function) {
            write_indent(ctx);
            codebuf_write(ctx->out, "%s();\n",
                transpiler_c_user_callable_symbol(ctx, main_function_name));
        }

        /* Detached async blocks finish before the program exits. */
        if (ctx->uses_detached_async) {
            write_indent(ctx);
            codebuf_write(ctx->out, "pgy_async_drain_detached();\n");
        }

        /* Shutdown runtime */
        if (needs_thread_pool) {
            write_indent(ctx);
            codebuf_write(ctx->out, "pgy_pool_shutdown();\n");
        }

        write_indent(ctx);
        codebuf_write(ctx->out, main_status
            ? "return (int)pgy_main_status;\n" : "return 0;\n");
        ctx->indent--;
        codebuf_write(ctx->out, "}\n");
    }
}

#include "c/transpiler_domain_role_emit.h"

void
emit_event_invoke(ASTNode *node, TranspilerCtx *ctx)
{
    /* Event invoke is handled in emit_call for function-style invocation */
    (void)node;
    (void)ctx;
}
