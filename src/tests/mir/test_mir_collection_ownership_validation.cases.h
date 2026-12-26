#include "../../compiler/mir/mir_hir_fact_transfer.h"
#include "../../compiler/hir/hir_collection_owned_local_transition_adapter.h"
#include "../../compiler/mir/mir_loop_collection_cleanup.h"
#include "../../compiler/mir/mir_program_fact_validate.h"
#include "../../semantic/slot_summary.h"

static void
test_mir_collection_ownership_validation(void)
{
    {
        HIRProgram *owned_hir = NULL;
        RIRProgram *owned_rir = NULL;
        MIRProgram *owned_mir = NULL;
        MIRRoutine *owned_routine = NULL;
        MIRInstruction *owned_push = NULL;
        const char *owned_source =
            "struct TextNode{text:String;}struct Arena{rows:Array<String>;}"
            "func Fresh(node:TextNode)->String{return Concat(\"fresh\",\" value\");}"
            "func Project(nodes:Array<TextNode>)->Arena{var rows:Array<String> = [];"
            "ArrayPush(rows,Fresh(nodes[0]));return Arena(rows);}"
            "func Main()->Void{let nodes:Array<TextNode> = [TextNode(\"name\")];"
            "let arena=Project(nodes);Log(arena.rows[0]);}";
        if (lower_mir_from_landed_source(
                owned_source, &owned_hir, &owned_rir, &owned_mir))
            owned_routine = find_mir_routine_mut(
                owned_mir, "Project", MIR_SCOPE_FUNCTION);
        for (size_t b = 0; owned_routine != NULL
             && b < owned_routine->block_count; b++)
            for (size_t i = 0;
                 i < owned_routine->blocks[b].instruction_count; i++) {
                MIRInstruction *inst =
                    &owned_routine->blocks[b].instructions[i];
                if (inst->has_collection_ownership_receipt
                    && inst->collection_ownership_effect_kind
                        == PGY_COLLECTION_EFFECT_OWNED_STRING_PUSH)
                    owned_push = inst;
            }
        uint32_t owned_source_id = owned_push == NULL ? 0
            : ast_call_semantic_callee_decl_id(
                ast_call_argument(owned_push->expr0, 1));
        uint32_t owned_ast_kind = 0, owned_ast_receiver = 0;
        uint32_t owned_ast_source = 0;
        bool owned_ast_receipt = owned_push != NULL
            && ast_call_semantic_collection_effect(owned_push->expr0,
                &owned_ast_kind, &owned_ast_receiver, &owned_ast_source);
        bool owned_control = owned_push != NULL && owned_source_id != 0
            && owned_push->collection_ownership_receiver_binding_id != 0
            && owned_push->collection_ownership_source_binding_id
                == owned_source_id
            && owned_ast_receipt
            && owned_ast_kind == PGY_COLLECTION_EFFECT_OWNED_STRING_PUSH
            && owned_ast_receiver
                == owned_push->collection_ownership_receiver_binding_id
            && owned_ast_source == owned_source_id
            && mir_validate(owned_mir, NULL);
        TEST("MIR independent String push retains its exact owned transfer");
        EXPECT(owned_control);
        if (owned_control) {
            MIRInstruction saved = *owned_push;
            ASTNode saved_call = *owned_push->expr0;
            for (unsigned fault = 0; fault < 8; fault++) {
                if (fault == 0)
                    owned_push->collection_ownership_effect_kind =
                        PGY_COLLECTION_EFFECT_SHALLOW_MUTATION;
                if (fault == 1)
                    owned_push->collection_ownership_source_binding_id = 0;
                if (fault == 2)
                    owned_push->expr0->data.call.semantic_collection_effect_kind =
                        PGY_COLLECTION_EFFECT_SHALLOW_MUTATION;
                if (fault == 3)
                    owned_push->expr0->data.call.semantic_collection_receiver_binding_id++;
                if (fault == 4)
                    owned_push->expr0->data.call.semantic_collection_source_binding_id++;
                if (fault == 5)
                    owned_push->expr0->data.call.semantic_collection_effect_set = false;
                if (fault == 6)
                    owned_push->has_collection_ownership_receipt = false;
                if (fault == 7)
                    owned_push->collection_ownership_receiver_binding_id++;
                bool refused = !mir_validate_collection_ownership_transitions(
                    owned_routine, NULL);
                *saved.expr0 = saved_call;
                *owned_push = saved;
                TEST("MIR independent owned push refuses tuple drift or erasure");
                EXPECT(refused && mir_validate_collection_ownership_transitions(
                    owned_routine, NULL));
            }
        }
        mir_destroy(owned_mir);
        rir_destroy(owned_rir);
        hir_destroy(owned_hir);
    }
    {
        HIRProgram *member_hir = NULL;
        RIRProgram *member_rir = NULL;
        MIRProgram *member_mir = NULL;
        MIRRoutine *member_routine = NULL;
        MIRInstruction *member_push = NULL;
        const char *member_source =
            "struct Rows{names:Array<String>;}"
            "func Append(inout rows:Rows,ref text:String)->Void{"
            "ArrayPush(rows.names,text);}"
            "func Main()->Int{let text=Concat(\"b\",\"\");"
            "var rows=Rows([Concat(\"a\",\"\")]);Append(rows,text);"
            "Print(rows.names[1]);Print(text);return 0;}";
        if (lower_mir_from_landed_source(
                member_source, &member_hir, &member_rir, &member_mir))
            member_routine = find_mir_routine_mut(
                member_mir, "Append", MIR_SCOPE_FUNCTION);
        for (size_t b = 0; member_routine != NULL
             && b < member_routine->block_count; b++)
            for (size_t i = 0;
                 i < member_routine->blocks[b].instruction_count; i++) {
                MIRInstruction *inst =
                    &member_routine->blocks[b].instructions[i];
                if (inst->has_collection_ownership_receipt
                    && inst->collection_ownership_effect_kind
                        == PGY_COLLECTION_EFFECT_OWNED_STRING_PUSH)
                    member_push = inst;
            }
        ASTNode *member_receiver = member_push == NULL ? NULL
            : ast_call_argument(member_push->expr0, 0);
        ASTNode *member_root = member_receiver != NULL
                && member_receiver->type == AST_MEMBER_ACCESS
            ? ast_member_object(member_receiver) : NULL;
        uint32_t member_root_id = member_root != NULL
                && member_root->type == AST_IDENTIFIER
            ? ast_identifier_binding_syntax_id(member_root) : 0;
        const MIRDeclHeader *rows_header = member_mir == NULL ? NULL
            : mir_find_decl_header(member_mir, "Rows");
        uint32_t names_field_id = 0;
        for (size_t i = 0; rows_header != NULL
             && i < mir_decl_header_field_count(rows_header); i++) {
            const MIRDeclField *field = mir_decl_header_field(rows_header, i);
            if (field != NULL && field->name != NULL
                && strcmp(field->name, "names") == 0)
                names_field_id = field->source_syntax_id;
        }
        uint32_t member_ast_kind = 0, member_ast_receiver = 0;
        uint32_t member_ast_source = 0;
        bool member_ast_receipt = member_push != NULL
            && ast_call_semantic_collection_effect(member_push->expr0,
                &member_ast_kind, &member_ast_receiver, &member_ast_source);
        bool member_control = member_push != NULL && names_field_id != 0
            && member_root_id != 0 && names_field_id != member_root_id
            && member_push->collection_ownership_receiver_binding_id
                == names_field_id
            && member_ast_receipt
            && member_ast_kind == PGY_COLLECTION_EFFECT_OWNED_STRING_PUSH
            && member_ast_receiver == names_field_id
            && member_ast_source
                == member_push->collection_ownership_source_binding_id
            && mir_validate(member_mir, NULL);
        TEST("MIR direct member String push retains the exact leaf-field identity");
        EXPECT(member_control);
        if (member_control) {
            MIRInstruction saved = *member_push;
            ASTNode saved_call = *member_push->expr0;
            uint32_t forged_id = names_field_id + 1;
            if (forged_id == 0 || forged_id == member_root_id)
                forged_id = names_field_id + 2;
            member_push->collection_ownership_receiver_binding_id = forged_id;
            member_push->expr0->data.call.semantic_collection_receiver_binding_id
                = forged_id;
            bool refused = !mir_validate_collection_ownership_transitions(
                member_routine, NULL);
            *saved.expr0 = saved_call;
            *member_push = saved;
            TEST("MIR direct member receipt refuses coherent leaf-field forgery");
            EXPECT(refused && mir_validate_collection_ownership_transitions(
                member_routine, NULL) && mir_validate(member_mir, NULL));
        }
        mir_destroy(member_mir);
        rir_destroy(member_rir);
        hir_destroy(member_hir);
    }
    {
        HIRProgram *hir = NULL;
        RIRProgram *rir = NULL;
        MIRProgram *mir = NULL;
        bool lowered = lower_mir_from_source(
            "func Main()->Int{var n:Int=0;while n<3{var rows:Array<String> = [];"
            "ArrayPush(rows,\"x\");n=n+Count(rows,0)+Other(rows);}return n;}"
            "func Count(ref rows:Array<String>,number:Int)->Int{return ArrayLength(rows)+number;}"
            "func Other(ref rows:Array<String>)->Int{return ArrayLength(rows);}",
            &hir, &rir, &mir);
        MIRRoutine *caller = lowered ? find_mir_routine_mut(mir, "Main", MIR_SCOPE_FUNCTION) : NULL;
        MIRRoutine *callee = lowered ? find_mir_routine_mut(mir, "Count", MIR_SCOPE_FUNCTION) : NULL;
        MIRFunctionParamFlowSummary *row = NULL;
        for (size_t i = 0; callee != NULL && i < callee->function_param_flow_summary_count; i++)
            if (callee->function_param_flow_summaries[i].parameter_index == 0) row = &callee->function_param_flow_summaries[i];
        bool control = row != NULL && row->array_preserved == PGY_FUNCTION_PARAM_ARRAY_PRESERVED_ALL &&
            mir_validate(mir, NULL) && mir_validate_loop_collection_cleanup(caller, NULL);
        TEST("MIR loop cleanup consumes a later declared callee's published Array verdict");
        EXPECT(control);
        for (unsigned fault = 0; control && fault < 10; fault++) {
            MIRFunctionParamFlowSummary saved = *row;
            size_t saved_count = callee->function_param_flow_summary_count;
            if (fault < 4) row->array_preserved = fault;
            if (fault == 3) row->array_preserved = 4;
            if (fault == 4) row->parameter_index = 1;
            if (fault == 5) row->mask |= SLOT_PARAM_SUMMARY_WRITE;
            if (fault == 6) row->mask |= SLOT_PARAM_SUMMARY_RETURN_ESCAPE;
            if (fault == 7) row->mask |= SLOT_PARAM_SUMMARY_CALL_ESCAPE;
            if (fault == 8) row->mask |= SLOT_PARAM_SUMMARY_CHANNEL_ESCAPE;
            if (fault == 9) callee->function_param_flow_summary_count = 0;
            bool rejected = !mir_validate(mir, NULL) && !mir_validate_loop_collection_cleanup(caller, NULL);
            *row = saved;
            callee->function_param_flow_summary_count = saved_count;
            TEST("MIR cleanup refuses absent, partial, malformed, cross-formal and changed callee evidence");
            EXPECT(rejected && mir_validate(mir, NULL));
        }
        if (control) {
            SemanticResult snapshot = {0};
            for (size_t r = 0; r < hir->routine_count; r++)
                snapshot.function_param_flow_fact_count += hir->routines[r].function_param_flow_summary_count;
            snapshot.function_param_flow_facts = calloc(snapshot.function_param_flow_fact_count,
                sizeof(*snapshot.function_param_flow_facts));
            size_t at = 0;
            for (size_t r = 0; snapshot.function_param_flow_facts != NULL && r < hir->routine_count; r++)
                for (size_t p = 0; p < hir->routines[r].function_param_flow_summary_count; p++) {
                    const HIRFunctionParamFlowSummary *source = &hir->routines[r].function_param_flow_summaries[p];
                    snapshot.function_param_flow_facts[at++] = (PgyFunctionParamFlowFact){
                        hir->routines[r].source_syntax_id, source->parameter_index, source->mask, source->array_preserved};
                }
            bool projected = mir_validate_function_flow_hir_projection(hir, &snapshot, NULL);
            HIRFunctionParamFlowSummary *changed = &((HIRRoutine *)callee->hir_routine)->function_param_flow_summaries[0];
            uint32_t preserved = changed->array_preserved;
            changed->array_preserved ^= PGY_FUNCTION_PARAM_ARRAY_DESCRIPTOR_PRESERVED;
            bool stale = !mir_validate_function_flow_hir_projection(hir, &snapshot, NULL);
            changed->array_preserved = preserved;
            TEST("MIR entry refuses a changed HIR verdict against the original semantic snapshot");
            EXPECT(projected && stale && mir_validate_function_flow_hir_projection(hir, &snapshot, NULL));
            MIRRoutine *other = find_mir_routine_mut(mir, "Other", MIR_SCOPE_FUNCTION);
            HIRRoutine *projected_other = other != NULL ? (HIRRoutine *)other->hir_routine : NULL;
            bool duplicate_refused = false;
            if (projected_other != NULL && projected_other->function_param_flow_summary_count > 0) {
                uint32_t identity = projected_other->source_syntax_id;
                HIRFunctionParamFlowSummary saved = projected_other->function_param_flow_summaries[0];
                projected_other->source_syntax_id = callee->source_syntax_id;
                projected_other->function_param_flow_summaries[0] = *changed;
                duplicate_refused = !mir_validate_function_flow_hir_projection(hir, &snapshot, NULL);
                projected_other->function_param_flow_summaries[0] = saved;
                projected_other->source_syntax_id = identity;
            }
            TEST("MIR entry refuses duplicate HIR rows replacing a distinct semantic formal");
            EXPECT(duplicate_refused && mir_validate_function_flow_hir_projection(hir, &snapshot, NULL));
            size_t count = snapshot.function_param_flow_fact_count;
            snapshot.function_param_flow_fact_count = 0;
            TEST("MIR entry refuses missing semantic rows rather than trusting HIR alone");
            EXPECT(!mir_validate_function_flow_hir_projection(hir, &snapshot, NULL));
            snapshot.function_param_flow_fact_count = count;
            free(snapshot.function_param_flow_facts);
        }
        mir_destroy(mir); rir_destroy(rir); hir_destroy(hir);
    }
    {
        HIRProgram *hir = NULL;
        RIRProgram *rir = NULL;
        MIRProgram *mir = NULL;
        bool lowered = lower_mir_from_source(
            "func Fill(inout rows:Array<String>)->Void{"
            "ArrayPushOwnedString(rows,Concat(\"owned\",\" value\"));}"
            "func Main()->Int{var n:Int=0;while n<2{"
            "var rows:Array<String> = [];"
            "ArrayPushOwnedString(rows,Concat(\"direct\",\" value\"));"
            "Fill(rows);n=n+ArrayLength(rows);}return n;}",
            &hir, &rir, &mir);
        MIRRoutine *caller = lowered
            ? find_mir_routine_mut(mir, "Main", MIR_SCOPE_FUNCTION) : NULL;
        MIRRoutine *callee = lowered
            ? find_mir_routine_mut(mir, "Fill", MIR_SCOPE_FUNCTION) : NULL;
        MIRFunctionParamFlowSummary *row = NULL;
        size_t cleanup_count = 0;
        for (size_t i = 0; callee != NULL
             && i < callee->function_param_flow_summary_count; i++)
            if (callee->function_param_flow_summaries[i].parameter_index == 0)
                row = &callee->function_param_flow_summaries[i];
        for (size_t b = 0; caller != NULL && b < caller->block_count; b++)
            for (size_t i = 0; i < caller->blocks[b].instruction_count; i++)
                cleanup_count += caller->blocks[b].instructions[i]
                    .collection_cleanup_kind != 0;
        bool control = row != NULL && callee->param_abi_facts != NULL
            && callee->param_abi_facts[0].carriage
                == MIR_PARAM_CARRIAGE_VALUE_RESULT
            && row->mask == SLOT_PARAM_SUMMARY_NONE
            && row->array_preserved == PGY_FUNCTION_PARAM_ARRAY_PRESERVED_ALL
            && cleanup_count == 1
            && mir_validate_loop_collection_cleanup(caller, NULL)
            && mir_validate(mir, NULL);
        TEST("MIR loop cleanup retains responsibility after an exact restored inout Array call");
        EXPECT(control);
        for (unsigned fault = 0; control && fault < 10; fault++) {
            MIRFunctionParamFlowSummary saved = *row;
            size_t saved_count = callee->function_param_flow_summary_count;
            if (fault < 4) row->array_preserved = fault;
            if (fault == 3) row->array_preserved = 4;
            if (fault == 4) row->parameter_index = 1;
            if (fault == 5) row->mask = SLOT_PARAM_SUMMARY_RELEASE;
            if (fault == 6) row->mask = SLOT_PARAM_SUMMARY_RETURN_ESCAPE;
            if (fault == 7) row->mask = SLOT_PARAM_SUMMARY_CALL_ESCAPE;
            if (fault == 8) row->mask = SLOT_PARAM_SUMMARY_CHANNEL_ESCAPE;
            if (fault == 9) callee->function_param_flow_summary_count = 0;
            bool rejected = !mir_validate_loop_collection_cleanup(caller, NULL)
                && !mir_validate(mir, NULL);
            *row = saved;
            callee->function_param_flow_summary_count = saved_count;
            TEST("MIR restored inout cleanup refuses missing, escaping, releasing or partial evidence");
            EXPECT(rejected && mir_validate(mir, NULL));
        }
        mir_destroy(mir); rir_destroy(rir); hir_destroy(hir);
    }
    {
        HIRProgram *hir = NULL;
        RIRProgram *rir = NULL;
        MIRProgram *mir = NULL;
        const char *source = "func Main()->Int{var n:Int=0;while n<3{"
            "var rows:Array<String> = [];ArrayPush(rows,\"x\");n=n+ArrayLength(rows);}return n;}";
        bool lowered = lower_mir_from_source(source, &hir, &rir, &mir);
        MIRRoutine *r = lowered ? find_mir_routine_mut(mir, "Main", MIR_SCOPE_FUNCTION) : NULL;
        MIRInstruction *cleanup = NULL;
        for (size_t b = 0; r != NULL && b < r->block_count; b++)
            for (size_t i = 0; i < r->blocks[b].instruction_count; i++)
                if (r->blocks[b].instructions[i].collection_cleanup_kind != 0)
                    cleanup = &r->blocks[b].instructions[i];
        bool control = cleanup != NULL && mir_validate(mir, NULL) &&
            mir_validate_loop_collection_cleanup(r, NULL);
        TEST("MIR loop-local Array has checked iteration cleanup before its next birth");
        EXPECT(control);
        for (unsigned fault = 0; control && fault < 6; fault++) {
            MIRInstruction saved = *cleanup;
            if (fault == 0) cleanup->collection_cleanup_kind = 0;
            if (fault == 1) cleanup->collection_cleanup_target = r->entry_block;
            if (fault == 2) cleanup->binding_syntax_id++;
            if (fault == 3) cleanup->collection_cleanup_kind = 2;
            if (fault == 4) cleanup->arg0 = "unrelated.1";
            if (fault == 5) cleanup->use_count = 0;
            bool rejected = !mir_validate_loop_collection_cleanup(r, NULL) && !mir_validate(mir, NULL);
            *cleanup = saved;
            TEST("MIR missing, redirected, cross-binding, glue, storage and liveness faults refuse");
            EXPECT(rejected && mir_validate(mir, NULL));
        }
        mir_destroy(mir); rir_destroy(rir); hir_destroy(hir);
    }
    {
        HIRProgram *hir = NULL;
        RIRProgram *rir = NULL;
        MIRProgram *mir = NULL;
        bool lowered = lower_mir_from_source("func Main()->Int{var n:Int=0;while n<1{n=n+1;}"
            "var rows:Array<String> = [];ArrayPush(rows,\"x\");return ArrayLength(rows);}", &hir, &rir, &mir);
        MIRRoutine *r = lowered ? find_mir_routine_mut(mir, "Main", MIR_SCOPE_FUNCTION) : NULL;
        size_t automatic = 0;
        MIRInstruction *cleanup = NULL;
        for (size_t b = 0; r != NULL && b < r->block_count; b++)
            for (size_t i = 0; i < r->blocks[b].instruction_count; i++)
                if (r->blocks[b].instructions[i].collection_cleanup_kind != 0) {
                    automatic++;
                    cleanup = &r->blocks[b].instructions[i];
                }
        bool control = lowered && r != NULL && automatic == 1 && cleanup != NULL
            && cleanup->collection_cleanup_target == SIZE_MAX
            && cleanup->collection_cleanup_kind == 1
            && mir_validate_loop_collection_cleanup(r, NULL)
            && mir_validate(mir, NULL);
        TEST("MIR a local born after a finished loop is retired on function exit");
        EXPECT(control);
        for (unsigned fault = 0; control && fault < 6; fault++) {
            MIRInstruction saved = *cleanup;
            if (fault == 0) cleanup->collection_cleanup_kind = 0;
            if (fault == 1) cleanup->collection_cleanup_target = r->entry_block;
            if (fault == 2) cleanup->binding_syntax_id++;
            if (fault == 3) cleanup->collection_cleanup_kind = 2;
            if (fault == 4) cleanup->arg0 = "unrelated.1";
            if (fault == 5) cleanup->use_count = 0;
            bool rejected = !mir_validate_loop_collection_cleanup(r, NULL)
                && !mir_validate(mir, NULL);
            *cleanup = saved;
            TEST("MIR function-local cleanup faults refuse before emission");
            EXPECT(rejected && mir_validate(mir, NULL));
        }
        mir_destroy(mir); rir_destroy(rir); hir_destroy(hir);
    }
    {
        HIRProgram *field_hir = NULL;
        RIRProgram *field_rir = NULL;
        MIRProgram *field_mir = NULL;
        const char *source =
            "struct FieldArtifact{text:String;}struct FieldRows{values:Array<Int>;}"
            "func FieldArtifactFrom(text:String)->FieldArtifact{let spare=FieldArtifact(\"other\");return FieldArtifact(text);}"
            "func FieldDigest(text:String,count:Int,ref left:FieldRows,ref right:FieldRows)->Int{"
            "return StringLength(text)+count+ArrayLength(left.values)+ArrayLength(right.values);}"
            "func FieldProbe()->Bool{let artifact=FieldArtifactFrom(\"literal\");let spare=FieldArtifact(\"other\");"
            "let unrelated:Array<String> = [];let data=FieldRows([1]);"
            "return FieldDigest(artifact.text,0,data,data)>0;}"
            "func FieldForeign()->Bool{return true;}"
             "func Main()->Void{if FieldProbe(){Log(\"ok\");}}"
             "subject Player{var hp:Int;action Guard(self)->Void within Arena authorized by self{return;}}"
             "zone Arena{subject slot hero:Player authority hero}"
             "intent Patrol(arena:Arena,hero:Player){step Verify{on:hero.Guard();expect:true;}}";
        bool lowered = lower_mir_from_source(source, &field_hir, &field_rir, &field_mir);
        MIRRoutine *probe = lowered ? find_mir_routine_mut(field_mir, "FieldProbe", MIR_SCOPE_FUNCTION) : NULL;
        MIRRoutine *foreign = lowered ? find_mir_routine_mut(field_mir, "FieldForeign", MIR_SCOPE_FUNCTION) : NULL;
        MIRRoutine *patrol = lowered ? find_mir_routine_mut(field_mir, "Patrol", MIR_SCOPE_INTENT) : NULL;
        MIRInstruction *returned = NULL, *foreign_return = NULL;
        MIRBasicBlock *return_block = NULL;
        for (size_t b = 0; probe != NULL && b < probe->block_count; b++)
            for (size_t i = 0; i < probe->blocks[b].instruction_count; i++)
                if (probe->blocks[b].instructions[i].kind == MIR_INST_RETURN) {
                    returned = &probe->blocks[b].instructions[i];
                    return_block = &probe->blocks[b];
                }
        for (size_t b = 0; foreign != NULL && b < foreign->block_count; b++)
            for (size_t i = 0; i < foreign->blocks[b].instruction_count; i++)
                if (foreign->blocks[b].instructions[i].kind == MIR_INST_RETURN)
                    foreign_return = &foreign->blocks[b].instructions[i];
        ASTNode *root = returned == NULL ? NULL : returned->expr0;
        ASTNode *sink = root != NULL && root->type == AST_BINARY ? ast_binary_left(root) : NULL;
        ASTNode *member = sink != NULL && sink->type == AST_CALL ? ast_call_argument(sink, 0) : NULL;
        PgyCollectionEffectView view = {0};
        bool control = lowered && probe != NULL && patrol != NULL && foreign_return != NULL && return_block != NULL &&
            sink != NULL && sink->type == AST_CALL && ast_call_arg_count(sink) == 4 &&
            member != NULL && member->type == AST_MEMBER_ACCESS &&
            semantic_collection_effect_snapshot_current(field_mir->collection_effect_snapshot,
                field_mir->collection_effect_source_program, &view) && view.source_use_count != 0 &&
            mir_validate_collection_effect_evidence(field_mir, NULL, NULL) && mir_validate(field_mir, NULL) &&
            mir_validate_emission_contract(probe, probe->has_cleanup_block, false, NULL);
        TEST("MIR nested selected-field source remains admitted beside an unrelated intent step");
        EXPECT(control);
        if (control) {
            MIRRoutine *producer = find_mir_routine_mut(field_mir, "FieldArtifactFrom", MIR_SCOPE_FUNCTION);
            MIRInstruction *definition = NULL, *producer_return = NULL;
            ASTNode *alternate_definition = NULL, *alternate_return = NULL;
            for (size_t b = 0; b < probe->block_count; b++)
                for (size_t i = 0; i < probe->blocks[b].instruction_count; i++) {
                    MIRInstruction *inst = &probe->blocks[b].instructions[i];
                    if (inst->kind != MIR_INST_DEF || inst->arg0 == NULL) continue;
                    if (strcmp(inst->arg0, "artifact") == 0) definition = inst;
                    if (strcmp(inst->arg0, "spare") == 0) alternate_definition = inst->expr0;
                }
            for (size_t b = 0; producer != NULL && b < producer->block_count; b++)
                for (size_t i = 0; i < producer->blocks[b].instruction_count; i++) {
                    MIRInstruction *inst = &producer->blocks[b].instructions[i];
                    if (inst->kind == MIR_INST_RETURN) producer_return = inst;
                    if (inst->kind == MIR_INST_DEF && inst->arg0 != NULL && strcmp(inst->arg0, "spare") == 0)
                        alternate_return = inst->expr0;
                }
            bool roles = definition != NULL && alternate_definition != NULL &&
                producer_return != NULL && alternate_return != NULL;
            TEST("MIR field recipe role substitutions have original same-caller alternatives");
            EXPECT(roles);
            for (unsigned role = 0; roles && role < 2; role++) {
                MIRInstruction *inst = role == 0 ? definition : producer_return;
                MIRRoutine *owner = role == 0 ? probe : producer;
                ASTNode *saved = inst->expr0;
                inst->expr0 = role == 0 ? alternate_definition : alternate_return;
                bool refused = !mir_validate_collection_effect_evidence(field_mir, owner, NULL) &&
                    !mir_validate(field_mir, NULL) &&
                    !mir_validate_emission_contract(owner, owner->has_cleanup_block, false, NULL);
                inst->expr0 = saved;
                TEST("MIR field recipe producer cannot become another original nominal call");
                EXPECT(refused && mir_validate(field_mir, NULL) &&
                    mir_validate_emission_contract(owner, owner->has_cleanup_block, false, NULL));
            }
            ASTNode unrelated_sink = *sink;
            unrelated_sink.stable_id = 0;
            TEST("MIR source hook binds both protected value and exact sink slot");
            EXPECT(!semantic_collection_effect_snapshot_source_use(field_mir->collection_effect_snapshot,
                    probe->source_syntax_id, &unrelated_sink, 0, member) &&
                !semantic_collection_effect_snapshot_source_use(field_mir->collection_effect_snapshot,
                    probe->source_syntax_id, sink, 1, member) &&
                !semantic_collection_effect_snapshot_source_use(field_mir->collection_effect_snapshot,
                    probe->source_syntax_id, sink, 0, ast_call_argument(sink, 1)) &&
                semantic_collection_effect_snapshot_source_use(field_mir->collection_effect_snapshot,
                    probe->source_syntax_id, sink, 0, member) &&
                semantic_collection_effect_snapshot_source_use(field_mir->collection_effect_snapshot,
                    probe->source_syntax_id, sink, 0, member));
            TEST("MIR pure field source classification is reusable");
            EXPECT(hir_collection_source_expression_current(field_mir->collection_effect_snapshot,
                    probe->hir_routine, root) &&
                hir_collection_source_expression_current(field_mir->collection_effect_snapshot,
                    probe->hir_routine, root));
            MIRInstruction saved_return = *returned;
            for (unsigned fault = 0; fault < 5; fault++) {
                ASTNode changed_root = *root, changed_sink = *sink, changed_member = *member;
                ASTNode *arguments[4];
                for (size_t a = 0; a < 4; a++) arguments[a] = ast_call_argument(sink, a);
                if (fault != 0) {
                    changed_root.data.binary.left = &changed_sink;
                    changed_sink.data.call.arguments = arguments;
                }
                if (fault == 2) {
                    arguments[0] = ast_call_argument(sink, 1);
                    arguments[1] = member;
                }
                if (fault == 3) changed_sink.data.call.arg_count = 0;
                if (fault == 4) arguments[0] = &changed_member;
                bool local_refused = fault == 0
                    ? !semantic_collection_effect_snapshot_source_root(field_mir->collection_effect_snapshot,
                        probe->source_syntax_id, &changed_root)
                    : fault == 4
                        ? !semantic_collection_effect_snapshot_source_value(field_mir->collection_effect_snapshot,
                            probe->source_syntax_id, &changed_member)
                        : !semantic_collection_effect_snapshot_source_use(field_mir->collection_effect_snapshot,
                            probe->source_syntax_id, fault == 1 ? &changed_sink : sink, 0,
                            fault == 3 ? NULL : arguments[0]);
                returned->expr0 = &changed_root;
                bool evidence_refused = !mir_validate_collection_effect_evidence(field_mir, probe, NULL);
                bool full_refused = !mir_validate(field_mir, NULL);
                bool emission_refused = !mir_validate_emission_contract(probe,
                    probe->has_cleanup_block, false, NULL);
                *returned = saved_return;
                TEST("MIR actual nested source operand cannot detach or change ordinal");
                if (!evidence_refused || !full_refused || !emission_refused)
                    printf("\n  nested source fault=%u evidence=%d full=%d emission=%d\n",
                        fault, evidence_refused, full_refused, emission_refused);
                EXPECT(local_refused && evidence_refused && full_refused && emission_refused &&
                    ast_binary_left(root) == sink && ast_call_argument(sink, 0) == member &&
                    mir_validate(field_mir, NULL) &&
                    mir_validate_emission_contract(probe, probe->has_cleanup_block, false, NULL));
            }
            MIRInstruction saved_foreign = *foreign_return;
            foreign_return->expr0 = root;
            bool foreign_refused = !mir_validate_collection_effect_evidence(field_mir, foreign, NULL) &&
                !mir_validate(field_mir, NULL) && !mir_validate_emission_contract(foreign,
                    foreign->has_cleanup_block, false, NULL);
            *foreign_return = saved_foreign;
            TEST("MIR protected nested source cannot migrate to another caller");
            EXPECT(foreign_refused && mir_validate(field_mir, NULL) &&
                mir_validate_emission_contract(foreign, foreign->has_cleanup_block, false, NULL));
            ASTNode cycle = *root;
            cycle.data.binary.left = &cycle;
            TEST("MIR pure source visitor refuses an active-path cycle");
            EXPECT(!hir_collection_source_expression_current(field_mir->collection_effect_snapshot,
                    foreign->hir_routine, &cycle) &&
                hir_collection_source_expression_current(field_mir->collection_effect_snapshot,
                    foreign->hir_routine, saved_foreign.expr0));
            /* This checks only lifetime evidence, not equivalence of return deletion. */
            size_t saved_count = return_block->instruction_count;
            return_block->instruction_count = (size_t)(returned - return_block->instructions);
            bool unused_allowed = mir_validate_collection_effect_evidence(field_mir, probe, NULL);
            return_block->instruction_count = saved_count;
            TEST("MIR pure source recipe need not have an executed consumer");
            EXPECT(unused_allowed && mir_validate(field_mir, NULL));
        }
        mir_destroy(field_mir);
        rir_destroy(field_rir);
        hir_destroy(field_hir);
    }
    {
        HIRProgram *hir = NULL;
        RIRProgram *rir = NULL;
        MIRProgram *mir = NULL;
        bool lowered = lower_mir_from_source(
            "func Seen(k:Int)->Bool{var m:HashMap<Int,Int> = MapNew();"
            "MapSet(m,1,2);if MapHas(m,k){return true;}return false;}"
            "func Publish()->HashMap<Int,Int>{var m:HashMap<Int,Int> = MapNew();"
            "MapSet(m,1,2);return m;}"
            "func Main()->Int{if Seen(1){return 1;}return 0;}", &hir, &rir, &mir);
        MIRRoutine *reader = lowered ? find_mir_routine_mut(mir, "Seen", MIR_SCOPE_FUNCTION) : NULL;
        MIRRoutine *publisher = lowered ? find_mir_routine_mut(mir, "Publish", MIR_SCOPE_FUNCTION) : NULL;
        MIRInstruction *edge = NULL;
        ASTNode *birth = NULL, *store = NULL;
        size_t returns = 0, transferred = 0;
        for (size_t b = 0; reader && b < reader->block_count; b++)
            for (size_t i = 0; i < reader->blocks[b].instruction_count; i++) {
                MIRInstruction *inst = &reader->blocks[b].instructions[i];
                if (inst->kind == MIR_INST_DEF && inst->expr0 && inst->expr0->type == AST_CALL)
                    birth = inst->expr0;
                if (inst->kind == MIR_INST_STMT && inst->expr0 && inst->expr0->type == AST_CALL)
                    store = inst->expr0;
                if (inst->collection_cleanup_kind == 3 && inst->collection_cleanup_target == SIZE_MAX) {
                    returns++;
                    edge = inst;
                }
            }
        for (size_t b = 0; publisher && b < publisher->block_count; b++)
            for (size_t i = 0; i < publisher->blocks[b].instruction_count; i++)
                transferred += publisher->blocks[b].instructions[i].collection_cleanup_kind != 0;
        bool control = reader && publisher && birth && store && returns == 2 && transferred == 0 &&
            edge && edge->resource_runtime_fact_present && mir_validate(mir, NULL);
        TEST("MIR retires private map storage on both exits and preserves a returned map");
        EXPECT(control);
        for (unsigned fault = 0; control && fault < 8; fault++) {
            MIRInstruction saved = *edge;
            if (fault == 0) edge->resource_runtime_fact_present = false;
            if (fault == 1) edge->resource_runtime_fact.runtime_call_abi_id++;
            if (fault == 2) edge->resource_runtime_fact.runtime_fn = "pgy_array_drop_Int";
            if (fault == 3) edge->resource_runtime_fact.abi_type_name = "HashMap<Int,String>";
            if (fault == 4) edge->resource_runtime_fact.call_shape = "container_ptr_to_void";
            if (fault == 5) edge->collection_cleanup_target = reader->entry_block;
            if (fault == 6) ast_call_set_semantic_callee_is_stdlib(birth, false);
            if (fault == 7) ast_call_set_semantic_callee_is_stdlib(store, false);
            bool rejected = !mir_validate_loop_collection_cleanup(reader, NULL) && !mir_validate(mir, NULL);
            *edge = saved;
            if (fault == 6) ast_call_set_semantic_callee_is_stdlib(birth, true);
            if (fault == 7) ast_call_set_semantic_callee_is_stdlib(store, true);
            TEST("MIR map cleanup refuses tampered birth, receiver, exit and ABI facts");
            EXPECT(rejected && mir_validate(mir, NULL));
        }
        mir_destroy(mir); rir_destroy(rir); hir_destroy(hir);
    }
    {
        HIRProgram *hir = NULL;
        RIRProgram *rir = NULL;
        MIRProgram *mir = NULL;
        bool lowered = lower_mir_from_source(
            "func Pass(x:HashMap<Int,Int>)->HashMap<Int,Int>{return x;}"
            "func Make(f:Bool)->HashMap<Int,Int>{var m:HashMap<Int,Int> = MapNew();"
            "MapSet(m,1,2);if f{return m;}return Pass(m);}"
            "func GetPassed(x:HashMap<Int,Int>)->Int{let alias:HashMap<Int,Int> = Pass(x);"
            "return MapGet(alias,1);}"
            "func Main()->Int{let fresh:HashMap<Int,Int> = Make(false);return MapGet(fresh,1);}",
            &hir, &rir, &mir);
        MIRRoutine *main_fn = lowered ? find_mir_routine_mut(mir, "Main", MIR_SCOPE_FUNCTION) : NULL;
        MIRRoutine *pass = lowered ? find_mir_routine_mut(mir, "Pass", MIR_SCOPE_FUNCTION) : NULL;
        size_t caller = 0, other = 0;
        for (size_t r = 0; lowered && r < mir->routine_count; r++) {
            MIRRoutine *fn = &mir->routines[r];
            for (size_t b = 0; b < fn->block_count; b++)
                for (size_t i = 0; i < fn->blocks[b].instruction_count; i++)
                    if (fn->blocks[b].instructions[i].collection_cleanup_kind == 3) {
                        if (fn == main_fn) caller++;
                        else other++;
                    }
        }
        bool valid = pass && caller == 1 && !other && mir_validate(mir, NULL) &&
            pass->function_param_flow_summary_count == 1;
        TEST("MIR transfers fresh map retirement to one caller and never retires a returned formal");
        EXPECT(valid);
        if (valid) {
            unsigned mask = pass->function_param_flow_summaries[0].mask;
            pass->function_param_flow_summaries[0].mask = 0;
            bool rejected = !mir_validate_loop_collection_cleanup(main_fn, NULL);
            pass->function_param_flow_summaries[0].mask = mask;
            TEST("Caller retirement rechecks the forwarding return proof");
            EXPECT(rejected && mir_validate(mir, NULL));
        }
        mir_destroy(mir); rir_destroy(rir); hir_destroy(hir);
    }
    {
        HIRProgram *hir = NULL;
        RIRProgram *rir = NULL;
        MIRProgram *mir = NULL;
        bool lowered = lower_mir_from_source(
            "func Make()->HashMap<Int,String>{var m:HashMap<Int,String> = MapNew();"
            "MapSet(m,1,\"old\");return m;}"
            "func Main()->Int{let m:HashMap<Int,String> = Make();"
            "let s:String = MapGet(m,1);return StringLength(s);}", &hir, &rir, &mir);
        MIRRoutine *fn = lowered ? find_mir_routine_mut(mir, "Main", MIR_SCOPE_FUNCTION) : NULL;
        MIRInstruction *edge = NULL;
        size_t count = 0;
        for (size_t b = 0; fn && b < fn->block_count; b++)
            for (size_t i = 0; i < fn->blocks[b].instruction_count; i++) {
                MIRInstruction *inst = &fn->blocks[b].instructions[i];
                if (inst->collection_cleanup_kind == 3) { edge = inst; count++; }
            }
        bool valid = count == 1 && edge->resource_runtime_fact_present && mir_validate(mir, NULL);
        TEST("String map loan ends before the single deep retirement of its returned owner");
        EXPECT(valid);
        if (valid) {
            MIRResourceRuntimeRow saved = edge->resource_runtime_fact;
            edge->resource_runtime_fact.runtime_fn = "pgy_map_drop_int";
            bool bad_drop = !mir_validate_loop_collection_cleanup(fn, NULL);
            edge->resource_runtime_fact = saved;
            edge->resource_runtime_fact.call_shape = "map_ptr_to_void";
            bool shallow = !mir_validate_loop_collection_cleanup(fn, NULL);
            edge->resource_runtime_fact = saved;
            TEST("String maps reject a scalar destructor or a shallow LLVM ABI");
            EXPECT(bad_drop && shallow && mir_validate(mir, NULL));
        }
        mir_destroy(mir); rir_destroy(rir); hir_destroy(hir);
    }
}
