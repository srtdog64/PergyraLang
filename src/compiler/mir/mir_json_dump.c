#include "mir_json_dump_shared.h"

/* --- Lossless MIR JSON serialization (schema pgy.mir.v1) ------------------- */

void
mir_json_emit_str(FILE *out, const char *s)
{
    fputc('"', out);
    if (s != NULL) {
        for (const unsigned char *p = (const unsigned char *)s; *p != '\0'; p++) {
            switch (*p) {
            case '"':  fputs("\\\"", out); break;
            case '\\': fputs("\\\\", out); break;
            case '\n': fputs("\\n", out); break;
            case '\r': fputs("\\r", out); break;
            case '\t': fputs("\\t", out); break;
            default:
                if (*p < 0x20)
                    fprintf(out, "\\u%04x", (unsigned)*p);
                else
                    fputc((int)*p, out);
                break;
            }
        }
    }
    fputc('"', out);
}

void
mir_json_emit_str_or_null(FILE *out, const char *s)
{
    if (s == NULL)
        fputs("null", out);
    else
        mir_json_emit_str(out, s);
}

void
mir_json_emit_expr_or_null(FILE *out, ASTNode *expr)
{
    char *text;

    if (expr == NULL) {
        fputs("null", out);
        return;
    }
    text = ast_capture_inline(expr);
    mir_json_emit_str_or_null(out, text);
    free(text);
}

static void
mir_json_emit_defer_body(FILE *out, ASTNode *body)
{
    size_t count = ast_block_statement_count(body);

    fputs(",\"defer_body\":[", out);
    for (size_t i = 0; i < count; i++) {
        if (i > 0)
            fputc(',', out);
        mir_json_emit_expr_or_null(out, ast_block_statement(body, i));
    }
    fputc(']', out);
}

static const char *
mir_json_identifier_name(ASTNode *node)
{
    if (node == NULL || node->type != AST_IDENTIFIER)
        return NULL;
    return ast_identifier_name(node);
}

/* Semantic's subject family for a match case; consumers branch on it instead
 * of the variant spelling (docs/205 section 2.3). Other instructions carry no
 * such key. */
static void
mir_json_emit_match_subject_family(FILE *out, const MIRInstruction *inst)
{
    if (inst == NULL || mir_instruction_match_pattern_count(inst) == 0)
        return;
    fputs(",\"match_subject_family\":", out);
    mir_json_emit_str_or_null(out, pgy_match_subject_family_name(
        (PgyMatchSubjectFamily)inst->match_subject_family));
}

static void
mir_json_emit_match_variant_facts(FILE *out, const MIRInstruction *inst)
{
    ASTNode *pattern;
    ASTNode *callee;
    const char *variant = NULL;

    fputs(",\"match_variant\":", out);
    if (inst == NULL || mir_instruction_match_pattern_count(inst) != 1) {
        fputs("null,\"match_bindings\":[],\"match_binding_types\":[]", out);
        mir_json_emit_match_subject_family(out, inst);
        return;
    }

    pattern = mir_instruction_match_pattern_at(inst, 0);
    if (pattern != NULL && pattern->type == AST_CALL) {
        callee = ast_call_callee(pattern);
        variant = mir_json_identifier_name(callee);
    } else {
        const char *name = mir_json_identifier_name(pattern);
        if (name != NULL && strcmp(name, "None") == 0)
            variant = name;
    }

    if (variant == NULL) {
        fputs("null,\"match_bindings\":[],\"match_binding_types\":[]", out);
        mir_json_emit_match_subject_family(out, inst);
        return;
    }

    mir_json_emit_str(out, variant);
    fputs(",\"match_bindings\":[", out);
    if (pattern != NULL && pattern->type == AST_CALL) {
        size_t emitted = 0;
        for (size_t i = 0; i < ast_call_arg_count(pattern); i++) {
            const char *binding =
                mir_json_identifier_name(ast_call_argument(pattern, i));
            if (binding == NULL)
                continue;
            if (emitted > 0)
                fputc(',', out);
            mir_json_emit_str(out, binding);
            emitted++;
        }
    }
    fputc(']', out);
    fputs(",\"match_binding_types\":[", out);
    for (size_t i = 0; i < inst->match_binding_type_count; i++) {
        if (i > 0)
            fputc(',', out);
        mir_json_emit_str_or_null(
            out, mir_instruction_match_binding_type_at(inst, i));
    }
    fputc(']', out);
    mir_json_emit_match_subject_family(out, inst);
}

