/* Exercise the production validator only. No mutated MIR reaches codegen. */
static void
test_mir_destructure_storage(void)
{
    HIRProgram *hir = NULL;
    RIRProgram *rir = NULL;
    MIRProgram *mir = NULL;
    bool ok = lower_mir_from_source(
        "func Main() -> Void { let (a,b) = Split(\"a,b,c\", \",\"); "
        "let (c,d) = StringSplit(\"d:e\", \":\"); Log(d); Log(a); }",
        &hir, &rir, &mir);
    MIRRoutine *r = ok ? find_mir_routine_mut(mir, "Main", MIR_SCOPE_FUNCTION) : NULL;
    MIRInstruction *defs[2] = { NULL, NULL };
    size_t found = 0;
    MIRBasicBlock *exit_block = NULL;
    for (size_t b = 0; r && b < r->block_count; ++b) {
        MIRBasicBlock *block = &r->blocks[b];
        for (size_t i = 0; i < block->instruction_count; ++i) {
            MIRInstruction *inst = &block->instructions[i];
            if (inst->kind == MIR_INST_DESTRUCTURE && found < 2) defs[found++] = inst;
            if (inst->kind == MIR_INST_RETURN) exit_block = block;
        }
    }
    TEST("two owned array destructures borrow from separate typed slots until exit");
    bool ready = found == 2 && exit_block && exit_block->retires_stored_arrays &&
        r->stored_array_count == 2 && r->destructure_type_fact_count == 4 &&
        defs[0]->stored_array_slot == 0 && defs[1]->stored_array_slot == 1 &&
        defs[0]->abi_type_name && !strcmp(defs[0]->abi_type_name, "Array<String>") &&
        defs[0]->abi_layout_id == mir_abi_layout_id(mir_abi_lookup("Array<String>")) &&
        r->stored_array_rows && r->stored_array_rows[0].runtime_fn &&
        !strcmp(r->stored_array_rows[0].runtime_fn, "pgy_array_drop_owned_String") &&
        mir_validate(mir, NULL);
    EXPECT(ready);
    if (ready) {
        MIRDestructureTypeFact *fact = &r->destructure_type_facts[0];
        uint32_t id = fact->owned_string_array_call_id;
        TEST("missing owned initializer identity refuses");
        fact->owned_string_array_call_id = 0;
        EXPECT(id && !mir_validate(mir, NULL));
        TEST("foreign same-type initializer identity refuses");
        fact->owned_string_array_call_id = r->destructure_type_facts[2].owned_string_array_call_id;
        EXPECT(fact->owned_string_array_call_id && !mir_validate(mir, NULL));
        fact->owned_string_array_call_id = id;
        TEST("shared destructure storage slot refuses");
        defs[1]->stored_array_slot = 0;
        EXPECT(!mir_validate(mir, NULL));
        defs[1]->stored_array_slot = 1;
        TEST("missing array capture refuses");
        defs[0]->stored_array_site = NULL;
        EXPECT(!mir_validate(mir, NULL));
        defs[0]->stored_array_site = defs[0]->expr0;
        TEST("shallow release cannot retire owned string elements");
        MIRResourceRuntimeRow saved = r->stored_array_rows[0];
        const MIRResourceRuntimeRow *shallow =
            mir_abi_resource_runtime_row_for_type_name("Array<String>", "ReleaseStorage");
        r->stored_array_rows[0].resource_op_name = "ReleaseStorage";
        r->stored_array_rows[0].runtime_call_abi_id =
            mir_abi_resource_runtime_row_id(&r->stored_array_rows[0]);
        EXPECT(!shallow && !mir_validate(mir, NULL));
        r->stored_array_rows[0] = saved;
        TEST("missing exit retirement refuses");
        exit_block->retires_stored_arrays = false;
        EXPECT(!mir_validate(mir, NULL));
        exit_block->retires_stored_arrays = true;
        TEST("original two-slot receipt validates after restoration");
        EXPECT(mir_validate(mir, NULL));
    }
    mir_destroy(mir); rir_destroy(rir); hir_destroy(hir);
}
