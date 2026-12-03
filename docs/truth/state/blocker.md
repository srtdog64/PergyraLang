# Current blocker

Owner: Claude lane (GPT root lane's work since 2026-11-19).
Checked 2026-12-03 KST on the [fixed-input run](../evidence/2026-12-03_drv2_loop_constructor_handoff.md).
Published revision and CI are in [main](main.md).

## Ownership automation

- The fixed DRV-2 replay passed **2573** on C and LLVM. Both stopped at
  **2694**, collection ownership transition in
  `SemanticAstFutureLifecycleAdmissionFromFacts`. The loop re-enters
  the two Array<String> births after their constructor handoff, which
  the collection CFG has not consumed. [Measurements](measurements.md)
- The [independent routine census](../evidence/2026-12-03_drv2_independent_routine_census.md)
  found 69 candidate refusals across the fixed input. The constructor
  handoff group covers two routines and four source bindings. Use a
  cumulative replay to confirm production blockers before counting closure.
- The guarded nested field replacement runs on C and LLVM. The full
  replay still must reach the whole-program retirement proof at 1648.
  [Focused checks](../evidence/2026-12-03_scalar_array_pop_guarded_retirement.md)
- The independent push control at 6014 reaches the same `statement`
  refusal on C and LLVM. The phi-predecessor frame owns the query's
  Array-of-record. It needs each inserted Array<Int> field's transfer
  and release recipe.
- The [active plan](../../agent_work_directives/selfhost_owned_value_lifetime_execution_2026-11-18.md)
  owns the execution chain. `semantic.hashmap_collection_ownership` stays
  ACTIVE. The old 1438 stop and refusal census remain
  [historical evidence](../../audits/selfhost_full_mir_independent_refusal_census_2026-11-18.md).

## Generality and closure order

- Keep the general C and LLVM MIR emitters as the consumers. The
  [2,746-program sweep](measurements.md) still includes route refusals and
  default C output differences. `selfhost.semantic_artifact_admission`
  also remains ACTIVE.
- `diagnostic.catalog`, `abi.layout_rows` and `semantic.nominal_field_kind`
  remain BRIDGE. Registered semantic JSON receipts, Array ABI rows and
  typed member rebinds cover specific subsets. Finish the dependencies
  reached by the active executable rung first.
- Absorb the remaining program-extension route into the general emitter
  before retiring its registry row. Schedule broader IR spine migrations
  after the [native freeze condition](../decisions/2026-11-24_native_pipeline_becomes_frozen_oracle_after_v1.md)
  is met.
- V1 requires both [published goals](../decisions/2026-11-22_v1_stays_two_goals.md)
  on one commit, together with actual bootstrap and installed-driver CI.
  The [registry](../../semantics/sot_owner_spine_registry.md) owns individual
  fact status. The live census is in [gates](gates.md).
