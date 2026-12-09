# Current blocker

Owner: Claude lane (GPT root lane's work since 2026-11-19).
Checked 2026-12-10 KST. Published revision and CI are in [main](main.md).
Every remaining item is in the [V1 work list](../../agent_work_directives/v1_remaining_work_2026-12-05.md).

## Ownership automation

- The fixed DRV-2 input (regenerated 2026-12-09) stops at collection
  ownership transition **7689** (`DirectMirScalarProgramAppendExpression`)
  on C and LLVM on the `101942109` driver, at 3.1 GiB and 63 s
  ([run](../evidence/2026-12-09_general_route_record_walks_and_binding_local_refs.md)):
  the refusal stops it, not memory. Old-input stops (7377) are not compared.
  Past 7689, routines that read a binding through expr1 or a match payload
  need LocalRefs the input predates; regenerating it is
  [OPEN](../decisions/2026-12-09_open_fixed_drv2_input_for_new_local_refs.md).
- Each run reports only its first stop; the full census is work list M3. The
  [2026-12-03 census](../evidence/2026-12-03_drv2_independent_routine_census.md) found 69 on an older driver.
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
