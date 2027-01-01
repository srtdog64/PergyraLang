/* A local value that owns its storage is released once on every way out of
 * its life. The rows are derived from the finished routine again and
 * compared, so a lost, moved, renamed or repeated release is refused. */

static size_t
value_release_rows(MIRRoutine *r, MIRInstruction **last)
{
    size_t count = 0;
    for (size_t b = 0; r != NULL && b < r->block_count; b++)
        for (size_t i = 0; i < r->blocks[b].instruction_count; i++)
            if (mir_value_release_planned(&r->blocks[b].instructions[i])) {
                count++;
                if (last != NULL) *last = &r->blocks[b].instructions[i];
            }
    return count;
}

static void
test_mir_value_release_count(const char *label, const char *source, const char *name, size_t count)
{
    HIRProgram *hir = NULL;
    RIRProgram *rir = NULL;
    MIRProgram *mir = NULL;
    bool lowered = lower_mir_from_landed_source(source, &hir, &rir, &mir);
    MIRRoutine *r = lowered ? find_mir_routine_mut(mir, name, MIR_SCOPE_FUNCTION) : NULL;
    TEST(label);
    EXPECT(r != NULL && value_release_rows(r, NULL) == count && mir_validate(mir, NULL));
    mir_destroy(mir); rir_destroy(rir); hir_destroy(hir);
}

