# Current blocker

Owner: Claude lane (GPT root lane's work since 2026-11-19).
Checked 2026-12-02 KST on the [installed-driver run](../evidence/2026-12-02_record_member_binding_and_lifetime.md).
Published revision and CI are in [main](main.md).

## Ownership automation

- The full fixed DRV-2 MIR stops on both C and LLVM at collection ownership
  transition ordinal **1648**, `SemanticAstAnalysisResolveCallReturnTypes`.
  Neither backend emits an artifact. Input, memory and time are in
  [measurements](measurements.md).
- The typed target identifies the member and its root. The next obligation
  is to join the fresh candidate to that field and transfer it on each
  publishing exit. The caller must retire the previous backing using its
  own admitted release recipe. An exit before publication leaves the
  caller's field in place and retires any candidate the callee still owns.
- A `false` result occurs both before and after the store. The falsifier
  holds the result constant across these two paths and checks that only the
  publishing path replaces the caller's field and retires its former
  backing. A mismatched formal or live conflicting loan grants no release.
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
