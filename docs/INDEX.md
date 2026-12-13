# PergyraLang documentation index

[Run a program](../README.md#quick-start) · [한국어](README_ko.md) · [Guides by task](Main.md) · [Project status](truth/README.md)

Use this index to find a specific document. For the current compiler task,
start with the [handoff](current_work_handoff.md). The linked contracts define
the rules. [Test results](truth/state/gates.md) record what ran on a particular revision.

## Practical reading order

| If you are working on… | Read in this order |
|---|---|
| A first program | [Syntax](grammar/01_syntax.md) → [Examples](release/65_stable_example_surface_board.md) → [Intent-first design](language/01_intent_first_design.md) |
| A beta feature | [Supported subset](release/107_beta_stable_subset.md) → [Readiness checklist](release/100_beta_readiness_checklist.md) → [Required checks](release/111_beta_test_suite_freeze.md) |
| Compiler architecture | [Who owns each fact](compiler/125_source_of_truth_spine.md) → [Owner registry](semantics/sot_owner_spine_registry.md) → [Which checks to run](release/152_validation_isolation_policy.md) |
| Memory management | [Cleanup algorithm](compiler/207_compiler_owned_cleanup_algorithm.md) → [Proof assumptions](semantics/27_ownership_clean.md) → [Implementation limits](semantics/ownership_lifecycle_implementation_boundaries.md) |
| Concurrency | [Memory model](concurrency/113_memory_concurrency_model.md) → [Async design](concurrency/114_async_model_positioning.md) → [Usage](concurrency/05_async_concurrency.md) |
| Backends | [Backend and pointer scope](runtime/135_backend_wasm_pointer_closure.md) → [Source organization](compiler/115_inc_cleanup_status.md) → [LLVM issues](compiler/62_llvm_backend_debt_ledger.md) → [Coverage](compiler/44_llvm_backend_coverage.md) |
| Verification | [Proof obligations](semantics/102_formal_semantics_and_proof_obligations.md) → [Control flow and dataflow](compiler/103_cfg_body_dataflow_need.md) → [AIR](compiler/104_air_compiler_architecture.md) |
| Self-hosting | [Beta contract](release/107_beta_stable_subset.md) → [Self-hosting guide](self_hosted/README.md) → [Replacement criteria](self_hosted/10_hard_self_host_contract.md) |

**Browse by topic**

[Language](#language-surface) · [Modules](#modules-and-standard-library) · [Concurrency](#async-parallel-and-memory) · [Compiler algorithms](#core-compiler-algorithms) · [Semantics](#core-semantics) · [Backends](#runtime-abi-and-backend)

[Beta](#beta-closure-source-of-truth) · [Self-hosting](#self-hosting) · [Diagnostics](#diagnostics-observability-and-docs-quality) · [Implementation guides](#implementation-guides) · [Earlier reports](#historical-snapshots) · [Documentation policy](#current-documentation-policy)

## Beta closure source of truth

| Document | Purpose |
|---|---|
| [`current_work_handoff.md`](current_work_handoff.md) | Where to resume self-host work and how to check the current evidence |
| [`semantics/sot_owner_spine_registry.md`](semantics/sot_owner_spine_registry.md) | Which compiler component defines each fact and where migration is unfinished |
| [`100_beta_readiness_checklist.md`](release/100_beta_readiness_checklist.md) | Start here to find the checklist for a specific beta requirement |
| [`100a_beta_active_status.md`](release/100a_beta_active_status.md) | Beta checklist status and its recorded blockers |
| [`100b_beta_p0_semantics_systems_air.md`](release/100b_beta_p0_semantics_systems_air.md) | P0 formal semantics, systems baseline, CFG, AIR, and compiler quality gates |
| [`100c_beta_dag_mir_abi_runtime.md`](release/100c_beta_dag_mir_abi_runtime.md) | DAG, MIR, ABI/runtime, parallel, and pain-point closure gates |
| [`100d_beta_execution_log.md`](release/100d_beta_execution_log.md) | Immediate execution order and historical progress log |
| [`125_source_of_truth_spine.md`](compiler/125_source_of_truth_spine.md) | Where compiler decisions belong and how to avoid moving them back and forth |
| [`180_compiler_logical_spine_handles_gates.md`](compiler/180_compiler_logical_spine_handles_gates.md) | How to migrate callers to a single owner while preserving identities and tests |
| [`192_protocol_abi_api_registry.md`](compiler/192_protocol_abi_api_registry.md) | Protocol/ABI/API owner registry, consumer status, compatibility policy, and SoT closure blockers |
| [`193_mir_only_abi_first_backend_closure.md`](compiler/193_mir_only_abi_first_backend_closure.md) | AIR-bound MIR-only backend meaning, closure blockers, and the strict routine-signature rung |
| [`194_mn_scheduler_join_blueprint.md`](concurrency/194_mn_scheduler_join_blueprint.md) | How to connect the M:N fiber scheduler to `MovableScheduler` (WO-MN-1), with measurements and steps |
| [`197_region_arena_strategy.md`](runtime/197_region_arena_strategy.md) | Why the arena went unused and what a verified `region` plan needs to prove about escapes (WO-REG) |
| [`184_legacy_slot_interprocedural_hash_lookup.md`](compiler/184_legacy_slot_interprocedural_hash_lookup.md) | What slowed slot analysis across calls, how host indexing helped and which symbols still need work |
| [`185_sot_gate_catalog.md`](semantics/185_sot_gate_catalog.md) | Which checks cover each source of truth, what they cost and what counts as evidence |
| [`191_memory_safety_adversarial_corpus.md`](security/191_memory_safety_adversarial_corpus.md) | Memory, concurrency, FFI and sandbox cases, with separate semantic and sanitizer checks |
| [`152_validation_isolation_policy.md`](release/152_validation_isolation_policy.md) | How to select checks for a change and classify unrelated CI failures |
| [`133_beta_completed_closure_archive.md`](release/133_beta_completed_closure_archive.md) | Completed beta-closure evidence moved out of the active checklist |
| [`19_design_philosophy.md`](language/19_design_philosophy.md) | Systems-language identity and non-negotiable substrate baseline |
| [`107_beta_stable_subset.md`](release/107_beta_stable_subset.md) | Single freeze point for the beta-stable language subset |
| [`111_beta_test_suite_freeze.md`](release/111_beta_test_suite_freeze.md) | Mandatory pre-beta gate inventory |
| [`70_beta_closure_master_board.md`](release/70_beta_closure_master_board.md) | B0/B1/B2 closure board and prioritization |
| [`71_beta_execution_tickets.md`](release/71_beta_execution_tickets.md) | Execution-ticket breakdown for beta closure |
| [`120_vision_and_capability_audit.md`](release/120_vision_and_capability_audit.md) | Anti-hype current-vs-vision audit for external claims |

<a id="post-beta-self-hosting-track"></a>

## Self-hosting

| Document | Purpose |
|---|---|
| [`self_hosted/README.md`](self_hosted/README.md) | How to build and check the compiler written in Pergyra |
| [`self_hosted/00_agent_entry.md`](self_hosted/00_agent_entry.md) | Agent handoff rules for self-hosted work |
| [`self_hosted/01_staged_roadmap.md`](self_hosted/01_staged_roadmap.md) | Staged roadmap from soft self-host tools to compiler slices |
| [`self_hosted/02_required_language_surface.md`](self_hosted/02_required_language_surface.md) | Which language features the compiler itself uses |
| [`self_hosted/03_tool_candidates.md`](self_hosted/03_tool_candidates.md) | First self-hostable tool candidates and non-goals |
| [`self_hosted/04_beta_exit_handoff.md`](self_hosted/04_beta_exit_handoff.md) | Exact beta-exit artifacts required before self-host migration starts |
| [`self_hosted/05_compiler_core_gap_analysis.md`](self_hosted/05_compiler_core_gap_analysis.md) | Hard self-host gap analysis and substrate entry criteria |
| [`self_hosted/06_self_host_groundwork_readiness.md`](self_hosted/06_self_host_groundwork_readiness.md) | Self-host substrate readiness and first AIR graph consumer slice |
| [`self_hosted/10_hard_self_host_contract.md`](self_hosted/10_hard_self_host_contract.md) | Active hard self-host substitution contract and SoT pass condition |
| [`self_hosted/11_compiler_world_architecture.md`](self_hosted/11_compiler_world_architecture.md) | How `PgyCompilerWorld` connects stages while each stage retains its own facts |
| [`self_hosted/12_intent_zone_self_host_architecture.md`](self_hosted/12_intent_zone_self_host_architecture.md) | Where intents and zones handle code generation, paths and source input |
| [`self_hosted/13_compiler_substrate_architecture.md`](self_hosted/13_compiler_substrate_architecture.md) | Who manages imports, code generation, runtime storage, caching and parity checks in the self-hosted compiler |
| [`self_hosted/14_target_compiler_world.md`](self_hosted/14_target_compiler_world.md) | Proposed route from fact zones through one projection intent to emitters and artifact comparison |
| [`self_hosted/15_pre_self_host_expansion_ledger.md`](self_hosted/15_pre_self_host_expansion_ledger.md) | What can proceed, what is on hold and which fallback paths are forbidden (READY/ACTIVE/HOLD) |
| [`self_hosted/17_pergyra_native_dogfood_contract.md`](self_hosted/17_pergyra_native_dogfood_contract.md) | How to distinguish a declaration from a reached path or a replacement (SURFACE/REACHABLE/SUBSTITUTING) |
| [`150_selfhost_driver_lsp_wiring.md`](self_hosted/150_selfhost_driver_lsp_wiring.md) | Self-host driver and LSP replacement ladders with honest planned/landed rung gates |
| [`158_self_bootstrap_execution_blueprint.md`](self_hosted/158_self_bootstrap_execution_blueprint.md) | How to compare compiler generations (M1) and compile the whole compiler (M2), with costs by stage |
| [`160_m2_completeness_execution_plan.md`](self_hosted/160_m2_completeness_execution_plan.md) | What M2 still needs for the full compiler, from the typed AST to a fixed point |
| [`163_design_completeness_red_team_audit.md`](self_hosted/163_design_completeness_red_team_audit.md) | Design review of self-hosting, runtime storage, ABI and backend agreement |
| [`post_selfhost_validation_milestone.md`](self_hosted/post_selfhost_validation_milestone.md) | Falsifiable post-self-host product validation criteria and generated V1 bug-class projection |
| [`post_selfhost_validation_bug_classes.json`](self_hosted/post_selfhost_validation_bug_classes.json) | V1 case IDs, claim counts, diagnostics, runtime observations and fixture owners |

## Historical snapshots

| Document | Purpose |
|---|---|
| [`98_beta_closure_readiness_report.md`](release/98_beta_closure_readiness_report.md) | Readiness at the time of the report |

## Core compiler algorithms

| Document | Purpose |
|---|---|
| [`207_compiler_owned_cleanup_algorithm.md`](compiler/207_compiler_owned_cleanup_algorithm.md) | How cleanup works across branches, loops and calls, with diagrams and proof limits |
| [`208_layered_complexity_minimization.md`](compiler/208_layered_complexity_minimization.md) | How to decide which complexity belongs in code, the language, the ABI or the OS, and how to measure cost |
| [`209_ownership_lifecycle_algorithm_code.md`](compiler/209_ownership_lifecycle_algorithm_code.md) | Algorithms for releasing values, trees and graphs, handling partial failures and compensating actions |

## Core semantics

| Document | Purpose |
|---|---|
| [`102_formal_semantics_and_proof_obligations.md`](semantics/102_formal_semantics_and_proof_obligations.md) | Starting points and assumptions for the formal proofs |
| [`semantics/`](semantics/) | Split formal semantics and proof notes |
| [`semantics/proofs/PergyraMulCost.md`](semantics/proofs/PergyraMulCost.md) | Fixed-width multiplication proofs, C and LLVM measurements and the open lower-bound question |
| [`semantics/09_abstraction_loss_contracts.md`](semantics/09_abstraction_loss_contracts.md) | Abstraction loss contract rules for compiler and tooling boundaries |
| [`semantics/pass_contract_manifest.md`](semantics/pass_contract_manifest.md) | What each pass must carry through CFG, MIR, AIR, type resolution, ABI and slot checks |
| [`semantics/10_behavior_contract_closure_gaps.md`](semantics/10_behavior_contract_closure_gaps.md) | Remaining proof gaps before calling behavior contracts a closed calculus |
| [`semantics/18_machine_neutral_compute.md`](semantics/18_machine_neutral_compute.md) | Which AIR, MIR and ABI facts apply across targets, from C and LLVM to proposed accelerators |
| [`semantics/19_theoretical_foundations.md`](semantics/19_theoretical_foundations.md) | Which results come from prior research and what remains to prove for Pergyra’s own abstract machine |
| [`171_cs_theory_reference_map.md`](semantics/171_cs_theory_reference_map.md) | How each theoretical result maps to an invariant, an owner and a test |
| [`172_basis_selection_legitimization.md`](semantics/172_basis_selection_legitimization.md) | Five criteria for keeping or dropping a language construct, from expressibility to removal (M1–M5) |
| [`173_intent_axis_strengthening.md`](semantics/173_intent_axis_strengthening.md) | How `intent` connects separate verification facts and why INT-0 precedes INT-1 |
| [`175_state_space_exploration_blueprint.md`](semantics/175_state_space_exploration_blueprint.md) | How AIR bounds the search space and which replay and shrinking rules apply before library adoption |
| [`semantics/21_basis_convergence_triangulation.md`](semantics/21_basis_convergence_triangulation.md) | Where game, domain modeling, multi-agent, ontology and language terminology agree (M3) |
| [`semantics/22_axis_macro_expressibility.md`](semantics/22_axis_macro_expressibility.md) | Which constructs a library can express and which need language support (M1) |
| [`103_cfg_body_dataflow_need.md`](compiler/103_cfg_body_dataflow_need.md) | Why CFG/body dataflow is required for beta-grade ownership and cleanup |
| [`104_air_compiler_architecture.md`](compiler/104_air_compiler_architecture.md) | AIR architecture and abstraction drift model |
| [`105_runtime_panic_contract.md`](runtime/105_runtime_panic_contract.md) | Runtime panic and hard-fail contract |
| [`106_ownership_model_comparison.md`](semantics/106_ownership_model_comparison.md) | Ownership comparison and Option C lift |

## Async, parallel, and memory

| Document | Purpose |
|---|---|
| [`05_async_concurrency.md`](concurrency/05_async_concurrency.md) | User-facing async/concurrency guide |
| [`113_memory_concurrency_model.md`](concurrency/113_memory_concurrency_model.md) | Frozen beta memory/concurrency contract |
| [`114_async_model_positioning.md`](concurrency/114_async_model_positioning.md) | How async boundaries affect callers and how to separate those concerns |
| [`53_parallel_core_policy.md`](concurrency/53_parallel_core_policy.md) | Parallel core policy |
| [`54_parallel_execution_relayout_board.md`](concurrency/54_parallel_execution_relayout_board.md) | Parallel execution implementation board |
| [`74_slot_pinning_caching.md`](runtime/74_slot_pinning_caching.md) | Slot pinning / lease / view rules |
| [`168_fortran_parallel_evidence.md`](concurrency/168_fortran_parallel_evidence.md) | Fortran-inspired rules for independent iterations, aliasing, purity, layout and reductions |
| [`186_parallel_full_implementation_plan.md`](concurrency/186_parallel_full_implementation_plan.md) | Which parallel workloads run, how chunking is measured and which optimizations remain |

## Runtime, ABI, and backend

| Document | Purpose |
|---|---|
| [`36_ir_pipeline_architecture.md`](compiler/36_ir_pipeline_architecture.md) | Compiler IR pipeline overview |
| [`37_compiler_contracts.md`](compiler/37_compiler_contracts.md) | Compiler contracts |
| [`38_mir_only_backend_migration.md`](compiler/38_mir_only_backend_migration.md) | MIR-only backend migration |
| [`38_c_macro_deception_and_abi.md`](compiler/38_c_macro_deception_and_abi.md) | C macro and ABI lessons |
| [`39_test_driven_abi_and_explicit_lowering.md`](compiler/39_test_driven_abi_and_explicit_lowering.md) | Test-driven ABI and explicit lowering |
| [`40_lowering_rules.md`](compiler/40_lowering_rules.md) | Lowering rule catalog |
| [`44_llvm_backend_coverage.md`](compiler/44_llvm_backend_coverage.md) | LLVM backend coverage map |
| [`48_abi_performance_contract.md`](compiler/48_abi_performance_contract.md) | ABI performance contract |
| [`51_c_backend_reference_policy.md`](compiler/51_c_backend_reference_policy.md) | C backend reference policy |
| [`52_llvm_native_first_roadmap.md`](compiler/52_llvm_native_first_roadmap.md) | LLVM/native-first roadmap |
| [`62_llvm_backend_debt_ledger.md`](compiler/62_llvm_backend_debt_ledger.md) | LLVM backend remaining debt |
| [`92_inc_split_roadmap.md`](compiler/92_inc_split_roadmap.md) | Include-split closure and P0 physical owner-module promotion process |
| [`compiler_owner_clusters.tsv`](compiler/compiler_owner_clusters.tsv) | Machine-readable inventory of landed physical compiler owner clusters |
| [`115_inc_cleanup_status.md`](compiler/115_inc_cleanup_status.md) | Current `.inc` cleanup ledger |
| [`known_bug_if_call_assign_then_let_then_if.md`](compiler/known_bug_if_call_assign_then_let_then_if.md) | A case where lowering could lose an assignment inside `if` |
| [`128_pointer_risk_register.md`](security/128_pointer_risk_register.md) | Pointer/lifetime risk register for ABI, containers, scratch buffers, and raw escape |
| [`191_memory_safety_adversarial_corpus.md`](security/191_memory_safety_adversarial_corpus.md) | Executable memory-safety corpus and hard self-host/bootstrap substitution contract |
| [`132_unsafe_capability_scope.md`](security/132_unsafe_capability_scope.md) | Unsafe capability scope contract |
| [`135_backend_wasm_pointer_closure.md`](runtime/135_backend_wasm_pointer_closure.md) | What has been verified for WASM, pointers and lifetimes, and where coverage ends |
| [`136_abi_niche_and_explicit_layout.md`](compiler/136_abi_niche_and_explicit_layout.md) | Tagged Option layout, proposed niche optimizations and layout rules for raw and external calls |
| [`139_golden_adt_verification_methodology.md`](semantics/139_golden_adt_verification_methodology.md) | How to combine golden tests, ADTs, differential checks, model checking and proofs in a self-host review |
| [`141_closure_capture_design.md`](concurrency/141_closure_capture_design.md) | Who owns the captured environment and how each backend lowers a closure |
| [`142_evidence_driven_guard_amortization.md`](runtime/142_evidence_driven_guard_amortization.md) | When repeated slot checks can reuse verified evidence and how to measure the cost |
| [`143_evidence_parameter_attributes.md`](runtime/143_evidence_parameter_attributes.md) | How the ABI carries LLVM pointers and which optimizer attributes need separate MIR evidence |
| [`145_bit_layout_boundary_matrix.md`](runtime/145_bit_layout_boundary_matrix.md) | When to convert bit order and when reinterpretation needs a world boundary |
| [`162_target4_unified_mir_consumption_blueprint.md`](compiler/162_target4_unified_mir_consumption_blueprint.md) | How C and LLVM could consume the same MIR decisions by construction (target 4) |

## Language surface

| Document | Purpose |
|---|---|
| [`01_syntax.md`](grammar/01_syntax.md) | Syntax by construct |
| [`02_grammar.md`](grammar/02_grammar.md) | Formal grammar |
| [`03_naming.md`](grammar/03_naming.md) | Naming conventions |
| [`65_stable_example_surface_board.md`](release/65_stable_example_surface_board.md) | Examples, their compiler paths and the tests that cover them |
| [`00_vision.md`](language/00_vision.md) | Language vision |
| [`00_engine_core_spec.md`](language/00_engine_core_spec.md) | Engine/core spec |
| [`01_intent_first_design.md`](language/01_intent_first_design.md) | Intent-first design |
| [`04_generic_design.md`](language/04_generic_design.md) | Generic types and bounds |
| [`07_error_handling.md`](language/07_error_handling.md) | Error handling model |
| [`08_module_system.md`](language/08_module_system.md) | Module system design |
| [`147_surface_sugar_triad.md`](language/147_surface_sugar_triad.md) | Which uses of `?` and string interpolation work, and why tuple returns were deferred |
| [`151_generic_axis_composition.md`](language/151_generic_axis_composition.md) | Generic semantic-axis composition matrix and gated rung ladder |
| [`21_slot_relation_model.md`](language/21_slot_relation_model.md) | Slot relation model |
| [`22_ownership_model.md`](language/22_ownership_model.md) | Ownership model |
| [`22_class_object_model.md`](language/22_class_object_model.md) | Class/object model |
| [`24_visibility_model.md`](language/24_visibility_model.md) | Visibility model |
| [`25_declaration_vs_instantiation.md`](language/25_declaration_vs_instantiation.md) | Declaration vs instantiation |
| [`26_vessel_action_model.md`](language/26_vessel_action_model.md) | Vessel/action model |
| [`200_object_to_action_boundary_patterns.md`](language/200_object_to_action_boundary_patterns.md) | When to choose `struct`, `class`, `object`, `tobject`, `vessel`, `subject` or `action` |
| [`42_keyword_orthogonality.md`](language/42_keyword_orthogonality.md) | Keyword orthogonality |
| [`45_math_layer_design.md`](language/45_math_layer_design.md) | Math layer design |
| [`46_texmath_spec.md`](language/46_texmath_spec.md) | TeX math spec |

## Modules and standard library

| Document | Purpose |
|---|---|
| [`99_language_module_taxonomy.md`](stdlib/99_language_module_taxonomy.md) | Core/foundation/execution/compat/domain-kit taxonomy |
| [`language_module_manifest.json`](stdlib/language_module_manifest.json) | Machine-readable module taxonomy |
| [`language_module_cases.json`](stdlib/language_module_cases.json) | Module-layer case manifest |
| [`108_stdlib_beta_freeze.md`](stdlib/108_stdlib_beta_freeze.md) | Stdlib beta freeze list |
| [`148_stdlib_architecture.md`](stdlib/148_stdlib_architecture.md) | Which library layers are implemented and which ones are sketches |
| [`206_minimal_unit_decisions.md`](language/206_minimal_unit_decisions.md) | Rocq models for the smallest decisions about slots, authority, transfers, strings, clocks and arithmetic |
| [`201_insere_zeno_lineage_and_library_adoption.md`](stdlib/201_insere_zeno_lineage_and_library_adoption.md) | Where Insere and Zeno influenced three library and tooling paths, and what adoption still requires |
| [`109_package_module_resolver_contract.md`](stdlib/109_package_module_resolver_contract.md) | Palea package and module resolver contract for `pgy.toml`, `pgy.lock`, and local builds |
| [`195_world_universe_composition.md`](language/195_world_universe_composition.md) | Proposed WorldGraph and UniverseManifest composition and post-beta shared library loading |
| [`29_stdlib_design.md`](stdlib/29_stdlib_design.md) | Stdlib design |
| [`67_layered_stdlib_and_domain_kits.md`](stdlib/67_layered_stdlib_and_domain_kits.md) | Layered stdlib and domain kit policy |

## Diagnostics, observability, and docs quality

| Document | Purpose |
|---|---|
| [`72_diagnostic_codes.md`](tooling/72_diagnostic_codes.md) | Diagnostic code registry |
| [`73_diagnostic_vocabulary.md`](tooling/73_diagnostic_vocabulary.md) | Diagnostic vocabulary |
| [`110_string_unicode_policy.md`](language/110_string_unicode_policy.md) | String/unicode beta policy |
| [`112_observability_trace_schema.md`](tooling/112_observability_trace_schema.md) | Observability and trace schema |
| [`116_documentation_quality_audit.md`](tooling/116_documentation_quality_audit.md) | Documentation quality audit and next cleanup priorities |
| [`118_slot_model_rigor_audit.md`](runtime/118_slot_model_rigor_audit.md) | Slot/ownership rigor audit and forbidden marketing vocabulary |
| [`119_pergyra_lineage_positioning.md`](language/119_pergyra_lineage_positioning.md) | Lineage positioning without feature-parity claims |
| [`120_vision_and_capability_audit.md`](release/120_vision_and_capability_audit.md) | Which capabilities have evidence and which are still proposed |
| [`121_types_as_domain_medium.md`](language/121_types_as_domain_medium.md) | Type-system mandate and subject/authority/projection modeling guard |
| [`122_managing_intent_drift.md`](language/122_managing_intent_drift.md) | How to recognize drift using the 5×5 matrix |
| [`123_terminal_output_standard.md`](tooling/123_terminal_output_standard.md) | How Core, Stream CLI and Grid TUI handle terminal output |
| [`124_syntax_pattern_matrix.md`](language/124_syntax_pattern_matrix.md) | Compare common syntax with C#, Rust, TypeScript, Python, Go and Swift |
| [`127_compiler_speed_engineering.md`](tooling/127_compiler_speed_engineering.md) | Which compile-time techniques from DMD, LDC and GDC to measure and how to interpret results |
| [`129_tex_semantics_lessons.md`](language/129_tex_semantics_lessons.md) | Lessons from TeX on scanner boundaries, token identity, effects, recovery and test cases |
| [`130_c_backend_owner_migration_map.md`](compiler/130_c_backend_owner_migration_map.md) | C backend owner migration map and guardrails for avoiding mechanical helper/header churn |
| [`131_ai_coding_atomic_units.md`](tooling/131_ai_coding_atomic_units.md) | How to state an objective, split work into verifiable changes and choose checks by risk |
| [`134_language_surface_hygiene.md`](language/134_language_surface_hygiene.md) | When similar language terms have distinct meanings and how to resolve aliases |
| [`149_external_review_2026_07.md`](reviews/149_external_review_2026_07.md) | Which external review findings held up and where the project tracks them |
| [`165_external_review_2026_07c.md`](reviews/165_external_review_2026_07c.md) | Which findings from review 4 apply to intent, evidence and SEA, and what needs rechecking |
| [`166_production_bar_review_2026_07.md`](release/166_production_bar_review_2026_07.md) | How to assess production claims, keep partial results in scope and route P0 issues |
| [`reviews/2026-07-12_architecture_review_checked.md`](reviews/2026-07-12_architecture_review_checked.md) | July 11 review findings checked on July 12, grouped by what held up, changed or remained open |
| [`reviews/2026-07-18_architecture_review_checked.md`](reviews/2026-07-18_architecture_review_checked.md) | July 18 review of memory use, place facts, projections, external runtime support, TSan and sandboxing |
| [`reviews/2026-07-20_architecture_review_checked.md`](reviews/2026-07-20_architecture_review_checked.md) | July 20 review of peak memory, projections, bootstrap evidence and sandbox instances |
| [`196_content_instance_runtime_context.md`](runtime/196_content_instance_runtime_context.md) | Capability/budget `ContentInstance` context ABI, TLS binding, and remaining sandbox owners |
| [`reviews/2026-07-19_production_review_checked.md`](reviews/2026-07-19_production_review_checked.md) | Production review at `2575f9a7` covering runtime fixes, memory evidence and remaining blockers |
| [`170_keyword_lineage_cs_application_map.md`](language/170_keyword_lineage_cs_application_map.md) | Keyword, influenced-language, computer-science, and implementation-owner routing map |
| [`199_language_word_and_dogfood_grammar.md`](language/199_language_word_and_dogfood_grammar.md) | Which language constructs are declared and which actually run in the compiler |
| [`169_agent_boundary_sentinel_library.md`](tooling/169_agent_boundary_sentinel_library.md) | How to trace a misplaced decision to its owner and choose a check |

## Implementation guides

| Document | Purpose |
|---|---|
| [`20_compiler_pipeline_guide.md`](compiler/20_compiler_pipeline_guide.md) | Contributor guide for the compiler pipeline |
| [`semantics/ownership_lifecycle_implementation_boundaries.md`](semantics/ownership_lifecycle_implementation_boundaries.md) | What must hold before cleanup, recovery, batch retirement and failure reporting can be implemented |
| [`66_semantic_implementation_map.md`](compiler/66_semantic_implementation_map.md) | Semantic implementation map |
| [`94_arena_index_lifetime_plan.md`](runtime/94_arena_index_lifetime_plan.md) | Arena/index lifetime plan |
| [`95_ast_dispatch_partition.md`](compiler/95_ast_dispatch_partition.md) | AST dispatch partition |
| [`101_semantic_split_template.md`](compiler/101_semantic_split_template.md) | Semantic split template |

## Current documentation policy

- For a beta-stable claim, link to a regression or smoke test that exercises it.
  Examples must meet the semantic, runtime, C, LLVM, diagnostic and test contracts.
  Label future designs as out-of-beta or post-beta.
- Save text as UTF-8. If a damaged document cannot be repaired immediately,
  point readers to a newer authoritative document that supersedes it.
- Before publishing a claim, check the [slot terminology](runtime/118_slot_model_rigor_audit.md),
  [language comparisons](language/119_pergyra_lineage_positioning.md) and
  [evidence for each capability](release/120_vision_and_capability_audit.md).
- Follow [the type and domain modeling rules](language/121_types_as_domain_medium.md).
  Use `subject` for an actor with identity and `authority` for permission to act.
  Neither ranks the importance of information. Projection and visibility
  determine what a reader can see.