static void
test_mir_value_release(void)
{
#define MAKE "func Made(n:Int)->Array<Int>{var out:Array<Int> = [];ArrayPush(out,n);return out;}"
    test_mir_value_release_count("MIR a value handed to the caller is not released by its maker",
        MAKE "func Main()->Int{return ArrayLength(Made(1));}", "Made", 0);
    test_mir_value_release_count("MIR a value is released on each return it reaches",
        MAKE "func Pick(f:Bool)->Int{let xs:Array<Int> = Made(3);if f{return 1;}Log(\"x\");"
        "return ArrayLength(xs);}func Main()->Int{return Pick(true);}", "Pick", 2);
    test_mir_value_release_count("MIR a value replaced on one branch is released there and at the end",
        "func Main()->Int{var xs:Array<Int> = [1];if ArrayLength(xs)==1{xs=[2,3];}"
        "return ArrayLength(xs);}", "Main", 2);
    test_mir_value_release_count("MIR a name that outlives a join keeps what it reads",
        MAKE "func Pick(f:Bool)->Int{var xs:Array<Int> = Made(3);let first:Array<Int> = xs;"
        "if f{xs=Made(5);}return first[0]+xs[0];}func Main()->Int{return Pick(true);}", "Pick", 0);
    test_mir_value_release_count("MIR a parameter stays with the caller",
        "func Len(xs:Array<Int>)->Int{return ArrayLength(xs);}"
        "func Main()->Int{return 0;}", "Len", 0);
    test_mir_value_release_count("MIR a value read inside a join is released after it",
        "func Main()->Int{let xs:Array<Int> = [1,2];"
        "let s:Int=parallel (x in xs) join with sum {give x;};return s;}", "Main", 1);
    /* The body takes the element first, so the edge into it releases nothing:
     * one release before the return of the body, one on the way past it. */
    test_mir_value_release_count("MIR a loop that returns keeps its collection for the element",
        "func First(n:Int)->Int{let xs:Array<Int> = [n];for x in xs{return x;}return 0;}"
        "func Main()->Int{return First(1);}", "First", 2);
    {
        HIRProgram *hir = NULL;
        RIRProgram *rir = NULL;
        MIRProgram *mir = NULL;
        bool lowered = lower_mir_from_landed_source("func First(n:Int)->Int{"
            "let xs:Array<Int> = [n];for x in xs{return x;}return 0;}"
            "func Main()->Int{return First(1);}", &hir, &rir, &mir);
        MIRRoutine *r = lowered ? find_mir_routine_mut(mir, "First", MIR_SCOPE_FUNCTION) : NULL;
        bool into_body = false;
        for (size_t b = 0; r != NULL && b < r->block_count; b++)
            for (size_t i = 0; i < r->blocks[b].instruction_count; i++) {
                const MIRInstruction *inst = &r->blocks[b].instructions[i];
                into_body |= mir_value_release_planned(inst) && r->blocks[b].has_succ_true
                    && inst->collection_cleanup_target == r->blocks[b].succ_true;
            }
        TEST("MIR a loop releases its collection after the element is taken");
        EXPECT(r != NULL && !into_body);
        mir_destroy(mir); rir_destroy(rir); hir_destroy(hir);
    }
    {
        HIRProgram *hir = NULL;
        RIRProgram *rir = NULL;
        MIRProgram *mir = NULL;
        bool lowered = lower_mir_from_landed_source(MAKE
            "func Same(xs:Array<Int>)->Array<Int>{return xs;}"
            "func Pick(f:Bool)->Int{let xs:Array<Int> = Made(3);if f{return 1;}Log(\"x\");"
            "return ArrayLength(xs);}func Main()->Int{let ys:Array<Int> = Same([1]);"
            "return Pick(true)+ArrayLength(ys);}", &hir, &rir, &mir);
        MIRRoutine *r = lowered ? find_mir_routine_mut(mir, "Pick", MIR_SCOPE_FUNCTION) : NULL;
        MIRRoutine *made = lowered ? find_mir_routine_mut(mir, "Made", MIR_SCOPE_FUNCTION) : NULL;
        MIRInstruction *row = NULL;
        bool control = value_release_rows(r, &row) == 2 && made != NULL
            && made->returns_owned_value && mir_validate(mir, NULL);
        TEST("MIR value releases hold before a fault");
        EXPECT(control);
        for (unsigned fault = 0; control && fault < 6; fault++) {
            MIRInstruction saved = *row;
            if (fault == 0) row->collection_cleanup_kind = 0;
            if (fault == 1) row->collection_cleanup_target = r->entry_block;
            if (fault == 2) row->binding_syntax_id++;
            if (fault == 3) row->arg0 = "other.1";
            if (fault == 4) row->use_count = 0;
            if (fault == 5) made->returns_owned_value = false;
            bool refused = !mir_validate_value_releases(r, NULL) && !mir_validate(mir, NULL);
            *row = saved;
            made->returns_owned_value = true;
            TEST("MIR a lost, moved, renamed or unfounded value release refuses");
            EXPECT(refused && mir_validate(mir, NULL));
        }
        if (control) {
            r->returns_owned_value = true;
            TEST("MIR a result nobody made is not the caller's to release");
            EXPECT(!mir_validate_value_releases(r, NULL) && !mir_validate(mir, NULL));
            r->returns_owned_value = false;
        }
        if (control) {
            MIRBasicBlock *block = NULL;
            for (size_t b = 0; b < r->block_count; b++)
                for (size_t i = 0; i < r->blocks[b].instruction_count; i++)
                    if (&r->blocks[b].instructions[i] == row) block = &r->blocks[b];
            MIRInstruction twice = *row;
            MIRInstruction *kept = block->instructions;
            size_t count = block->instruction_count;
            MIRInstruction *longer = malloc((count + 1) * sizeof(*longer));
            bool refused = longer != NULL;
            if (refused) {
                size_t at = (size_t)(row - kept);
                memcpy(longer, kept, at * sizeof(*longer));
                longer[at] = twice;
                memcpy(longer + at + 1, kept + at, (count - at) * sizeof(*longer));
                block->instructions = longer;
                block->instruction_count = count + 1;
                refused = !mir_validate_value_releases(r, NULL);
                block->instructions = kept;
                block->instruction_count = count;
                free(longer);
            }
            TEST("MIR a repeated value release refuses");
            EXPECT(refused && mir_validate(mir, NULL));
        }
        mir_destroy(mir); rir_destroy(rir); hir_destroy(hir);
    }
#undef MAKE
}
