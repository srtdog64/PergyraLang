/* Declaration-metadata JSON dump owner (schema pgy.mir.v1).
 * Split from mir_json_dump.c by responsibility: nominal/ability/enum/role
 * declaration headers, their fields, generic params, methods, and variants.
 * Instruction/routine/program serialization stays in mir_json_dump.c. */

#include "../mir.h"
#include "mir_decl_headers.h"
#include "mir_json_dump_decl.h"
#include "mir_json_dump_internal.h"
#include "mir_nominal_abi_layout.h"
#include "mir_type_helpers.h"

#include <stdio.h>
#include <stdlib.h>

#include "../../parser/ast_api.h"
#include "../../semantic/callable_contract_vocabulary.h"

static const char *
mir_json_nominal_kind_name(NominalDeclKind kind)
{
    switch (kind) {
    case NOMINAL_DECL_SUBJECT: return "subject";
    case NOMINAL_DECL_VESSEL:  return "vessel";
    case NOMINAL_DECL_STRUCT:  return "struct";
    case NOMINAL_DECL_OBJECT:  return "object";
    case NOMINAL_DECL_TOBJECT: return "tobject";
    case NOMINAL_DECL_CLASS:
    default:                   return "class";
    }
}

static void
mir_json_emit_ability_ref(FILE *out, const MIRAbilityRef *ref);

#define PGY_MIR_DECL_FIELD_KIND(identity, stable_id, spelling_value,          \
                                ast_label_value)                              \
    static const char kMirDeclFieldKind##identity[] = spelling_value;
#include "mir_decl_field_kind_vocabulary.def"
#undef PGY_MIR_DECL_FIELD_KIND

static const char *
mir_json_decl_field_kind_name(const MIRDeclField *field)
{
    switch (mir_decl_field_kind_or(field, MIR_DECL_FIELD_UNKNOWN)) {
    case MIR_DECL_FIELD_CLASS:
        return kMirDeclFieldKindFIELD;
    case MIR_DECL_FIELD_SHARED:
        return kMirDeclFieldKindSHARED_FIELD;
    case MIR_DECL_FIELD_ROSTER_SLOT:
        return kMirDeclFieldKindROSTER_SLOT;
    case MIR_DECL_FIELD_WORLD_ROSTER_SLOT:
        return kMirDeclFieldKindWORLD_ROSTER;
    case MIR_DECL_FIELD_WORLD_ZONE_SLOT:
        return kMirDeclFieldKindWORLD_ZONE;
    case MIR_DECL_FIELD_DOMAIN_SLOT:
        if (mir_decl_field_is_subject_like(field))
            return kMirDeclFieldKindSUBJECT_SLOT;
        if (mir_decl_field_is_tobject_like(field))
            return kMirDeclFieldKindTOBJECT_SLOT;
        if (mir_decl_field_is_binding_like(field))
            return kMirDeclFieldKindBINDING_SLOT;
        return kMirDeclFieldKindOBJECT_SLOT;
    case MIR_DECL_FIELD_ZONE_LAYER_SLOT:
        if (mir_decl_field_is_relation_layer(field))
            return mir_decl_field_is_pool_layer(field)
                ? kMirDeclFieldKindRELATION_POOL
                : kMirDeclFieldKindRELATION_SLOT;
        return mir_decl_field_is_pool_layer(field)
            ? kMirDeclFieldKindEFFECT_POOL : kMirDeclFieldKindEFFECT_SLOT;
    case MIR_DECL_FIELD_ROLE_SLOT:
        return kMirDeclFieldKindROLE_SLOT;
    case MIR_DECL_FIELD_UNKNOWN:
    default:
        return "unknown";
    }
}

