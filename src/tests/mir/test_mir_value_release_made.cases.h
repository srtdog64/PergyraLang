/* A record is released by its fields, and a value no name takes at the end of
 * its instruction. Both are derived again and compared. */

static MIRInstruction *
value_release_unnamed(MIRRoutine *r)
{
    for (size_t b = 0; r != NULL && b < r->block_count; b++)
        for (size_t i = 0; i < r->blocks[b].instruction_count; i++)
            if (r->blocks[b].instructions[i].value_temp_count != 0) return &r->blocks[b].instructions[i];
    return NULL;
}

static void
test_mir_value_release_made(void)
{
#define ROW "struct Row{name:String;n:Int;}func Made(n:Int)->Row{return Row(Concat(\"r\",ToString(n)),n);}"
    test_mir_value_release_count("MIR a record made here is released after its last read",
        ROW "func Main()->Int{let r=Made(1);return r.n+StringLength(r.name);}", "Main", 1);
    test_mir_value_release_count("MIR a name that looks into a record is not released beside it",
        ROW "func Main()->Int{let r=Made(1);let t=r.name;return r.n+StringLength(t);}", "Main", 1);
    test_mir_value_release_count("MIR a record parameter stays with the caller",
        ROW "func Len(r:Row)->Int{return StringLength(r.name);}func Main()->Int{return Len(Made(1));}", "Len", 0);
    test_mir_value_release_count("MIR a record given to a function and its changed copy are released there",
        ROW "func End(r:Row)->Int{let a=r;var b=a;b.name=Concat(a.name,\"?\");return StringLength(b.name);}"
        "func Main()->Int{return End(Made(1));}", "End", 2);
    HIRProgram *hir = NULL;
    RIRProgram *rir = NULL;
    MIRProgram *mir = NULL;
    bool lowered = lower_mir_from_landed_source(ROW
        "func Len(r:Row,xs:Array<Int>)->Int{return StringLength(r.name)+ArrayLength(xs);}"
        "func Rename(inout r:Row,t:String)->Void{r.name=Concat(t,\"!\");}"
        "func Uses(n:Int)->Int{return Len(Made(n),[n,2]);}"
        "func Shares(n:Int)->Int{var r=Made(n);Rename(r,r.name);return StringLength(r.name);}"
        "func Main()->Int{return Uses(1)+Shares(2);}", &hir, &rir, &mir);
    MIRRoutine *uses = lowered ? find_mir_routine_mut(mir, "Uses", MIR_SCOPE_FUNCTION) : NULL;
    MIRRoutine *shares = lowered ? find_mir_routine_mut(mir, "Shares", MIR_SCOPE_FUNCTION) : NULL;
    MIRRoutine *rename = lowered ? find_mir_routine_mut(mir, "Rename", MIR_SCOPE_FUNCTION) : NULL;
    MIRInstruction *unnamed = value_release_unnamed(uses);
    MIRInstruction *shared = value_release_unnamed(shares);
    bool control = uses != NULL && shares != NULL && rename != NULL && mir_validate(mir, NULL);
    TEST("MIR two values without a name wait in two slots");
    EXPECT(control && unnamed != NULL && unnamed->value_temp_count == 2 && uses->value_slot_count == 2 &&
        unnamed->value_temps[0].slot != unnamed->value_temps[1].slot);
    TEST("MIR an argument that looks into the record the call changes takes a copy");
    EXPECT(control && shared != NULL && shared->value_temp_count == 1 && shared->value_temps[0].copied &&
        rename->params_lose == 1);
    control = control && unnamed != NULL && shared != NULL && unnamed->value_temp_count == 2;
    for (unsigned fault = 0; control && fault < 7; fault++) {
        MIRInstruction saved_unnamed = *unnamed, saved_shared = *shared;
        size_t slots = uses->value_slot_count;
        MIRValueTemp rows[2] = {unnamed->value_temps[0], unnamed->value_temps[1]};
        MIRValueTemp kept = shared->value_temps[0];
        if (fault == 0) unnamed->value_temp_count = 1;
        if (fault == 1) rows[1].slot = rows[0].slot;
        if (fault == 2) rows[0].type_name = "Box";
        if (fault == 3) rows[0].site = rows[1].site;
        if (fault == 4) uses->value_slot_count = 1;
        if (fault == 5) kept.copied = false;
        if (fault == 6) rename->params_lose = 0;
        if (fault > 0 && fault < 4) unnamed->value_temps = rows;
        if (fault == 5) shared->value_temps = &kept;
        bool refused = !mir_validate(mir, NULL);
        *unnamed = saved_unnamed;
        *shared = saved_shared;
        uses->value_slot_count = slots;
        rename->params_lose = 1;
        TEST("MIR a lost, shared or misnamed slot, or an unfounded promise refuses");
        EXPECT(refused && mir_validate(mir, NULL));
    }
    mir_destroy(mir); rir_destroy(rir); hir_destroy(hir);
#undef ROW
}

