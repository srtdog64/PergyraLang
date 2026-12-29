/* Only compiler-side plans are inspected. No mutated program is emitted. */
static bool
intent_both_plans(AIRProgram *air, MIRProgram *mir, bool accept)
{
    PgyVerifiedProjectionPlanRow c = {0}, llvm = {0};
    const char *error = NULL;
    bool a = pgy_verified_projection_plan_intent_observability_with_air(
        air, mir, PGY_PROJECTION_TARGET_C, &c, &error);
    error = NULL;
    bool b = pgy_verified_projection_plan_intent_observability_with_air(
        air, mir, PGY_PROJECTION_TARGET_LLVM, &llvm, &error);
    if (a != accept || b != accept) return false;
    return !accept || (c.verified && llvm.verified && c.air_certificate_fingerprint &&
        c.air_certificate_fingerprint == llvm.air_certificate_fingerprint);
}

static bool
intent_ingress_denied(MIRLowerRequest *request, HIRProgram *hir,
                      DIRProgram *dir, RIRProgram *rir)
{
    MIRProgram *mir = mir_lower(request, NULL);
    AIRProgram *air = air_synthesize(hir, dir, rir, NULL, NULL);
    bool denied = !mir && !air;
    mir_destroy(mir);
    air_destroy(air);
    return denied;
}

static bool
intent_binding_denied(AIRProgram *air, MIRProgram *mir)
{
    return !mir_validate(mir, NULL) && !air_mir_source_current(air, mir) &&
        !air_mir_evidence_binding_current(air, mir) && intent_both_plans(air, mir, false);
}

#include "compiler/air_shared.h"
#include "semantic/type_checker.h"

static uint64_t
intent_word(const uint8_t *data, size_t index)
{
    uint64_t value = 0;
    for (size_t i = 0; i < 8; ++i)
        value |= (uint64_t)data[index * 8 + i] << (8 * i);
    return value;
}

/* Keep AST, dependent types and all facts identical, but issue a second
 * independent semantic seal. Its live epoch must not match the first. */
static bool
intent_epoch_refused(AIRProgram *air, MIRProgram *mir, SemanticResult *sem,
                     const uint8_t *wire, size_t n)
{
    SemanticContext ctx = {0};
    PgyIntentParticipant participants[4];
    if (!sem->intent_using_count) return false;
    uint32_t owner = sem->intent_using_facts[0].intent_id;
    for (size_t i = 0; i < 4; ++i) {
        const PgyIntentParticipant *p = pgy_using_participant(sem->intent_using_snapshot, owner, i);
        if (!p) return false;
        participants[i] = *p;
    }
    ctx.intent_participants = participants;
    ctx.intent_participant_count = ctx.intent_participant_capacity = 4;
    ctx.intent_using_facts = sem->intent_using_facts;
    ctx.intent_using_count = ctx.intent_using_capacity = sem->intent_using_count;
    ctx.program_root = sem->annotated_ast;
    SemanticResult other = *sem;
    other.intent_using_snapshot = pgy_using_seal(ctx.program_root, &ctx);
    bool ok = pgy_using_semantic_current(&other) &&
        pgy_using_snapshots_match(other.intent_using_snapshot, sem->intent_using_snapshot,
                                  ctx.program_root) &&
        !pgy_air_intent_admit(air, mir, &other, wire, n);
    pgy_using_drop(other.intent_using_snapshot);
    return ok;
}

