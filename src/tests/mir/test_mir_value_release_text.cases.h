/* A text may be a literal or belong to somebody else, so a place that is
 * released takes a copy of one. Copies, releases of a replaced value, and
 * what a callee keeps are derived again and compared as the rows are. */

static MIRInstruction *
value_release_marked(MIRRoutine *r, bool copies)
{
    for (size_t b = 0; r != NULL && b < r->block_count; b++)
        for (size_t i = 0; i < r->blocks[b].instruction_count; i++) {
            MIRInstruction *inst = &r->blocks[b].instructions[i];
            if (copies ? inst->value_copy_count != 0 : inst->replaced_value != NULL) return inst;
        }
    return NULL;
}

/* The result can be released even though neither the receiver nor an
 * argument is ours. Recheck the exact target before trusting the call. */
static void
test_mir_method_text_result(void)
{
    HIRProgram *hir = NULL;
    RIRProgram *rir = NULL;
    MIRProgram *mir = NULL;
    bool lowered = lower_mir_from_landed_source(
        "subject Card { let caption:String; } zone Shelf { subject slot card:Card }"
        "world Board { zone shelf:Shelf "
        "func Label(self,n:Int)->String{if n==0{return shelf.card.caption;}return shelf.card.caption+\".\";}"
        "func Borrow(self,n:Int)->String{return shelf.card.caption;} }"
        "func Main()->Int{let b=Board(Shelf(Card(\"saved\")));"
        "return StringLength(b.Label(1))+StringLength(b.Borrow(0));}",
        &hir, &rir, &mir);
    MIRRoutine *label = lowered ? find_mir_routine_mut(mir, "Label", MIR_SCOPE_METHOD) : NULL;
    MIRRoutine *borrow = lowered ? find_mir_routine_mut(mir, "Borrow", MIR_SCOPE_METHOD) : NULL;
    MIRRoutine *r = lowered ? find_mir_routine_mut(mir, "Main", MIR_SCOPE_FUNCTION) : NULL;
    MIRInstruction *copy = value_release_marked(label, true);
    ASTNode *left = NULL, *right = NULL;
    for (size_t b = 0; r && b < r->block_count; b++)
        for (size_t i = 0; i < r->blocks[b].instruction_count; i++) {
            MIRInstruction *inst = &r->blocks[b].instructions[i];
            if (inst->kind == MIR_INST_RETURN && inst->expr0 && inst->expr0->type == AST_BINARY) {
                left = ast_binary_left(inst->expr0);
                right = ast_binary_right(inst->expr0);
            }
        }
    ASTNode *call = left ? ast_call_argument(left, 0) : NULL;
    uint32_t site = call ? ast_node_stable_id(call) : 0;
    uint32_t reader = left ? ast_node_stable_id(left) : 0;
    uint32_t other = right ? ast_node_stable_id(right) : 0;
    bool control = r && label && borrow && copy && copy->kind == MIR_INST_RETURN && call &&
        ast_call_semantic_callee_decl_id(call) == label->source_syntax_id &&
        (pgy_string_site(mir->string_lifetime, reader) & 1u) &&
        (pgy_string_site(mir->string_lifetime, other) & (PGY_STRING_READS(0) | 1u)) == PGY_STRING_READS(0) &&
        (pgy_string_site(mir->string_lifetime, site) & PGY_STRING_MADE) && mir_validate(mir, NULL);
    TEST("MIR a mixed method result copies a borrow, a pure borrow stays borrowed");
    EXPECT(control && label->returns_owned_value && !borrow->returns_owned_value &&
        !label->params_read && !label->params_lose && !value_release_marked(borrow, true));
    for (int fault = 0; control && fault < 9; fault++) {
        MIRRoutine *check = fault == 4 ? label : fault == 5 ? borrow : r;
        uint32_t *flags = mir->string_lifetime->sites;
        uint32_t saved = flags[site];
        size_t copies = copy->value_copy_count;
        if (fault == 0) flags[site] &= ~PGY_STRING_MADE;
        if (fault == 1) ast_call_set_semantic_callee_decl_id(call, 0);
        if (fault == 2) ast_call_set_semantic_callee_decl_id(call, borrow->source_syntax_id);
        if (fault == 3) label->returns_owned_value = false;
        if (fault == 4) copy->value_copy_count = 0;
        if (fault == 5) borrow->returns_owned_value = true;
        if (fault == 6) flags[reader] &= ~1u;
        if (fault == 7) flags[other] |= 1u;
        if (fault == 8) ast_call_set_semantic_callee_value_binding_id(call, borrow->source_syntax_id);
        bool refused = !mir_validate_value_releases(check, NULL) && !mir_validate(mir, NULL);
        flags[site] = saved;
        flags[reader] |= 1u;
        flags[other] &= ~1u;
        ast_call_set_semantic_callee_value_binding_id(call, 0);
        ast_call_set_semantic_callee_decl_id(call, label->source_syntax_id);
        label->returns_owned_value = true;
        borrow->returns_owned_value = false;
        copy->value_copy_count = copies;
        TEST("MIR refuses a missing, stale or borrowed method result fact");
        EXPECT(refused && mir_validate(mir, NULL));
    }
    mir_destroy(mir); rir_destroy(rir); hir_destroy(hir);
}

