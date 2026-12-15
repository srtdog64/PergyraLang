# Moved record formals on the general route

Observed on 2026-12-15 KST in WSL `Ubuntu-C-WSL` (16 CPUs). The change
lands as `a1fc0668f` on main `c7f25e9bf`. It was integrated as
`89e68ad19` on `29515aa75`, which adds two record release changes from
another lane (`d14cc8654`, `29515aa75`) after the ownership cleanup
landing; the two main commits after `29515aa75` change only documents,
and `src/`, `scripts/` and `tests/` are identical. The focused cases and the first integration ran on
`56ee680b7`, the same change on `44561d82a` (the stress gate), against
the base driver `3a77fec70ce3eb3f…` built at test profile from
`194de7a65`. The second integration ran on `89e68ad19` itself, against
the base driver `95f59c8ab639b9c9…` built from `29515aa75`. Every
driver uses the same native compiler and codegen seed as its base.

## Change

A callee that takes a record by value and returns a new record holding
it, as `Wrap(leaf, seed) -> Pair { return Pair(leaf, MakeLeaf(seed)); }`,
left the caller unable to release the result: the result recipe treated
the field read from the formal as unknown storage.

`owned_moved_record_formal_owner.pgy` marks a by-value record formal
moved when it occurs once in its routine, in the routine's only value
return, as a field of the record that return builds or as the argument of
a callee that moves its own formal the same way. No operation may target
the formal and no record value of the routine may lack a local identity.
A fixed point carries the fact through forwarding callees. The result
recipe walks the callee's return for a call with no alias formal and
gives a moved formal the recipe of the caller's argument. A named local
argument is not followed: it keeps its own owner.

## Focused cases

Leaked bytes / allocations under ASan+LSan (`use_stacks=0:use_registers=0`).
Every route printed the native output and no route reported a memory
error. Default C sends these programs through the MIR to AST round trip,
whose output releases no local; it is listed for completeness.

| Program | Base general C, LLVM, default LLVM | Candidate general C, LLVM, default LLVM | Candidate default C |
|---|---|---|---|
| `h5_int_only_wrap` (task repro) | 16 B / 2 | 0 | 32 B / 2 |
| `h4_wrap1_once` (String variant) | 113 B / 9 | 0 | 130 B / 14 |
| `h1_wrap1_fresh` (10 rounds) | 1,133 B / 90 | 0 | 1,306 B / 140 |
| `h3_wrap3_fresh` (three wraps) | 2,432 B / 190 | 0 | 2,944 B / 280 |
| `p3_forwarded_chain` | 3,953 B / 287 | 0 | 5,282 B / 369 |
| `f1_kept_in_holder` | 16 B / 2 | 16 B / 2 | 48 B / 3 |
| `f2_returned_twice` | 16 B / 2 | 16 B / 2 | 32 B / 2 |
| `f3_part_still_read` | 24 B / 3 | 24 B / 3 | 48 B / 3 |
| `f4_local_read_after` | 16 B / 2 | 16 B / 2 | 32 B / 2 |
| `f5_wrapped_twice_in_one` | 32 B / 4 | 8 B / 1 | 64 B / 4 |
| `h2_wrap1_local` | 1,133 B / 90 | 1,133 B / 90 | 1,306 B / 140 |
| `p2_local_moved` | 16 B / 2 | 16 B / 2 | 32 B / 2 |

The base column was measured with `b85dd8bfff9ce674…`, the release-profile
driver of the same Clone fix before its rebase onto main. `f1` to `f4` are
the falsifiers: the callee also keeps the formal in a holder, returns it
twice, the caller still reads a part, or the argument is a named local
read after the call. `f5` holds two results of the same callee in one
constructor; the walk of the second result sees the callee's nodes
already covered, so one field stays unreleased. `h2` and `p2` pass a
named local.

A driver built without the single-use rule (`uses[row] == 1`) frees
`f1`'s leaf twice: `attempting double-free` on general C, general LLVM and
default LLVM.

## Push gates

`direct_mir_general_route_moved_record_formal_release_owner.sh` runs
`int_wrap`, `string_wrap`, `layered_wraps` (three wraps, 40 rounds) and
`forwarded_chain` with no leak, and `kept_in_holder`, `returned_twice`,
`part_still_read` and `local_read_after` with their listed leak, on
native C/LLVM, default C/LLVM and direct C output and under ASan on
general C, general LLVM and default LLVM. On the final tree it fails on
the base driver (`int_wrap` leaks 16 B in 2 allocations); the driver
without the single-use rule fails it with exit 134 in `kept_in_holder`
on default LLVM.

