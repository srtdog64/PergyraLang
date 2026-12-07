# Current blocker

Owner: Claude lane (GPT root lane's work since 2026-11-19).
Checked 2026-12-05 KST. Published revision and CI are in [main](main.md).
Every remaining item is in the
[V1 work list](../../agent_work_directives/v1_remaining_work_2026-12-05.md).

## Ownership automation

- The fixed DRV-2 input last stopped at collection ownership transition
  **7377** on C and LLVM, on the `ec79208ba` driver
  ([run](../evidence/2026-12-04_drv2_named_return_and_bool_literal.md)).
  The head driver has not been run on it (work list M2).
- That stop is transition progress, not admission. The aggregate storage
  retirement of `29089db8c` needs every caller to hand over a fresh
  aggregate whose every Array the callee retires. No registered routine
  retires all of its record's Arrays, so final verification still has to
  refuse at the callers. `direct_mir_aggregate_storage_retirement_owner.sh`
  shows that no program reaches the emitted release.
- Each run reports only its first stop, so the size of the remaining set is
  unknown. The full census is work list M3. The
  [2026-12-03 routine census](../evidence/2026-12-03_drv2_independent_routine_census.md)
  found 69 candidates on an earlier driver.
- Return provenance has two owners: native's parameter-flow summary in the
  front end, and a backend MIR walk in the self-host
  (`owned_return_parameter_origin_owner.pgy`). Work list O4 moves it to the
  front end.
- The `Array<record>` field layout of `9d52ba73f` let default LLVM compile
  19 programs native refuses. Three of them free memory twice or read
  released storage; the direct MIR sharing guard now refuses those three.
  The other 16 run without a memory error but leak. The front-end rule for
  record formals is work list O3.
- Open leaks are listed by program and size in the
  [repair record](../evidence/2026-12-06_record_sharing_guard_and_review_repairs.md):
  15 copy-landed fixtures, record Array literals, a phi-shared source and
  a round-trip member Clone. Work list O5 owns them.
- The [active plan](../../agent_work_directives/selfhost_owned_value_lifetime_execution_2026-11-18.md)
  owns the execution chain. `semantic.hashmap_collection_ownership` stays
  ACTIVE.

## Generality

- The measured distance is in the
  [2026-12-05 census](../evidence/2026-12-05_v1_distance_census.md), with
  the totals in [measurements](measurements.md).
- The same 399 programs stop in the self-host front end on both targets.
  The general emitter refuses 563 more on default LLVM. Default C refuses
  153, because it still sends programs through the MIR to AST round trip.
- Wrong outputs come first among the fixes: default C 8, default LLVM 1.
- `selfhost.semantic_artifact_admission` remains ACTIVE and eleven rows
  remain BRIDGE. The work list names the item each one closes with. The
  four native IR spine rows wait for the
  [native freeze](../decisions/2026-11-24_native_pipeline_becomes_frozen_oracle_after_v1.md).

## One commit

V1 requires both [published goals](../decisions/2026-11-22_v1_stays_two_goals.md)
on one commit, together with actual bootstrap and installed-driver CI. The
[registry](../../semantics/sot_owner_spine_registry.md) owns individual fact
status. The live census is in [gates](gates.md).
