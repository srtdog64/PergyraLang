# Cell buffer clones and Option fallbacks on main · 2026-12-27 KST

The [collection lane](../lanes/collection_field_cleanup.md) replayed the
[three outstanding controls](2026-12-27_cell_and_alias_cleanup.md#limits)
on Linux. All three produced their expected output without a leak on C
and LLVM, both from verified MIR and through the default source driver.

## Inputs and boundaries

The working tree started at `b0282a5ff895f20bd041d788198b69adb12d00fb`
with 43 local changes. It includes the [earlier declaration and cleanup
work](2026-12-27_driver_ownership_and_declarations.md) through
`bf74153a71e4f379f5e730938cba6c80eb8a1e24`, the [cell and
loan work](2026-12-27_cell_and_alias_cleanup.md), the field and caller
storage changes from `065a952d8` and `f6bd3160f`, and the
[changes for this run](../../agent_work_directives/driver_ownership_closure_2026-12-26.md#local-main-and-originmain-on-2026-12-27).
The local zone-result changes stayed in place. The test snapshot used
these Git trees.

| Directory | Tree ID |
|---|---|
| `src` | `c8a29980893e4416ede51751687bb50ea8661361` |
| `tests` | `cda1d2191a316e0be28fc0c1f60bc7728b174b8e` |

For comparison a separate Linux snapshot combined the local commit
with `1680b0b9894de986e7c636822232603fe5e2c0a2` from origin/main.
The merge preview tree was `1d4aca322bdc1cb781372d3bec705f664f3d32fd`.
The before and after measurements below used this same preview with
the earlier lane changes, then the fixes. No merge, installation or
publication was made. The local main build independently repeated the
after measurements with its own native compiler and driver.

## Results

Each admitted run reports bytes and allocations. The original general
routes and default LLVM refused the subject clone at the declaration
inventory. Default C built two independent buffers and retired neither.

| Program | Before | After, each of four paths | Expected lines |
|---|---|---|---|
| `array_in_subject_clone` | 32 / 2 on default C | 0 / 0 | 1, 3 |
| `fallback_cell_none` | 4 / 1 on each path | 0 / 0 | bcx |
| `fallback_cell_some` | 3 / 1 on each path | 0 / 0 | k1, k1 |

- The [cell lifetime owner](../../../src/self_hosted/compiler/direct_mir/direct_mir_identity_cell_lifetime_owner.pgy)
  checks the producer, unique constructor use and later observations.
  A subject outside a zone slot can hold a fresh or independently cloned
  `Array<Int>` or `Array<Bool>`. Both backends update the actual descriptor
  on growth. They release the displaced backing on reconstruction and
  the current one on exit. The two previous allocations were 16 bytes each.
- The [call owner](../../../src/self_hosted/compiler/owned_call_operand_retirement_owner.pgy)
  retires the fresh right operand of `??` after a call that only reads it,
  and only if that branch ran. The [local lifetime plan](../../../src/self_hosted/compiler/owned_local_storage_recipe_owner.pgy)
  keeps an independently owned `Some` payload until the local can retire.
  A loan from a named String leaves the drop with its original owner.
  The effect control prints `fallback` once. The borrow control reads the
  value through the cell, the Option and the original binding.
- An integrated record-array write can own a copied array beside a
  borrowed String. The [loan owner](../../../src/self_hosted/compiler/owned_record_array_loan_owner.pgy)
  checks that borrowed writes agree on the owned fields. The displaced
  slot and the exit state select the release for those fields. The
  earlier whole-element decision left the independent copy behind.

## Replay

The local driver ran the [previous 25 programs](2026-12-27_cell_and_alias_cleanup.md#fixed-replay),
the three above and five more positive controls. The original 21 cell bodies and the three outstanding control bodies
were unchanged. The additions cover
Boolean elements, repeated construction with two arrays, looped calls,
a side effect on the right and a borrowed payload. Each of the 132
executions exited zero with expected stdout and empty sanitizer stderr.
For each program the source and MIR artifacts matched byte for byte per
backend. The first 100 stdout hashes matched the previous release replay.
Both native backends also printed the expected results for the eight
additional programs.

Use the [test profile](2026-12-27_cell_and_alias_cleanup.md#test-profile-build-and-replay)
with the following binaries. The seed generated C from
`driver_bootstrap_main.pgy` through `--source`. The driver replayed the
native machine manifest byte for byte. The native compiler build reported 16 warnings.
Clang 18.1.3 reported 417 warnings
in generated driver C, including 332 discarded qualifiers, 63 incomplete
return paths and 22 unused values.

| Artifact | SHA-256 |
|---|---|
| Local native | `097e62e950f5525213aa8d7a285e6b921e764b676e5e256e03e4c01b382f6c5d` |
| Codegen seed | `d1faaae5d3b93d6e1de8ab8b387c404b2f4085702805ef37ad4eaee5c1fab635` |
| Local driver | `d31d1234a4dd2302e5816b8bf41625af9fd0323baf70263671bdef68e3663ca5` |
| Preview before | `3737a48fc30e6fe382f3bc7665cb7b7c76cf7cacf024c9ef7ddc28a011af303b` |
| Preview after | `f00afd5c0f77202d5fbcc9f4a608d92e48fd01e9c01b4ebbc8d59a8fe513ceea` |
| Local replay CSV | `9a93917413e6d0a525487aa8104fa2b81a040a409caedec7a8b72ace794e510c` |

For the direct replay we compiled emitted C with ASan and UBSan.
We marked LLVM definitions with `sanitize_address` and linked the
ASan-instrumented runtime. This does not instrument pre-existing IR
with source-level UBSan. Leak detection used
`LSAN_OPTIONS=use_stacks=0:use_registers=0:exitcode=69`.

```bash
set -euo pipefail
export PGY_SELFHOST_CC=clang
suite=tests/self_hosted/parity
for gate in cell_state tagged_value record_field_array_abi subject_clone
do
    bash "$suite/direct_mir/direct_mir_${gate}_owner.sh"
done
bash "$suite/ownership/caller_storage_write_owner.sh"
bash "$suite/ownership/ownership_cleanup_stress_owner.sh"
bash "$suite/direct_mir/default_route_native_runtime_parity_owner.sh"
```

## Checks and limits

- The [cell gate](../../../tests/self_hosted/parity/direct_mir/direct_mir_cell_state_owner.sh)
  ran 105 programs leak-free per backend, refused 13 and rejected all
  1,838 altered rows. Both source backends preserved 27 projections.
  A named borrowed array, a field loan escaping the cell, a zone slot
  and a copy-out kept through another alias all failed without an artifact.
- The [tagged gate](../../../tests/self_hosted/parity/direct_mir/direct_mir_tagged_value_owner.sh)
  ran 98 programs, 63 leak-free, and refused eight. All 554 altered
  rows were rejected. The five cell fallbacks also matched the sanitized
  MIR output on both source backends. The other 35 listed leaks remain.
- Record arrays, caller storage, default parity, subject clone, zone
  results, opaque zone calls and parallel blocks passed their contracts.
  The [stress gate](../../../tests/self_hosted/parity/ownership/ownership_cleanup_stress_owner.sh)
  matched all 92 baseline rows, with 76 clean executions and 16 expected
  refusals. The merge preview repeated the cell, tagged, record-array
  and stress checks. It also passed the parallel join gate, including
  1,170 altered rows.
- The stale-storage check initially expected 83 bytes in four allocations
  for `slice_text_observed_then_set`. The previous driver `9511b1d6` and
  this build emitted identical general C and LLVM for that control and
  both measured 59 bytes in three allocations per backend. The stricter
  expectation still records a leak. Default C separately measured 131
  bytes in six allocations on this control.
- The authority edge, component and keyword registry gates passed.
  Diagnostic positions also passed on imported sources, broken inputs
  and the native surface controls. No release bootstrap fixed point,
  full driver census or hosted CI result is claimed for this working tree.

## Extra semantic check

The separate `collection_inout_effect_owner.sh` gate remains unverified.
The direct invocation lacked a shared probe receipt. Running
`make self-host-semantic-owner-probe-build` then produced both identity
binaries and the C semantic probe. The LLVM semantic probe did not
finish within the repository limit of 1,200 seconds. The native analyses
reported 20 warnings per identity build and 91 per semantic probe build.
No shared receipt was substituted and the time limit stayed unchanged.

We independently submitted all 16 borrow-formal diagnostic inputs to
the local driver's verified MIR producer and both default source routes.
All 48 refused without an artifact. Every input reported the expected
`borrow_boundary_escape` and boundary, with the same span across routes.
In particular, the child-scope alias reported
`unproved_inout_copy_entry` at line 9, column 9. This checks the changed
diagnostic at the public boundary. The combined internal contract gate
also checks facts and mutations that this replay does not cover.