static void
mir_json_emit_decl_fields(FILE *out, const MIRDeclHeader *header)
{
    size_t emitted = 0;
    fputs(",\"fields\":[", out);
    for (size_t f = 0; f < mir_decl_header_field_count(header); f++) {
        const MIRDeclField *field = mir_decl_header_field(header, f);
        if (mir_decl_field_kind_or(field, MIR_DECL_FIELD_UNKNOWN)
            == MIR_DECL_FIELD_ROLE_SLOT)
            continue;
        if (emitted > 0)
            fputc(',', out);
        fputs("{\"name\":", out);
        mir_json_emit_str_or_null(out, mir_decl_field_name(field));
        fputs(",\"type\":", out);
        mir_json_emit_str_or_null(out, mir_decl_field_type_name(field));
        fputs(",\"field_kind\":", out);
        mir_json_emit_str(out, mir_json_decl_field_kind_name(field));
        /* pgy.mir.v1 declaration-field identity key: "source_syntax_id". */
        fprintf(out, ",\"source_syntax_id\":%u",
                mir_decl_field_source_syntax_id(field));
        {
            ASTNode *initializer = mir_decl_field_initializer(field);
            if (initializer != NULL) {
                fputs(",\"default\":", out);
                mir_json_emit_expr_or_null(out, initializer);
            }
        }
        fputc('}', out);
        emitted++;
    }
    fputc(']', out);
}

static void
mir_json_emit_decl_role_slots(FILE *out, const MIRDeclHeader *header)
{
    size_t emitted = 0;

    fputs(",\"role_slots\":[", out);
    for (size_t f = 0; f < mir_decl_header_field_count(header); f++) {
        const MIRDeclField *field = mir_decl_header_field(header, f);
        size_t ability_count;

        if (mir_decl_field_kind_or(field, MIR_DECL_FIELD_UNKNOWN)
            != MIR_DECL_FIELD_ROLE_SLOT)
            continue;
        if (emitted > 0)
            fputc(',', out);
        fputs("{\"name\":", out);
        mir_json_emit_str_or_null(out, mir_decl_field_name(field));
        fprintf(out, ",\"dynamic\":%s,\"abilities\":[",
                mir_decl_field_is_dynamic(field) ? "true" : "false");
        ability_count = mir_decl_field_required_ability_count(field);
        for (size_t a = 0; a < ability_count; a++) {
            if (a > 0)
                fputc(',', out);
            mir_json_emit_ability_ref(
                out, mir_decl_field_required_ability_ref(field, a));
        }
        fputs("]}", out);
        emitted++;
    }
    fputc(']', out);
}

static void
mir_json_emit_decl_zone_authorities(FILE *out, const MIRDeclHeader *header)
{
    size_t count = mir_decl_header_zone_authority_count(header);

    fputs(",\"zone_authorities\":[", out);
    for (size_t i = 0; i < count; i++) {
        const MIRDeclZoneAuthority *authority =
            mir_decl_header_zone_authority(header, i);
        size_t ability_count =
            mir_decl_zone_authority_required_ability_count(authority);
        if (i > 0)
            fputc(',', out);
        fputs("{\"subject_slot\":", out);
        mir_json_emit_str_or_null(
            out, mir_decl_zone_authority_subject_slot_name(authority));
        fputs(",\"requires\":[", out);
        for (size_t a = 0; a < ability_count; a++) {
            if (a > 0)
                fputc(',', out);
            mir_json_emit_ability_ref(
                out,
                mir_decl_zone_authority_required_ability_ref(authority, a));
        }
        fputs("]}", out);
    }
    fputc(']', out);
}

static void
mir_json_emit_decl_generic_params(FILE *out, const MIRDeclHeader *header)
{
    size_t count = mir_decl_header_generic_param_count(header);

    if (count == 0)
        return;
    fputs(",\"generic_params\":[", out);
    for (size_t i = 0; i < count; i++) {
        const MIRDeclGenericParam *param =
            mir_decl_header_generic_param(header, i);
        if (i > 0)
            fputc(',', out);
        fputs("{\"name\":", out);
        mir_json_emit_str_or_null(out, mir_decl_generic_param_name(param));
        fputs(",\"constraint\":", out);
        mir_json_emit_str_or_null(
            out, mir_decl_generic_param_constraint_type_name(param));
        fputs(",\"default_type\":", out);
        mir_json_emit_str_or_null(
            out, mir_decl_generic_param_default_type_name(param));
        fputc('}', out);
    }
    fputc(']', out);
}

static void
mir_json_emit_decl_method_params(FILE *out, const MIRDeclMethod *method)
{
    fputs(",\"params\":[", out);
    for (size_t p = 0; p < mir_decl_method_param_count(method); p++) {
        FuncParam *param = mir_decl_method_param(method, p);
        if (p > 0)
            fputc(',', out);
        fputs("{\"name\":", out);
        mir_json_emit_str_or_null(out, param != NULL ? param->name : NULL);
        fputs(",\"type\":", out);
        mir_json_emit_str_or_null(out,
            mir_decl_method_param_type_name(method, p));
        fputc('}', out);
    }
    fputc(']', out);
}

