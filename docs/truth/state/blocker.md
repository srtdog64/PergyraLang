# Current blocker

Owner: Claude lane (GPT root lane's work since 2026-11-19).
Checked 2026-12-23 KST. Published revision and CI are in [main](main.md).
Every remaining item is in the [V1 work list](../../agent_work_directives/v1_remaining_work_2026-12-05.md).

## Ownership automation

- The fixed MIR and the source at `4be9fb6f0`, installed entry included, reach
  the end of both general targets ([replay](../evidence/2026-12-23_compiler_source_general_route.md#fixed-drv-2),
  [today's source](../evidence/2026-12-23_compiler_source_general_route.md#the-emitted-driver-against-the-default-build)).
  The driver they emit matches the default build and leaks
  ([causes](../evidence/2026-12-23_left_text_release.md#still-open)).
- The compiler source still carries its manual releases, and the installed
  driver is still built by the default route. [Both go next](../evidence/2026-12-23_compiler_source_general_route.md#still-open).
- A callee can leave static or borrowed storage in an `inout` place that the
  caller then frees ([open](../evidence/2026-12-23_compiler_source_general_route.md#still-open)). The next change closes it.
- Storage without a proof of one owner is kept and leaks. A mixed String
  result is copied where its receipt asks and leaks its allocation; the
  [directive](../../agent_work_directives/drv2_string_result_ownership_2026-12-13.md)
  moves that copy to the producer (work list O4), with the seven copies the
  self-host front end misses.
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
- The [12-09 sweep](../evidence/2026-12-09_general_route_record_walks_and_binding_local_refs.md) leaves 3 wrong default C outputs, none on LLVM.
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
