    const char *source =
        "func Consume(text:String)->Int{return StringLength(text);}"
        "func Outside()->Void{let slot:Slot<Int> = ClaimSlot<Int>();Release(slot);}"
        "subject Hosted { let id:Int; action Fetch(self)->Void { return; } }"
        "func Main()->Void{let risk:Array<String> = [Concat(\"he\",\"ap\")];"
        "let slot:Slot<Int> = ClaimSlot<Int>();Write(slot,1);"
        "defer{Log(Consume(ReadFile(\"tests/cases/backend_compare/string_io/io.txt\")));Release(slot);};"
        "let value=Read(slot);Log(value);Log(risk[0]);}";
    Lexer *lexer = lexer_create(source);
    Parser *parser = parser_create(lexer);
    ASTNode *program = parser_parse_program(parser);
    SemanticResult *sem = NULL;
    DIRProgram *dir = NULL;
    HIRProgram *hir = NULL;
    RIRProgram *rir = NULL;
    AIRProgram *air = NULL;
    ASTNode *defer_stmt = NULL, *read_call = NULL;
    RIROp *io = NULL;
    RIRScope *outside_scope = NULL, *main_scope = NULL;
    size_t io_index = SIZE_MAX;
    char *error = NULL;
    bool ok = false;

    if (program == NULL || parser_has_error(parser)) goto cleanup;
    sem = semantic_analyze(program);
    if (sem == NULL || !sem->success) goto cleanup;
    ASTNode *host_decl = ast_program_statement(sem->annotated_ast, 2);
    ASTNode *main_decl = ast_program_statement(sem->annotated_ast, 3);
    defer_stmt = ast_block_statement(ast_func_body(main_decl), 3);
    ASTNode *other_stmt = ast_block_statement(ast_func_body(main_decl), 0);
    ASTNode *log = ast_block_statement(ast_defer_body(defer_stmt), 0);
    ASTNode *consume = ast_call_argument(log, 0);
    read_call = ast_call_argument(consume, 0);
    if (defer_stmt == NULL || defer_stmt->type != AST_DEFER_STMT ||
        read_call == NULL || read_call->type != AST_CALL ||
        ast_node_stable_id(defer_stmt) == 0 || other_stmt == NULL ||
        ast_node_stable_id(other_stmt) == 0 ||
        ast_node_stable_id(other_stmt) == ast_node_stable_id(defer_stmt)) goto cleanup;
    dir = dir_lower(sem->annotated_ast, &error);
    hir = hir_lower(sem->annotated_ast, &error);
    rir = rir_lower(sem->annotated_ast, &error);
    if (dir == NULL || hir == NULL || rir == NULL ||
        !rir_enrich_with_hir_flow(rir, hir, &error)) goto cleanup;
    size_t io_count = 0;
    bool early_resource_transition = false;
    bool outside_release = false;
    for (size_t s = 0; s < rir->scope_count; s++) {
        RIRScope *scope = &rir->scopes[s];
        if (scope->kind == RIR_SCOPE_FUNCTION && scope->name != NULL &&
            strcmp(scope->name, "Outside") == 0) {
            outside_scope = scope;
            for (size_t i = 0; i < scope->op_count; i++)
                if (scope->ops[i].kind == RIR_OP_RELEASE &&
                    scope->ops[i].subject != NULL &&
                    strcmp(scope->ops[i].subject, "slot") == 0)
                    outside_release = true;
        }
        if (scope->kind != RIR_SCOPE_FUNCTION || scope->name == NULL ||
            strcmp(scope->name, "Main") != 0) continue;
        main_scope = scope;
        for (size_t i = 0; i < scope->op_count; i++) {
            RIROp *op = &scope->ops[i];
            if ((op->kind == RIR_OP_RELEASE || op->kind == RIR_OP_MOVE) &&
                op->subject != NULL && strcmp(op->subject, "slot") == 0)
                early_resource_transition = true;
            if (op->kind == RIR_OP_IO && op->subject != NULL &&
                strcmp(op->subject, "ReadFile") == 0 && op->ast == read_call) {
                io = op;
                io_index = i;
                io_count++;
            }
        }
    }
    if (io_count != 1 || io == NULL || io_index == SIZE_MAX ||
        main_scope == NULL || outside_scope == NULL ||
        !outside_release || early_resource_transition ||
        !io->has_source_statement_syntax_id ||
        io->source_statement_syntax_id != ast_node_stable_id(defer_stmt)) goto cleanup;

    /* The original HIR/DIR inventories, not an IO-shaped RIR row alone, own the call. */
    AIRProgram *without_rir = air_synthesize(hir, dir, NULL, NULL, &error);
    bool bare_io_present = false;
    for (size_t i = 0; without_rir != NULL && i < without_rir->boundary_count; i++)
        if (without_rir->boundaries[i].kind == AIR_BOUNDARY_IO &&
            without_rir->boundaries[i].ast == read_call) bare_io_present = true;
    if (!bare_io_present) {
        printf("readfile original-owner withdrawal control has no AIR IO boundary\n");
        air_destroy(without_rir);
        goto cleanup;
    }
    bool missing_owner_denied = !air_collect_rir_evidence(
        without_rir, rir, NULL, NULL, &error);
    air_destroy(without_rir);
    free(error); error = NULL;
    without_rir = air_synthesize(hir, dir, NULL, NULL, &error);
    bool missing_owner_restored = without_rir != NULL &&
        air_collect_rir_evidence(without_rir, rir, hir, dir, &error) &&
        air_verify(without_rir, NULL, &error) && air_drift_count(without_rir) == 0;
    air_destroy(without_rir);
    free(error); error = NULL;
    if (!missing_owner_denied || !missing_owner_restored)
        printf("readfile original HIR/DIR inventory withdrawal: refused=%d restore=%d\n",
               (int)missing_owner_denied, (int)missing_owner_restored);

    /* The parsed Main declaration remains in RIR and HIR routines; only its
       source-function projection is removed. */
    size_t main_function_index = SIZE_MAX;
    for (size_t i = 0; i < hir->function_count; i++)
        if (hir->functions[i] == main_decl) main_function_index = i;
    if (main_function_index == SIZE_MAX || hir->function_count < 2) goto cleanup;
    ASTNode **without_main = (ASTNode **)calloc(hir->function_count,
        sizeof(*without_main));
    if (without_main == NULL) goto cleanup;
    for (size_t i = 0, j = 0; i < hir->function_count; i++)
        if (i != main_function_index) without_main[j++] = hir->functions[i];
    ASTNode **saved_functions = hir->functions;
    size_t saved_function_count = hir->function_count;
    size_t saved_function_capacity = hir->function_capacity;
    hir->functions = without_main;
    hir->function_count = saved_function_count - 1;
    hir->function_capacity = saved_function_count - 1;
    air = air_synthesize(hir, dir, rir, NULL, &error);
    bool hir_projection_synthesized = air != NULL;
    bool hir_projection_collected = air != NULL &&
        air_collect_dag_evidence(air, sem, &error);
    bool hir_projection_verified = hir_projection_collected &&
        air_verify(air, NULL, &error) && air_drift_count(air) == 0;
    bool hir_projection_denied = !hir_projection_verified;
    air_destroy(air); air = NULL;
    free(error); error = NULL;
    hir->functions = saved_functions;
    hir->function_count = saved_function_count;
    hir->function_capacity = saved_function_capacity;
    free(without_main);
    air = air_synthesize(hir, dir, rir, NULL, &error);
    bool hir_projection_restored = air != NULL &&
        air_collect_dag_evidence(air, sem, &error) && air_verify(air, NULL, &error) &&
        air_drift_count(air) == 0;
    air_destroy(air); air = NULL;
    free(error); error = NULL;
    if (!hir_projection_denied || !hir_projection_restored)
        printf("readfile HIR Main function-list erasure: synth=%d collect=%d verify=%d restore=%d\n",
               (int)hir_projection_synthesized, (int)hir_projection_collected,
               (int)hir_projection_verified, (int)hir_projection_restored);

    /* Remove both original HIR declaration and function projection, leaving
       the RIR IO scope and parsed source untouched. */
    size_t main_decl_index = SIZE_MAX;
    for (size_t i = 0; i < hir->decl_count; i++)
        if (hir->decls[i].ast == main_decl) main_decl_index = i;
    HIRRoutine *main_hir_routine = NULL, *host_hir_routine = NULL;
    for (size_t i = 0; i < hir->routine_count; i++) {
        HIRRoutine *routine = &hir->routines[i];
        if (routine->ast == main_decl) main_hir_routine = routine;
        if (host_decl != NULL && routine->is_hosted && routine->owner_name != NULL &&
            strcmp(routine->owner_name, "Hosted") == 0 &&
            routine->owner_ast_type == host_decl->type)
            host_hir_routine = routine;
    }
    if (main_decl_index == SIZE_MAX || hir->decl_count < 1 || host_decl == NULL ||
        main_hir_routine == NULL || host_hir_routine == NULL ||
        host_hir_routine->decl_id >= hir->decl_count ||
        hir->decls[host_hir_routine->decl_id].ast != host_decl ||
        host_hir_routine->decl_id >= main_decl_index) goto cleanup;
    HIRDecl *without_main_decl = (HIRDecl *)calloc(hir->decl_count,
        sizeof(*without_main_decl));
    ASTNode **without_main_function = (ASTNode **)calloc(hir->function_count,
        sizeof(*without_main_function));
    if (without_main_decl == NULL || without_main_function == NULL) {
        free(without_main_decl);
        free(without_main_function);
        goto cleanup;
    }
    for (size_t i = 0, j = 0; i < hir->decl_count; i++)
        if (i != main_decl_index) without_main_decl[j++] = hir->decls[i];
    for (size_t i = 0, j = 0; i < hir->function_count; i++)
        if (i != main_function_index) without_main_function[j++] = hir->functions[i];
    HIRDecl *saved_decls = hir->decls;
    size_t saved_decl_count = hir->decl_count;
    size_t saved_decl_capacity = hir->decl_capacity;
    hir->decls = without_main_decl;
    hir->decl_count = saved_decl_count - 1;
    hir->decl_capacity = saved_decl_count - 1;
    hir->functions = without_main_function;
    hir->function_count = saved_function_count - 1;
    hir->function_capacity = saved_function_count - 1;
    air = air_synthesize(hir, dir, rir, NULL, &error);
    bool dual_hir_synthesized = air != NULL;
    bool dual_hir_collected = air != NULL && air_collect_dag_evidence(air, sem, &error);
    bool dual_hir_verified = dual_hir_collected && air_verify(air, NULL, &error) &&
        air_drift_count(air) == 0;
    bool dual_hir_denied = !dual_hir_verified;
    air_destroy(air); air = NULL;
    free(error); error = NULL;

    /* The real Hosted declaration stays in the remaining HIR inventory.
       Recasting Main's surviving routine and RIR scope as that host must not
       hide its original function IO when Main's own projections are gone. */
    bool saved_main_hosted = main_hir_routine->is_hosted;
    size_t saved_main_decl_id = main_hir_routine->decl_id;
    ASTNode *saved_main_declaration_ast = main_hir_routine->declaration_ast;
    const char *saved_main_owner_name = main_hir_routine->owner_name;
    ASTNodeType saved_main_owner_type = main_hir_routine->owner_ast_type;
    RIRScope saved_host_scope = *main_scope;
    main_hir_routine->is_hosted = true;
    main_hir_routine->decl_id = host_hir_routine->decl_id;
    main_hir_routine->declaration_ast = host_decl;
    main_hir_routine->owner_name = host_hir_routine->owner_name;
    main_hir_routine->owner_ast_type = host_hir_routine->owner_ast_type;
    main_scope->kind = RIR_SCOPE_METHOD;
    main_scope->owner_name = host_hir_routine->owner_name;
    air = air_synthesize(hir, dir, rir, NULL, &error);
    bool coherent_host_synthesized = air != NULL;
    bool coherent_host_collected = air != NULL && air_collect_dag_evidence(air, sem, &error);
    bool coherent_host_verified = coherent_host_collected && air_verify(air, NULL, &error) &&
        air_drift_count(air) == 0;
    bool coherent_host_denied = !coherent_host_verified;
    air_destroy(air); air = NULL;
    free(error); error = NULL;
    *main_scope = saved_host_scope;
    main_hir_routine->is_hosted = saved_main_hosted;
    main_hir_routine->decl_id = saved_main_decl_id;
    main_hir_routine->declaration_ast = saved_main_declaration_ast;
    main_hir_routine->owner_name = saved_main_owner_name;
    main_hir_routine->owner_ast_type = saved_main_owner_type;

    hir->decls = saved_decls;
    hir->decl_count = saved_decl_count;
    hir->decl_capacity = saved_decl_capacity;
    hir->functions = saved_functions;
    hir->function_count = saved_function_count;
    hir->function_capacity = saved_function_capacity;
    air = air_synthesize(hir, dir, rir, NULL, &error);
    bool dual_hir_restored = air != NULL && air_collect_dag_evidence(air, sem, &error) &&
        air_verify(air, NULL, &error) && air_drift_count(air) == 0;
    air_destroy(air); air = NULL;
    free(error); error = NULL;
    air = air_synthesize(hir, dir, rir, NULL, &error);
    bool coherent_host_restored = air != NULL && air_collect_dag_evidence(air, sem, &error) &&
        air_verify(air, NULL, &error) && air_drift_count(air) == 0;
    air_destroy(air); air = NULL;
    free(error); error = NULL;

    /* Keep the original AST, Main routine/witness and RIR scope identity.
       Each missing projection is measured once with every other bit state. */
    RIRScope saved_main_inventory_scope = *main_scope;
    RIROp *without_main_io = (RIROp *)calloc(saved_main_inventory_scope.op_count,
                                             sizeof(*without_main_io));
    bool main_masks_denied = without_main_io != NULL;
    bool main_masks_restored = without_main_io != NULL;
    bool triple_owner_denied = false, triple_owner_restored = false;
    if (without_main_io != NULL) {
        for (size_t i = 0, j = 0; i < saved_main_inventory_scope.op_count; i++)
            if (i != io_index) without_main_io[j++] = saved_main_inventory_scope.ops[i];
        for (unsigned mask = 1; mask < 8; mask++) {
            hir->decls = (mask & 1u) != 0 ? without_main_decl : saved_decls;
            hir->decl_count = saved_decl_count - ((mask & 1u) != 0 ? 1u : 0u);
            hir->decl_capacity = (mask & 1u) != 0 ?
                saved_decl_count - 1 : saved_decl_capacity;
            hir->functions = (mask & 2u) != 0 ? without_main_function : saved_functions;
            hir->function_count = saved_function_count - ((mask & 2u) != 0 ? 1u : 0u);
            hir->function_capacity = (mask & 2u) != 0 ?
                saved_function_count - 1 : saved_function_capacity;
            if ((mask & 4u) != 0) {
                main_scope->ops = without_main_io;
                main_scope->op_count = saved_main_inventory_scope.op_count - 1;
                main_scope->op_capacity = main_scope->op_count;
            }
            air = air_synthesize(hir, dir, rir, NULL, &error);
            bool synthesized = air != NULL;
            bool collected = air != NULL && air_collect_dag_evidence(air, sem, &error);
            bool verified = collected && air_verify(air, NULL, &error) &&
                air_drift_count(air) == 0;
            bool denied = !verified;
            air_destroy(air); air = NULL;
            free(error); error = NULL;
            hir->decls = saved_decls;
            hir->decl_count = saved_decl_count;
            hir->decl_capacity = saved_decl_capacity;
            hir->functions = saved_functions;
            hir->function_count = saved_function_count;
            hir->function_capacity = saved_function_capacity;
            *main_scope = saved_main_inventory_scope;
            air = air_synthesize(hir, dir, rir, NULL, &error);
            bool restored = air != NULL && air_collect_dag_evidence(air, sem, &error) &&
                air_verify(air, NULL, &error) && air_drift_count(air) == 0;
            air_destroy(air); air = NULL;
            free(error); error = NULL;
            printf("readfile HIR decl/function and RIR IO missing mask %u: synth=%d collect=%d verify=%d denied=%d restore=%d\n",
                   mask, (int)synthesized, (int)collected, (int)verified,
                   (int)denied, (int)restored);
            main_masks_denied = main_masks_denied && denied;
            main_masks_restored = main_masks_restored && restored;
            if (mask == 7u) {
                triple_owner_denied = denied;
                triple_owner_restored = restored;
            }
        }
    }
    free(without_main_io);
    free(without_main_decl);
    free(without_main_function);
    printf("readfile HIR decl+function withdrawal: synth=%d collect=%d verify=%d denied=%d restore=%d\n",
           (int)dual_hir_synthesized, (int)dual_hir_collected,
           (int)dual_hir_verified, (int)dual_hir_denied, (int)dual_hir_restored);
    printf("readfile HIR decl+function and RIR IO withdrawal: denied=%d restore=%d\n",
           (int)triple_owner_denied, (int)triple_owner_restored);
    printf("readfile coherent Hosted Main impersonation: synth=%d collect=%d verify=%d denied=%d restore=%d\n",
           (int)coherent_host_synthesized, (int)coherent_host_collected,
           (int)coherent_host_verified, (int)coherent_host_denied,
           (int)coherent_host_restored);


    bool scope_faults_denied = true;
    bool scope_faults_restored = true;
    RIRScope original_main_scope = *main_scope;
    for (unsigned fault = 0; fault < 3; fault++) {
        if (fault == 0) main_scope->kind = RIR_SCOPE_METHOD;
        if (fault == 1) main_scope->owner_name = "Hosted";
        if (fault == 2) main_scope->name = "Other";
        air = air_synthesize(hir, dir, rir, NULL, &error);
        bool synthesized = air != NULL;
        bool collected = air != NULL && air_collect_dag_evidence(air, sem, &error);
        bool verified = collected && air_verify(air, NULL, &error) &&
            air_drift_count(air) == 0;
        bool denied = !verified;
        air_destroy(air); air = NULL;
        free(error); error = NULL;
        *main_scope = original_main_scope;
        air = air_synthesize(hir, dir, rir, NULL, &error);
        bool restored = air != NULL && air_collect_dag_evidence(air, sem, &error) &&
            air_verify(air, NULL, &error) && air_drift_count(air) == 0;
        air_destroy(air); air = NULL;
        free(error); error = NULL;
        printf("readfile Main scope identity fault %u: synth=%d collect=%d verify=%d denied=%d restore=%d\n",
               fault, (int)synthesized, (int)collected, (int)verified,
               (int)denied, (int)restored);
        scope_faults_denied = scope_faults_denied && denied;
        scope_faults_restored = scope_faults_restored && restored;
    }

    /* A top-level action-shaped AST must have freshly issued HIR and RIR
       facts; mutating only the old scope would leave is_action_like stale. */
    bool saved_action = main_decl->data.func_decl.is_action;
    main_decl->data.func_decl.is_action = true;
    DIRProgram *action_dir = dir_lower(sem->annotated_ast, &error);
    HIRProgram *action_hir = hir_lower(sem->annotated_ast, &error);
    RIRProgram *action_rir = rir_lower(sem->annotated_ast, &error);
    bool action_hir_fact = false, action_rir_fact = false;
    for (size_t i = 0; action_hir != NULL && i < action_hir->routine_count; i++)
        if (action_hir->routines[i].ast == main_decl &&
            action_hir->routines[i].is_action_like &&
            !action_hir->routines[i].is_hosted)
            action_hir_fact = true;
    for (size_t i = 0; action_rir != NULL && i < action_rir->scope_count; i++)
        if (action_rir->scopes[i].ast == main_decl &&
            action_rir->scopes[i].kind == RIR_SCOPE_METHOD &&
            action_rir->scopes[i].owner_name == NULL)
            action_rir_fact = true;
    bool action_enriched = action_rir != NULL && action_hir != NULL &&
        rir_enrich_with_hir_flow(action_rir, action_hir, &error);
    air = action_dir != NULL && action_enriched ?
        air_synthesize(action_hir, action_dir, action_rir, NULL, &error) : NULL;
    bool top_action_positive = action_hir_fact && action_rir_fact &&
        air != NULL && air_collect_dag_evidence(air, sem, &error) &&
        air_verify(air, NULL, &error) && air_drift_count(air) == 0;
    air_destroy(air); air = NULL;
    rir_destroy(action_rir);
    hir_destroy(action_hir);
    dir_destroy(action_dir);
    free(error); error = NULL;
    main_decl->data.func_decl.is_action = saved_action;
    air = air_synthesize(hir, dir, rir, NULL, &error);
    bool top_action_restored = air != NULL && air_collect_dag_evidence(air, sem, &error) &&
        air_verify(air, NULL, &error) && air_drift_count(air) == 0;
    air_destroy(air); air = NULL;
    free(error); error = NULL;
    printf("readfile top-level action-shaped owner: accepted=%d restore=%d\n",
           (int)top_action_positive, (int)top_action_restored);

    const struct {
        const char *label;
        const char *owner;
        ASTNodeType owner_type;
        const char *source;
    } hosted_cases[] = {
        { "subject", "Hosted", AST_CLASS_DECL,
          "func Consume(text:String)->Int{return StringLength(text);}"
          "subject Hosted { let id:Int; action Fetch(self)->Void {"
          "Log(Consume(ReadFile(\"tests/cases/backend_compare/string_io/io.txt\"))); } }"
          "func Main()->Void{} " },
        { "enum", "Route", AST_ENUM_DECL,
          "func Consume(text:String)->Int{return StringLength(text);}"
          "enum Route { One, func Value(self)->Int {"
          "return Consume(ReadFile(\"tests/cases/backend_compare/string_io/io.txt\")); } }"
          "func Main()->Void{let route:Route=One;Log(Route_Value(route));}" },
        { "enum-payload", "Packet", AST_ENUM_DECL,
          "func Consume(text:String)->Int{return StringLength(text);}"
          "enum Packet { Payload(Int), Empty, func Value(self)->Int {"
          "return Consume(ReadFile(\"tests/cases/backend_compare/string_io/io.txt\")); } }"
          "func Main()->Void{let packet:Packet=Payload(23);Log(Packet_Value(packet));}" },
    };
    bool hosted_method_positive = true;
    bool hosted_layout_denied = true;
    bool hosted_layout_not_regenerated = true;
    bool hosted_layout_restored = true;
    bool hosted_identity_denied = true;
    bool hosted_identity_restored = true;
