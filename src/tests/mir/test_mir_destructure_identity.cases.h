#include "../../compiler/mir/mir_destructure_type_facts.h"

static void
test_mir_destructure_invalid_joins(void)
{
    TEST("ordered and permuted destructure facts plus 26 invalid joins");
    const char *names[] = {"a","b","c","d","e","f","g","h","i"};
    const char *results[] = {"a.2","b.1","c.1","d.1","e.1","f.1","g.1","h.1","i.1"};
    const char *rename[9];
    uint32_t ids[9];
    MIRSourceLocalType locals[9] = {0};
    MIRLocalBinding defs[9] = {0};
    MIRDestructureTypeFact facts[10] = {0};
    MIRRoutine r = {.source_syntax_id=2, .destructure_type_facts=facts,
        .destructure_type_fact_capacity=10, .source_local_types=locals,
        .source_local_type_count=9,.source_local_type_capacity=9};
    MIRBasicBlock b = {.source_local_defs=defs,.source_local_def_count=9,
        .renamed_locals=rename,.renamed_local_count=9,.renamed_local_capacity=9};
    MIRInstruction inst = {.kind=MIR_INST_DESTRUCTURE,.source_stable_id=26,
        .has_source_statement_stable_id=true,.source_statement_stable_id=26,
        .destructure_binding_names=names,.destructure_binding_ids=ids,
        .destructure_result_names=results};
#define READY() mir_destructure_bindings_ready(&r,&b,&inst)
    for (size_t count=8; count<=9; count++) {
        inst.destructure_binding_count=count;
        r.destructure_type_fact_count=count;
        for (size_t i=0; i<9; ++i) {
            ids[i]=100+i;
            rename[i]=results[i];
            locals[i].name=(char *)names[i];
            locals[i].type_name=i==1 ? "String" : "Int";
            locals[i].binding_syntax_id=ids[i];
            defs[i]=(MIRLocalBinding){names[i],ids[i]};
            facts[i]=(MIRDestructureTypeFact){2,26,i,count,locals[i].type_name, (uint32_t)(100+i), 0};
        }
        EXPECT(READY());
        MIRDestructureTypeFact tmp=facts[1]; facts[1]=facts[0]; facts[0]=tmp;
        EXPECT(READY());
    }
#define CHECK_BAD_JOIN(type,field,bad) do { \
    type saved=(field); (field)=(bad); \
    bool refused=!READY(); (field)=saved; \
    EXPECT(refused); tests++; \
} while (0)
    unsigned tests=0;
    CHECK_BAD_JOIN(size_t, r.destructure_type_fact_count,8);
    facts[9]=facts[0];
    CHECK_BAD_JOIN(size_t, r.destructure_type_fact_count,10);
    CHECK_BAD_JOIN(size_t, facts[0].binding_index,0);
    CHECK_BAD_JOIN(size_t, facts[0].binding_index,9);
    CHECK_BAD_JOIN(size_t, facts[0].binding_index,SIZE_MAX);
    CHECK_BAD_JOIN(size_t, facts[0].binding_count,8);
    CHECK_BAD_JOIN(uint32_t, facts[0].destructure_syntax_id,27);
    CHECK_BAD_JOIN(uint32_t, facts[0].function_syntax_id,3);
    CHECK_BAD_JOIN(char *, facts[0].binding_type_name,NULL);
    CHECK_BAD_JOIN(char *, facts[0].binding_type_name,"Int");
    CHECK_BAD_JOIN(size_t, inst.destructure_binding_count,SIZE_MAX);
    CHECK_BAD_JOIN(uint32_t, inst.source_stable_id,25);
    CHECK_BAD_JOIN(const char **, inst.destructure_binding_names,NULL);
    CHECK_BAD_JOIN(uint32_t *, inst.destructure_binding_ids,NULL);
    CHECK_BAD_JOIN(const char **, inst.destructure_result_names,NULL);
    CHECK_BAD_JOIN(uint32_t, ids[1],ids[0]);
    CHECK_BAD_JOIN(uint32_t, ids[1],0);
    CHECK_BAD_JOIN(uint32_t, locals[0].binding_syntax_id,ids[1]);
    CHECK_BAD_JOIN(char *, locals[0].name,"other");
    CHECK_BAD_JOIN(const char *, results[0],NULL);
    CHECK_BAD_JOIN(const char *, results[1],results[0]);
    CHECK_BAD_JOIN(const char *, results[1],"b.2");
    CHECK_BAD_JOIN(size_t, b.renamed_local_count,8);
    CHECK_BAD_JOIN(size_t, b.renamed_local_capacity,7);
    CHECK_BAD_JOIN(size_t, r.destructure_type_fact_capacity,8);
    CHECK_BAD_JOIN(MIRDestructureTypeFact *, r.destructure_type_facts,NULL);
    EXPECT(READY());
    EXPECT(tests==26);
    CHECK_BAD_JOIN(uint32_t, facts[0].binding_syntax_id,0);
    CHECK_BAD_JOIN(uint32_t, facts[0].binding_syntax_id,9001);
    CHECK_BAD_JOIN(uint32_t, facts[0].binding_syntax_id,ids[0]);
    EXPECT(tests==29 && READY());
#undef CHECK_BAD_JOIN
#undef READY
}

