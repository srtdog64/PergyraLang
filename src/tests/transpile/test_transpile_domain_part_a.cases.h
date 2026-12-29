static void
test_ability_role_emit(void)
{
    printf("\n[ability_role_emit]\n");

    TEST("ability emits vtable typedef");
    {
        const char *source =
            "ability Damageable { func TakeDamage(amount: Int) -> Void; }\n"
            "func Main() -> Void { return; }\n";
        ASTNode *program = NULL;
        HIRProgram *hir = NULL;
        RIRProgram *rir = NULL;
        MIRProgram *mir = NULL;
        bool ok = lower_pipeline_from_source(source, &program, &hir, &rir, &mir, NULL);
        TranspilerCtx *ctx = transpiler_ctx_create();

        EXPECT(ok);
        ctx->mir = mir;
        emit_program(ctx);

        EXPECT_STR_CONTAINS(ctx->out->data, "Damageable_vtable");
        EXPECT_STR_CONTAINS(ctx->out->data, "(*TakeDamage)");
        EXPECT_STR_CONTAINS(ctx->out->data, "void *self");

        transpiler_ctx_destroy(ctx);
        mir_destroy(mir);
        rir_destroy(rir);
        hir_destroy(hir);
        ast_destroy(program);
    }

    TEST("role emits static method and vtable instance");
    {
        const char *source =
            "ability Healable { func Heal() -> Void; }\n"
            "subject Player {}\n"
            "role PlayerHeal for Player {\n"
            "    impl ability Healable { func Heal() -> Void { return; } }\n"
            "}\n"
            "func Main() -> Void { return; }\n";
        ASTNode *program = NULL;
        HIRProgram *hir = NULL;
        RIRProgram *rir = NULL;
        MIRProgram *mir = NULL;
        bool ok = lower_pipeline_from_source(source, &program, &hir, &rir, &mir, NULL);
        TranspilerCtx *ctx = transpiler_ctx_create();

        EXPECT(ok);
        ctx->mir = mir;
        emit_program(ctx);

        EXPECT_STR_CONTAINS(ctx->out->data, "PlayerHeal_Heal");
        EXPECT_STR_CONTAINS(ctx->out->data, "Healable_vtable");
        EXPECT_STR_CONTAINS(ctx->out->data, "vtable_instance");
        EXPECT_STR_CONTAINS(ctx->out->data, ".Heal = PlayerHeal_Heal");

        transpiler_ctx_destroy(ctx);
        mir_destroy(mir);
        rir_destroy(rir);
        hir_destroy(hir);
        ast_destroy(program);
    }

    TEST("generic ability specialization emits canonical vtable tag");
    {
        const char *source =
            "ability BatchReady<T> { func BatchMark(batch: T) -> String; }\n"
            "subject Courier { var staged: Int; }\n"
            "role CourierRoute for Courier {\n"
            "    impl ability BatchReady<Int> {\n"
            "        func BatchMark(batch: Int) -> String { return \"batch-\" + ToString(batch); }\n"
            "    }\n"
            "}\n"
            "func Main() -> Void { return; }\n";
        ASTNode *program = NULL;
        HIRProgram *hir = NULL;
        RIRProgram *rir = NULL;
        MIRProgram *mir = NULL;
        bool ok = lower_pipeline_from_source(source, &program, &hir, &rir, &mir, NULL);
        TranspilerCtx *ctx = transpiler_ctx_create();

        EXPECT(ok);
        EXPECT(ctx != NULL);
        if (ok && ctx != NULL) {
            ctx->mir = mir;
            emit_program(ctx);
            EXPECT(ctx->backend_error == NULL);
            EXPECT_STR_CONTAINS(ctx->out->data, "BatchReady_Int_vtable");
            EXPECT_STR_CONTAINS(ctx->out->data, "CourierRoute_BatchReady_Int_vtable_instance");
            EXPECT_STR_NOT_CONTAINS(ctx->out->data, "BatchReady_Int__vtable");
        }

        transpiler_ctx_destroy(ctx);
        mir_destroy(mir);
        rir_destroy(rir);
        hir_destroy(hir);
        ast_destroy(program);
    }

    TEST("method emission topology rejects a routine without blocks");
    {
        MIRRoutine missing_blocks = {0};
        char *error = NULL;
        missing_blocks.kind = MIR_SCOPE_METHOD;
        missing_blocks.name = "MissingBody";
        missing_blocks.has_signature = true;
        EXPECT(!mir_validate_emission_topology(&missing_blocks, false, false, &error));
        free(error);
    }

    TEST("role include forwards inherited impls through derived wrappers");
    {
        const char *source =
            "ability Updatable { func Tick() -> Void; }\n"
            "subject Player {}\n"
            "role BaseRole for Player {\n"
            "    impl ability Updatable { func Tick() -> Void { return; } }\n"
            "}\n"
            "role DerivedRole for Player {\n"
            "    include BaseRole;\n"
            "}\n"
            "func Main() -> Void { return; }\n";
        ASTNode *program = NULL;
        HIRProgram *hir = NULL;
        RIRProgram *rir = NULL;
        MIRProgram *mir = NULL;
        bool ok = lower_pipeline_from_source(source, &program, &hir, &rir, &mir, NULL);
        TranspilerCtx *ctx = transpiler_ctx_create();

        EXPECT(ok);
        ctx->mir = mir;
        emit_program(ctx);

        EXPECT_STR_CONTAINS(ctx->out->data, "DerivedRole_Tick");
        EXPECT_STR_CONTAINS(ctx->out->data, "DerivedRole_Updatable_vtable_instance");

        transpiler_ctx_destroy(ctx);
        mir_destroy(mir);
        rir_destroy(rir);
        hir_destroy(hir);
        ast_destroy(program);
    }
}

