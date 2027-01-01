#include "mir_json_dump_shared.h"
#include "map-storage-birth-proof.h"
#include "mir_loop_collection_cleanup.h"
#include "mir_value_release.h"
#include <stdlib.h>
#include <string.h>

static void
mir_json_emit_block(FILE *out, const MIRRoutine *routine,
                    const MIRBasicBlock *block, size_t index, bool emit_local_refs)
{
    fprintf(out, "{\"id\":%zu,\"reachable\":%s,\"instructions\":[",
            index, block->is_reachable ? "true" : "false");
    for (size_t k = 0, written = 0;
         k < block->instruction_count && block->instructions != NULL; k++) {
        if (mir_value_release_planned(&block->instructions[k]))
            continue;
        if (written++ > 0)
            fputc(',', out);
        mir_json_emit_instruction(out, routine, &block->instructions[k], emit_local_refs);
    }
    fputs("]", out);
    if (routine->kind == MIR_SCOPE_INTENT) {
        const char *role = "body";
        if (index == routine->entry_block)
            role = "entry";
        else if (routine->has_cleanup_block && index == routine->cleanup_block)
            role = "cleanup";
        else if (routine->has_rollback_block && index == routine->rollback_block)
            role = "rollback";
        else if (routine->has_invalidation_block && index == routine->invalidation_block)
            role = "invalidation";
        else if (block->is_intent_execution_plan_block)
            role = "execution";
        else if (block->is_intent_legacy_mirror_block)
            role = "mirror";
        fputs(",\"intent_block_role\":", out);
        mir_json_emit_str(out, role);
    }
    if (block->has_succ_true)
        fprintf(out, ",\"succ_true\":%zu", block->succ_true);
    if (block->has_succ_false)
        fprintf(out, ",\"succ_false\":%zu", block->succ_false);
    fputc('}', out);
}

static void
mir_json_emit_source_locals(FILE *out, const MIRRoutine *routine)
{
    fputs(",\"source_locals\":[", out);
    for (size_t s = 0; s < mir_routine_source_local_type_count(routine);
         s++) {
        if (s > 0)
            fputc(',', out);
        fputs("{\"name\":", out);
        mir_json_emit_str_or_null(out,
            mir_routine_source_local_name_at(routine, s));
        fputs(",\"type\":", out);
        mir_json_emit_str_or_null(out,
            mir_routine_source_local_type_name_at(routine, s));
        fprintf(out, ",\"binding_syntax_id\":%u",
                routine->source_local_types[s].binding_syntax_id);
        /* The checked native binding is a leaf. Preserve its declaration
         * and slot so the common reader can join either identity model. */
        const uint32_t id = routine->source_local_types[s].binding_syntax_id;
        for (size_t i = 0; id && i < routine->destructure_type_fact_count; ++i) {
            const MIRDestructureTypeFact *fact = &routine->destructure_type_facts[i];
            if (fact->binding_syntax_id != id)
                continue;
            fprintf(out, ",\"destructure_syntax_id\":%u,\"binding_index\":%zu",
                    fact->destructure_syntax_id, fact->binding_index);
            break;
        }
        fputc('}', out);
    }
    fputc(']', out);
}

static const char *
mir_json_collection_ownership_name(PgyStringArrayOwnership ownership)
{
    switch (ownership) {
        case PGY_STRING_ARRAY_OWNERSHIP_UNKNOWN:
            return "unknown";
        case PGY_STRING_ARRAY_BORROWED_ELEMENTS:
            return "borrowed-elements";
        case PGY_STRING_ARRAY_OWNED_ELEMENTS:
            return "owned-elements";
        case PGY_STRING_ARRAY_MAP_KEYS_SNAPSHOT:
            return "map-keys-snapshot";
    }
    return "invalid";
}

static const char *
mir_json_collection_disposition_name(PgyCollectionDisposition disposition)
{
    switch (disposition) {
        case PGY_COLLECTION_DISPOSITION_LIVE:
            return "live";
        case PGY_COLLECTION_DISPOSITION_RETIRED:
            return "retired";
        case PGY_COLLECTION_DISPOSITION_HANDED_OFF:
            return "handed-off";
        /* This is a transient semantic-checker state. A function-exit check
         * must restore the empty carrier before HIR/MIR projection, so never
         * serialize it as an ordinary retired fact. */
        case PGY_COLLECTION_DISPOSITION_RELEASED_MEMBER_MOVE:
            return "invalid";
    }
    return "invalid";
}

