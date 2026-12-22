# Current blocker

Owner: Claude lane (GPT root lane's work since 2026-11-19).
Checked 2026-12-22 KST. Published revision and CI are in [main](main.md).
Every remaining item is in the [V1 work list](../../agent_work_directives/v1_remaining_work_2026-12-05.md).

## Ownership automation

- The fixed MIR passes readiness 28 (Array storage release) and stops in
  the owned-local lifetime at a cell Clone loan, on both general targets.
  The [record](../evidence/2026-12-22_readiness28_storage_sharing.md#next-refusals)
  lists the refusals behind it. A String read in place from a kept record local is lent and the record is
  never released ([cost](../evidence/2026-12-22_kept_record_string_results.md#cost)).
  A mixed result is copied where its receipt asks and leaks its
  allocation; the [directive](../../agent_work_directives/drv2_string_result_ownership_2026-12-13.md)
  moves that copy to the producer (work list O4).
- Storage another place still names is not released and leaks
  ([cost](../evidence/2026-12-22_held_storage_release.md#cost)), like the Arrays a
  releasing callee does not free ([cost](../evidence/2026-12-22_readiness28_storage_sharing.md#cost)). A routine that returns its
  `own` record formal frees a static String in it ([open](../evidence/2026-12-22_held_storage_release.md#still-open)).
- Publishing an owned Option payload through a subsequent return remains
  open; nested clauses and `on` writeback run on both general targets.
- Return provenance has two owners: native's parameter-flow summary in the
  front end, and a backend MIR walk in the self-host
  (`owned_return_parameter_origin_owner.pgy`). The self-host MIR producer
  writes no `function_param_flow_summaries`, so the general route refuses a
  by-value payload-enum formal whose payload holds a String. Work list O4
  moves both to the front end.
- Default LLVM compiles 16 programs native refuses (the `9d52ba73f`
  `Array<record>` layout); they leak without a memory error. The sharing
  guard refuses three more that freed twice or read released storage (O3).
- Open leaks are listed by program and size in the
  [repair record](../evidence/2026-12-06_record_sharing_guard_and_review_repairs.md):
  15 copy-landed fixtures, record Array literals, a phi-shared source and
  a round-trip member Clone. Work list O5 owns them.
- The [active plan](../../agent_work_directives/selfhost_owned_value_lifetime_execution_2026-11-18.md)
  owns the execution chain; `semantic.hashmap_collection_ownership` stays ACTIVE.

## Generality

- Distance: [2026-12-05 census](../evidence/2026-12-05_v1_distance_census.md);
  totals in [measurements](measurements.md).
- At the census the same 399 programs stopped in the self-host front end
  on both targets. The [12-09 sweep](../evidence/2026-12-09_general_route_record_walks_and_binding_local_refs.md)
  leaves 3 default C wrong outputs and none on default LLVM.
- Default C keeps programs with declarations on the round trip; the general
  emitter refuses 35 of them, in eleven missing facts, and admits the same
  15 stress positives ([record](../evidence/2026-12-17_general_route_stress_admission.md#sweep)).
- Seven gates no push CI job runs fail; [gates](gates.md) lists them.
- `selfhost.semantic_artifact_admission` remains ACTIVE and eleven rows
  remain BRIDGE. The work list names the item each one closes with. The
  four native IR spine rows wait for the
  [native freeze](../decisions/2026-11-24_native_pipeline_becomes_frozen_oracle_after_v1.md).

## One commit

V1 requires both [published goals](../decisions/2026-11-22_v1_stays_two_goals.md)
on one commit, together with actual bootstrap and installed-driver CI. The
[registry](../../semantics/sot_owner_spine_registry.md) owns individual fact
status. The live census is in [gates](gates.md).