static void
mir_json_emit_mask_names(FILE *out, uint32_t mask,
                         PgyCallableContractAxis axis,
                         bool local_when_zero)
{
    bool first = true;
    size_t count = pgy_callable_contract_vocabulary_axis_count(axis);
    fputc('[', out);
    if (mask == 0 && local_when_zero) {
        const PgyCallableContractWordSpec *zero =
            pgy_callable_contract_vocabulary_at_rank(axis, count - 1);
        mir_json_emit_str_or_null(out, zero->spelling);
    } else {
        for (size_t i = 0; i < count; i++) {
            const PgyCallableContractWordSpec *spec =
                pgy_callable_contract_vocabulary_at_rank(axis, i);
            if (spec == NULL || spec->mask == 0 ||
                (mask & spec->mask) == 0)
                continue;
            if (!first)
                fputc(',', out);
            mir_json_emit_str_or_null(out, spec->spelling);
            first = false;
        }
    }
    fputc(']', out);
}

static void
mir_json_emit_decl_method_contract(FILE *out, const MIRDeclMethod *method)
{
    fputs(",\"callable_kind\":", out);
    mir_json_emit_str_or_null(
        out, mir_decl_method_is_action_like(method) ? "action" : "function");
    fputs(",\"contract\":{\"requires\":[", out);
    for (size_t i = 0; i <
            mir_decl_method_required_ability_count(method); i++) {
        if (i > 0)
            fputc(',', out);
        mir_json_emit_ability_ref(
            out, mir_decl_method_required_ability_ref(method, i));
    }
    fputs("],\"within\":", out);
    mir_json_emit_str_or_null(out, mir_decl_method_within_zone(method));
    fputs(",\"causes\":", out);
    mir_json_emit_str_or_null(out, mir_decl_method_causes_effect(method));
    fputs(",\"authorized_by\":[", out);
    for (size_t i = 0; i < mir_decl_method_authorized_by_count(method); i++) {
        if (i > 0)
            fputc(',', out);
        mir_json_emit_str_or_null(out, mir_decl_method_authorized_by(method, i));
    }
    fputs("],\"caps_present\":", out);
    fputs(mir_decl_method_has_caps_clause(method) ? "true" : "false", out);
    fputs(",\"caps\":", out);
    mir_json_emit_mask_names(
        out, mir_decl_method_declared_capabilities(method),
        PGY_CALLABLE_CONTRACT_AXIS_CAPABILITY, false);
    fputs(",\"effects_present\":", out);
    fputs(mir_decl_method_has_effects_clause(method) ? "true" : "false", out);
    fputs(",\"effects\":", out);
    mir_json_emit_mask_names(
        out, mir_decl_method_declared_effects(method),
        PGY_CALLABLE_CONTRACT_AXIS_EFFECT,
        mir_decl_method_has_effects_clause(method));
    fputc('}', out);
}

static void
mir_json_emit_decl_methods(FILE *out,
                           const MIRDeclHeader *header,
                           bool include_params)
{
    fputs(",\"methods\":[", out);
    for (size_t m = 0; m < mir_decl_header_method_count(header); m++) {
        const MIRDeclMethod *method = mir_decl_header_method(header, m);
        if (m > 0)
            fputc(',', out);
        fputs("{\"name\":", out);
        mir_json_emit_str_or_null(out, mir_decl_method_name(method));
        fputs(",\"return\":", out);
        mir_json_emit_str_or_null(out,
            mir_decl_method_return_type_name(method));
        mir_json_emit_decl_method_contract(out, method);
        if (include_params)
            mir_json_emit_decl_method_params(out, method);
        fprintf(out, ",\"source_syntax_id\":%u",
                mir_decl_method_source_syntax_id(method));
        fputc('}', out);
    }
    fputc(']', out);
}

static void
mir_json_emit_ability_ref(FILE *out, const MIRAbilityRef *ref)
{
    fputs("{\"base\":", out);
    mir_json_emit_str_or_null(out, mir_ability_ref_base_name(ref));
    fputs(",\"actuals\":[", out);
    for (size_t i = 0; i < mir_ability_ref_actual_arg_count(ref); i++) {
        if (i > 0)
            fputc(',', out);
        mir_json_emit_str_or_null(
            out, mir_ability_ref_actual_arg_type_name(ref, i));
    }
    fputs("]}", out);
}