void
mir_json_emit_routine_signature(FILE *out, const MIRRoutine *routine)
{
    if (!mir_routine_has_signature(routine))
        return;
    fputs(",\"generics\":[", out);
    for (size_t g = 0; g < mir_routine_generic_param_count(routine); g++) {
        if (g > 0)
            fputc(',', out);
        mir_json_emit_str_or_null(out,
            mir_routine_generic_param_name(routine, g));
    }
    fputc(']', out);
    if (mir_routine_generic_param_count(routine) > 0) {
        fputs(",\"generic_constraints\":[", out);
        for (size_t g = 0; g < mir_routine_generic_param_count(routine); g++) {
            if (g > 0)
                fputc(',', out);
            fputs("{\"name\":", out);
            mir_json_emit_str_or_null(out,
                mir_routine_generic_param_name(routine, g));
            fputs(",\"constraint\":", out);
            mir_json_emit_str_or_null(out,
                mir_routine_generic_param_constraint(routine, g));
            fputc('}', out);
        }
        fputc(']', out);
    }
    fputs(",\"params\":[", out);
    for (size_t p = 0; p < mir_routine_param_count(routine); p++) {
        FuncParam *fp = mir_routine_param(routine, p);
        const char *param_type = mir_routine_param_type_name(routine, p);
        const MIRTypeLayout *param_layout =
            mir_routine_param_abi_layout(routine, p);
        if (p > 0)
            fputc(',', out);
        fputs("{\"name\":", out);
        mir_json_emit_str_or_null(out, fp != NULL ? fp->name : NULL);
        fprintf(out, ",\"source_syntax_id\":%u",
                ast_func_param_stable_id(fp));
        fputs(",\"type\":", out);
        mir_json_emit_str_or_null(out, param_type);
        fputs(",\"carriage\":", out);
        mir_json_emit_str(out, mir_param_carriage_name(
            mir_routine_param_carriage(routine, p)));
        fputs(",\"resource\":", out);
        mir_json_emit_str(out, mir_param_resource_kind_name(
            mir_routine_param_resource_kind(routine, p)));
        fputs(",\"pass\":", out);
        mir_json_emit_str(out,
            mir_routine_param_passes_indirect(routine, p)
                ? "indirect"
                : "direct");
        fputs(",\"abi_type_name\":", out);
        mir_json_emit_str_or_null(out, param_type);
        fprintf(out, ",\"abi_layout_id\":%u,\"abi_layout_required\":%s",
                mir_routine_param_abi_layout_id(routine, p),
                param_layout != NULL ? "true" : "false");
        fputs(",\"abi_layout\":", out);
        mir_json_emit_abi_layout_value(out, param_layout);
        fputc('}', out);
    }
    fputs("],\"return\":", out);
    mir_json_emit_str_or_null(out, mir_routine_return_type_name(routine));
}

/* A destructure whose initializer is not a plain name reads it once into a
 * temporary Array of its element type (destructure_temporary_owner.pgy
 * decides the same temporary from the expr0 graph). The row publishes that
 * storage's ABI. Only the JSON carries it: native codegen reads a
 * destructure's abi_type_name as its claim slot type. */
static const MIRTypeLayout *
mir_json_destructure_temporary_layout(const MIRInstruction *inst)
{
    char type_name[128];
    int written;

    if (inst == NULL || inst->kind != MIR_INST_DESTRUCTURE
        || inst->abi_type_name != NULL || inst->type_layout != NULL
        || inst->expr0 == NULL || inst->expr0->type == AST_IDENTIFIER
        || inst->destructure_element_type_name == NULL) {
        return NULL;
    }
    written = snprintf(type_name, sizeof(type_name), "Array<%s>",
                       inst->destructure_element_type_name);
    if (written <= 0 || (size_t)written >= sizeof(type_name))
        return NULL;
    return mir_abi_lookup(type_name);
}

static void
mir_json_emit_instruction_abi_layout(FILE *out, const MIRInstruction *inst)
{
    const MIRTypeLayout *temporary = mir_json_destructure_temporary_layout(inst);
    const MIRTypeLayout *layout = temporary != NULL
        ? temporary
        : inst != NULL ? inst->type_layout : NULL;
    const char *abi_type_name = temporary == NULL && inst != NULL
            && inst->abi_type_name != NULL
        ? inst->abi_type_name
        : layout != NULL ? layout->abi_type_name : NULL;

    fputs(",\"abi_type_name\":", out);
    mir_json_emit_str_or_null(out, abi_type_name);
    fprintf(out, ",\"abi_layout_id\":%u,\"abi_layout_required\":%s",
            temporary != NULL ? mir_abi_layout_id(temporary)
                : inst != NULL ? inst->abi_layout_id : 0,
            layout != NULL ? "true" : "false");
    fputs(",\"abi_layout\":", out);
    mir_json_emit_abi_layout_value(out, layout);
}