static void
test_air_intent_section(AIRProgram *air, MIRProgram *mir, SemanticResult *sem,
                        const MIRInstruction *work, const MIRInstruction *shadow)
{
    enum { PARTICIPANTS = 9 + 8, READS = PARTICIPANTS + 4 * 5,
           CLEANUPS = READS + 2 * 12, SECOND = CLEANUPS + 9, CFG = SECOND + 9 };
    size_t n = 0;
    uint8_t *wire = pgy_air_intent_export(air, mir, sem, &n);
    TEST("native explicit v1 verifies the complete participant and cleanup sequence");
    bool ok = wire && n > (CFG + 16) * 8 &&
        intent_word(wire, 0) == UINT64_C(0x49594750) && intent_word(wire, 1) == 1 &&
        intent_word(wire, 2) == 1 && intent_word(wire, 4) == 1 &&
        intent_word(wire, 5) == 2 && intent_word(wire, 6) == 2 &&
        intent_word(wire, 13) == 4 && intent_word(wire, PARTICIPANTS + 1) == work->source_stable_id &&
        intent_word(wire, PARTICIPANTS + 6) == shadow->source_stable_id &&
        intent_word(wire, PARTICIPANTS + 4) == intent_word(wire, PARTICIPANTS + 9) &&
        intent_word(wire, READS + 6) == work->source_stable_id &&
        intent_word(wire, READS + 18) == work->source_stable_id &&
        intent_word(wire, CLEANUPS + 2) == work->source_stable_id &&
        intent_word(wire, SECOND + 2) == shadow->source_stable_id &&
        intent_word(wire, CLEANUPS + 6) == work->id && intent_word(wire, SECOND + 6) == shadow->id &&
        pgy_air_intent_admit(air, mir, sem, wire, n);
    EXPECT(ok);
    if (!ok) { free(wire); return; }

    TEST("missing section, truncated, excess, source-free or foreign epoch refuse");
    EXPECT(!pgy_air_intent_admit(air, mir, sem, NULL, 0) &&
           !pgy_air_intent_admit(air, mir, sem, wire, n - 1) &&
           !pgy_air_intent_admit(air, mir, sem, wire, SIZE_MAX) &&
           !pgy_air_intent_admit(air, mir, NULL, wire, n) &&
           !pgy_air_intent_admit(NULL, mir, sem, wire, n) &&
           intent_epoch_refused(air, mir, sem, wire, n));

    AIRSourceOriginWitness *w = air->source_origin;
    const uint8_t *original = w->intent_wire;
    TEST("version, scope, counts, owner, type, event, instruction and CFG mutations refuse");
    size_t fields[] = { 1, 2, 3, 4, 5, 6, 7, 9, 10, 13, 15, PARTICIPANTS + 2,
        PARTICIPANTS + 8, READS + 3, READS + 10, SECOND + 6, CFG, CFG + 6 };
    ok = true;
    for (size_t i = 0; i < sizeof(fields) / sizeof(*fields); ++i) {
        size_t offset = fields[i] * 8;
        wire[offset] ^= 1;
        if (pgy_air_intent_admit(air, mir, sem, wire, n)) ok = false;
        wire[offset] ^= 1;
    }
    wire[n - 1] ^= 1;
    EXPECT(ok && !pgy_air_intent_admit(air, mir, sem, wire, n));
    memcpy(wire, original, n);

    TEST("same-zone read receiver, reversed, missing and repeated cleanup refuse");
    memcpy(wire + 8 * (READS + 6), original + 8 * (PARTICIPANTS + 6), 8);
    ok = !pgy_air_intent_admit(air, mir, sem, wire, n);
    memcpy(wire, original, n);
    memcpy(wire + CLEANUPS * 8, original + SECOND * 8, 72);
    memcpy(wire + SECOND * 8, original + CLEANUPS * 8, 72);
    ok = ok && !pgy_air_intent_admit(air, mir, sem, wire, n);
    memcpy(wire, original, n);
    memmove(wire + SECOND * 8, wire + CFG * 8, n - CFG * 8);
    wire[6 * 8] = 1;
    ok = ok && !pgy_air_intent_admit(air, mir, sem, wire, n - 72);
    memcpy(wire, original, n);
    memcpy(wire + SECOND * 8, original + CLEANUPS * 8, 72);
    EXPECT(ok && !pgy_air_intent_admit(air, mir, sem, wire, n));

    TEST("reissuing the digest cannot authorize a collapsed same-zone target");
    memcpy(wire, original, n);
    memcpy(wire + (SECOND + 2) * 8, original + (CLEANUPS + 2) * 8, 8);
    uint64_t saved = air->verification_certificate_fingerprint;
    uint8_t *owned = w->intent_wire;
    w->intent_wire = wire;
    air->verification_certificate_fingerprint = pgy_air_evidence_certificate_fingerprint(air);
    EXPECT(air->verification_certificate_fingerprint != saved &&
           pgy_air_evidence_certificate_ready(air, NULL) &&
           !air_mir_evidence_binding_current(air, mir) &&
           !pgy_air_intent_admit(air, mir, sem, wire, n) && intent_both_plans(air, mir, false));
    w->intent_wire = NULL;
    w->intent_wire_size = 0;
    air->verification_certificate_fingerprint = pgy_air_evidence_certificate_fingerprint(air);
    TEST("stripping the section cannot downgrade a checked explicit plan");
    EXPECT(!air_mir_evidence_binding_current(air, mir) && intent_both_plans(air, mir, false));
    w->intent_wire = owned;
    w->intent_wire_size = n;
    air->verification_certificate_fingerprint = saved;
    TEST("the restored section admits and both target plans agree");
    EXPECT(pgy_air_intent_admit(air, mir, sem, owned, n) && intent_both_plans(air, mir, true));
    free(wire);
}