static void
mir_json_emit_role_includes(FILE *out, const MIRDeclHeader *header)
{
    fputs(",\"includes\":[", out);
    for (size_t i = 0; i < mir_decl_header_role_include_count(header); i++) {
        const MIRDeclRoleInclude *include =
            mir_decl_header_role_include(header, i);
        if (i > 0)
            fputc(',', out);
        mir_json_emit_str_or_null(out, mir_decl_role_include_name(include));
    }
    fputc(']', out);
}

static void
mir_json_emit_role_impls(FILE *out, const MIRDeclHeader *header)
{
    fputs(",\"impls\":[", out);
    for (size_t i = 0; i < mir_decl_header_role_impl_count(header); i++) {
        const MIRDeclRoleImpl *impl = mir_decl_header_role_impl(header, i);
        if (i > 0)
            fputc(',', out);
        fputs("{\"ability\":", out);
        mir_json_emit_ability_ref(out, mir_decl_role_impl_ability_ref(impl));
        fprintf(out, ",\"method_start\":%zu,\"method_count\":%zu}",
                mir_decl_role_impl_method_start_index(impl),
                mir_decl_role_impl_method_count(impl));
    }
    fputc(']', out);
}

static void
mir_json_emit_enum_variants(FILE *out, const MIRDeclHeader *header)
{
    fputs(",\"variants\":[", out);
    for (size_t v = 0; v < mir_decl_header_enum_variant_count(header); v++) {
        const MIRDeclEnumVariant *variant =
            mir_decl_header_enum_variant(header, v);
        if (v > 0)
            fputc(',', out);
        fputs("{\"name\":", out);
        mir_json_emit_str_or_null(out, mir_decl_enum_variant_name(variant));
        const size_t param_count =
            mir_decl_enum_variant_param_count(variant);
        fprintf(out, ",\"param_count\":%zu,\"param_types\":[",
                param_count);
        for (size_t p = 0; p < param_count; p++) {
            if (p > 0)
                fputc(',', out);
            mir_json_emit_str_or_null(
                out, mir_decl_enum_variant_param_type_name(variant, p)
            );
        }
        fputc(']', out);
        fputc('}', out);
    }
    fputc(']', out);
}

static bool
mir_json_decl_is_supported_nominal(ASTNodeType ast_type,
                                   NominalDeclKind nominal_kind)
{
    return ast_type == AST_ZONE_DECL
        || ast_type == AST_EFFECT_DECL
        || ast_type == AST_RELATION_DECL
        || ast_type == AST_PARTY_DECL
        || (ast_type == AST_CLASS_DECL
        && (nominal_kind == NOMINAL_DECL_STRUCT
            || nominal_kind == NOMINAL_DECL_CLASS
            || nominal_kind == NOMINAL_DECL_SUBJECT
            || nominal_kind == NOMINAL_DECL_VESSEL
            || nominal_kind == NOMINAL_DECL_OBJECT
            || nominal_kind == NOMINAL_DECL_TOBJECT));
}

static bool
mir_json_decl_is_unsupported_fact(ASTNodeType ast_type,
                                  NominalDeclKind nominal_kind)
{
    if (ast_type == AST_EVENT_DECL)
        return true;
    return ast_type == AST_CLASS_DECL
        && !mir_json_decl_is_supported_nominal(ast_type, nominal_kind);
}

