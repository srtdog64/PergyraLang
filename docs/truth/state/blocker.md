# Current blocker

Owner: Claude lane (GPT root lane's work since 2026-11-19).
Checked 2026-12-11 KST. Published revision and CI are in [main](main.md).
Every remaining item is in the [V1 work list](../../agent_work_directives/v1_remaining_work_2026-12-05.md).

## Ownership automation

- On `2173001e5` the [fixed DRV-2 replay](../evidence/2026-12-11_direct_mir_local_ref_lane_scan.md)
  refused C and LLVM at `stage=local_refs` in `CompilePergyraCArtifact`,
  routine ordinal 8890. [Mixed-zone construction](../evidence/2026-12-11_mixed_zone_slot_layout.md)
  passed on both targets.
- The intent plan admits all 15 routines and 25 placements. Preserve each
  step's `on` definition, `expect` order, authority, sync and writeback on
  C/LLVM. The existing Clone admission covers all 25 placed subjects. The
  replacement and cleanup of each placed subject's previous state still
  need an executable transfer contract. [Controls and census](../evidence/2026-12-11_direct_mir_local_ref_lane_scan.md#intent-handoff)
- Return provenance has two owners: native's parameter-flow summary in the
  front end, and a backend MIR walk in the self-host
  (`owned_return_parameter_origin_owner.pgy`). The self-host MIR producer
  writes no `function_param_flow_summaries`, so the general route refuses a
  by-value payload-enum formal whose payload holds a String. Work list O4
  moves both to the front end.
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
  owns the execution chain; `semantic.hashmap_collection_ownership` stays ACTIVE.

## Generality

- The measured distance is in the
  [2026-12-05 census](../evidence/2026-12-05_v1_distance_census.md), with
  the totals in [measurements](measurements.md).
- At the census the same 399 programs stopped in the self-host front end
  on both targets; default C still uses the MIR to AST round trip. The
  [12-09 sweep](../evidence/2026-12-09_general_route_record_walks_and_binding_local_refs.md)
  leaves 3 default C wrong outputs and none on default LLVM.
- A `ref` parameter of an enum whose payload is another enum is refused on
  both general backends (`owned array result has no fresh or transferred
  storage owner`), on `535f7d1c8` too; the cause is not pinned. Seven gates
  no push CI job runs fail there as well; [gates](gates.md) lists them.
- `selfhost.semantic_artifact_admission` remains ACTIVE and eleven rows
  remain BRIDGE. The work list names the item each one closes with. The
  four native IR spine rows wait for the
  [native freeze](../decisions/2026-11-24_native_pipeline_becomes_frozen_oracle_after_v1.md).

## One commit

V1 requires both [published goals](../decisions/2026-11-22_v1_stays_two_goals.md)
on one commit, together with actual bootstrap and installed-driver CI. The
[registry](../../semantics/sot_owner_spine_registry.md) owns individual fact
status. The live census is in [gates](gates.md).
