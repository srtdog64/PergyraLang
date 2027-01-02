/* A plain `=` replaces the value of an Array<String> born from `[]`. The
 * transition owner reads both MIR forms of the statement, the SSA DEF under a
 * branch and the straight-line ASSIGN: `[]` is a fresh empty array, and any
 * other value leaves the binding REBOUND, which admits stores but no owned
 * replacement, owned pop or deep drop. A rebind or birth of another shape
 * still fails closed. */

static MIRInstruction *
collection_rebind_find(MIRRoutine *routine, MIRInstKind kind,
                       uint32_t binding, bool assignment)
{
    for (size_t b = 0; routine != NULL && b < routine->block_count; b++) {
        MIRBasicBlock *block = &routine->blocks[b];
        for (size_t i = 0; i < block->instruction_count; i++) {
            MIRInstruction *inst = &block->instructions[i];
            bool at_assignment = inst->ast != NULL
                && inst->ast->type == AST_ASSIGNMENT;
            if (inst->kind == kind && at_assignment == assignment
                && (kind == MIR_INST_ASSIGN
                    || inst->binding_syntax_id == binding))
                return inst;
        }
    }
    return NULL;
}

static MIRInstruction *
collection_rebind_pop(MIRRoutine *routine, uint32_t binding)
{
    for (size_t b = 0; routine != NULL && b < routine->block_count; b++) {
        MIRBasicBlock *block = &routine->blocks[b];
        for (size_t i = 0; i < block->instruction_count; i++) {
            MIRInstruction *inst = &block->instructions[i];
            ASTNode *callee = inst->expr0 != NULL
                && inst->expr0->type == AST_CALL
                ? ast_call_callee(inst->expr0) : NULL;
            const char *name = callee != NULL
                && callee->type == AST_IDENTIFIER
                ? ast_identifier_name(callee) : NULL;
            if (inst->has_collection_ownership_receipt
                && inst->collection_ownership_receiver_binding_id == binding
                && name != NULL && strcmp(name, "ArrayPop") == 0)
                return inst;
        }
    }
    return NULL;
}

/* Returns 1 when the routine validates, 0 when it is refused at `stage`,
 * and -1 for any other result. */
static int
collection_rebind_validate(const MIRRoutine *routine, const char *stage)
{
    char *error = NULL;
    bool valid = mir_validate_collection_ownership_transitions(routine, &error);
    int result = valid ? 1
        : (error != NULL && stage != NULL && strstr(error, stage) != NULL)
            ? 0 : -1;
    free(error);
    return result;
}

