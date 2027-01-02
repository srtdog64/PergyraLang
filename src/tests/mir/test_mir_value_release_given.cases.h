/* A value that is done with goes to the function that takes it, as a whole
 * or by its fields. Which place is given, when, and that no copy is made for
 * it is derived again and compared. */

static MIRInstruction *
value_release_giving(MIRRoutine *r, size_t at)
{
    for (size_t b = 0; r != NULL && b < r->block_count; b++)
        for (size_t i = 0; i < r->blocks[b].instruction_count; i++)
            if (r->blocks[b].instructions[i].value_give_count != 0 && at-- == 0) return &r->blocks[b].instructions[i];
    return NULL;
}

static void
test_mir_value_release_given(void)
{
    HIRProgram *hir = NULL;
    RIRProgram *rir = NULL;
    MIRProgram *mir = NULL;
    bool lowered = lower_mir_from_landed_source(
        "struct Part{names:Array<String>;n:Int;}struct Row{part:Part;text:String;}"
        "func New(n:Int)->Row{return Row(Part([\"a\",ToString(n)],n),Concat(\"t\",ToString(n)));}"
        "func Put(r:Row,w:String)->Row{var out=r;ArrayPush(out.part.names,w);return out;}"
        "func With(r:Row,p:Part)->Row{return Row(p,Concat(r.text,\"!\"));}"
        "func Whole(n:Int)->Int{var a=New(n);a=Put(a,\"b\");let b=Clone(a);return ArrayLength(b.part.names);}"
        "func Parts(n:Int)->Int{let a=New(n);let b=With(a,a.part);return ArrayLength(b.part.names);}"
        "func Viewed(n:Int)->Row{let a=New(n);let p=a.part;return Row(Part(p.names,p.n+1),Concat(a.text,\"?\"));}"
        "func Again(n:Int)->Int{let a=New(n);let b=Put(a,\"c\");return ArrayLength(b.part.names)+ArrayLength(a.part.names);}"
        "func Main()->Int{return Whole(1)+Parts(2)+Viewed(3).part.n+Again(4);}", &hir, &rir, &mir);
    MIRRoutine *put = lowered ? find_mir_routine_mut(mir, "Put", MIR_SCOPE_FUNCTION) : NULL;
    MIRRoutine *with = lowered ? find_mir_routine_mut(mir, "With", MIR_SCOPE_FUNCTION) : NULL;
    MIRRoutine *whole = lowered ? find_mir_routine_mut(mir, "Whole", MIR_SCOPE_FUNCTION) : NULL;
    MIRRoutine *parts = lowered ? find_mir_routine_mut(mir, "Parts", MIR_SCOPE_FUNCTION) : NULL;
    MIRRoutine *viewed = lowered ? find_mir_routine_mut(mir, "Viewed", MIR_SCOPE_FUNCTION) : NULL;
    MIRRoutine *again = lowered ? find_mir_routine_mut(mir, "Again", MIR_SCOPE_FUNCTION) : NULL;
    bool control = put != NULL && with != NULL && whole != NULL && parts != NULL && viewed != NULL && again != NULL &&
        mir_validate(mir, NULL);
    TEST("MIR a function takes what every caller can give, and needs the whole of what it changes");
    EXPECT(control && put->params_taken == 1 && put->params_whole == 1 && (with->params_taken & 2u) != 0);
    MIRInstruction *call = value_release_giving(whole, 0), *last = value_release_giving(whole, 1);
    TEST("MIR a value used for the last time is given, and the copy the source asks for is not made");
    EXPECT(control && call != NULL && last != NULL && value_release_marked(whole, true) == NULL &&
        last->value_gives[0].spares != NULL && last->value_gives[0].place == last->value_gives[0].named);
    MIRInstruction *part = value_release_giving(parts, 0);
    TEST("MIR a part is given beside the value it lies in");
    EXPECT(control && part != NULL && value_release_marked(parts, true) == NULL);
    MIRInstruction *view = value_release_giving(viewed, 0);
    TEST("MIR a part named through a view leaves the value it lies in");
    EXPECT(control && view != NULL && view->value_gives[0].place != view->value_gives[0].named &&
        ast_member_object(view->value_gives[0].place)->type == AST_MEMBER_ACCESS);
    TEST("MIR a value that is read again is copied for the call");
    EXPECT(control && value_release_giving(again, 0) == NULL);
    control = control && call != NULL && last != NULL && part != NULL && view != NULL;
    for (unsigned fault = 0; control && fault < 12; fault++) {
        MIRInstruction *inst = fault < 6 ? call : fault < 8 ? last : fault == 8 ? part : view;
        MIRValueGive *rows = inst->value_gives, *other = last->value_gives;
        MIRValueGive saved = rows[0];
        size_t count = inst->value_give_count;
        uint64_t taken = put->params_taken, needs = put->params_whole;
        if (fault == 0) inst->value_give_count = count - 1;
        if (fault == 1) rows[0].place = other[0].place;
        if (fault == 2) rows[0].type_name = "Part";
        if (fault == 3) rows[0].after = rows[0].place;
        if (fault == 4) put->params_taken = 0;
        if (fault == 5) put->params_taken = 3;
        if (fault == 6) rows[0].spares = NULL;
        if (fault == 7) rows[0].named = rows[0].spares;
        if (fault == 8) rows[0].late = !rows[0].late;
        if (fault == 9) rows[0].place = rows[0].named;
        if (fault == 10) rows[0].place = ast_member_object(rows[0].place);
        if (fault == 11) rows[0].gives_nothing = !rows[0].gives_nothing;
        bool refused = !mir_validate(mir, NULL);
        rows[0] = saved;
        inst->value_give_count = count;
        put->params_taken = taken;
        put->params_whole = needs;
        TEST("MIR a lost, misplaced or misnamed gift refuses");
        EXPECT(refused && mir_validate(mir, NULL));
    }
    mir_destroy(mir); rir_destroy(rir); hir_destroy(hir);
}