static void
test_mir_swap_destructure_positions(MIRInstruction *inst)
{
    uint32_t id = inst->destructure_binding_ids[0];
    const char *name = inst->destructure_binding_names[0];
    const char *result = inst->destructure_result_names[0];
    inst->destructure_binding_ids[0] = inst->destructure_binding_ids[1];
    inst->destructure_binding_names[0] = inst->destructure_binding_names[1];
    inst->destructure_result_names[0] = inst->destructure_result_names[1];
    inst->destructure_binding_ids[1] = id;
    inst->destructure_binding_names[1] = name;
    inst->destructure_result_names[1] = result;
}

static void
test_mir_destructure_same_type_swap(void)
{
    HIRProgram *hir = NULL;
    RIRProgram *rir = NULL;
    MIRProgram *mir = NULL;
    bool ok = lower_mir_from_source(
        "func Main() -> Void { let (n, s) = (7, 11); Log(n); Log(s); }",
        &hir, &rir, &mir);
    MIRRoutine *routine = ok ? find_mir_routine_mut(mir, "Main", MIR_SCOPE_FUNCTION) : NULL;
    MIRInstruction *out = NULL;
    size_t found = 0;
    for (size_t b = 0; routine && b < routine->block_count; ++b) {
        MIRBasicBlock *block = &routine->blocks[b];
        for (size_t i = 0; i < block->instruction_count; ++i) {
            if (block->instructions[i].kind == MIR_INST_DESTRUCTURE) {
                out = &block->instructions[i];
                ++found;
            }
        }
    }
    bool before = found == 1 && out && out->destructure_binding_count == 2
        && out->destructure_binding_ids && out->destructure_binding_names
        && out->destructure_result_names && mir_validate(mir, NULL);
    bool rejected = false, restored = false;
    if (before) {
        char *error = NULL;
        test_mir_swap_destructure_positions(out);
        rejected = !mir_validate(mir, &error) && error
            && strstr(error, "inconsistent positional binding identity");
        test_mir_swap_destructure_positions(out);
        free(error);
        restored = mir_validate(mir, NULL);
    }
    TEST("same-type destructure rejects a coherent position swap");
    EXPECT(before && rejected && restored);
    mir_destroy(mir); rir_destroy(rir); hir_destroy(hir);
}

static void
test_mir_destructure_output_identity(void)
{
    test_mir_destructure_invalid_joins();
    test_mir_destructure_same_type_swap();
    HIRProgram *hir = NULL;
    RIRProgram *rir = NULL;
    MIRProgram *mir = NULL;
    bool ok = lower_mir_from_source(
        "func Main() -> Void {"
        " unsafe { let (n, s) = (7, \"inner\"); Log(n); Log(s); }"
        " let (n, s) = (42, \"outer\"); Log(n); Log(s); }",
        &hir, &rir, &mir);
    MIRRoutine *routine = ok ? find_mir_routine_mut(mir, "Main", MIR_SCOPE_FUNCTION) : NULL;
    MIRInstruction *outputs[2] = {0};
    size_t count = 0;
    if (routine != NULL) {
        for (size_t b = 0; b < routine->block_count; b++) {
            MIRBasicBlock *block = &routine->blocks[b];
            for (size_t i = 0; i < block->instruction_count; i++) {
                MIRInstruction *inst = &block->instructions[i];
                if (inst->kind == MIR_INST_DESTRUCTURE && count < 2)
                    outputs[count++] = inst;
            }
        }
    }
    bool distinct = count == 2 && outputs[0]->destructure_result_names != NULL
        && outputs[1]->destructure_result_names != NULL;
    for (size_t d = 0; distinct && d < 2; d++)
        distinct = outputs[0]->destructure_binding_ids[d] != outputs[1]->destructure_binding_ids[d]
            && strcmp(outputs[0]->destructure_result_names[d], outputs[1]->destructure_result_names[d]) != 0;
    TEST("destructure outputs keep reused-name positional SSA identities distinct");
    EXPECT(ok && distinct && mir_validate(mir, NULL));
    bool independent = false, missing = false, crosswired = false;
    char *error = NULL;
    if (count == 2) {
        ASTNode *ast = outputs[0]->ast;
        outputs[0]->ast = NULL;
        independent = mir_populate_use_edges(routine, &error);
        free(error); error = NULL;
        uint32_t id = outputs[0]->destructure_binding_ids[0];
        outputs[0]->destructure_binding_ids[0] = 0;
        missing = !mir_populate_use_edges(routine, &error) && error != NULL
            && strstr(error, "positional SSA binding identity") != NULL;
        free(error); error = NULL;
        outputs[0]->destructure_binding_ids[0] = outputs[0]->destructure_binding_ids[1];
        crosswired = !mir_populate_use_edges(routine, &error) && error != NULL
            && strstr(error, "positional SSA binding identity") != NULL;
        outputs[0]->destructure_binding_ids[0] = id;
        outputs[0]->ast = ast;
    }
    TEST("destructure SSA projection no longer reads the statement AST payload");
    EXPECT(independent);
    TEST("missing destructure identity refuses before code emission"); EXPECT(missing);
    TEST("crosswired destructure identity refuses before code emission"); EXPECT(crosswired);
    free(error);
    mir_destroy(mir); rir_destroy(rir); hir_destroy(hir);
}