void
mir_json_emit_instruction(FILE *out, const MIRRoutine *routine,
                          const MIRInstruction *inst, bool emit_local_refs)
{
    fprintf(out, "{\"id\":%zu,\"kind\":", inst->id);
    mir_json_emit_str(out, mir_inst_kind_name(inst->kind));
    fprintf(out, ",\"binding_syntax_id\":%u", inst->binding_syntax_id);
    fputs(",\"name\":", out);
    mir_json_emit_str_or_null(out, inst->name);
    fputs(",\"result\":", out);
    mir_json_emit_str_or_null(out, inst->result_name);
    fputs(",\"arg0\":", out);
    mir_json_emit_str_or_null(out, inst->arg0);
    fputs(",\"arg1\":", out);
    mir_json_emit_str_or_null(out, inst->arg1);
    fputs(",\"slot_anchor\":", out);
    mir_json_emit_str_or_null(out, inst->slot_anchor);
    mir_json_emit_instruction_abi_layout(out, inst);
    fputs(",\"machine_layer\":", out);
    if (inst->machine_layer_fact_present) {
        fputs("{\"operation\":", out);
        mir_json_emit_str(out,
            rir_machine_contact_kind_name(inst->machine_contact_kind));
        fputs(",\"manifest\":", out);
        mir_json_emit_str_or_null(out, inst->machine_layer_manifest_id);
        fputs(",\"physical_grant\":", out);
        mir_json_emit_str_or_null(out, inst->machine_layer_physical_grant_id);
        fprintf(out, ",\"physical_base\":%" PRIu64
                     ",\"physical_size\":%" PRIu64
                     ",\"physical_mode\":",
                inst->machine_layer_physical_base,
                inst->machine_layer_physical_size);
        mir_json_emit_str_or_null(out, inst->machine_layer_physical_mode);
        fputs(",\"runtime_operation\":", out);
        mir_json_emit_str_or_null(out, inst->machine_layer_runtime_operation);
        fprintf(out, ",\"hardware_adequate\":%s,\"authority_required\":%s,\"live_lease_required\":%s}",
            inst->machine_layer_hardware_adequate ? "true" : "false",
            inst->machine_layer_authority_required ? "true" : "false",
            inst->machine_layer_live_lease_required ? "true" : "false");
    } else {
        fputs("null", out);
    }
    /* Keep the semantic contact kind explicit even when the rich owner fact
     * is null.  Self-host MIR consumers can therefore reject a missing
     * machine-layer object instead of guessing from expression spelling. */
    fputs(",\"machine_contact_kind\":", out);
    if (rir_machine_contact_kind_is_present(inst->machine_contact_kind)) {
        mir_json_emit_str(out,
            rir_machine_contact_kind_name(inst->machine_contact_kind));
    } else {
        fputs("null", out);
    }
    fputs(",\"expr0\":", out);
    mir_json_emit_expr_or_null(out, inst->expr0);
    fputs(",\"expr0_graph\":", out);
    MIRJsonExpressionGraph lanes[2] = {0};
    mir_json_emit_instruction_expression_graph(out, routine, inst, 0,
        emit_local_refs ? &lanes[0] : NULL);
    fputs(",\"expr1\":", out);
    mir_json_emit_expr_or_null(out, mir_instruction_match_guard(inst) != NULL
        ? mir_instruction_match_guard(inst) : inst->expr1);
    fputs(",\"expr1_graph\":", out);
    mir_json_emit_instruction_expression_graph(out, routine, inst, 1,
        emit_local_refs ? &lanes[1] : NULL);
    if (inst->kind == MIR_INST_STMT && inst->arg0 != NULL
        && (strcmp(inst->arg0, "ArrayPush") == 0
            || strcmp(inst->arg0, "ArraySet") == 0
            || strcmp(inst->arg0, "ArrayPop") == 0)) {
        fputs(",\"collection_mutation_target_graph\":", out);
        mir_json_emit_instruction_expression_graph(out, routine, inst, 2, NULL);
    }
    fputs(",\"collection_ownership_receipt\":", out);
    if (inst->has_collection_ownership_receipt) {
        const char *kind = NULL;
        switch ((PgyCollectionOwnershipEffectKind)
                    inst->collection_ownership_effect_kind) {
        case PGY_COLLECTION_EFFECT_OWNED_STRING_PUSH:
            kind = "owned-string-push";
            break;
        case PGY_COLLECTION_EFFECT_SHALLOW_MUTATION:
            kind = "shallow-mutation";
            break;
        case PGY_COLLECTION_EFFECT_DROP:
            kind = "drop";
            break;
        case PGY_COLLECTION_EFFECT_OWNED_STRING_SET:
            kind = "owned-string-set";
            break;
        case PGY_COLLECTION_EFFECT_OWNED_STRING_POP:
            kind = "owned-string-pop";
            break;
        default:
            kind = "invalid";
            break;
        }
        fputs("{\"kind\":", out);
        mir_json_emit_str(out, kind);
        fprintf(out,
            ",\"receiver_binding_syntax_id\":%u"
            ",\"source_binding_syntax_id\":%u}",
            inst->collection_ownership_receiver_binding_id,
            inst->collection_ownership_source_binding_id);
    } else {
        fputs("null", out);
    }
    if (inst->collection_cleanup_kind != 0) {
        fprintf(out, ",\"collection_cleanup\":{\"binding_syntax_id\":%u,\"kind\":%u,\"target\":",
            inst->binding_syntax_id, inst->collection_cleanup_kind);
        if (inst->collection_cleanup_target == SIZE_MAX) fputs("null", out);
        else fprintf(out, "%zu", inst->collection_cleanup_target);
        fputs("}", out);
    }
    if (emit_local_refs) {
        mir_json_emit_instruction_local_ref(out, routine, inst, lanes);
        mir_json_expression_graph_dispose(&lanes[0]);
        mir_json_expression_graph_dispose(&lanes[1]);
    }
    if (!mir_json_emit_instruction_runtime_abi(out, inst)
        && inst->text_builder_runtime_row != NULL) {
        const MIRTextBuilderRuntimeRow *row =
            inst->text_builder_runtime_row;
        fputs(",\"runtime_call_abi\":{\"owner\":", out);
        mir_json_emit_str_or_null(out, row->owner_name);
        fputs(",\"source\":", out);
        mir_json_emit_str_or_null(out, row->source_name);
        fputs(",\"operation\":", out);
        mir_json_emit_str_or_null(out, row->operation);
        fputs(",\"c_symbol\":", out);
        mir_json_emit_str_or_null(out, row->c_inline_fn);
        fputs(",\"llvm_symbol\":", out);
        mir_json_emit_str_or_null(out, row->llvm_export_fn);
        fputs(",\"c_shape\":", out);
        mir_json_emit_str(out,
            mir_text_builder_call_shape_name(row->c_call_shape));
        fputs(",\"llvm_shape\":", out);
        mir_json_emit_str(out,
            mir_text_builder_call_shape_name(row->llvm_call_shape));
        fputc('}', out);
    }
    fputs(",\"speculation\":", out);
    if (inst->has_speculation_safety_fact) {
        fprintf(out, "{\"pure\":%s,\"non_trapping\":%s}",
            inst->speculation_is_pure ? "true" : "false",
            inst->speculation_is_non_trapping ? "true" : "false");
    } else {
        fputs("null", out);
    }
    fputs(",\"source_type\":", out);
    mir_json_emit_str_or_null(out,
        mir_instruction_source_inline_text(inst) != NULL
            ? mir_source_node_type_name((ASTNodeType)
                  mir_instruction_source_node_type_or(inst, AST_PROGRAM))
            : NULL);
    if (inst->name != NULL &&
        (strcmp(inst->name, "IntentBinding") == 0 ||
         strcmp(inst->name, "IntentParticipant") == 0 ||
         strcmp(inst->name, "IntentValue") == 0)) {
        fprintf(out, ",\"binding_source_syntax_id\":%u",
                mir_instruction_source_stable_id(inst));
    }
    if (mir_instruction_source_is_defer_stmt(inst))
        mir_json_emit_defer_body(out, inst->expr0);
    fputs(",\"match_patterns\":[", out);
    for (size_t p = 0; p < mir_instruction_match_pattern_count(inst); p++) {
        if (p > 0)
            fputc(',', out);
        mir_json_emit_expr_or_null(out,
            mir_instruction_match_pattern_at(inst, p));
    }
    fputc(']', out);
    mir_json_emit_match_variant_facts(out, inst);
    if (inst->kind == MIR_INST_DESTRUCTURE)
        fprintf(out, ",\"destructure_syntax_id\":%u", inst->source_stable_id);
    fputs(",\"destructure_element_type\":", out);
    mir_json_emit_str_or_null(out, inst->destructure_element_type_name);
    fputs(",\"destructure_bindings\":[", out);
    for (size_t d = 0; d < mir_instruction_destructure_binding_count(inst);
         d++) {
        if (d > 0)
            fputc(',', out);
        mir_json_emit_str_or_null(out,
            mir_instruction_destructure_binding_name_at(inst, d));
    }
    fputc(']', out);
    fputs(",\"uses\":[", out);
    size_t wire_use_count = inst->kind == MIR_INST_RETURN
        ? inst->return_expression_use_count : inst->use_count;
    for (size_t m = 0; m < wire_use_count; m++) {
        if (m > 0)
            fputc(',', out);
        mir_json_emit_str(out, inst->uses[m]);
    }
    fputs("],\"ast\":", out);
    mir_json_emit_str_or_null(out, mir_instruction_source_inline_text(inst));
    fputc('}', out);
}