static const char *
mir_json_collection_origin_name(PgyCollectionOrigin origin)
{
    switch (origin) {
        case PGY_COLLECTION_ORIGIN_UNKNOWN:
            return "unknown";
        case PGY_COLLECTION_ORIGIN_BORROWED_LITERAL:
            return "borrowed-literal";
        case PGY_COLLECTION_ORIGIN_MAP_KEYS:
            return "map-keys";
        case PGY_COLLECTION_ORIGIN_BINDING:
            return "binding";
        case PGY_COLLECTION_ORIGIN_EMPTY_LITERAL:
            return "empty-literal";
        case PGY_COLLECTION_ORIGIN_MEMBER_MOVE:
            return "member-move";
        case PGY_COLLECTION_ORIGIN_CLONE:
            return "clone";
        case PGY_COLLECTION_ORIGIN_CALL_RESULT:
            return "call-result";
        case PGY_COLLECTION_ORIGIN_OWNED_LITERAL:
            return "owned-literal";
    }
    return "invalid";
}

static void
mir_json_emit_collection_ownership_facts(FILE *out,
                                         const MIRRoutine *routine)
{
    fprintf(out, ",\"collection_ownership_fact_count\":%zu",
            routine->collection_ownership_fact_count);
    fputs(",\"collection_ownership_facts\":[", out);
    for (size_t i = 0; i < routine->collection_ownership_fact_count; i++) {
        const MIRCollectionOwnershipFact *fact =
            &routine->collection_ownership_facts[i];
        if (i > 0)
            fputc(',', out);
        fprintf(out,
            "{\"function_syntax_id\":%u,\"binding_syntax_id\":%u,"
            "\"origin_syntax_id\":%u,\"source_binding_syntax_id\":%u,"
            "\"element_ownership\":",
            fact->function_syntax_id,
            fact->binding_syntax_id,
            fact->origin_syntax_id,
            fact->source_binding_syntax_id);
        mir_json_emit_str(out,
            mir_json_collection_ownership_name(fact->element_ownership));
        fputs(",\"disposition\":", out);
        mir_json_emit_str(out,
            mir_json_collection_disposition_name(fact->disposition));
        fputs(",\"origin\":", out);
        mir_json_emit_str(out,
            mir_json_collection_origin_name(fact->origin));
        fputc('}', out);
    }
    fputc(']', out);
}

static void
mir_json_emit_call_handoff_members(FILE *out, unsigned members)
{
    fputs("\"members\":[", out);
    bool first = true;
    for (unsigned bit = 0; pgy_call_handoff_member_name(bit) != NULL; bit++) {
        if ((members & (1u << bit)) == 0u) continue;
        if (!first) fputc(',', out);
        mir_json_emit_str(out, pgy_call_handoff_member_name(bit));
        first = false;
    }
    fputc(']', out);
}

static void
mir_json_emit_call_handoff_divergence(FILE *out, int divergence)
{
    fputs(",\"divergence\":", out);
    const char *name = divergence >= 0
        ? pgy_call_handoff_divergence_name((PgyCallHandoffDivergenceId)divergence)
        : NULL;
    mir_json_emit_str(out, name != NULL ? name : "");
}

static void
mir_json_emit_call_handoff_action(FILE *out, const PgyCallHandoffActionRow *row)
{
    fprintf(out, "{\"call_site\":%u,\"callee\":", row->call_site);
    mir_json_emit_str(out, row->callee != NULL ? row->callee : "");
    fprintf(out, ",\"parameter_index\":%u,\"binding_syntax_id\":%u,"
        "\"compiler_clone\":%s,", row->parameter_index, row->binding_syntax_id,
        row->compiler_clone ? "true" : "false");
    mir_json_emit_call_handoff_members(out, row->members);
    fputs(",\"origin\":", out);
    mir_json_emit_str(out, pgy_call_handoff_origin_name(
        (PgyCallHandoffOrigin)row->origin));
    fputs(",\"later\":", out);
    mir_json_emit_str(out, pgy_call_handoff_later_name(
        (PgyCallHandoffLater)row->later));
    fputs(",\"context\":", out);
    mir_json_emit_str(out, pgy_call_handoff_context_name(
        (PgyCallHandoffContext)row->context));
    fputs(",\"elements\":", out);
    mir_json_emit_str(out, pgy_call_handoff_elements_name(
        (PgyCallHandoffElements)row->elements));
    fputs(",\"action\":", out);
    mir_json_emit_str(out, pgy_call_handoff_action_name(
        (PgyCallHandoffAction)row->action));
    mir_json_emit_call_handoff_divergence(out, row->divergence);
    fputs(",\"row\":", out);
    mir_json_emit_str(out, row->handed_off ? "handed-off" : "kept");
    fputc('}', out);
}

