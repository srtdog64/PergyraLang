# Observed record parameters and Array<Int> Clones release on the general route

Observed on 2026-12-15 KST in WSL `Ubuntu-C-WSL` (16 CPUs). The
measurements below are on candidate `94d1fe763` over base `6d8c281d2`. It
was rebased without conflict onto `451511dbb` as `194de7a65`, and the stress
gate commit followed as `44561d82a`. The integration run is on `44561d82a`.
Both commits were then rebased onto `6d6d5d884`, which changed only docs, as
`506896d3c` and `ecd654de0`. The read-only findings and the remaining
items are in the
[ownership cleanup checklist](../../audits/ownership_cleanup_checklist_2026-12-15.md).

| Executable | SHA-256 |
|---|---|
| Native `bin/pgy` (same C source on both sides) | `e7aa8f5b1d30c71384110e3527092c1c7f633bab27f0e3bc89e1291d4bf39c59` |
| Before: installed driver of `b1be49bae` (test profile, the source of `6d8c281d2`) | `fc80c583c98604ab26714f29359b17fa05eb0aae226070a9bee5e87e28ec372d` |
| Before: release driver of clean `6d8c281d2` | `fbaae481f1e900e1b6c73ec2fdd0c7923d3d8bf2444c917782000a3d7003bc60` |
| Candidate release driver | `b85dd8bfff9ce674e18f1b1ec6fcefc7f9a688c666f3fe60ed68b73acc39f43b` |

Both release drivers were built by the same codegen seed: base in 281 s,
candidate in 227 s, with peak RSS 3,845,608 and 3,846,108 KiB.

## Change

- `owned_storage_result_recipe_owner.pgy`: an `Array<Int>` `Clone` result
  gets the `Array<Int>` literal's release recipe. Only `Array<Bool>` Clones
  had one, so a grown `Array<Int>` copy leaked its buffer (16 bytes in the
  nested-copy fixtures).
- `direct_mir_array_storage_call_preservation_owner.pgy`: a record
  parameter is proved preserving when every field read yields a value
  without storage, or an Array or record field whose own uses pass the same
  proof. A record that the callee stores, returns or passes to a constructor
  stays unproved. So does a record whose field Array grows, a field read
  bound to a local that flows elsewhere, and any record value whose
  definition is unknown. Before, only Array parameters could be proved, so a
  record lent by value to a reader blocked the caller's release (36 bytes in
  the nested-copy fixtures).
- `direct_mir_expression_graph_routine_owner.pgy`: the graph to routine map
  that the preservation owner and the identity-cell Clone owner each
  computed is one owner. It fills an empty literal Array from the caller,
  so the preservation owner's `ArrayDrop` keeps literal provenance. The
  first version returned a new Array, and the native checker refused that
  `ArrayDrop` while building the driver.
- Gate `direct_mir_general_route_observed_record_release_owner.sh`, added to
  `scripts/ci_push_linux_steps.sh`. Seven programs run on native C, native
  LLVM, general C and general LLVM under ASan with no leak; one of them
  Clones and rewraps a three-level record at every level (480 bytes in 25
  allocations on the before driver). Three falsifiers
  keep their listed leak with no memory error:
  - a callee that grows a field;
  - a callee that binds a field to a local;
  - a callee that stores the record.
- `collection_copy_landing_execution_owner.sh`: the two nested-copy rows'
  default LLVM leak goes from 52 bytes in 3 allocations to none. Their
  default C leak (88 bytes) stays.

## Falsifiers

| Driver | New gate |
|---|---|
| Before (`fc80c583…`) | Fails: `record_read_call` leaks 36 bytes in 2 allocations |
| Candidate with the stored/returned-root rule skipped for record parameters | Fails: `record_grown_by_callee` double free under ASan |
| Candidate | Passes, 22 s |

## Corpus emission diff

Every program in `/root/sweep/list_all.txt` (2,746) was lowered once to MIR
with the before driver. Both drivers then emitted C and LLVM from that MIR.

| | MIR admitted | Both refused | Same | Changed |
|---|---:|---:|---:|---:|
| C | 1,832 | 558 | 1,262 | 12 |
| LLVM | 1,832 | 509 | 1,314 | 9 |

