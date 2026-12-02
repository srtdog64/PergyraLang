# Current blocker

Owner: Claude lane (GPT root lane's work since 2026-11-19).
Checked 2026-12-03 KST on the [installed-driver run](../evidence/2026-12-03_indexed_array_assignment.md).
Published revision and CI are in [main](main.md).

## Ownership automation

- The fixed DRV-2 replay passed ordinal 1805 and stopped at **2303**,
  `SemanticAstCollectionExclusiveValueFactsFrom`, on C and LLVM.
  The MIR has two compiler Clone sites for `HashMap<String, Int>`
  inside the record constructor. The general consumer needs the
  runtime's independent copy and an admitted release recipe for the
  resulting fields. [Measurements](measurements.md)
- Distinct exits now retain their own local retirement states. The
  obligation at 1648 is to join the fresh candidate to the typed field
  and transfer it on each publishing exit. The caller must retire the
  previous backing using its own admitted release recipe. An exit before
  publication leaves the caller's field in place.
- Native C and LLVM produced `false, kept, false, new` in the forwarding
  control. Both installed targets refuse retirement without the owning
  caller's receipt. The primary positive must recover the displaced
  backing on the publishing edge alone. A mismatched formal or live
  conflicting loan grants no release.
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
