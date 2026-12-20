/* A plain `=` replaces the value of an Array<String> whose birth owned its
 * String elements (here an owned literal). The owned-local transition view
 * reads the statement in both MIR forms as one REBIND: an owned set, pop or
 * drop published before it validates, the same operation published after it
 * (as by a front end that kept the birth premise) fails, and an owned push
 * after it still validates. A rebind of another shape fails closed. */

static bool
owned_rebind_statement(const MIRInstruction *inst, uint32_t binding)
{
    ASTNode *target = inst->ast != NULL && inst->ast->type == AST_ASSIGNMENT
        ? ast_assignment_target(inst->ast) : NULL;
    return target != NULL && target->type == AST_IDENTIFIER
        && ast_identifier_binding_syntax_id(target) == binding;
}

/* The block and row of the receipt of `kind` on `binding`, and the last row
 * of the same block that belongs to the rebind statement. */
static MIRBasicBlock *
owned_rebind_locate(MIRRoutine *routine, uint32_t binding, uint32_t kind,
                    size_t *op_row, size_t *rebind_row)
{
    for (size_t b = 0; routine != NULL && b < routine->block_count; b++) {
        MIRBasicBlock *block = &routine->blocks[b];
        size_t op = SIZE_MAX, rebind = SIZE_MAX;
        for (size_t i = 0; i < block->instruction_count; i++) {
            const MIRInstruction *inst = &block->instructions[i];
            if (inst->has_collection_ownership_receipt
                && inst->collection_ownership_receiver_binding_id == binding
                && inst->collection_ownership_effect_kind == kind)
                op = i;
            if (owned_rebind_statement(inst, binding))
                rebind = i;
        }
        if (op != SIZE_MAX && rebind != SIZE_MAX && op < rebind) {
            *op_row = op;
            *rebind_row = rebind;
            return block;
        }
    }
    return NULL;
}

/* Moves row `from` to `to` (to > from), shifting the rows between up. */
static void
owned_rebind_rotate(MIRBasicBlock *block, size_t from, size_t to, bool back)
{
    MIRInstruction saved;
    if (!back) {
        saved = block->instructions[from];
        memmove(&block->instructions[from], &block->instructions[from + 1],
                (to - from) * sizeof(saved));
        block->instructions[to] = saved;
        return;
    }
    saved = block->instructions[to];
    memmove(&block->instructions[from + 1], &block->instructions[from],
            (to - from) * sizeof(saved));
    block->instructions[from] = saved;
}

static int
owned_rebind_validate(const MIRRoutine *routine, const char *stage)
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
test_mir_collection_ownership_validation_11(void)
{
    static const char *const sources[4] = {
        /* 0: an owned set, then a straight-line rebind (an ASSIGN). */
        "func Main() -> Int {\n"
        "    var names: Array<String> = [Concat(\"a\", \"b\")];\n"
        "    ArraySet(names, 0, Concat(\"s\", \"4\"));\n"
        "    names = [\"q\"];\n"
        "    Log(names[0]);\n"
        "    return 0;\n"
        "}\n",
        /* 1: the same under a branch, where the rebind is a DEF. */
        "func Main() -> Int {\n"
        "    var names: Array<String> = [Concat(\"a\", \"b\")];\n"
        "    if StringLength(\"x1\") % 2 == 0 {\n"
        "        ArraySet(names, 0, Concat(\"s\", \"4\"));\n"
        "        names = [\"q\"];\n"
        "    }\n"
        "    Log(names[0]);\n"
        "    return 0;\n"
        "}\n",
        /* 2: a deep drop, then a rebind of the released binding. */
        "func Main() -> Int {\n"
        "    var names: Array<String> = [Concat(\"a\", \"b\")];\n"
        "    ArrayDropOwnedStrings(names);\n"
        "    names = [\"q\"];\n"
        "    Log(names[0]);\n"
        "    return 0;\n"
        "}\n",
        /* 3: an owned push into the rebound value. */
        "func Main() -> Int {\n"
        "    var names: Array<String> = [Concat(\"a\", \"b\")];\n"
        "    names = [\"q\"];\n"
        "    ArrayPush(names, Concat(\"r\", \"3\"));\n"
        "    Log(ArrayLength(names));\n"
        "    return 0;\n"
        "}\n",
    };
    static const uint32_t kinds[3] = {
        PGY_COLLECTION_EFFECT_OWNED_STRING_SET,
        PGY_COLLECTION_EFFECT_OWNED_STRING_SET,
        PGY_COLLECTION_EFFECT_DROP,
    };
    bool baseline[4] = {false, false, false, false};
    bool late_refused[3] = {false, false, false};
    bool shape_refused = false;

    for (size_t s = 0; s < 4; s++) {
        HIRProgram *hir = NULL;
        RIRProgram *rir = NULL;
        MIRProgram *mir = NULL;
        MIRRoutine *routine = NULL;
        uint32_t binding = 0;

        if (lower_mir_from_landed_source(sources[s], &hir, &rir, &mir))
            routine = find_mir_routine_mut(mir, "Main", MIR_SCOPE_FUNCTION);
        if (routine != NULL && routine->collection_ownership_fact_count == 1
            && routine->collection_ownership_facts[0].origin
                == PGY_COLLECTION_ORIGIN_OWNED_LITERAL)
            binding = routine->collection_ownership_facts[0].binding_syntax_id;
        baseline[s] = binding != 0
            && owned_rebind_validate(routine, NULL) == 1;
        if (baseline[s] && s < 3) {
            size_t op = 0, rebind = 0;
            MIRBasicBlock *block = owned_rebind_locate(routine, binding,
                kinds[s], &op, &rebind);
            if (block != NULL) {
                owned_rebind_rotate(block, op, rebind, false);
                late_refused[s] = owned_rebind_validate(routine,
                    "stage=invalid-state-transition") == 0;
                owned_rebind_rotate(block, op, rebind, true);
                late_refused[s] = late_refused[s]
                    && owned_rebind_validate(routine, NULL) == 1;
            }
            if (s == 0 && block != NULL) {
                MIRInstruction *assign = &block->instructions[rebind];
                MIRInstruction saved = *assign;
                assign->requires_source_local_decl_emit = true;
                shape_refused = owned_rebind_statement(assign, binding)
                    && owned_rebind_validate(routine,
                        "stage=owned-rebind-shape") == 0;
                *assign = saved;
                shape_refused = shape_refused
                    && owned_rebind_validate(routine, NULL) == 1;
            }
        }
        mir_destroy(mir);
        rir_destroy(rir);
        hir_destroy(hir);
    }

    TEST("MIR owned-local collection transitions read a rebind of an owned birth");
    EXPECT(baseline[0] && baseline[1] && baseline[2] && baseline[3]
           && late_refused[0] && late_refused[1] && late_refused[2]
           && shape_refused);
}