No program moved between refused and admitted. Each changed program was
built from both outputs with ASan and UBSan and run. Every run printed the
native output and reported no memory error. Leaks fell or stayed the same:

| Program | Before | Candidate |
|---|---|---|
| `by_value_getter_lend_result_path_grown_landed_valid` | 64 B / 3 | 32 B / 2 |
| `default_aggregate_move_read_only_struct_valid` | 96 B / 6 | 80 B / 4 |
| `formal_let_alias_grown_landed_valid` | 64 B / 3 | 56 B / 2 |
| `lent_path_copy_grown_landed_valid` | 56 B / 2 | 24 B / 1 |
| `loan_carrier_unchanged_by_call_before_loan_valid` | 44 B / 3 | 32 B / 2 |
| `local_copy_source_element_set_landed_valid` | 40 B / 3 | 32 B / 2 |
| `local_copy_source_sorted_landed_valid` | 36 B / 2 | 24 B / 1 |

C and LLVM give the same numbers. The other five changed programs
(`auth_val`, `medium_val`, `class_field_array_method`,
`subject_class_combined`, `zeroarg_private_int_nested_valid`) leak nothing
on either driver; their emitted text changed only.

## Cases

The four routes are general C and LLVM (verified MIR, then
`--mir-json-backend`), and default C and LLVM (`bin/pgy` with the installed
driver). Outputs equal native in every admitted run, and no run reported a
memory error. Leaks are LSan counts without stack and register roots.

| Input | General C / LLVM before | General C / LLVM candidate | Default LLVM before → candidate | Default C |
|---|---|---|---|---|
| `exclusive_nested_copy_grown_read_landed_positive` | 52 B / 3 | 0 | 52 B → 0 | 88 B / 4, unchanged |
| `exclusive_nested_copy_prefix_read_landed_positive` | 52 B / 3 | 0 | 52 B → 0 | 88 B / 4, unchanged |
| `alias`, `explicit` (user variants) | 52 B / 3 | 0 | 52 B → 0 | 64 B / 3, unchanged |
| `clone_grow_local` | 16 B / 1 | 0 | 16 B → 0 | 32 B / 2 |
| `clone_loop_early` | 96 B / 6 | 0 | 96 B → 0 | 112 B / 7 |
| `clone_two_reads` | 48 B / 2 | 0 | 48 B → 0 | 64 B / 3 |
| `clone_record_result` | 8 B / 1 | 0 | 8 B → 0 | 32 B / 2 |
| `clone_returned` | refused | 0 | refused → 0 | 32 B / 2 |
| `rec_flat_readcall`, `rec_nested_readcall` | 36 B / 2 | 0 | 36 B → 0 | 48 B / 2 |
| Composite (211 lines) | 84,112 B / 4,506 | 0 | 84,112 B → 0 | 935,212 B / 31,909, unchanged |

The falsifier sources keep their leaks on both drivers: `neg_param_push`
48 B, `neg_field_local_alias` 12 B, `neg_record_boxed` 8 B and
`pos_string_field_read` 8 B. `neg_member_push` stays refused on the
general route, and native refuses `neg_field_returned`.

Native leaks on the same inputs, for comparison:
- `loop_constructor_handoff_retirement`: C 84 B / 7, LLVM 132 B / 7.
- Its 1,024-call variant: C 16,420 B / 1,028, LLVM 16,468 B / 1,028.
- `field`: C 116 B / 7, LLVM 140 B / 7.
- Composite: C 729,205 B / 32,969, LLVM 777,317 B / 32,969.

## Layered records

A four-level record (`Root`, `Branch`, `Pair`, `Leaf`), with an
`Array<Int>`, an `Array<String>` and fresh String elements at each leaf,
ran in six programs and 18 single-level variants on the four routes.
Every output equals native and no run reports a memory error. General C,
general LLVM and default LLVM (before → candidate):