static void
test_air_checked_zone_read_identity(void)
{
    TEST("checked intent workflow reaches both target plans");
    FILE *f = fopen(PGY_PROJECT_ROOT
        "/tests/self_hosted/parity/fixture/intent_guard_post_compensation_execution.pgy", "rb");
    char source[65536] = {0};
    bool loaded = f && fread(source, 1, sizeof(source) - 1, f) && feof(f);
    if (f) fclose(f);
    EXPECT(loaded);
    if (!loaded) return;
    Lexer *lexer = lexer_create(source);
    Parser *parser = parser_create(lexer);
    ASTNode *root = parser_parse_program(parser);
    SemanticResult *sem = parser_has_error(parser) ? NULL : semantic_analyze(root);
    char *error = NULL;
    HIRProgram *hir = sem && sem->success ? hir_lower_with_semantic_facts(sem, NULL, &error) : NULL;
    DIRProgram *dir = hir ? dir_lower_with_hir_facts(root, hir, &error) : NULL;
    RIRProgram *rir = dir ? rir_lower_with_hir_facts(root, hir, &error) : NULL;
    AIRProgram *air = NULL;
    MIRProgram *mir = NULL;
    bool ok = rir && dir_validate(dir, &error) && rir_enrich_with_hir_flow(rir, hir, &error) &&
        rir_validate_semantic_hir_flow_coverage(rir, hir, sem, &error) &&
        rir_validate_against_dir(rir, dir, &error) && rir_intent_reads_current(rir, hir);
    EXPECT(ok);
    if (!ok) goto done;
    MIRLowerRequest request;
    mir_lower_request_init(&request, hir, rir, sem);
    mir_lower_request_bind_dir(&request, dir);
    air = air_synthesize(hir, dir, rir, NULL, &error);
    mir = mir_lower(&request, &error);
    ok = air && mir && mir_validate(mir, &error) && air_collect_dag_evidence(air, sem, &error) &&
        air_collect_mir_evidence(air, mir, &error) && air_verify(air, NULL, &error) &&
        air_mir_evidence_binding_current(air, mir) && intent_both_plans(air, mir, true);
    EXPECT(ok);
    if (!ok) goto done;
    RIROp *reads[2] = {0};
    MIRInstruction *targets[2] = {0};
    HIRRoutine *owner = NULL;
    size_t nr = 0, nt = 0;
    for (size_t i = 0; i < hir->routine_count; ++i)
        if (hir->routines[i].ordinary_intent_checked) owner = &hir->routines[i];
    for (size_t i = 0; i < rir->scope_count; ++i) {
        RIRScope *scope = &rir->scopes[i];
        for (size_t j = 0; j < scope->op_count; ++j) {
            RIROp *op = &scope->ops[j];
            if (op->intent_read.kind != PGY_USING_EXPLICIT_ZONE_READ) continue;
            if (nr < 2) reads[nr] = op;
            ++nr;
        }
    }
    for (size_t i = 0; i < mir->routine_count; ++i) {
        MIRRoutine *r = &mir->routines[i];
        if (r->kind != MIR_SCOPE_INTENT || !r->has_invalidation_block) continue;
        MIRBasicBlock *b = &r->blocks[r->invalidation_block];
        for (size_t j = 0; j < b->instruction_count; ++j) {
            MIRInstruction *inst = &b->instructions[j];
            if (inst->kind != MIR_INST_CLEANUP_EDGE ||
                inst->source_node_type != AST_INTENT_INVOLVES) continue;
            if (nt < 2) targets[nt] = inst;
            ++nt;
        }
    }
    ok = nr == 2 && nt == 2 && owner && owner->intent_using_count == 2 &&
        targets[0]->source_stable_id != targets[1]->source_stable_id &&
        reads[0]->intent_read.participant_decl_id == targets[0]->source_stable_id &&
        reads[1]->intent_read.participant_decl_id == targets[0]->source_stable_id &&
        !strcmp(targets[0]->arg0, "work") && !strcmp(targets[1]->arg0, "shadow_work");
    EXPECT(ok);
    if (!ok) goto done;

    test_air_intent_section(air, mir, sem, targets[0], targets[1]);

    DIRIntentInfo *info = &dir->intents[0];
    RIRScope *scope = NULL;
    for (size_t i = 0; i < rir->scope_count; ++i)
        if (rir->scopes[i].kind == RIR_SCOPE_INTENT && rir->scopes[i].ast == info->ast)
            scope = &rir->scopes[i];
    size_t at = SIZE_MAX;
    for (size_t i = 0; scope && i < scope->fact_count; ++i)
        if (scope->facts[i].kind == RIR_FACT_RESOURCE &&
            scope->facts[i].resource_kind == RIR_RESOURCE_ZONE_HANDLE &&
            scope->facts[i].declaration_syntax_id == targets[1]->source_stable_id) at = i;
    TEST("unused second zone has a distinct owned resource and a known non-zone peer");
    ok = at != SIZE_MAX && info->participant_count >= 3 &&
        info->participants[2].subject_type_node_id < dir->node_count &&
        dir->nodes[info->participants[2].subject_type_node_id].kind != DIR_NODE_ZONE &&
        scope->facts[at].state == RIR_STATE_OWNED;
    EXPECT(ok);
    if (!ok) goto done;
    DIRIntentParticipant *shadow = &info->participants[1];
    size_t original = shadow->subject_type_node_id;
    size_t nonzone = info->participants[2].subject_type_node_id;
    TEST("changing only the unread zone's DIR target refuses before AIR and MIR");
    shadow->subject_type_node_id = nonzone;
    EXPECT(intent_ingress_denied(&request, hir, dir, rir));
    shadow->subject_type_node_id = original;

    RIRFact removed = scope->facts[at];
    size_t bytes = (scope->fact_count - at - 1) * sizeof(removed);
    memmove(&scope->facts[at], &scope->facts[at + 1], bytes);
    --scope->fact_count;
    TEST("removing only the unused handle refuses before AIR and MIR");
    EXPECT(intent_ingress_denied(&request, hir, dir, rir));
    TEST("non-zone classification cannot mask a missing unused zone handle");
    shadow->subject_type_node_id = nonzone;
    EXPECT(intent_ingress_denied(&request, hir, dir, rir));
    shadow->subject_type_node_id = original;
    memmove(&scope->facts[at + 1], &scope->facts[at], bytes);
    ++scope->fact_count;
    scope->facts[at] = removed;

    TEST("semantic and HIR own separate ordered participant evidence for both zone handles");
    const PgyIntentParticipant *unread = pgy_using_participant(sem->intent_using_snapshot,
                                                               owner->source_syntax_id, 1);
    const PgyIntentParticipant *clone = pgy_using_participant(hir->intent_using_snapshot,
                                                              owner->source_syntax_id, 1);
    const PgyIntentParticipant *peer = pgy_using_participant(hir->intent_using_snapshot,
                                                             owner->source_syntax_id, 2);
    ok = unread && clone && unread != clone && peer &&
        peer->classification == PGY_INVOLVES_NONZONE &&
        unread->classification == PGY_INVOLVES_ZONE && unread->ordinal == 1 &&
        unread->declaration_id == targets[1]->source_stable_id &&
        clone->declaration_id == unread->declaration_id &&
        clone->type_ref_id == unread->type_ref_id && clone->type_ref_id == shadow->type_ref_id &&
        clone->target_decl_id == reads[0]->intent_read.zone_decl_id &&
        clone->target_decl_id == unread->target_decl_id && shadow->checked_target_id == clone->target_decl_id;
    EXPECT(ok);
    if (!ok) goto done;
    TEST("unread same-type participant declaration and type identity swaps refuse");
    DIRIntentParticipant original_shadow = *shadow;
    shadow->declaration_id = info->participants[0].declaration_id;
    EXPECT(intent_ingress_denied(&request, hir, dir, rir));
    *shadow = original_shadow;
    shadow->type_ref_id = info->participants[0].type_ref_id;
    EXPECT(intent_ingress_denied(&request, hir, dir, rir));
    *shadow = original_shadow;
    shadow->ordinal = 0;
    EXPECT(intent_ingress_denied(&request, hir, dir, rir));
    *shadow = original_shadow;
    shadow->checked_target_id = 0;
    EXPECT(intent_ingress_denied(&request, hir, dir, rir));
    *shadow = original_shadow;
    TEST("syntax-only DIR cannot stand in for checked participants");
    DIRProgram *raw_dir = dir_lower(root, NULL);
    MIRLowerRequest raw_request = request;
    mir_lower_request_bind_dir(&raw_request, raw_dir);
    EXPECT(raw_dir && intent_ingress_denied(&raw_request, hir, raw_dir, rir));
    dir_destroy(raw_dir);
    TEST("duplicate same-zone handle identity cannot cover the unused participant");
    scope->facts[at].declaration_syntax_id = targets[0]->source_stable_id;
    EXPECT(intent_ingress_denied(&request, hir, dir, rir));
    scope->facts[at] = removed;
    TEST("unread ownership, stale type and restored checked ingress");
    scope->facts[at].state = RIR_STATE_BORROWED_READ;
    EXPECT(intent_ingress_denied(&request, hir, dir, rir));
    scope->facts[at] = removed;
    ASTNode *unused_type = ast_intent_involves_subject_type(removed.ast);
    char *original_type = unused_type->data.type.name;
    unused_type->data.type.name = "ChangedZone";
    EXPECT(!pgy_using_semantic_current(sem) && intent_ingress_denied(&request, hir, dir, rir));
    unused_type->data.type.name = original_type;
    MIRProgram *recovered = mir_lower(&request, NULL);
    AIRProgram *restored_air = air_synthesize(hir, dir, rir, NULL, NULL);
    EXPECT(recovered && restored_air && mir_validate(recovered, NULL));
    mir_destroy(recovered);
    air_destroy(restored_air);

    TEST("checked display, event and census substitutions are refused");
    RIROp saved = *reads[1];
    reads[1]->subject = targets[1]->arg0;
    EXPECT(intent_ingress_denied(&request, hir, dir, rir) && intent_binding_denied(air, mir));
    *reads[1] = saved;
    reads[1]->slot_anchor = targets[1]->arg0;
    EXPECT(intent_ingress_denied(&request, hir, dir, rir) && intent_binding_denied(air, mir));
    *reads[1] = saved;
    reads[1]->intent_read = reads[0]->intent_read;
    EXPECT(intent_ingress_denied(&request, hir, dir, rir) && intent_binding_denied(air, mir));
    *reads[1] = saved;
    reads[1]->intent_read = (PgyIntentUsingFact){0};
    EXPECT(intent_ingress_denied(&request, hir, dir, rir) && intent_binding_denied(air, mir));
    *reads[1] = saved;
    reads[1]->intent_read.participant_decl_id = targets[1]->source_stable_id;
    EXPECT(intent_ingress_denied(&request, hir, dir, rir) && intent_binding_denied(air, mir));
    *reads[1] = saved;
    AIRProgram *deferred = air_synthesize(hir, dir, NULL, NULL, NULL);
    EXPECT(!deferred);
    air_destroy(deferred);
    AIRProgram *fresh = air_synthesize(hir, dir, rir, NULL, NULL);
    PgyIntentUsingFact last = sem->intent_using_facts[1];
    sem->intent_using_facts[1] = sem->intent_using_facts[0];
    MIRProgram *bad = mir_lower(&request, NULL);
    EXPECT(!bad && fresh && !air_collect_dag_evidence(fresh, sem, NULL));
    mir_destroy(bad);
    sem->intent_using_facts[1] = last;
    EXPECT(fresh && air_collect_dag_evidence(fresh, sem, NULL));
    air_destroy(fresh);
    DIRIntentStep *step = &dir->intents[0].steps[1];
    const char *saved_alias = step->using_alias;
    step->using_alias = targets[1]->arg0;
    EXPECT(intent_ingress_denied(&request, hir, dir, rir));
    step->using_alias = saved_alias;
    PgyUsingSnapshot *receipt = hir->intent_using_snapshot;
    PgyIntentUsingFact *rows = owner->intent_using;
    hir->intent_using_snapshot = NULL;
    owner->intent_using = NULL;
    owner->ordinary_intent_checked = false;
    owner->intent_using_count = 0;
    EXPECT(intent_ingress_denied(&request, hir, dir, rir));
    hir->intent_using_snapshot = receipt;
    owner->intent_using = rows;
    owner->ordinary_intent_checked = true;
    owner->intent_using_count = 2;
    ASTNode *where = ast_intent_step_where_type(saved.ast);
    char *name = where->data.type.name;
    where->data.type.name = "ChangedZone";
    EXPECT(intent_ingress_denied(&request, hir, dir, rir) && intent_binding_denied(air, mir));
    where->data.type.name = name;

    TEST("two same-zone detach obligations cannot collapse to the first ID");
    MIRInstruction second = *targets[1];
    targets[1]->binding_syntax_id = targets[0]->binding_syntax_id;
    EXPECT(intent_binding_denied(air, mir));
    *targets[1] = second;
    targets[1]->source_stable_id = targets[0]->source_stable_id;
    EXPECT(intent_binding_denied(air, mir));
    *targets[1] = second;
    targets[1]->arg0 = targets[0]->arg0;
    EXPECT(intent_binding_denied(air, mir));
    *targets[1] = second;
    struct RIRIntentReceipt *saved_receipt = mir->intent_receipt;
    mir->intent_receipt = NULL;
    EXPECT(intent_binding_denied(air, mir));
    mir->intent_receipt = saved_receipt;
    AIRIntentNode saved_step = air->intents[1];
    air->intents[1] = air->intents[0];
    EXPECT(!air_mir_source_current(air, mir) && intent_both_plans(air, mir, false));
    air->intents[1] = saved_step;
    EXPECT(mir_validate(mir, NULL) && air_mir_evidence_binding_current(air, mir) &&
           intent_both_plans(air, mir, true));
done:
    if (error) fprintf(stderr, "intent projection: %s\n", error);
    free(error);
    air_destroy(air);
    mir_destroy(mir);
    rir_destroy(rir);
    dir_destroy(dir);
    hir_destroy(hir);
    semantic_result_destroy(sem);
    ast_destroy(root);
    parser_destroy(parser);
    lexer_destroy(lexer);
}
