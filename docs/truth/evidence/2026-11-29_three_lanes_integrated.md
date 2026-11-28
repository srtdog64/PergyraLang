# Three fix lanes integrated on main

Observed 2026-11-29 KST in WSL `Ubuntu-C-WSL` tree `/root/ts4`, detached at
local main `996738224`. It carries, on top of `cdcc4dbbb` (CI green, run
46194786815, 34 jobs):

- `5729cb96f` and `8e08acfee`: an inout field the callee still holds in a
  local at its exit is copied, and a member rebind's ordinal is not read as
  a local row ([evidence](2026-11-29_inout_field_copy_and_rebind_ordinal.md));
- `996738224`: the self-host front end refuses a borrowed slot handle passed
  to an `own` parameter ([evidence](2026-11-29_selfhost_slot_borrow_escape.md)).

Test-profile driver `/root/ts4-drv-int3`. Baseline rows `pf1_*`, from the
driver of `6d465ba7a` (same compiler source as `cdcc4dbbb`).

## Results

- Native build; codegen bootstrap gen2 == gen3 (127,084 lines, 1,117 s);
  driver build 229 s. Native oracle C emission of the driver source rc 0
  (498 s).
- Static gates PASS: component contract and caps, language registry (the
  language-word inventory regenerated: use counts of 14 words grew with the
  new fixtures), SoT edge (`CLOSED=65 BRIDGE=12 ACTIVE=2`) and adequacy,
  gate reachability (898 scripts, undeclared 0).
- PASS on the new driver: `slot_release_flow_owner.sh`,
  `slot_borrow_escape_owner.sh`, `default_c_parameter_foreach_owner.sh`,
  `inout_field_copy_owner.sh`, `c_array_literal_element_store_smoke.sh`,
  `mir_loop_flow_carriage_owner.sh`, the five
  `selfhost_cleanup_release_owner.sh` causes (including
  `rebind-member-ordinal`), and `make slot-contract-test-smoke`,
  `runtime-panic-codegen-test-smoke` and
  `self-host-mir-receiver-carriage-admission-test-smoke`.
- Sweep of 2,746 programs against `pf1` (columns: equal to native / refused
  / other output / admitted though native refuses):
  - default C: 1,427 / 593 / 8 / 80 to 1,428 / 592 / 8 / 72. The eight
    `slot_wrapper_*_own_invalid` programs are now refused, as on native.
    `raw_view_ownership/node_projection_probe` timed out in compilation on
    `pf1` and now compiles and aborts with 134, as native does.
  - default LLVM: 983 / 1,045 / 0 / 25 to 984 / 1,044 / 0 / 25.
    `formal_string_store_landing_map_array_set_valid` now runs equal to
    native. Twelve `slot_wrapper_*_own_invalid` rows moved from a
    `CODEGEN ERROR` refusal to `PGY_SEM_BORROW_ESCAPE`; native refuses all
    twelve.
  - No equal or admitted row was lost, and no output changed.