/* The routine's call hand-off rows (slice S2): the class of each of its
 * formals the hand-off owner read, the action at each site of a tracked
 * local, and the copy plan. The vocabulary is call_handoff_rule.def's. */
static void
mir_json_emit_call_handoff(FILE *out, const MIRProgram *mir,
                           const MIRRoutine *routine)
{
    const PgyCallHandoffLedger *ledger = mir->call_handoff_ledger;
    uint32_t id = routine->source_syntax_id;
    size_t classes = 0, actions = 0, clones = 0;
    for (size_t i = 0; ledger != NULL && i < ledger->class_count; i++)
        classes += ledger->classes[i].function_syntax_id == id;
    for (size_t i = 0; ledger != NULL && i < ledger->action_count; i++)
        actions += ledger->actions[i].function_syntax_id == id;
    for (size_t i = 0; ledger != NULL && i < ledger->clone_count; i++)
        clones += ledger->clones[i].function_syntax_id == id;
    fprintf(out, ",\"call_handoff\":{\"complete\":%s,\"class_count\":%zu,"
        "\"classes\":[",
        pgy_call_handoff_ledger_incomplete(ledger, id) ? "false" : "true",
        classes);
    bool first = true;
    for (size_t i = 0; ledger != NULL && i < ledger->class_count; i++) {
        const PgyCallHandoffClassRow *row = &ledger->classes[i];
        if (row->function_syntax_id != id) continue;
        if (!first) fputc(',', out);
        fprintf(out, "{\"parameter_index\":%u,", row->parameter_index);
        mir_json_emit_call_handoff_members(out, row->members);
        mir_json_emit_call_handoff_divergence(out, row->divergence);
        fputc('}', out);
        first = false;
    }
    fprintf(out, "],\"action_count\":%zu,\"actions\":[", actions);
    first = true;
    for (size_t i = 0; ledger != NULL && i < ledger->action_count; i++) {
        if (ledger->actions[i].function_syntax_id != id) continue;
        if (!first) fputc(',', out);
        mir_json_emit_call_handoff_action(out, &ledger->actions[i]);
        first = false;
    }
    fprintf(out, "],\"clone_count\":%zu,\"clones\":[", clones);
    first = true;
    for (size_t i = 0; ledger != NULL && i < ledger->clone_count; i++) {
        const PgyCallHandoffCloneRow *row = &ledger->clones[i];
        if (row->function_syntax_id != id) continue;
        if (!first) fputc(',', out);
        fprintf(out, "{\"site\":%u,\"binding_syntax_id\":%u,\"callee\":",
            row->site, row->binding_syntax_id);
        mir_json_emit_str(out, row->callee != NULL ? row->callee : "");
        fprintf(out, ",\"argument_index\":%ld}", row->argument_index);
        first = false;
    }
    fputs("]}", out);
}

