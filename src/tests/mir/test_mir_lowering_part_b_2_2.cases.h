    TEST("MIR validator rejects terminator without expression fact");
    {
        const char *src =
            "func TerminatorExpr(flag: Bool) -> Int {\n"
            "    if flag {\n"
            "        return 1;\n"
            "    }\n"
            "    return 2;\n"
            "}\n";
        HIRProgram *hir = NULL;
        RIRProgram *rir = NULL;
        MIRProgram *mir = NULL;
        MIRRoutine *routine = NULL;
        MIRInstruction *branch_inst = NULL;
        MIRInstruction *return_inst = NULL;
        ASTNode *saved_branch_expr = NULL;
        ASTNode *saved_return_expr = NULL;
        char *mir_error = NULL;
        bool rejected_branch = false;
        bool rejected_return = false;
        bool ok = lower_mir_from_source(src, &hir, &rir, &mir);
        if (ok)
            routine = find_mir_routine_mut(mir, "TerminatorExpr", MIR_SCOPE_FUNCTION);
        if (routine != NULL) {
            for (size_t bi = 0; bi < routine->block_count; bi++) {
                MIRBasicBlock *block = &routine->blocks[bi];
                for (size_t ii = 0; ii < block->instruction_count; ii++) {
                    MIRInstruction *inst = &block->instructions[ii];
                    if (branch_inst == NULL
                        && inst->kind == MIR_INST_BRANCH
                        && inst->branch_shape == MIR_BRANCH_EXPR)
                        branch_inst = inst;
                    if (return_inst == NULL
                        && inst->kind == MIR_INST_RETURN
                        && inst->ast != NULL)
                        return_inst = inst;
                }
            }
        }
        if (branch_inst != NULL) {
            saved_branch_expr = branch_inst->expr0;
            ASTNode *saved_ast = branch_inst->ast;
            branch_inst->expr0 = NULL;
            branch_inst->ast = NULL;
            rejected_branch =
                !mir_validate(mir, &mir_error)
                && mir_error != NULL
                && strstr(mir_error, "branch is missing MIR terminator expression fact") != NULL;
            branch_inst->ast = saved_ast;
            branch_inst->expr0 = saved_branch_expr;
            free(mir_error);
            mir_error = NULL;
        }
        if (return_inst != NULL) {
            saved_return_expr = return_inst->expr0;
            ASTNode *saved_ast = return_inst->ast;
            return_inst->expr0 = NULL;
            return_inst->ast = NULL;
            rejected_return =
                !mir_validate(mir, &mir_error)
                && mir_error != NULL
                && strstr(mir_error, "return is missing MIR terminator expression fact") != NULL;
            return_inst->ast = saved_ast;
            return_inst->expr0 = saved_return_expr;
        }
        EXPECT(ok
               && branch_inst != NULL
               && return_inst != NULL
               && saved_branch_expr != NULL
               && saved_return_expr != NULL
               && rejected_branch
               && rejected_return
               && mir_validate(mir, NULL));
        free(mir_error);
        mir_destroy(mir);
        rir_destroy(rir);
        hir_destroy(hir);
    }

}
