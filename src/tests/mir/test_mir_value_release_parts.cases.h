/* Arrays of records, Arrays whose elements hold storage and temporary Slices.
 * The release names the type, and a callee that only reads a Slice says so;
 * both are derived again and compared. */

static void
test_mir_value_release_parts(void)
{
#define KEY "struct Key{n:Int;}func Build()->Array<Key>{var rows:Array<Key> = [];ArrayPush(rows,Key(4));return rows;}"
    test_mir_value_release_count("MIR a returned record Array stays live for its caller",
        KEY "func Main()->Int{let rows=Build();return rows[0].n;}", "Build", 0);
    test_mir_value_release_count("MIR the caller retires its fresh record Array",
        KEY "func Main()->Int{let rows:Array<Key> = Build();return rows[0].n;}", "Main", 1);
    test_mir_value_release_count("MIR a borrowed record Array has no local release",
        "struct Key{n:Int;}func InspectRows(xs:Array<Key>)->Int{return xs[0].n;}"
        "func Main()->Int{return 0;}", "InspectRows", 0);
#undef KEY
    test_mir_value_release_count("MIR an Array of records with texts is released with its elements",
        "struct Label{name:String;}func Main()->Int{var xs:Array<Label> = [];"
        "ArrayPush(xs,Label(\"text\"));return ArrayLength(xs);}", "Main", 1);
    test_mir_value_release_count("MIR a record that keeps a Slice keeps its backing",
        "struct View{values:Slice<Long>;}func Hold(rows:Slice<Long>)->View{return View(rows);}"
        "func Pick(n:Int)->Long{var xs:Array<Long> = [4L,8L];let view=Hold(xs[..]);"
        "if n==0{return view.values[0];}return view.values[1];}"
        "func Main()->Int{return Pick(1) as Int;}", "Pick", 2);
    HIRProgram *hir = NULL;
    RIRProgram *rir = NULL;
    MIRProgram *mir = NULL;
    bool lowered = lower_mir_from_landed_source("struct Entry{cost:Double;index:Int;seen:Bool;}"
        "func Value(a:Int,b:Int,c:Int,xs:Slice<Long>)->Int{return (xs[0] as Int)+a+b+c;}"
        "func Views()->Int{var xs:Array<Long> = [5L,9L];return Value(0,1,2,xs[1..2]);}"
        "func Main()->Int{var data:Array<Entry> = [];let cost:Double=1.0;"
        "ArrayPush(data,Entry(cost,0,false));return data[0].index+Views();}", &hir, &rir, &mir);
    MIRRoutine *r = lowered ? find_mir_routine_mut(mir, "Main", MIR_SCOPE_FUNCTION) : NULL;
    MIRRoutine *views = lowered ? find_mir_routine_mut(mir, "Views", MIR_SCOPE_FUNCTION) : NULL;
    MIRRoutine *value = lowered ? find_mir_routine_mut(mir, "Value", MIR_SCOPE_FUNCTION) : NULL;
    MIRInstruction *row = NULL;
    bool control = value_release_rows(r, &row) == 1 && value_release_rows(views, NULL) == 1 &&
        value != NULL && value->param_count == 4 && (value->params_read & 8u) != 0 && mir_validate(mir, NULL);
    TEST("MIR a record Array and the backing of a temporary Slice are released at their last use");
    EXPECT(control && row->abi_type_name != NULL && strcmp(row->abi_type_name, "Array<Entry>") == 0);
    for (unsigned fault = 0; control && fault < 7; fault++) {
        const char *type = row->abi_type_name;
        char *view = value->param_type_names[3];
        uint64_t read = value->params_read;
        uint32_t identity = value->source_syntax_id;
        if (fault == 0) row->abi_type_name = "Array<Int>";
        if (fault == 1) row->abi_type_name = NULL;
        if (fault == 2) value->params_read &= ~8u;
        if (fault == 3) value->param_type_names[3] = "Slice<Double>";
        if (fault == 4) value->param_type_names[3] = "Slice<Long>stale";
        if (fault == 5) value->source_syntax_id = views->source_syntax_id;
        if (fault == 6) value->result_sees |= 8u;
        bool refused = !mir_validate(mir, NULL);
        row->abi_type_name = type;
        value->param_type_names[3] = view;
        value->params_read = read;
        value->source_syntax_id = identity;
        if (fault == 6) value->result_sees &= ~UINT64_C(8);
        TEST("MIR a release of the wrong type, or a Slice without a reader's word refuses");
        EXPECT(refused && mir_validate(mir, NULL));
    }
    mir_destroy(mir); rir_destroy(rir); hir_destroy(hir);
}