/* Add changes what it is passed. AddAll returns the record it was given, whose
 * other fields no plan follows, so nothing releases what Add would copy from.
 * Main releases what it passes, so there Add has to copy. AddTwo puts the
 * result of Add where its own parameter was: that result lies in what nobody
 * releases, so it is not copied either. */
static MIRProgram *
spent_program(const char *main_source, HIRProgram **hir, RIRProgram **rir)
{
    char source[1200];
    MIRProgram *mir = NULL;
    snprintf(source, sizeof(source), "%s%s",
        "struct Rows{a:Array<Int>;b:Array<Int>;}struct Whole{rows:Rows;left:HashMap<String,Int>;}"
        "func Add(target:Rows,n:Int)->Rows{var a:Array<Int> =target.a;ArrayPush(a,n);return Rows(a,target.b);}"
        "func AddAll(target:Whole,n:Int)->Whole{target.rows=Add(target.rows,n);return target;}", main_source);
    return lower_mir_from_landed_source(source, hir, rir, &mir) ? mir : NULL;
}

static void
test_mir_value_release_spent(void)
{
    static const char *const mains[] = {
        "func Main()->Int{var w=Whole(Rows([],[]),MapNew());w=AddAll(w,1);return ArrayLength(w.rows.a);}",
        "func Main()->Int{var w=Whole(Rows([],[]),MapNew());w=AddAll(w,1);let r=Rows([1],[2]);"
        "let s=Add(r,2);return ArrayLength(w.rows.a)+ArrayLength(s.a);}",
        "func AddTwo(target:Rows,n:Int)->Rows{target=Add(target,n);var a:Array<Int> =target.a;"
        "ArrayPush(a,n);return Rows(a,target.b);}"
        "func AddMore(target:Whole,n:Int)->Whole{target.rows=AddTwo(target.rows,n);return target;}"
        "func Main()->Int{var w=Whole(Rows([],[]),MapNew());w=AddAll(w,1);w=AddMore(w,1);"
        "return ArrayLength(w.rows.a);}"};
    for (unsigned at = 0; at < 3; at++) {
        unsigned mixed = at == 1;
        HIRProgram *hir = NULL;
        RIRProgram *rir = NULL;
        MIRProgram *mir = spent_program(mains[at], &hir, &rir);
        MIRRoutine *add = mir != NULL ? find_mir_routine_mut(mir, "Add", MIR_SCOPE_FUNCTION) : NULL;
        bool control = add != NULL && mir_validate(mir, NULL);
        TEST("MIR a parameter is changed in place where nobody releases it, and taken where a caller gives it");
        EXPECT(control && (add->params_spent & 1u) == (mixed ? 0u : 1u) && (add->params_taken & 1u) == mixed &&
            value_release_marked(add, true) == NULL);
        MIRRoutine *two = mir != NULL ? find_mir_routine_mut(mir, "AddTwo", MIR_SCOPE_FUNCTION) : NULL;
        TEST("MIR a result that lies in what nobody releases is not copied");
        EXPECT(control && (at != 2 || (two != NULL && !add->returns_owned_value && !two->returns_owned_value &&
            value_release_marked(two, true) == NULL && value_release_marked(two, false) == NULL)));
        if (control) add->params_spent ^= 1u;
        TEST("MIR a forged answer about what callers release refuses");
        EXPECT(control && !mir_validate_value_releases(add, NULL) && !mir_validate(mir, NULL));
        if (control) add->params_spent ^= 1u;
        mir_destroy(mir); rir_destroy(rir); hir_destroy(hir);
    }
}
