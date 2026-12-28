static void
test_rir_lowering(void)
{
    printf("\n[rir]\n");

    TEST("RIR captures slot claim/read/write/release in function scope");
    {
        HIRProgram *hir = NULL;
        const char *src =
            "func Flow() -> Void {\n"
            "    let s: Slot<Int> = ClaimSlot<Int>();\n"
            "    Write(s, 1);\n"
            "    let v = Read(s);\n"
            "    Release(s);\n"
            "}\n";
        RIRProgram *rir = NULL;
        bool ok = lower_rir_from_source(src, &hir, &rir);
        const RIRScope *flow = find_scope(rir, "Flow", RIR_SCOPE_FUNCTION);
        EXPECT(ok
               && rir_validate(rir, NULL)
               && flow != NULL
               && scope_has_resource_fact(flow, "s", RIR_RESOURCE_LOCAL_SLOT)
               && scope_has_fact_slot_anchor(flow, RIR_FACT_RESOURCE, "s", "s")
               && scope_has_op(flow, RIR_OP_CLAIM)
               && scope_has_op(flow, RIR_OP_WRITE)
               && scope_has_op(flow, RIR_OP_READ)
               && scope_has_op(flow, RIR_OP_RELEASE));
        rir_destroy(rir);
        hir_destroy(hir);
    }

    TEST("RIR materializes source channel send recv and select ops");
    {
        HIRProgram *hir = NULL;
        RIRProgram *rir = NULL;
        const char *src =
            "func ChannelOps() -> Int {\n"
            "    let ch: Channel<Int> = Channel(1);\n"
            "    ch <- 1;\n"
            "    let first: Int = <- ch;\n"
            "    select {\n"
            "        case next = <-ch:\n"
            "            return next;\n"
            "        default:\n"
            "            return first;\n"
            "    }\n"
            "    return first;\n"
            "}\n";
        bool ok = lower_rir_from_source(src, &hir, &rir);
        const RIRScope *flow = find_scope(rir, "ChannelOps", RIR_SCOPE_FUNCTION);
        EXPECT(ok
               && rir_validate(rir, NULL)
               && flow != NULL
               && scope_has_op_subject(flow, RIR_OP_CHANNEL_SEND, "ch")
               && scope_has_op_subject(flow, RIR_OP_CHANNEL_RECV, "ch")
               && scope_has_op_subject(flow, RIR_OP_CHANNEL_SELECT, "select"));
        rir_destroy(rir);
        hir_destroy(hir);
    }

    TEST("RIR materializes stable IO calls as boundary ops");
    {
        HIRProgram *hir = NULL;
        RIRProgram *rir = NULL;
        const char *src =
            "func Load() -> Void {\n"
            "    ReadFile(\"settings.txt\");\n"
            "    Sleep(1);\n"
            "}\n";
        bool ok = lower_rir_from_source(src, &hir, &rir);
        const RIRScope *flow = find_scope(rir, "Load", RIR_SCOPE_FUNCTION);
        EXPECT(ok
               && rir_validate(rir, NULL)
               && flow != NULL
               && scope_has_op_subject(flow, RIR_OP_IO, "ReadFile")
               && scope_has_op_subject(flow, RIR_OP_IO, "Sleep"));
        rir_destroy(rir);
        hir_destroy(hir);
    }

    TEST("RIR materializes parallel async and spawn boundary ops");
    {
        HIRProgram *hir = NULL;
        RIRProgram *rir = NULL;
        const char *src =
            "func Worker() -> Int { return 1; }\n"
            "async func ParallelOps() -> Void {\n"
            "    let f: Future<Int> = spawn Worker();\n"
            "    let first: Int = await f;\n"
            "    let second: Int = await spawn Worker();\n"
            "    async { Log(1); }\n"
            "    parallel {\n"
            "        Log(2);\n"
            "        Log(3);\n"
            "    }\n"
            "}\n";
        bool ok = lower_rir_from_source(src, &hir, &rir);
        const RIRScope *flow = find_scope(rir, "ParallelOps", RIR_SCOPE_FUNCTION);
        const RIRStateSummary *future = scope_find_state_summary(flow, "f");
        EXPECT(ok
               && rir_validate(rir, NULL)
               && flow != NULL
               && scope_has_op_subject(flow, RIR_OP_SPAWN, "spawn")
               && scope_has_op_subject(flow, RIR_OP_AWAIT_LOCAL, "f")
               && scope_has_op_subject(flow, RIR_OP_AWAIT_LOCAL, "spawn")
               && scope_has_resource_fact(flow,
                                          "f",
                                          RIR_RESOURCE_LOCAL_FUTURE_HANDLE)
               && future != NULL
               && future->initial_state == RIR_STATE_REMOTE_PENDING
               && future->final_state == RIR_STATE_RELEASED
               && scope_has_op_subject(flow, RIR_OP_ASYNC, "async")
               && scope_has_op_subject(flow, RIR_OP_PARALLEL, "parallel"));
        rir_destroy(rir);
        hir_destroy(hir);
    }

    TEST("RIR await consumes remote Future handles");
    {
        HIRProgram *hir = NULL;
        RIRProgram *rir = NULL;
        const char *src =
            "async func JoinRemote(own pending: RemoteFuture<Int>) -> Void {\n"
            "    let result = await pending;\n"
            "}\n";
        bool ok = lower_rir_from_source(src, &hir, &rir);
        const RIRScope *flow = find_scope(rir, "JoinRemote", RIR_SCOPE_FUNCTION);
        const RIRStateSummary *pending =
            scope_find_state_summary(flow, "pending");
        EXPECT(ok
               && rir_validate(rir, NULL)
               && flow != NULL
               && scope_has_op_subject(flow, RIR_OP_AWAIT_REMOTE, "pending")
               && scope_has_resource_fact(flow,
                                          "pending",
                                          RIR_RESOURCE_REMOTE_FUTURE_HANDLE)
               && pending != NULL
               && pending->initial_state == RIR_STATE_REMOTE_PENDING
               && pending->final_state == RIR_STATE_RELEASED);
        rir_destroy(rir);
        hir_destroy(hir);
    }

    TEST("RIR captures projection, authority, lifecycle, and intent compensation");
    {
        HIRProgram *hir = NULL;
        const char *src =
            "subject Buyer { let hp: Int; action Pay(self) -> Void { return; } }\n"
            "ability Payable { func Pay() -> Void; }\n"
            "role BuyerPay for Buyer {\n"
            "    impl ability Payable { func Pay() -> Void { return; } }\n"
            "}\n"
            "object BuyerView { let hp: Int; }\n"
            "tobject BuyerDto { let hp: Int; }\n"
            "relation CartLink for source: Buyer, target: Buyer { }\n"
            "effect PaymentEffect for bearer: Buyer { }\n"
            "zone PaymentZone {\n"
            "    subject slot buyer: Buyer\n"
            "    object slot view: BuyerView\n"
            "    tobject slot packet: BuyerDto\n"
            "    relation slot cart: CartLink\n"
            "    effect slot paymentFx: PaymentEffect\n"
            "    authority buyer requires Payable\n"
            "    refresh view from buyer by buyer\n"
            "    publish packet from buyer by buyer\n"
            "    apply paymentFx to buyer by buyer\n"
            "    link cart between buyer, buyer by buyer\n"
            "    detach paymentFx from buyer by buyer\n"
            "    unlink cart between buyer, buyer by buyer\n"
            "}\n"
            "intent Purchase(payment: PaymentZone, buyer: Buyer) {\n"
            "    rollback: full;\n"
            "    step pay {\n"
            "        where: PaymentZone;\n"
            "        using: payment;\n"
            "        who: buyer;\n"
            "        requires: Payable;\n"
            "        authorized by: buyer;\n"
            "        on: buyer.Pay();\n"
            "        compensate: buyer.Pay();\n"
            "    }\n"
            "}\n";
        RIRProgram *rir = NULL;
        bool ok = lower_rir_from_source(src, &hir, &rir);
        const RIRScope *zone = find_scope(rir, "PaymentZone", RIR_SCOPE_ZONE);
        const RIRScope *intent = find_scope(rir, "Purchase", RIR_SCOPE_INTENT);
        const RIRStateSummary *payment_fx = scope_find_state_summary(zone, "paymentFx");
        const RIRStateSummary *cart = scope_find_state_summary(zone, "cart");
        bool zone_ok = zone != NULL
                       && scope_has_fact_slot_anchor(zone, RIR_FACT_AUTHORITY, "buyer", "buyer")
                       && scope_has_fact_slot_anchor(zone, RIR_FACT_CAPABILITY, "buyer", "buyer")
                       && scope_has_fact_slot_anchor(zone, RIR_FACT_PROJECTION, "view", "view")
                       && scope_has_fact_slot_anchor(zone, RIR_FACT_PROJECTION, "packet", "packet")
                       && scope_has_op(zone, RIR_OP_PROJECT_REFRESH)
                       && scope_has_op(zone, RIR_OP_PROJECT_PUBLISH)
                       && scope_has_op(zone, RIR_OP_ATTACH_EFFECT)
                       && scope_has_op(zone, RIR_OP_LINK_RELATION)
                       && scope_has_op(zone, RIR_OP_DETACH_EFFECT)
                       && scope_has_op(zone, RIR_OP_UNLINK_RELATION)
                       && payment_fx != NULL
                       && payment_fx->resource_kind == RIR_RESOURCE_EFFECT_INSTANCE
                       && payment_fx->initial_state == RIR_STATE_DETACHED
                       && payment_fx->final_state == RIR_STATE_DETACHED
                       && cart != NULL
                       && cart->resource_kind == RIR_RESOURCE_RELATION_INSTANCE
                       && cart->initial_state == RIR_STATE_DETACHED
                       && cart->final_state == RIR_STATE_DETACHED;
        bool intent_ok = intent != NULL
                         && scope_has_fact_slot_anchor(intent, RIR_FACT_RESOURCE, "payment", "payment")
                         && scope_has_op_slot_anchor(intent, RIR_OP_READ, "payment")
                         && scope_has_op_slot_anchor(intent, RIR_OP_AUTHORIZE, "buyer")
                         && scope_has_op(intent, RIR_OP_AUTHORIZE)
                         && scope_has_op(intent, RIR_OP_COMPENSATE_INTENT_STEP)
                         && scope_has_op(intent, RIR_OP_ABORT_INTENT)
                         && scope_has_op(intent, RIR_OP_COMMIT_INTENT);
        EXPECT(ok
               && rir_validate(rir, NULL)
               && zone_ok
               && intent_ok
               && scope_has_conservative_semantics(zone,
                                                   RIR_FLOW_PROJECTION
                                                       | RIR_FLOW_INVALIDATION
                                                       | RIR_FLOW_PROJECTION_INVALIDATION)
               && scope_has_conservative_semantics(intent,
                                                   RIR_FLOW_AUTHORITY
                                                       | RIR_FLOW_INVALIDATION
                                                       | RIR_FLOW_AUTHORITY_LOSS));
        rir_destroy(rir);
        hir_destroy(hir);
    }

    TEST("RIR normalizes final resource state for valid linear flow");
    {
        HIRProgram *hir = NULL;
        const char *src =
            "func FlowEnd() -> Void {\n"
            "    let s: Slot<Int> = ClaimSlot<Int>();\n"
            "    Read(s);\n"
            "    Release(s);\n"
            "}\n";
        RIRProgram *rir = NULL;
        bool ok = lower_rir_from_source(src, &hir, &rir);
        const RIRScope *flow = find_scope(rir, "FlowEnd", RIR_SCOPE_FUNCTION);
        const RIRStateSummary *summary = scope_find_state_summary(flow, "s");
        EXPECT(ok
               && rir_validate(rir, NULL)
               && flow != NULL
               && !flow->has_state_errors
               && summary != NULL
               && summary->initial_state == RIR_STATE_OWNED
               && summary->final_state == RIR_STATE_RELEASED
               && !summary->has_transition_error);
        rir_destroy(rir);
        hir_destroy(hir);
    }

    TEST("RIR enriches branch join with conservative flow merge facts");
    {
        HIRProgram *hir = NULL;
        RIRProgram *rir = NULL;
        const char *src =
            "func MergeSlot(flag: Bool) -> Void {\n"
            "    let s: Slot<Int> = ClaimSlot<Int>();\n"
            "    if flag {\n"
            "        let rv: ReadView<Int> = ViewRead(s);\n"
            "    } else {\n"
            "        let wv: WriteView<Int> = ViewWrite(s);\n"
            "    }\n"
            "}\n";
        bool ok = lower_rir_from_source(src, &hir, &rir);
        const RIRScope *flow = find_scope(rir, "MergeSlot", RIR_SCOPE_FUNCTION);
        bool found_join_merge = false;
        if (flow != NULL) {
            for (size_t i = 0; i < flow->flow_block_count; i++) {
                const RIRFlowBlock *block = &flow->flow_blocks[i];
                if (!block->is_join)
                    continue;
                for (size_t j = 0; j < block->fact_count; j++) {
                    const RIRFlowFact *fact = &block->facts[j];
                    if (fact->name != NULL
                        && strcmp(fact->name, "s") == 0
                        && fact->merged_from_join
                        && !fact->has_merge_conflict
                        && fact->entry_state == RIR_STATE_BORROWED_WRITE) {
                        found_join_merge = true;
                    }
                }
            }
        }
        EXPECT(ok
               && rir_validate(rir, NULL)
               && flow != NULL
               && flow->flow_block_count > 0
               && flow->has_flow_sensitive_merge
               && found_join_merge
               && rir_validate_hir_flow_coverage(rir, hir, NULL));
        rir_destroy(rir);
        hir_destroy(hir);
    }

    TEST("RIR strict ResourceFlow coverage joins live semantic publication");
    {
        const char *sources[] = {
            "func Inspect(ref first: Slot<Int>, ref second: Slot<Int>) -> Int { return 1; }"
            "func Other(ref first: Slot<Int>) -> Int { return 2; }"
            "func Main() -> Void { return; }",
            "func Main() -> Void { return; }"
        };
        for (size_t variant = 0; variant < 2; variant++) {
            Lexer *lexer = lexer_create(sources[variant]);
            Parser *parser = parser_create(lexer);
            ASTNode *ast = parser_parse_program(parser);
            SemanticResult *sem = ast != NULL && !parser_has_error(parser)
                ? semantic_analyze(ast) : NULL;
            HIRProgram *hir = sem != NULL && sem->success
                ? hir_lower_with_semantic_facts(sem, NULL, NULL) : NULL;
            RIRProgram *rir = hir != NULL
                ? rir_lower_with_hir_facts(sem->annotated_ast, hir, NULL) : NULL;
            bool ready = rir != NULL && rir_enrich_with_hir_flow(rir, hir, NULL)
                && rir_validate_semantic_hir_flow_coverage(rir, hir, sem, NULL)
                && rir_validate_hir_flow_coverage(rir, hir, NULL)
                && rir_validate(rir, NULL);
            EXPECT(ready);
            if (ready) {
                EXPECT(!rir_validate_semantic_hir_flow_coverage(rir, hir, NULL, NULL));
                SemanticResult wrong = *sem;
                ASTNode detached = *sem->annotated_ast;
                wrong.annotated_ast = &detached;
                EXPECT(!rir_validate_semantic_hir_flow_coverage(rir, hir, &wrong, NULL));
                EXPECT(sem->resource_flow_fact_count == (variant == 0 ? 3 : 0));
                if (variant == 0) {
                    HIRRoutine *routine = &hir->routines[0];
                    HIRRoutine *other = &hir->routines[1];
                    RIRScope *scope = (RIRScope *)rir_scope_for_hir_routine(rir, routine);
                    const RIRScope *foreign = rir_scope_for_hir_routine(rir, other);
                    bool rows = scope != NULL && foreign != NULL
                        && routine->resource_flow_symbol_count == 2
                        && scope->resource_flow_symbol_count == 2
                        && other->resource_flow_symbol_count == 1
                        && foreign->resource_flow_symbol_count == 1;
                    EXPECT(rows);
                    if (rows) {
                        bool verified = scope->resource_identity_verified;
                        EXPECT(verified);
                        scope->resource_identity_verified = !verified;
                        EXPECT(!rir_validate_semantic_hir_flow_coverage(rir, hir, sem, NULL));
                        scope->resource_identity_verified = verified;
                        HIRResourceFlowSymbol *hs = routine->resource_flow_symbols;
                        RIRResourceFlowSymbol *rs = scope->resource_flow_symbols;
                        HIRResourceFlowSymbol h0 = hs[0], h1 = hs[1];
                        RIRResourceFlowSymbol r0 = rs[0], r1 = rs[1];
                        EXPECT(strcmp(h0.name, other->resource_flow_symbols[0].name) == 0);
                        EXPECT(h0.declaration_syntax_id != other->resource_flow_symbols[0].declaration_syntax_id);
                        for (int field = 0; field < 8; field++) {
                            switch (field) {
                                case 0: rs[0].stable_index = ++hs[0].stable_index; break;
                                case 1: rs[0].declaration_syntax_id = ++hs[0].declaration_syntax_id; break;
                                case 2: rs[0].line = ++hs[0].line; break;
                                case 3: rs[0].column = ++hs[0].column; break;
                                case 4: rs[0].symbol_kind = ++hs[0].symbol_kind; break;
                                case 5: hs[0].is_parameter = !hs[0].is_parameter;
                                    rs[0].is_parameter = hs[0].is_parameter; break;
                                case 6: rs[0].parameter_index = ++hs[0].parameter_index; break;
                                case 7: hs[0].name = "foreign"; rs[0].name = (char *)"foreign"; break;
                            }
                            EXPECT(!rir_validate_semantic_hir_flow_coverage(rir, hir, sem, NULL));
                            hs[0] = h0; rs[0] = r0;
                        }
                        rs[0].declaration_syntax_id++;
                        EXPECT(!rir_validate_semantic_hir_flow_coverage(rir, hir, sem, NULL));
                        rs[0] = r0;
                        hs[0] = h1; hs[1] = h0; rs[0] = r1; rs[1] = r0;
                        EXPECT(!rir_validate_semantic_hir_flow_coverage(rir, hir, sem, NULL));
                        hs[0] = h0; hs[1] = h1; rs[0] = r0; rs[1] = r1;
                        hs[0] = other->resource_flow_symbols[0];
                        rs[0] = foreign->resource_flow_symbols[0];
                        EXPECT(!rir_validate_semantic_hir_flow_coverage(rir, hir, sem, NULL));
                        hs[0] = h0; rs[0] = r0;
                        scope->resource_flow_symbol_count = 0;
                        EXPECT(!rir_validate_semantic_hir_flow_coverage(rir, hir, sem, NULL));
                        scope->resource_flow_symbol_count = 3;
                        EXPECT(!rir_validate_semantic_hir_flow_coverage(rir, hir, sem, NULL));
                        scope->resource_flow_symbol_count = 2;
                        scope->resource_flow_symbols = NULL;
                        EXPECT(!rir_validate_semantic_hir_flow_coverage(rir, hir, sem, NULL));
                        scope->resource_flow_symbols = rs;
                        routine->resource_flow_symbol_count = 0;
                        scope->resource_flow_symbol_count = 0;
                        EXPECT(!rir_validate_semantic_hir_flow_coverage(rir, hir, sem, NULL));
                        routine->resource_flow_symbol_count = 2;
                        scope->resource_flow_symbol_count = 2;
                        routine->resource_flow_symbols = NULL;
                        EXPECT(!rir_validate_semantic_hir_flow_coverage(rir, hir, sem, NULL));
                        routine->resource_flow_symbols = hs;
                        wrong = *sem;
                        wrong.resource_flow_facts = NULL;
                        EXPECT(!rir_validate_semantic_hir_flow_coverage(rir, hir, &wrong, NULL));
                        wrong = *sem;
                        wrong.resource_flow_fact_count--;
                        EXPECT(!rir_validate_semantic_hir_flow_coverage(rir, hir, &wrong, NULL));
                        PgyResourceFlowFact saved = sem->resource_flow_facts[0];
                        sem->resource_flow_facts[0].function_syntax_id = 0;
                        EXPECT(!rir_validate_semantic_hir_flow_coverage(rir, hir, sem, NULL));
                        sem->resource_flow_facts[0] = saved;
                        sem->resource_flow_facts[0].stable_index++;
                        EXPECT(!rir_validate_semantic_hir_flow_coverage(rir, hir, sem, NULL));
                        sem->resource_flow_facts[0] = saved;
                        EXPECT(rir_validate_semantic_hir_flow_coverage(rir, hir, sem, NULL));
                        EXPECT(rir->scope_count == 3);
                        if (rir->scope_count == 3) {
                            RIRScope extra[4] = {rir->scopes[0], rir->scopes[1], rir->scopes[2], {0}};
                            RIRScope *saved_scopes = rir->scopes;
                            size_t saved_capacity = rir->scope_capacity;
                            /* Synthetic unrelated scope metadata only; no executable route. */
                            extra[3].kind = RIR_SCOPE_ZONE;
                            extra[3].resource_flow_symbols = &r0;
                            extra[3].resource_flow_symbol_count = 1;
                            extra[3].resource_flow_symbol_capacity = 1;
                            rir->scopes = extra;
                            rir->scope_count = 4;
                            rir->scope_capacity = 4;
                            EXPECT(!rir_validate_semantic_hir_flow_coverage(rir, hir, sem, NULL));
                            extra[3].resource_flow_symbol_count = 0;
                            EXPECT(!rir_validate_semantic_hir_flow_coverage(rir, hir, sem, NULL));
                            extra[3].resource_flow_symbols = NULL;
                            extra[3].resource_flow_symbol_capacity = 0;
                            extra[3].resource_identity_verified = true;
                            EXPECT(!rir_validate_semantic_hir_flow_coverage(rir, hir, sem, NULL));
                            extra[3].resource_identity_verified = false;
                            EXPECT(rir_validate_semantic_hir_flow_coverage(rir, hir, sem, NULL));
                            rir->scopes = saved_scopes;
                            rir->scope_count = 3;
                            rir->scope_capacity = saved_capacity;
                            EXPECT(rir_validate_semantic_hir_flow_coverage(rir, hir, sem, NULL));
                        }
                    }
                } else {
                    EXPECT(rir->scope_count == 1);
                    if (rir->scope_count == 1) {
                        RIRScope *scope = &rir->scopes[0];
                        bool verified = scope->resource_identity_verified;
                        scope->resource_identity_verified = !verified;
                        EXPECT(!rir_validate_semantic_hir_flow_coverage(rir, hir, sem, NULL));
                        scope->resource_identity_verified = verified;
                        EXPECT(rir_validate_semantic_hir_flow_coverage(rir, hir, sem, NULL));
                    }
                }
            }
            rir_destroy(rir);
            hir_destroy(hir);
            semantic_result_destroy(sem);
            ast_destroy(ast);
            parser_destroy(parser);
            lexer_destroy(lexer);
        }
    }

    TEST("RIR coverage retains unreachable blocks from a constant branch");
    {
        HIRProgram *hir = NULL;
        RIRProgram *rir = NULL;
        const char *src =
            "func Main() -> Void { if true { Log(1); } else { Log(2); } }\n";
        bool ok = lower_rir_from_source(src, &hir, &rir);
        bool ready = ok && rir->scope_count == 1
            && rir_validate_hir_flow_coverage(rir, hir, NULL);
        EXPECT(ready);
        bool found = false;
        if (ready) {
            RIRScope *flow = &rir->scopes[0];
            for (size_t i = 0; i < flow->flow_block_count; i++) {
                if (flow->flow_blocks[i].is_reachable) continue;
                found = true;
                flow->flow_blocks[i].is_reachable = true;
                EXPECT(!rir_validate_hir_flow_coverage(rir, hir, NULL));
                flow->flow_blocks[i].is_reachable = false;
                EXPECT(rir_validate_hir_flow_coverage(rir, hir, NULL));
                break;
            }
        }
        EXPECT(found);
        rir_destroy(rir);
        hir_destroy(hir);
    }

    TEST("RIR tracks invalidation semantics across projection and transfer flow");
    {
        HIRProgram *hir = NULL;
        RIRProgram *rir = NULL;
        const char *src =
            "subject Buyer { let hp: Int; action Pay(self) -> Void { return; } }\n"
            "object BuyerView { let hp: Int; }\n"
            "zone PaymentZone {\n"
            "    subject slot buyer: Buyer\n"
            "    object slot view: BuyerView\n"
            "    refresh view from buyer by buyer\n"
            "}\n"
            "world CommerceWorld { zone pay: PaymentZone }\n"
            "intent Shift(pay: PaymentZone, buyer: Buyer) {\n"
            "    step step1 {\n"
            "        where: PaymentZone;\n"
            "        using: pay;\n"
            "        who: buyer;\n"
            "        on: buyer.Pay();\n"
            "    }\n"
            "}\n";
        bool ok = lower_rir_from_source(src, &hir, &rir);
        const RIRScope *zone = find_scope(rir, "PaymentZone", RIR_SCOPE_ZONE);
        const RIRScope *intent = find_scope(rir, "Shift", RIR_SCOPE_INTENT);
        EXPECT(ok
               && rir_validate(rir, NULL)
               && zone != NULL
               && intent != NULL
               && scope_has_conservative_semantics(zone, RIR_FLOW_PROJECTION)
               && scope_has_conservative_semantics(intent, RIR_FLOW_INVALIDATION));
        rir_destroy(rir);
        hir_destroy(hir);
    }

    TEST("RIR keeps embedded world-zone handles visible while zone projection remains conservative");
    {
        HIRProgram *hir = NULL;
        RIRProgram *rir = NULL;
        const char *src =
            "subject Buyer { let hp: Int; }\n"
            "object BuyerView { let hp: Int; }\n"
            "zone CheckoutZone {\n"
            "    subject slot buyer: Buyer\n"
            "    object slot view: BuyerView\n"
            "    refresh view from buyer by buyer\n"
            "}\n"
            "world CommerceWorld {\n"
            "    zone checkout: CheckoutZone\n"
            "    activate checkout\n"
            "}\n";
        bool ok = lower_rir_from_source(src, &hir, &rir);
        const RIRScope *zone = find_scope(rir, "CheckoutZone", RIR_SCOPE_ZONE);
        const RIRScope *world = find_scope(rir, "CommerceWorld", RIR_SCOPE_WORLD);
        EXPECT(ok
               && rir_validate(rir, NULL)
               && zone != NULL
               && world != NULL
               && scope_has_fact_slot_anchor(zone, RIR_FACT_PROJECTION, "view", "view")
               && scope_has_conservative_semantics(zone, RIR_FLOW_PROJECTION)
               && scope_has_resource_fact(world, "checkout", RIR_RESOURCE_ZONE_HANDLE));
        rir_destroy(rir);
        hir_destroy(hir);
    }