static void
mir_json_emit_routine(FILE *out, const MIRProgram *mir,
                      const MIRRoutine *routine)
{
    fputs("{\"name\":", out);
    mir_json_emit_str_or_null(out, routine->name);
    fputs(",\"kind\":", out);
    mir_json_emit_str(out, mir_scope_kind_name(routine->kind));
    fprintf(out, ",\"source_syntax_id\":%u,\"source_module_path\":",
            routine->source_syntax_id);
    mir_json_emit_str_or_null(out,
        routine->ast != NULL ? routine->ast->origin_path : NULL);
    fputs(",\"receiver_carriage\":", out);
    mir_json_emit_str(out,
        mir_receiver_carriage_name(routine->receiver_carriage));
    fprintf(out, ",\"function_param_flow_summary_count\":%zu",
            routine->function_param_flow_summary_count);
    fputs(",\"function_param_flow_summaries\":[", out);
    for (size_t i = 0; i < routine->function_param_flow_summary_count; i++) {
        if (i > 0)
            fputc(',', out);
        fprintf(out, "{\"parameter_index\":%zu,\"mask\":%u,\"array_preserved\":%u}",
                routine->function_param_flow_summaries[i].parameter_index,
                routine->function_param_flow_summaries[i].mask,
                routine->function_param_flow_summaries[i].array_preserved);
    }
    fputc(']', out);
    if (routine->owner_name != NULL) {
        fputs(",\"owner\":", out);
        mir_json_emit_str(out, routine->owner_name);
    }
    mir_json_emit_routine_signature(out, routine);
    mir_json_emit_resource_flow_symbols(out, routine);
    mir_json_emit_loop_flow_facts(out, routine);
    mir_json_emit_iteration_type_facts(out, routine);
    mir_json_emit_destructure_type_facts(out, routine);
    mir_json_emit_collection_ownership_facts(out, routine);
    mir_json_emit_call_handoff(out, mir, routine);
    bool emit_local_refs = mir_json_routine_local_refs_required(routine);
    fputs(",\"blocks\":[", out);
    for (size_t j = 0;
         j < routine->block_count && routine->blocks != NULL; j++) {
        if (j > 0)
            fputc(',', out);
        mir_json_emit_block(out, routine, &routine->blocks[j], j, emit_local_refs);
    }
    fputc(']', out);
    mir_json_emit_value_releases(out, routine);
    mir_json_emit_source_locals(out, routine);
    fputc('}', out);
}

static void
mir_json_emit_routines(FILE *out, const MIRProgram *mir)
{
    if (mir == NULL || mir->routines == NULL)
        return;
    for (size_t i = 0; i < mir->routine_count; i++) {
        if (i > 0)
            fputc(',', out);
        mir_json_emit_routine(out, mir, &mir->routines[i]);
    }
}

static const char *
mir_parallel_capture_kind_name(MIRParallelCaptureDispositionKind kind)
{
    switch (kind) {
    case MIR_PARALLEL_CAPTURE_SNAPSHOT_COPY:
        return "snapshot_copy";
    case MIR_PARALLEL_CAPTURE_JOIN_INDEX_DISJOINT:
        return "join_index_disjoint";
    case MIR_PARALLEL_CAPTURE_JOIN_READONLY:
        return "join_readonly";
    }
    return "unknown";
}

static void
mir_json_emit_parallel_capture_boundaries(FILE *out, const MIRProgram *mir)
{
    size_t count = mir_parallel_capture_boundary_count(mir);

    for (size_t i = 0; i < count; i++) {
        const MIRParallelCaptureBoundaryFact *boundary =
            mir_parallel_capture_boundary_at(mir, i);
        if (i > 0)
            fputc(',', out);
        fprintf(out,
            "{\"source_stable_id\":%u,\"task_count\":%zu,\"sealed\":%s,\"rows\":[",
            boundary->source_stable_id,
            boundary->task_count,
            boundary->sealed ? "true" : "false");
        for (size_t j = 0; j < boundary->row_count; j++) {
            const MIRParallelCaptureDispositionRow *row = &boundary->rows[j];
            if (j > 0)
                fputc(',', out);
            fputs("{\"name\":", out);
            mir_json_emit_str_or_null(out, row->name);
            fputs(",\"kind\":", out);
            mir_json_emit_str(out,
                mir_parallel_capture_kind_name(row->kind));
            fprintf(out, ",\"writer_task\":%zu}", row->writer_task);
        }
        fputs("]}", out);
    }
}

