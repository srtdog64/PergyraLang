# Cells, early exits and generic instances · 2026-12-23 to 24 KST

Programs with zones, worlds and vessels, with `?`, with a `defer` that has
several exits and with generic values compile on both general routes.
Tree: WSL `/root/d26`, the 18 commits `8f3b435ee` to `1c7d88cfc` on `9c22f1767`.
[Directive](../../agent_work_directives/cell_state_and_try_exits_2026-12-23.md)

## A memory defect the last two landings had

A function that only reads an `own Array<String>` leaves the release to its
caller. The caller freed every element, literals and borrowed texts included:

```
let names: Array<String> = ["a", "b"];
Log(Take(names));
```

General C and default LLVM both stopped with a segmentation fault. The defect
came in with `b45c96e65` and `9c22f1767` still has it. The gate of that landing
ran only Arrays that own their elements. Commit `b501b4138` releases the elements
as the Array's own rows say at the hand-over.

To look for relatives, 1,032 programs were generated: eight sources of an
Array of texts, four holders, four ways to pass it, seven uses in the callee
and two uses afterwards. The routes admitted 1,722 of the 2,064 compiles. None
gave a memory error under ASan or printed anything native does not.

## What changed

- **Cells.** A subject, zone or world is one place whichever name leads to it.
  Zone and world methods, shared fields and their literal defaults, vessels
  in a subject, compound updates and updates in a loop or a branch work on
  both general routes. `Slot<String>` and `Slot<Double>` hold a value.
- **`?`.** Both compilers turn `let x = F()?;` into a held wrapper, a test, a
  `return` and a read. On native, `?` used to leave a function without writing
  `inout` values back and without running a `defer`, and the statement
  `P(x)?;` did not run the call at all. A `?` in another position gets
  `PGY_SEM_TRY_PLACEMENT_INVALID` now.
- **`defer`.** A body runs at every exit it reaches, on the general routes too.
- **Generic instances.** An instance takes the ABI row of its actual type from
  the producer's rule. Two scans over the whole program are deleted.
- **Loops.** A `while` whose body always returns, and `while true` left only by
  `break`, take their header from the loop's summary.

## Gates

Each runs its programs on general C and LLVM under ASan and LSan and compares
the output with native. The last column counts altered MIRs, on two targets
each.

| Gate | Run | Without a leak | Refused | Altered MIRs refused |
|---|---:|---:|---:|---:|
| `direct_mir_cell_state_owner.sh` | 73 | 59 | 9 | 958 of 958 |
| `direct_mir_try_operator_owner.sh` | 28 | 21 | 11 | none |
| `direct_mir_deferred_read_owner.sh` | 55 | 42 | 22 | none |
| `direct_mir_generic_instance_owner.sh` | 22 | 19 | 1 | 586 of 586 |
| `direct_mir_returning_loop_owner.sh` | 24 | 22 | 2 | 606 of 628 |
| `direct_mir_receiver_record_owner.sh` | 10 | 10 | 2 | none |
| `direct_mir_record_clone_source_owner.sh` | 12 | 0 | 0 | none |
| `direct_mir_own_formal_release_owner.sh` | 29 | 22 | 4 | none |

The 22 admitted loop MIRs name another header for a `while` that has no back
edge. The MIR holds no second fact about that header, and the artifact is the
one of the unaltered program.

Programs that a gate kept as a refusal and that run now, each with the output
of native:

- `many_inout_kinds`, `record_array_from_mixed`, `lent_beside_inout`: a local
  lent beside an `inout` argument is kept instead of refused.
- `text_payload`, `slot_write`, `slot_forward`, `slot_alias`, `slot_compound`:
  a slot holds text, and a subject in a slot keeps its identity.
- `moved_member_push_borrowed`, `two_exits` and the class receiver program of
  the public LLVM receipt gate. That gate has `double-array-argument` instead.
- `default_aggregate_move_cloned_growth_landed_valid`, which leaks 64 bytes.

Three programs that native refuses run as well: `direct_ref_string_slot_invalid`,
`physical_return_slot_invalid`, `world_method_overlapping_moving_arguments_invalid`.
The self-host front end already admitted them. They run without a memory error.

Native: backend comparison of 1,000 programs, the unit tests and six smoke
gates pass.
The 598 altered MIRs of the older gates get the same verdict from the drivers
of `9c22f1767` and of the candidate.