`ownership_cleanup_stress_owner.sh` passes SAFETY on both drivers.
`s10_handoff_matrix` drops from 3,200 B / 400 to 1,600 B / 200 on general
C, general LLVM and default LLVM, and the commit rewrites those three
`baseline.tsv` rows; with them the gate fails on the base driver
(`worse` on the three rows). In the generated C the released bytes are
both leaves of `Wrap`'s result (the argument `MakeLeaf(i)` and the
callee's `MakeLeaf(seed)`). The 1,600 B left are the two `MakeLeaf`
results of `pair` around the field overwrite `pair.right = MakeLeaf(i + 9)`.
No other program or route changed.

## Integration run on `89e68ad19`

| Check | Result |
|---|---|
| `make ci-push-linux` all, prebuilt | 166 steps passed, 4,565 s. The memory gate observed 470,396 KiB and 3,514,912 KiB inside its two limits |
| Codegen bootstrap | gen2 == gen3, 132,582 lines |
| `self-host-driver-bootstrap-full-test-smoke` | gen2 == gen3, 243,542 lines |
| Zone sync and preparation contract smokes | Passed |
| Sanitizer jobs, runtime clock and scalar widening | Passed |
| Native oracle emission | 863,001 lines |
| Platform driver shard (C, LLVM) | Passed: 20 body fixtures, 285 MIR fixtures |
| CI seed-step targets and the record field ABI, observed release, moved formal and collection copy landing gates | Passed |
| Ownership cleanup stress gate | SAFETY passed; no row worse or better than the merged `baseline.tsv`. `s10` leaks 1,600 B / 200 on general C, general LLVM and default LLVM, and `s11` (the other lane's row) is clean on the same three |
| Focused cases above | Same bytes and allocations as on `56ee680b7` on every route |

## Integration run on `56ee680b7`

| Check | Result |
|---|---|
| `make ci-push-linux` all, prebuilt | 166 steps passed, 5,526 s. The memory gate observed 470,604 KiB and 3,514,856 KiB inside its two limits |
| Codegen bootstrap | gen2 == gen3, 132,582 lines |
| `self-host-driver-bootstrap-full-test-smoke` | gen2 == gen3, 243,315 lines |
| Zone sync and preparation contract smokes | Passed |
| Sanitizer jobs (returned-cleanup lifetime, inout member restore) | Passed |
| Native oracle emission | 862,171 lines |
| Platform driver shard (C, LLVM) | Passed: 20 body fixtures, 285 MIR fixtures |
| CI seed-step targets and the record field ABI, observed release, moved formal and collection copy landing gates | Passed |

## 2,746-program sweep

Columns cover the 2,028 programs native admits. No program changed class
between the base and candidate drivers in either integration, nor against
`b1be49bae`'s sweep; both integrations gave the same counts.

| Target | Equal | Refused | Other output | Admitted though native refuses |
|---|---:|---:|---:|---:|
| Default C, base and candidate | 1,541 | 484 | 3 | 75 |
| Default LLVM, base and candidate | 1,278 | 750 | 0 | 45 |

## Earlier runs

The commit was first integrated as `5696ef12c` on the Clone fix before its
rebase, then as `21ef69824` on `194de7a65`. On `21ef69824`
`ci-push-linux` failed 3 of 165 steps. Steps 114 and 122 found
`owned_storage_release_plan_owner.pgy` at 156 lines against its cap of
125: the release merge had moved there. It now lives in
`owned_result_lifetime_owner.pgy`, its only caller. Step 151,
`enum_validation_receipt_owner.sh`, compiles with the native compiler
only under a 90 s limit; the C compile takes 76 s of CPU and ran 91 s on
the loaded box. Its fixture's 327 imported files include none this
commit changes, and the step passed on `56ee680b7`.

On `5696ef12c` the platform driver shard stopped at
`missing inner List type diagnostic drifted`. The `6d8c281d2` driver
gives the same refusal; `8ba378993` and `5480fb1ba` on main changed that
expectation, and the shard passed on `56ee680b7`.
