# Native RIR fixes and slot front-end parity integrated on main

Observed 2026-11-29 KST in WSL `Ubuntu-C-WSL` tree `/root/ts4`, detached at
local main `d5bd59fed`. It carries four commits on top of `c0b91e0c1` (CI
green, run 46246557153):

- `54426f324`: native records a slot claimed in a nested block in the
  resource-flow universe, so RIR no longer refuses it;
- `2b5a026ab`: `PGY_SEM_IMMUTABLE_BINDING_WRITE` documented in the
  diagnostic catalog;
- `be832edd2`: the semantic selfcheck no longer refuses 35 sources that
  native admits
  ([evidence](2026-11-29_nested_slot_identity_and_preparation_targets.md));
- `d5bd59fed`: the self-host front end follows native's slot handle rules
  ([evidence](2026-11-29_selfhost_slot_frontend_parity.md)).

The slot release gate kept both lanes' changes: native's merged loop claim
in `slot_release_paths_ok` (`1 2 0 3 4 5 8 3 17`) and the dead-arm program.

Test-profile driver `/root/ts4-drv-int4`. Baseline rows `int3_*`.

## Results

- Native build; codegen bootstrap gen2 == gen3 (127,157 lines); driver build;
  native oracle C emission of the driver source rc 0.
- Static gates PASS: component contract and caps, language registry (the
  inventory regenerated), SoT edge (`CLOSED=65 BRIDGE=12 ACTIVE=2`) and
  adequacy, gate reachability (897 scripts, undeclared 0).
- PASS: `slot_release_flow_owner.sh` (20 refused, 2 run equal),
  `slot_borrow_escape_owner.sh` (27 refused, 2 run equal),
  `single_owner_handle_owner.sh`, `default_c_parameter_foreach_owner.sh`,
  `diagnostic_catalog_checker_parity.sh`,
  `c_array_literal_element_store_smoke.sh`, `mir_loop_flow_carriage_owner.sh`,
  the four `selfhost_cleanup_release_owner.sh` causes, and through make
  `test-rir` (46 passed), `rir-resource-flow-identity-test-smoke`,
  `slot-contract-test-smoke`, `runtime-panic-codegen-test-smoke`,
  `self-host-mir-receiver-carriage-admission-test-smoke`.
- The installed driver compiling the compiler:
  `self-host-domain-runtime-zone-sync-test-smoke` PASS and
  `self-host-driver-bootstrap-full-test-smoke` PASS (integrated MIR-consumer
  fixpoint gen2 == gen3). `self-host-preparation-contract-test-smoke` stopped
  at its installed-pair check, because `make pgy` leaves a `bin/pgy.exe` that
  makes the check look for `pgy-self-driver.exe`. That is the local layout;
  the target passed on CI at `c0b91e0c1`.
- Sweep of 2,746 programs against `int3`: default C unchanged (1,428 / 592
  / 8 / 72); default LLVM 984 to 983 equal. The one row is
  `formal_string_store_landing_map_array_set_valid`, equal on `int3` and
  refused now. It comes from the revert in `c0b91e0c1`: that program ran
  equal only with the reverted inout field copy.