static void
test_mir_collection_ownership_validation_10(void)
{
    static const char *const sources[4] = {
        /* 0: the fuzz finding, a rebind DEF after a branch push. */
        "func Main() -> Int {\n"
        "    var names: Array<String> = [];\n"
        "    if StringLength(\"x1\") % 2 == 0 {\n"
        "        ArrayPush(names, Concat(\"p\", \"2\"));\n"
        "    }\n"
        "    names = [\"q\"];\n"
        "    Log(ArrayLength(names));\n"
        "    return 0;\n"
        "}\n",
        /* 1: owned before a branch, rebind DEF, then a pop. */
        "func Main() -> Int {\n"
        "    var names: Array<String> = [];\n"
        "    ArrayPush(names, Concat(\"p\", \"2\"));\n"
        "    if StringLength(\"x1\") % 2 == 0 {\n"
        "        Log(1);\n"
        "    }\n"
        "    names = [\"q\"];\n"
        "    ArrayPop(names);\n"
        "    Log(ArrayLength(names));\n"
        "    return 0;\n"
        "}\n",
        /* 2: the same in straight-line code, a rebind ASSIGN. */
        "func Main() -> Int {\n"
        "    var names: Array<String> = [];\n"
        "    ArrayPush(names, Concat(\"p\", \"2\"));\n"
        "    names = [\"q\"];\n"
        "    ArrayPop(names);\n"
        "    Log(ArrayLength(names));\n"
        "    return 0;\n"
        "}\n",
        /* 3: a rebind to `[]` is a fresh empty array again. */
        "func Main() -> Int {\n"
        "    var names: Array<String> = [];\n"
        "    ArrayPush(names, Concat(\"p\", \"2\"));\n"
        "    if StringLength(\"x1\") % 2 == 0 {\n"
        "        Log(1);\n"
        "    }\n"
        "    names = [];\n"
        "    ArrayPush(names, Concat(\"r\", \"3\"));\n"
        "    ArrayPop(names);\n"
        "    Log(ArrayLength(names));\n"
        "    return 0;\n"
        "}\n",
    };
    bool baseline[4] = {false, false, false, false};
    bool rebind_faults_refused = false;
    bool birth_fault_refused = false;
    bool owned_pop_refused[3] = {false, false, false};
    bool assign_fault_refused = false;
    bool fresh_owned_pop = false;

    for (size_t s = 0; s < 4; s++) {
        HIRProgram *hir = NULL;
        RIRProgram *rir = NULL;
        MIRProgram *mir = NULL;
        MIRRoutine *routine = NULL;
        uint32_t binding = 0;

        if (lower_mir_from_source(sources[s], &hir, &rir, &mir))
            routine = find_mir_routine_mut(mir, "Main", MIR_SCOPE_FUNCTION);
        if (routine != NULL && routine->collection_ownership_fact_count == 1
            && routine->collection_ownership_facts[0].origin
                == PGY_COLLECTION_ORIGIN_EMPTY_LITERAL)
            binding = routine->collection_ownership_facts[0].binding_syntax_id;
        MIRInstruction *rebind = collection_rebind_find(routine,
            s == 2 ? MIR_INST_ASSIGN : MIR_INST_DEF, binding, true);
        MIRInstruction *birth = collection_rebind_find(routine,
            MIR_INST_DEF, binding, false);
        MIRInstruction *pop = collection_rebind_pop(routine, binding);
        baseline[s] = binding != 0 && rebind != NULL && birth != NULL
            && (s == 0 || pop != NULL)
            && collection_rebind_validate(routine, NULL) == 1;

        if (baseline[s] && s == 0) {
            MIRInstruction saved = *rebind;
            int refused = 0;

            rebind->requires_source_local_decl_emit = true;
            refused += collection_rebind_validate(routine,
                "stage=invalid-rebind") == 0;
            *rebind = saved;
            rebind->source_stable_id = saved.source_stable_id + 1;
            refused += collection_rebind_validate(routine,
                "stage=invalid-rebind") == 0;
            *rebind = saved;
            rebind->expr0 = saved.expr1;
            refused += collection_rebind_validate(routine,
                "stage=invalid-rebind") == 0;
            *rebind = saved;
            rebind->kind = MIR_INST_ASSIGN;
            refused += collection_rebind_validate(routine,
                "stage=invalid-rebind") == 0;
            *rebind = saved;
            rebind_faults_refused = refused == 4
                && collection_rebind_validate(routine, NULL) == 1;

            /* An exact empty birth forged where the rebind stood arrives
             * while the binding is still live on both paths. */
            rebind->ast = birth->ast;
            rebind->expr0 = birth->expr0;
            rebind->expr1 = birth->expr1;
            rebind->source_stable_id = birth->source_stable_id;
            rebind->source_node_type = birth->source_node_type;
            rebind->requires_source_local_decl_emit = true;
            /* The plan already released the first value on both paths, so
             * the forged birth is refused by the releases it leaves over. */
            birth_fault_refused = collection_rebind_validate(routine,
                "MIR value releases of") == 0;
            *rebind = saved;
            birth_fault_refused = birth_fault_refused
                && collection_rebind_validate(routine, NULL) == 1;
        }
        if (baseline[s] && (s == 1 || s == 2)) {
            uint32_t kind = pop->collection_ownership_effect_kind;

            /* The binding held an owned element before the rebind. A front
             * end that kept the birth premise published an owned pop here,
             * which read through a skipped rebind freed the literal "q".
             * Forge that publication and its MIR receipt together. */
            pop->expr0->data.call.semantic_collection_effect_kind =
                PGY_COLLECTION_EFFECT_OWNED_STRING_POP;
            pop->collection_ownership_effect_kind =
                PGY_COLLECTION_EFFECT_OWNED_STRING_POP;
            owned_pop_refused[s] =
                kind != PGY_COLLECTION_EFFECT_OWNED_STRING_POP
                && collection_rebind_validate(routine,
                    "stage=invalid-state-transition") == 0;
            pop->expr0->data.call.semantic_collection_effect_kind = kind;
            pop->collection_ownership_effect_kind = kind;
            owned_pop_refused[s] = owned_pop_refused[s]
                && collection_rebind_validate(routine, NULL) == 1;
            if (s == 2) {
                MIRInstruction saved = *rebind;
                rebind->expr1 = saved.expr0;
                assign_fault_refused = collection_rebind_validate(routine,
                    "stage=invalid-rebind") == 0;
                *rebind = saved;
            }
        }
        if (baseline[s] && s == 3)
            fresh_owned_pop = pop->collection_ownership_effect_kind
                == PGY_COLLECTION_EFFECT_OWNED_STRING_POP;
        mir_destroy(mir);
        rir_destroy(rir);
        hir_destroy(hir);
    }

    TEST("MIR collection ownership reads an Array<String> rebind as a new value");
    EXPECT(baseline[0] && baseline[1] && baseline[2] && baseline[3]
           && rebind_faults_refused && birth_fault_refused
           && assign_fault_refused && owned_pop_refused[1]
           && owned_pop_refused[2] && fresh_owned_pop);
}