| Program | Leak |
|---|---|
| Build the tree (call results or literals) and read fields | 0 → 0 |
| Four-level chain of readers that read `Array<Int>` fields | 0 → 0 |
| Clone, grow and rewrap at every level, 50 rounds | 6,781 B / 350 → 0 |
| `inout` writeback through three callees | 64 B / 1 → 0 |
| A reader reads an `Array<String>` field of the record | 288 B / 26 (one tree), 68,891 B / 5,588 (200 rounds), unchanged |
| A callee puts the record it received into the record it returns | 113 B / 9 per call, unchanged; 16 B / 2 with `Array<Int>` fields only |
| Copy a deep `Array<String>` field to a local and grow it | refused, `borrow_boundary_escape` |

The same `Array<String>` lent without a record leaks nothing on any
route: the String sharing owner proves its elements stay inside the call,
and the record proof has no such element proof, so it keeps an
`Array<String>` field read unproved. Native leaks at the same two places
(68 B / 10 and 125 B / 14).

## Default C

Default C hands a program to the general emitter only when the program has
no type declarations. It must also carry a collection ownership fact, or
need identity or a destructure temporary with every routine claimed
(`driver_rung2_scalar_c_substitution_owner.pgy`). Every other program is
emitted by the MIR to AST round trip. Its C has no cleanup call for any
local. The only frees in its user functions release `ToString` argument
temporaries inside an expression. Cleanup calls in user functions:

| Input | Declarations | Default C route | Default C | General C |
|---|---:|---|---:|---:|
| `writeback` | 0 | general emitter | 15 | 15 |
| `filtered` | 0 | general emitter | 18 | 18 |
| `records` | 2 | round trip | 0 | 12 |
| `field` | 2 | round trip | 0 | 3 |
| `clone_two_reads` | 0 | round trip | 0 | 6 |
| Composite | 4 | round trip | 5 | 51 |

Widening the claim breaks the bootstrap. `--mir-json` uses the same claim,
and the general route refuses the compiler program at readiness 26. A
try-the-general-emitter-then-fall-back path would be the dual route that
the rules forbid, and some refusals end in `Die`. The default C leaks
close with the round trip's deletion.

## String result replay

The [2026-12-14 replay](2026-12-14_string_return_rocq.md) repeats on both
drivers with the same results. `shared_callee` runs. `wrong-source`,
`wrong-target`, `missing-target`, `recursive-target` and `indexed_loop`
refuse and keep the prior output. `borrowed-branch` is still admitted on C
and LLVM and leaks 16 bytes. When LSan reports a leak it changes the exit
status, and output buffered for a pipe is not flushed, so the stdout of
that run is empty. With `detect_leaks=0` the same executable prints
`owned-string-result-composition-ready`.

## Integration run

On `44561d82a` in the WSL tree `/root/pgy-own-20261215/repo`, with native
`bin/pgy` `a236caab…` and the test-profile driver `23e63e8d…` built from that
tree. Heavy jobs held one of the box's two memory slots each; the load
average was about 10 because two other lanes ran their own integrations.

| Check | Result |
|---|---|
| Codegen bootstrap | `gen2 == gen3` at 132,582 lines (1,674 s) |
| Full driver bootstrap | `self-host-driver-bootstrap-full-test-smoke`: the integrated MIR consumer reached `gen2 == gen3` at 243,044 lines (4,557 s) |
| Zone sync | `self-host-domain-runtime-zone-sync-test-smoke` passed (127 s) |
| Preparation contract | `self-host-preparation-contract-test-smoke` passed (327 s). Rocq is not installed in this WSL, so the run set `PGY_ALLOW_MISSING_COQ=1` and the SoT authority model was declared skipped; its owner/consumer binding, negative mutations and edge census (80 authorities, CLOSED 67, BRIDGE 11, ACTIVE 2) ran. The first run without that setting stopped at the missing Rocq |
| `make ci-push-linux` all, prebuilt | 164 of 165 steps passed, the stress gate among them. Step 152, `logical_record_validation_receipt_owner.sh`, exceeded its 90 s limit on the native LLVM compile under load; run alone on the same tree it passed in 170 s |
| Sanitizer jobs | `direct_mir_owned_bare_retired_return_lifetime_owner` and `direct_mir_inout_member_restore_owner` passed |
| Runtime `Now` and scalar widening smokes | passed |
| Seed-step targets of `self-host-bootstrap-linux` | the legacy, composite and nested intent program LLVM targets, the driver source C action and the installed CLI mode passed (566 s) |
| Record field Array ABI, observed record release and copy landing execution gates | passed |
| Native oracle emission | 861,244 lines of native oracle C (1,612 s) |
| Sweep of 2,746 programs | identical to the sweep recorded for the previous landing on this machine (label `uw1`): default C equal on 1,541 and default LLVM on 1,278, and no program changed class |
| Platform driver shard | 2 backends, 20 body fixtures and 285 MIR fixtures (4,954 s) |

