# Collection field cleanup · 2026-12-26 KST

The [collection lane](../lanes/collection_field_cleanup.md) tested
`2150c54c5ddff6ba15ea5aadb4611ae3bb0cc946` in a separate Linux tree.
The publication worktree was clean at that revision. This update adds
only this page and the [run record](../evidence/2026-12-26_c_parity_record_array.md).
The main checkout's local work is separate.

## What changed

- [Default C](../../../tests/self_hosted/parity/direct_mir/default_route_native_runtime_parity_owner.sh)
  now matches native output and exits normally for both regressions.
  The party constructor uses the declared shared default. The receiver
  clones its zero-initialized prefix as empty text. Both examples still
  stop in the LLVM driver before emission.
- [s05](../../../tests/cases/ownership_cleanup_stress/programs/s05_record_array.pgy)
  now releases the old record on replacement and the remaining elements
  and outer array at exit. The [lifetime owner](../../../src/self_hosted/compiler/owned_local_record_array_owner.pgy)
  checks every insertion and follows read-only uses into value calls and
  iteration bindings. Borrowed inputs and escaping fields stay unproved.
- The [stress baseline](../../../tests/cases/ownership_cleanup_stress/baseline.tsv)
  requires zero leakage on all four s05 routes. Nine of 19 admitted
  programs per route were leak-free. All four required borrow errors
  still occurred. The remaining ten programs leaked 248,347 bytes
  in 15,635 allocations per route.

## What remains open

1. Verify the published installation against the [prior comparison](../evidence/2026-12-26_installed_driver_ownership.md#default-driver-comparison).
   The two LLVM refusals identify separate missing facts in the general
   emitter. Track the Speaker definition projection and the receiver's
   let-expression root mapping. Keep the runtime comparison on both.
2. The largest remaining stress leak is [s01](../../../tests/cases/ownership_cleanup_stress/programs/s01_deep_tree_churn.pgy).
   Trace each nested allocation to the last holder before extending
   retirement. The [record array controls](../../../tests/self_hosted/parity/direct_mir/direct_mir_record_field_array_abi_owner.sh)
   still require a borrowed field and a returned String to stay live.

Local results here use a candidate driver. The [integration lane](main.md)
owns installed-driver CI. The [bounded Rocq model](../evidence/2026-12-14_string_return_rocq.md)
and these tests leave V1 open.
