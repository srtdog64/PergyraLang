/* What a parameter holds before it is assigned, and the fields of objects
 * that release what a store replaces. Both are derived again and compared. */

static void
test_mir_value_release_entry(void)
{
    HIRProgram *hir = NULL;
    RIRProgram *rir = NULL;
    MIRProgram *mir = NULL;
    bool lowered = lower_mir_from_landed_source(
        "func Pick(n:Int,t:String)->String{if n>2{t=Concat(t,\"!\");}return Concat(t,\"?\");}"
        "func Turn(n:Int,rows:Array<Int>)->Array<Int>{if n>2{rows=[n];}return rows;}"
        "func Plain(rows:Array<Int>)->Int{return rows[0];}"
        "func Fill(inout rows:Array<Int>,n:Int)->Void{if n>1{rows=[n];}}"
        "func Main()->Int{var a:Array<Int> = [1,2];let b=Turn(4,a);let c=Plain(a);Fill(a,3);"
        "return a[0]+b[0]+c+StringLength(Pick(4,\"a\"));}",
        &hir, &rir, &mir);
    MIRRoutine *pick = lowered ? find_mir_routine_mut(mir, "Pick", MIR_SCOPE_FUNCTION) : NULL;
    MIRRoutine *turn = lowered ? find_mir_routine_mut(mir, "Turn", MIR_SCOPE_FUNCTION) : NULL;
    MIRRoutine *plain = lowered ? find_mir_routine_mut(mir, "Plain", MIR_SCOPE_FUNCTION) : NULL;
    MIRRoutine *fill = lowered ? find_mir_routine_mut(mir, "Fill", MIR_SCOPE_FUNCTION) : NULL;
    bool control = pick != NULL && plain != NULL && fill != NULL && mir_validate(mir, NULL);
    TEST("MIR an assigned parameter starts as a copy, an inout one as the caller's value");
    EXPECT(control && pick->params_copied == 2 && plain->params_copied == 0 && fill->params_copied == 0 &&
        fill->params_lose == 1);
    TEST("MIR an assigned parameter that callers give away starts as what they gave");
    EXPECT(control && turn != NULL && turn->params_copied == 0 && turn->params_taken == 2);
    for (unsigned fault = 0; control && fault < 5; fault++) {
        uint64_t copied = pick->params_copied, lose = fill->params_lose;
        if (fault == 0) pick->params_copied = 0;
        if (fault == 1) pick->params_copied = 3;
        if (fault == 2) plain->params_copied = 1;
        if (fault == 3) fill->params_copied = 1;
        if (fault == 4) fill->params_lose = 0;
        bool refused = !mir_validate(mir, NULL);
        pick->params_copied = copied;
        plain->params_copied = fill->params_copied = 0;
        fill->params_lose = lose;
        TEST("MIR a parameter that is not copied as its plan says refuses");
        EXPECT(refused && mir_validate(mir, NULL));
    }
    mir_destroy(mir); rir_destroy(rir); hir_destroy(hir);
#define HERO(place) "subject Hero{public var word:String;func Put(self,n:Int){" place "=ToString(n)+\"!\";}}"
    static const char *const sources[] = {
        HERO("self.word") "func Main()->Int{let h=Hero(\"a\");h.Put(6);h.Put(4);return StringLength(h.word);}",
        HERO("self.word") "func Main()->Int{let h=Hero(\"a\");defer{h.Put(6);};h.Put(4);return StringLength(h.word);}",
        HERO("word") "func Main()->Int{let h=Hero(\"a\");h.Put(6);h.Put(4);return StringLength(h.word);}"};
#undef HERO
    for (size_t s = 0; s < sizeof(sources) / sizeof(sources[0]); s++) {
        lowered = lower_mir_from_landed_source(sources[s], &hir, &rir, &mir);
        const MIRDeclHeader *hero = lowered ? mir_storage_declaration(mir, "Hero") : NULL;
        control = hero != NULL && hero->field_metadata_count == 1 && mir_validate(mir, NULL);
        bool releases = control && hero->field_metadata[0].releases_storage;
        TEST(s == 0 ? "MIR a field of a subject releases what a store replaces"
            : s == 1 ? "MIR a field that a deferred body stores into keeps what it holds"
                     : "MIR a field named without its receiver keeps what it holds");
        EXPECT(control && releases == (s == 0));
        if (control) hero->field_metadata[0].releases_storage = !releases;
        TEST("MIR a field that does not do what its bodies allow refuses");
        EXPECT(control && !mir_validate(mir, NULL));
        mir_destroy(mir); rir_destroy(rir); hir_destroy(hir);
    }
}