static void
mir_json_emit_decl(FILE *out, const MIRDeclHeader *header)
{
    ASTNodeType ast_type = mir_decl_header_ast_type_or(header, AST_PROGRAM);
    NominalDeclKind nominal_kind =
        mir_decl_header_nominal_kind_or(header, NOMINAL_DECL_CLASS);

    if (mir_json_decl_is_supported_nominal(ast_type, nominal_kind)) {
        bool is_struct_decl = ast_type == AST_CLASS_DECL
            && nominal_kind == NOMINAL_DECL_STRUCT;
        const char *json_nominal_kind = ast_type == AST_ZONE_DECL
            ? "zone" : mir_json_nominal_kind_name(nominal_kind);
        if (ast_type == AST_EFFECT_DECL)
            json_nominal_kind = "effect";
        if (ast_type == AST_RELATION_DECL)
            json_nominal_kind = "relation";
        if (ast_type == AST_PARTY_DECL)
            json_nominal_kind = "party";
        fputs("{\"kind\":", out);
        mir_json_emit_str(out, is_struct_decl ? "struct"
            : ast_type == AST_EFFECT_DECL ? "effect"
            : ast_type == AST_RELATION_DECL ? "relation" : "class");
        fputs(",\"nominal_kind\":", out);
        mir_json_emit_str(out, json_nominal_kind);
        fputs(",\"name\":", out);
        mir_json_emit_str_or_null(out, mir_decl_header_name(header));
        fprintf(out, ",\"source_syntax_id\":%u",
                mir_decl_header_source_syntax_id(header));
        fputs(",\"source_module_path\":", out);
        mir_json_emit_str_or_null(out, header->source_module_path);
        mir_json_emit_decl_generic_params(out, header);
        mir_json_emit_decl_fields(out, header);
        if (is_struct_decl) {
            const MIRTypeLayout *layout = mir_decl_header_abi_layout(header);
            fprintf(out,
                    ",\"abi_layout_id\":%u,\"abi_layout_required\":%s",
                    header->abi_layout_id,
                    layout != NULL ? "true" : "false");
            fputs(",\"abi_layout\":", out);
            mir_json_emit_abi_layout_value(out, layout);
        }
        if (ast_type == AST_ZONE_DECL)
            mir_json_emit_decl_zone_authorities(out, header);
        if (ast_type == AST_PARTY_DECL)
            mir_json_emit_decl_role_slots(out, header);
        if (!is_struct_decl)
            mir_json_emit_decl_methods(out, header, false);
        fputc('}', out);
        return;
    }

    if (ast_type == AST_ABILITY_DECL) {
        fputs("{\"kind\":\"ability\",\"name\":", out);
        mir_json_emit_str_or_null(out, mir_decl_header_name(header));
        fprintf(out, ",\"source_syntax_id\":%u",
                mir_decl_header_source_syntax_id(header));
        fputs(",\"source_module_path\":", out);
        mir_json_emit_str_or_null(out, header->source_module_path);
        mir_json_emit_decl_generic_params(out, header);
        mir_json_emit_decl_methods(out, header, true);
        fputc('}', out);
        return;
    }

    if (ast_type == AST_ENUM_DECL) {
        fputs("{\"kind\":\"enum\",\"name\":", out);
        mir_json_emit_str_or_null(out, mir_decl_header_name(header));
        fprintf(out, ",\"source_syntax_id\":%u",
                mir_decl_header_source_syntax_id(header));
        fputs(",\"source_module_path\":", out);
        mir_json_emit_str_or_null(out, header->source_module_path);
        mir_json_emit_enum_variants(out, header);
        fputc('}', out);
        return;
    }

    if (ast_type == AST_ROLE_DECL) {
        fputs("{\"kind\":\"role\",\"name\":", out);
        mir_json_emit_str_or_null(out, mir_decl_header_name(header));
        fprintf(out, ",\"source_syntax_id\":%u",
                mir_decl_header_source_syntax_id(header));
        fputs(",\"source_module_path\":", out);
        mir_json_emit_str_or_null(out, header->source_module_path);
        fputs(",\"for_type\":", out);
        mir_json_emit_str_or_null(
            out, mir_decl_header_role_subject_type_name(header));
        mir_json_emit_decl_generic_params(out, header);
        mir_json_emit_role_includes(out, header);
        mir_json_emit_role_impls(out, header);
        mir_json_emit_decl_methods(out, header, true);
        fputc('}', out);
        return;
    }

    fputs("{\"kind\":\"unsupported\",\"ast_type\":", out);
    mir_json_emit_str(out, mir_source_node_type_name(ast_type));
    if (ast_type == AST_CLASS_DECL) {
        fputs(",\"nominal_kind\":", out);
        mir_json_emit_str(out, mir_json_nominal_kind_name(nominal_kind));
    }
    fputs(",\"name\":", out);
    mir_json_emit_str_or_null(out, mir_decl_header_name(header));
    fprintf(out, ",\"source_syntax_id\":%u",
            mir_decl_header_source_syntax_id(header));
    fputs(",\"source_module_path\":", out);
    mir_json_emit_str_or_null(out, header->source_module_path);
    fputc('}', out);
}