## What still leaks

Texts stored in a cell or a slot are not released, and neither is a fresh
record that `Clone` copies. A local lent beside an `inout` argument is kept.

## Defects found later, open in this change

Both were found while the next commits were written, and both are older than
this change.

- An index past the end of an `Array` of records is not checked when the
  element is read, or when one member of it is, on all three self-host routes.
  The default C route does not check an `Array` of `Float` or `Double` either,
  or an `ArraySet` on an `Array` of records. Native stops with
  `class=out-of-bounds`. The self-host routes read whatever is there.
- A MIR in which a `case` row holds the text of a guard but no graph of it is
  accepted, and the guard is dropped. No producer writes such a row.

The commits that close them are written and go into the next change.

## Two drivers over the sweep list

2,746 programs on C and LLVM, against `87b9d67b1`: 64 programs that were
refused run on each target now, 36 of them without a leak and one with exit
status 1, as native. No program changed its output, none gave a memory error,
and none that ran is refused.

The candidate compiled its own source on general C. The driver built from that C
and the driver built by the previous compiler give the same output on 2,110
programs in nine modes. The native compiler checks 98 changed source files; 89
pass, and the other nine fail the same way on `9c22f1767`.

## Integration

- The first battery ran on `836a4672a`. Passed: codegen bootstrap gen2 == gen3
  (134,588 lines), driver bootstrap gen2 == gen3 (493,724 lines), domain
  runtime zone sync, the preparation contract, the bootstrap policy corpus, the
  seed-step targets with the fixed-point driver, and the Platform driver shard.
- It found two defects of this change. The checker of the diagnostic catalog
  had the old counts (`eb0ce3d0e`). The native compiler analyzed a program
  with a `?` once more than before, and took twice as long to refuse one, so a
  30 s limit expired (`1c7d88cfc`). The counts of analyses are the ones of
  `9c22f1767` now. That commit changes the native compiler only: the C it
  emits for the driver is the same before and after, so the fixed-point
  bootstraps, the seed step and the sweep were not repeated.
- The second battery ran on `1c7d88cfc`. Passed: codegen bootstrap gen2 == gen3
  (134,588 lines), all 127 core steps, 16 self-host steps and 67 gates steps,
  the Platform driver shard on C and LLVM, and the ownership, runtime and
  scalar gates run next to them, once more with gcc's C23 default.
- Platform `ci-linux` passed 98 of 99 steps. Step 37 compiles
  `slot_security.c`, and this machine has no OpenSSL headers; CI has them.
- Native compile of the whole driver, same machine and load: `driver_rung2_main`
  took 1,171.84 s of user time with the compiler of `9c22f1767` and 792 s with
  this one, `driver_bootstrap_main` 1,266.79 s and 582 s.
- Sweep of 2,746 programs on the default routes against the 2026-12-05
  native rows: equal on C 1,568 before and 1,572 now, on LLVM 1,441 and
  1,502. Every changed row went from refused to equal.
- Lowest free memory during the second battery: 13.1 GiB of 31 GiB.

## Fixed DRV-2

14 GiB address-space limit, 1,800 s per process, one run each, C and LLVM
side by side, nothing else running. Both drivers ran in one session, the new
one first.

| Driver | Target | Wall time | User time | Peak RSS (KiB) | Outcome |
|---|---|---:|---:|---:|---|
| `dea115a8…` (`1c7d88cfc`) | C | 2:09.26 | 121.39 s | 5,398,348 | Emits the program |
| `dea115a8…` (`1c7d88cfc`) | LLVM | 2:11.64 | 121.98 s | 7,506,012 | Emits the program |
| `5bd9df12…` (`87b9d67b1`) | C | 2:05.28 | 119.68 s | 5,542,632 | Emits the program |
| `5bd9df12…` (`87b9d67b1`) | LLVM | 2:07.17 | 119.80 s | 7,655,884 | Emits the program |

The LLVM text is the same as before (90,482,607 bytes, sha
`46b966f063776d2b`). The C grew by 840 bytes to 28,240,232 (sha
`92ba939c7b28b759`). User time is 1.4% higher on C and 1.8% on LLVM in this
one run, and the peak is 2.6% and 2.0% lower.