/* -----------------------------------------------------------------
 * Party codegen
 * ----------------------------------------------------------------- */

static void
test_party_emit(void)
{
    printf("\n[party_emit]\n");

    TEST("party emits struct with role slot and shared field");
    {
        ASTNode ability_node; memset(&ability_node, 0, sizeof(ability_node));
        ability_node.type = AST_ABILITY_DECL;
        ability_node.data.ability_decl.name = "Damageable";

        ASTNode party_node; memset(&party_node, 0, sizeof(party_node));
        party_node.type = AST_PARTY_DECL;
        party_node.data.party_decl.name = "DungeonTeam";

        /* Role slot */
        ASTNode rs; memset(&rs, 0, sizeof(rs));
        rs.type = AST_ROLE_SLOT;
        rs.data.role_slot.slot_name = "tank";
        ASTNode ab_type; memset(&ab_type, 0, sizeof(ab_type));
        ab_type.type = AST_TYPE;
        ab_type.data.type.name = "Damageable";
        ASTNode *abilities[1] = { &ab_type };
        rs.data.role_slot.required_abilities = abilities;
        rs.data.role_slot.ability_count = 1;

        ASTNode *role_slots[1] = { &rs };
        party_node.data.party_decl.role_slots = role_slots;
        party_node.data.party_decl.role_count = 1;

        /* Shared field */
        ASTNode shared; memset(&shared, 0, sizeof(shared));
        shared.type = AST_PARTY_SHARED;
        shared.data.party_shared.name = "formation";
        shared.data.party_shared.type = make_type_node("String");

        ASTNode *shared_fields[1] = { &shared };
        party_node.data.party_decl.shared_fields = shared_fields;
        party_node.data.party_decl.shared_count = 1;

        party_node.data.party_decl.methods = NULL;
        party_node.data.party_decl.method_count = 0;

        ASTNode program; memset(&program, 0, sizeof(program));
        ASTNode *stmts[2] = { &ability_node, &party_node };
        program.type = AST_PROGRAM;
        program.data.program.statements = stmts;
        program.data.program.count = 2;

        MIRProgram *mir = mir_program_from_ast(&program);
        MIRDeclHeaderInventory header_inventory;
        const MIRDeclHeader *party_header = NULL;
        g_last_mir = mir;
        mir_decl_header_inventory_from_program(mir, &header_inventory);
        for (size_t i = 0; i < header_inventory.count; i++) {
            const MIRDeclHeader *header =
                mir_decl_header_inventory_get(&header_inventory, i);
            if (header != NULL
                && mir_decl_header_ast_type_or(header, AST_PROGRAM)
                    == AST_PARTY_DECL) {
                party_header = header;
                break;
            }
        }
        TranspilerCtx *ctx = transpiler_ctx_create();
        emit_party_decl_from_mir_header(party_header, ctx);

        EXPECT_STR_CONTAINS(ctx->out->data, "typedef struct DungeonTeam");
        EXPECT_STR_CONTAINS(ctx->out->data, "void *tank");
        EXPECT_STR_CONTAINS(ctx->out->data, "Damageable_vtable");
        EXPECT_STR_CONTAINS(ctx->out->data, "formation");
        EXPECT_STR_CONTAINS(ctx->out->data, "} DungeonTeam;");

        transpiler_ctx_destroy(ctx);
        mir_destroy(mir);
    }

    TEST("party instance emits C compound literal");
    {
        ASTNode value; memset(&value, 0, sizeof(value));
        value.type = AST_IDENTIFIER;
        value.data.identifier.name = "tankRole";

        ASTNode instance; memset(&instance, 0, sizeof(instance));
        instance.type = AST_PARTY_INSTANCE;
        instance.data.party_instance.party_type = "DungeonTeam";
        instance.data.party_instance.assignments = calloc(1, sizeof(*instance.data.party_instance.assignments));
        instance.data.party_instance.assignment_count = 1;
        instance.data.party_instance.assignments[0].slot_name = "tank";
        instance.data.party_instance.assignments[0].value = &value;

        TranspilerCtx *ctx = transpiler_ctx_create();
        char *result = emit_expression(&instance, ctx);

        EXPECT_STR_CONTAINS(result, "(DungeonTeam){");
        EXPECT_STR_CONTAINS(result, ".tank = tankRole");

        free(result);
        free(instance.data.party_instance.assignments);
        transpiler_ctx_destroy(ctx);
    }
}

/* -----------------------------------------------------------------
 * Roster / World codegen
 * ----------------------------------------------------------------- */
