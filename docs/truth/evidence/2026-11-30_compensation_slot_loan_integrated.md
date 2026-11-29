# Compensation, receipts, LLVM slots and the inout loan rule integrated

Observed 2026-11-30 KST in WSL `Ubuntu-C-WSL` tree `/root/ts4`, detached at
local main `128ce35e4`. It carries, on top of `37b2fa8a3` (CI green, run
46271839093):

- `a65b26585` and `43d5cd4c9`: every registered semantic code has a public
  JSON receipt; transaction `compensate` handlers are checked, and a
  transaction is refused by name
  ([evidence](2026-11-29_transaction_compensation_and_json_receipts.md));
- `acb3a2dcf`: `Slot<T>` locals and `ref` parameters on the general LLVM
  route ([evidence](2026-11-29_selfhost_llvm_resource_slot.md));
- `73e9aa34e`: a callee releases nothing it was handed through a by-value,
  inout or ref formal ([evidence](2026-11-29_inout_field_loan.md));
- `128ce35e4`: the user's decision that a callee copies what it stores into
  storage it was handed (not implemented yet).

Test-profile driver `/root/ts4-drv-int6`. Baseline rows `int4_*`.

## Integration fix

The LLVM slot gate ran `slot_release_loop_claim_ok.pgy`, which the native
RIR lane (`54426f324`) had merged into `slot_release_paths_ok.pgy` and
deleted. The merged file also holds a DeviceSlot, which default LLVM still
refuses at its machine-layer projection. The loop claim program comes back
for that gate as `resource_slot_loop_claim.pgy`, with the same body. With
it, `direct_mir_resource_slot_owner.sh` passes on the new driver (8 programs,
3 MIR mutations refused) and fails on `/root/ts4-drv-rv`.

## Results

- Native build; codegen bootstrap gen2 == gen3 (127,255 lines); driver build;
  native oracle C emission of the driver source rc 0.
- Static gates PASS: component contract and caps, language registry (the
  inventory regenerated, again with the restored program), SoT edge
  (`CLOSED=65 BRIDGE=12 ACTIVE=2`) and adequacy, gate reachability (901
  scripts, undeclared 0).
- PASS: `transaction_compensation_owner.sh`,
  `public_semantic_json_receipt_registry_owner.sh`,
  `inout_field_loan_owner.sh`, `direct_mir_array_string_cleanup_fact_owner.sh`,
  the slot release, slot borrow escape, single owner handle, parameter
  for-each, diagnostic catalog and loop flow carriage gates, the four cleanup
  release causes, and through make `test-rir`, the RIR resource-flow
  identity, slot contract, runtime panic codegen and receiver carriage
  targets.
- The installed driver compiling the compiler, run in parallel:
  `self-host-domain-runtime-zone-sync-test-smoke` PASS (1,372 s),
  `self-host-preparation-contract-test-smoke` PASS (838 s, with `bin/pgy.exe`
  removed and `PGY_ALLOW_MISSING_COQ=1`),
  `self-host-driver-bootstrap-full-test-smoke` PASS (2,497 s, gen2 == gen3,
  223,497 lines). The whole run took 5,185 s; the same checks run one after
  another took about four hours before.
- Sweep of 2,746 programs against `int4`: default C unchanged (1,428 / 592
  / 8 / 72); default LLVM equal 983 to 1,025, refused 1,045 to 1,003. The 42
  changed rows all go from refused to equal; nothing was lost.