static void
test_mir_value_release_text(void)
{
    test_mir_value_release_count("MIR a made text is released after its last read",
        "func Len(s:String)->Int{let t=Concat(s,\"x\");return StringLength(t);}"
        "func Main()->Int{return Len(\"a\");}", "Len", 1);
    test_mir_value_release_count("MIR a literal is not released",
        "func Main()->Int{let t=\"x\";return StringLength(t);}", "Main", 0);
    test_mir_value_release_count("MIR a text parameter stays with the caller",
        "func Len(s:String)->Int{return StringLength(s);}func Main()->Int{return Len(\"a\");}", "Len", 0);
    test_mir_value_release_count("MIR a text handed to the caller is not released by its maker",
        "func Made(s:String)->String{let t=Concat(s,\"x\");return t;}"
        "func Main()->Int{return StringLength(Made(\"a\"));}", "Made", 0);
    test_mir_value_release_count("MIR a text a record keeps is not released",
        "struct Row{name:String;}func Held(s:String)->Row{let t=Concat(s,\"x\");return Row(t);}"
        "func Main()->Int{return StringLength(Held(\"a\").name);}", "Held", 0);
    test_mir_value_release_count("MIR a text an Array keeps a copy of is released",
        "func Keep(s:String)->Int{var a:Array<String> =[];let t=Concat(s,\"x\");ArrayPushOwnedString(a,t);"
        "return ArrayLength(a);}func Main()->Int{return Keep(\"a\");}", "Keep", 2);
    test_mir_value_release_count("MIR results nobody makes are not copied for a caller to release",
        "func A(k:Int)->String{if k>1{return B(k-1);}return \"a\";}func B(k:Int)->String{return A(k-1);}"
        "func Main()->Int{let t=A(3);return StringLength(t);}", "Main", 0);
    test_mir_value_release_count("MIR an assigned text parameter is released where its value dies",
        "func End(s:String,n:Int)->Int{s=Concat(s,\".\");if n>1{return 0;}return StringLength(s);}"
        "func Main()->Int{return End(\"a\",1);}", "End", 2);
    HIRProgram *hir = NULL;
    RIRProgram *rir = NULL;
    MIRProgram *mir = NULL;
    bool lowered = lower_mir_from_landed_source("struct Row{name:String;}"
        "func Pick(f:Bool,s:String)->String{if f{return Concat(\"made \",s);}return s;}"
        "func Keep(s:String)->Row{if StringLength(s)>2{return Row(Concat(s,\"!\"));}return Row(s);}"
        "func See(s:String)->Row{return Row(s);}"
        "func Store(inout a:Array<Row>,s:String)->Void{ArrayPush(a,Row(s));}"
        "func Hand(s:String)->(String,Int){return (s,1);}"
        "func Turn(n:Int)->Int{var t=\"start\";t=Concat(t,\"-a\");"
        "let u=Pick(n>1,t);return StringLength(u)+StringLength(t);}"
        "func Main()->Int{var a:Array<Row> = [];Store(a,\"x\");"
        "let h=Hand(\"h\");"
        "return Turn(2)+StringLength(Keep(\"k\").name)+StringLength(See(\"k\").name)+ArrayLength(a);}", &hir, &rir, &mir);
    MIRRoutine *pick = lowered ? find_mir_routine_mut(mir, "Pick", MIR_SCOPE_FUNCTION) : NULL;
    MIRRoutine *turn = lowered ? find_mir_routine_mut(mir, "Turn", MIR_SCOPE_FUNCTION) : NULL;
    MIRRoutine *keep = lowered ? find_mir_routine_mut(mir, "Keep", MIR_SCOPE_FUNCTION) : NULL;
    MIRRoutine *see = lowered ? find_mir_routine_mut(mir, "See", MIR_SCOPE_FUNCTION) : NULL;
    MIRRoutine *store = lowered ? find_mir_routine_mut(mir, "Store", MIR_SCOPE_FUNCTION) : NULL;
    MIRRoutine *hand = lowered ? find_mir_routine_mut(mir, "Hand", MIR_SCOPE_FUNCTION) : NULL;
    MIRInstruction *copy = value_release_marked(pick, true);
    MIRInstruction *literal = value_release_marked(turn, true);
    MIRInstruction *over = value_release_marked(turn, false);
    bool control = pick != NULL && turn != NULL && keep != NULL && store != NULL && hand != NULL && mir_validate(mir, NULL);
    TEST("MIR a function that makes one of its texts copies the others");
    EXPECT(control && pick->returns_owned_value && copy != NULL && copy->kind == MIR_INST_RETURN);
    TEST("MIR a released text starts from a copy of a literal and releases what it replaces");
    EXPECT(control && literal != NULL && over != NULL && over->kind == MIR_INST_ASSIGN);
    TEST("MIR a callee says which texts it only reads");
    EXPECT(control && (pick->params_read & 2u) != 0 && (store->params_read & 2u) != 0 && hand->params_read == 0);
    TEST("MIR a record handed to the caller holds a copy of the text it was given");
    EXPECT(control && keep->returns_owned_value && keep->params_read == 1 && value_release_marked(keep, true) != NULL);
    TEST("MIR a record of nothing but what the caller passed is a view of that");
    EXPECT(control && see != NULL && !see->returns_owned_value && see->params_read == 1 && see->result_sees == 1 &&
        value_release_marked(see, true) == NULL);
    control = control && copy != NULL && over != NULL && literal != NULL;
    for (unsigned fault = 0; control && fault < 6; fault++) {
        MIRInstruction saved_copy = *copy, saved_over = *over;
        uint64_t read = hand->params_read;
        MIRValueCopy moved = copy->value_copies[0];
        moved.site = over->expr1;
        MIRRoutine *r = fault == 0 || fault == 5 ? pick : fault == 4 ? hand : turn;
        if (fault == 0) copy->value_copy_count = 0;
        if (fault == 1) over->replaced_value = NULL;
        if (fault == 2) over->replaced_value = "other.1";
        if (fault == 3) over->replaced_value_type = "Array<Int>";
        if (fault == 4) hand->params_read = 1;
        if (fault == 5) copy->value_copies = &moved;
        bool refused = !mir_validate_value_releases(r, NULL) && !mir_validate(mir, NULL);
        *copy = saved_copy;
        *over = saved_over;
        hand->params_read = read;
        TEST("MIR a lost or misplaced copy, release or reader refuses");
        EXPECT(refused && mir_validate(mir, NULL));
    }
    mir_destroy(mir); rir_destroy(rir); hir_destroy(hir);
    test_mir_method_text_result();
}