static void
mir_json_emit_extern_block_decl(FILE *out, ASTNode *node)
{
    size_t member_count = 0;
    bool first_member = true;

    fputs("{\"kind\":\"extern\",\"nominal_kind\":\"extern\",\"name\":", out);
    mir_json_emit_str_or_null(out, ast_extern_block_abi(node));
    fprintf(out, ",\"source_syntax_id\":%u,\"source_module_path\":",
            ast_node_stable_id(node));
    mir_json_emit_str_or_null(out, node->origin_path);
    fputs(",\"fields\":[],\"methods\":[", out);
    (void)ast_extern_block_declarations(node, &member_count);
    for (size_t i = 0; i < member_count; i++) {
        ASTNode *decl = ast_extern_block_declaration(node, i);
        if (decl == NULL || decl->type != AST_FUNC_DECL)
            continue;
        if (!first_member)
            fputc(',', out);
        first_member = false;
        fputs("{\"name\":", out);
        mir_json_emit_str_or_null(out, ast_declaration_name(decl));
        char *return_type =
            mir_capture_type_name(ast_func_return_type(decl), NULL);
        fputs(",\"return\":", out);
        mir_json_emit_str_or_null(out, return_type);
        free(return_type);
        /* Host-ABI members carry a signature and nothing else: the contract
         * object is the canonical empty shape shared with ability members. */
        fputs(",\"callable_kind\":\"function\",\"contract\":{"
              "\"requires\":[],\"within\":null,\"causes\":null,"
              "\"authorized_by\":[],\"caps_present\":false,\"caps\":[],"
              "\"effects_present\":false,\"effects\":[]}", out);
        fputs(",\"params\":[", out);
        for (size_t j = 0; j < ast_func_param_count(decl); j++) {
            FuncParam *param = ast_func_param(decl, j);
            if (j > 0)
                fputc(',', out);
            fputs("{\"name\":", out);
            mir_json_emit_str_or_null(
                out, param != NULL ? param->name : NULL);
            char *param_type = mir_capture_type_name(
                param != NULL ? param->type : NULL, NULL);
            fputs(",\"type\":", out);
            mir_json_emit_str_or_null(out, param_type);
            free(param_type);
            fputs(",\"carriage\":", out);
            /* An extern member has no MIR routine: this row is the only
             * place that records whether a parameter is passed by address. */
            mir_json_emit_str(out, mir_param_carriage_name(
                mir_param_carriage_from_source_mode(
                    param != NULL ? param->mode : PARAM_MODE_DEFAULT)));
            fputc('}', out);
        }
        fputs("]}", out);
    }
    fputs("]}", out);
}

void
mir_json_emit_decls(FILE *out, const MIRProgram *mir)
{
    bool first_decl = true;
    ASTNode **extern_blocks = NULL;
    size_t extern_block_count = 0;

    if (mir == NULL || mir->decl_headers == NULL)
        return;
    for (size_t i = 0; i < mir->decl_header_count; i++) {
        const MIRDeclHeader *header = &mir->decl_headers[i];
        ASTNodeType ast_type = mir_decl_header_ast_type_or(header, AST_PROGRAM);
        NominalDeclKind nominal_kind =
            mir_decl_header_nominal_kind_or(header, NOMINAL_DECL_CLASS);

        if (ast_type == AST_FUNC_DECL || ast_type == AST_TYPE_ALIAS)
            continue;
        if (ast_type != AST_ENUM_DECL && ast_type != AST_ABILITY_DECL
            && ast_type != AST_ROLE_DECL
            && !mir_json_decl_is_supported_nominal(ast_type, nominal_kind)
            && !mir_json_decl_is_unsupported_fact(ast_type, nominal_kind))
            continue;
        if (!first_decl)
            fputc(',', out);
        first_decl = false;
        mir_json_emit_decl(out, header);
    }
    /* Extern blocks live in the active-extern inventory, not the header
     * inventory; they close the decls array so both producers keep the
     * host-ABI rows after every nominal, role, ability, and enum row. */
    mir_active_externs(mir, &extern_blocks, &extern_block_count);
    for (size_t i = 0; i < extern_block_count; i++) {
        if (extern_blocks[i] == NULL)
            continue;
        if (!first_decl)
            fputc(',', out);
        first_decl = false;
        mir_json_emit_extern_block_decl(out, extern_blocks[i]);
    }
}