## DRV-2

Fixed input `3233381a…` (the one the 2026-12-14 record used), 1,800 s and a
14 GiB address-space limit per process, through the two-slot heavy-job lock.
The drivers are the release builds above. Every run exits 1 at the known
refusal, scalar CFG readiness 26. User CPU seconds:

| Round | Order | LLVM base / candidate | C base / candidate |
|---|---|---:|---:|
| 1 | base first | 73.71 / 78.01 | 70.96 / 75.82 |
| 2 | candidate first | 70.61 / 76.49 | 67.73 / 71.44 |
| 3 | candidate first | 69.90 / 71.52 | 66.25 / 71.46 |
| 4 | control, base, candidate | 82.94 / 72.48 | 72.45 / 82.03 |
| 5 | control, base, candidate | 86.15 / 87.48 | 162.59 / 92.81 |

Peak RSS is 3,468,900 to 3,469,668 KiB in every run on both sides.

The candidate was slower in rounds 1 to 3, so the cause was checked before
landing:

- Ninety gdb stack samples per driver during the graph plan never contain
  the preservation owner, the routine owner, the identity-cell Clone owner
  or the recipe owner. The fixed input is refused before those owners run.
- With the generated temporaries' numbers normalized, the two drivers' C
  differs in 183 lines, all inside those owners.
- A control driver `5d67b0ab…` is clean `6d8c281d2` plus the new routine
  owner file, imported and never called. Its executed code equals the base.
  Its four runs (LLVM 78.20 and 76.98 s, C 75.63 and 83.92 s) are slower
  than the base's fastest runs (LLVM 69.90 s, C 66.25 s) and than the
  candidate's (71.52 s, 71.44 s).

So the difference in rounds 1 to 3 comes from where the functions land in
the binary, not from work the change adds. Rounds 4 and 5 also show that
this machine's spread (the base alone spans 66 to 163 s) is wider than
the difference.

## Stress judge

Fourteen looping programs and four must-refuse programs, judged on native
C/LLVM (reference) and the candidate's general C/LLVM and default C/LLVM
under ASan+UBSan and LSan (`use_stacks=0:use_registers=0`). SAFETY fails on a
wrong output, memory error, crash or timeout on an admitted route, or a memory
error in an admitted must-refuse program. Run time 44 s. The push gate
`tests/self_hosted/parity/ownership/ownership_cleanup_stress_owner.sh` runs
the same programs on the four driver routes in 31 s. It compares each program
and route with `tests/cases/ownership_cleanup_stress/baseline.tsv` and fails
on a refusal or a larger leak. With the base driver it fails on
`s12_escape_traps`, which is refused again on three routes.

| Route | Admitted | Leak-free | Leaked |
|---|---|---|---|
| native C | 14 | 0 | 998,488 B |
| native LLVM | 14 | 0 | 1,035,604 B |
| general C | 8 | 1 | 334,395 B |
| general LLVM | 8 | 1 | 334,395 B |
| default C | 11 | 0 | 913,996 B |
| default LLVM | 8 | 1 | 334,395 B |

- SAFETY: PASS. No memory error or output difference; all four routes refuse
  the four must-refuse programs.
- Against the base driver: no program or route is worse;
  `s12_escape_traps` is newly admitted on the general route.
- Leak causes, each isolated by a probe: field overwrite and whole-record
  reassignment, Arrays of records, a record with a `String` field lent to a
  reader, a `String` field that may hold a literal, `Array<String>` elements
  pushed by an inout callee, the constructor handoff and `Array<String>` field
  reads.
- Refused on the general route while native admits: six programs, among them
  any Array mutation after a `defer` registration (the checker reports
  `type: Array<String>` for an `Array<Int>`) and a `Clone` of a record that
  holds an Array of records, which the default C round trip stops on with
  `array kind code requires ... got: Array<Item>`.