static void
mir_dump_json_mode(const MIRProgram *mir, FILE *out,
                   const MirMapStorageBirthProof *receipts, size_t receipt_count)
{
    if (out == NULL)
        out = stdout;
    fputs(receipt_count
        ? "{\"schema\":\"pgy.mir.v1+map-storage-birth.1\",\"decls\":["
        : "{\"schema\":\"pgy.mir.v1\",\"decls\":[", out);
    mir_json_emit_decls(out, mir);
    fputc(']', out);
    mir_json_emit_domain_topology(out, mir);
    mir_json_emit_domain_runtime_assignments(out, mir);
    fputs(",\"parallel_capture_boundaries\":[", out);
    mir_json_emit_parallel_capture_boundaries(out, mir);
    fputc(']', out);
    mir_json_emit_intent_execution(out, mir);
    fputs(",\"generic_method_specializations\":[", out);
    mir_json_emit_generic_method_specializations(out, mir);
    fputc(']', out);
    if (receipt_count) {
        fputs(",\"map_storage_birth_receipts\":[", out);
        for (size_t i = 0; i < receipt_count; ++i) {
            if (i) fputc(',', out);
            pgy_map_storage_birth_json(out, &receipts[i]);
        }
        fputc(']', out);
    }
    fputs(",\"routines\":[", out);
    mir_json_emit_routines(out, mir);
    fputs("]}\n", out);
}


void
mir_dump_json(const MIRProgram *mir, FILE *out)
{
    mir_dump_json_mode(mir, out, NULL, 0);
}

/* Only this explicit API can select the negotiated text extension. If one
 * map retirement cannot obtain its typed birth proof, no bytes are emitted.
 * Non-map programs preserve the original V1 bytes; no binary transport. */
static bool
map_storage_receipt_required(const MIRRoutine *routine, const MIRInstruction *inst)
{
    if (inst->kind != MIR_INST_CLEANUP_EDGE) return false;
    if (inst->collection_cleanup_kind == 3) {
        const MIRResourceRuntimeRow *runtime = mir_collection_retirement_runtime_row(inst);
        if (runtime && runtime->abi_type_name &&
            strncmp(runtime->abi_type_name, "HashMap<", 8) == 0) return true;
        for (size_t j = 0; j < routine->source_local_type_count; j++) {
            const MIRSourceLocalType *l = &routine->source_local_types[j];
            if (l->binding_syntax_id == inst->binding_syntax_id && l->type_name &&
                strncmp(l->type_name, "HashMap<", 8) == 0) return true;
        }
    }
    if (inst->collection_cleanup_kind == 2)
        for (size_t j = 0; j < routine->collection_ownership_fact_count; j++) {
            const MIRCollectionOwnershipFact *f = &routine->collection_ownership_facts[j];
            if (f->binding_syntax_id == inst->binding_syntax_id &&
                f->origin == PGY_COLLECTION_ORIGIN_MAP_KEYS) return true;
        }
    return false;
}

bool
pgy_mir_dump_json_map_storage_birth_v1(const MIRProgram *mir, FILE *out)
{
    if (!mir) return false;
    size_t count = 0;
    for (size_t r = 0; r < mir->routine_count; ++r)
        for (size_t b = 0; b < mir->routines[r].block_count; ++b) {
            const MIRBasicBlock *block = &mir->routines[r].blocks[b];
            for (size_t i = 0; i < block->instruction_count; ++i)
                if (map_storage_receipt_required(&mir->routines[r], &block->instructions[i])) {
                    if (count == SIZE_MAX / sizeof(MirMapStorageBirthProof)) return false;
                    ++count;
                }
        }
    if (!count) { mir_dump_json(mir, out); return true; }
    MirMapStorageBirthProof *rows = calloc(count, sizeof(*rows));
    if (!rows) return false;
    size_t at = 0;
    bool ok = true;
    for (size_t r = 0; ok && r < mir->routine_count; ++r)
        for (size_t b = 0; ok && b < mir->routines[r].block_count; ++b) {
            const MIRBasicBlock *block = &mir->routines[r].blocks[b];
            for (size_t i = 0; ok && i < block->instruction_count; ++i) {
                const MIRInstruction *inst = &block->instructions[i];
                if (!map_storage_receipt_required(&mir->routines[r], inst)) continue;
                ok = at < count && block->id == b &&
                    pgy_map_storage_birth_prove(&mir->routines[r], block, inst, &rows[at]);
                if (ok) ++at;
            }
        }
    if (ok && at == count) {
        mir_dump_json_mode(mir, out, rows, count);
        ok = !ferror(out ? out : stdout);
    } else ok = false;
    free(rows);
    return ok;
}
