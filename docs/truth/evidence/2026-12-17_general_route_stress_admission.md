# General route admits the stress positives default C admits · 2026-12-17 KST

Item 4 of the 12-16 priority list: give default C and the general MIR
route the same cleanup. Default C admits 15 of the 18 ownership stress
positives; the general route admitted 12. The general route now admits the
same 15, with native's output and less leak than default C on each one
that was missing. Default C still sends programs with declarations through
the MIR-to-AST round trip; that claim is widened only when the general
route admits what it would take over (below).

## Commits

| Commit | Change | Program it opens |
|---|---|---|
| `980a50514` | A String local holding a loan, passed to a callee that keeps it, gets a compiler copy at the argument. A push or set whose value root is an owned store grounds the returned local. The MIR receipt accepts set and pop on an owned call result. | 5 sweep programs on C, 7 on LLVM. Also fixes a use-after-free on the general route: a loan kept in a callee's record was not copied (`kept_loan_copied_release`). |
| `c840c73cf`, narrowed by `d646852be` | A call-form `ArrayPushOwnedString` into a live Clone (or a proved owned call result) issues an owned push receipt. | s02. The first version covered any live array with owned elements; inout formals then got a receipt their MIR binding cannot attach, and two gates failed. `d646852be` limits it to the Clone. |
| `615b7e344` | The LocalRef plan admits the `match-synthetic:` let the producer binds for a match on a call. | s08, `nested_for_in_match` on LLVM |
| `824632f16` | A HashMap born by MapNew or map Clone in any block, owned by its local, is released by the next birth and at the exits. The proof refused a birth in a loop and a Clone outside the entry block. | s04 |
| `65bb2a4e2` | The record sharing guard lists two smaller leaks that `7516195fe` frees: 160 to 136 bytes and 24 to 0 | — |
| `4639b5e3a`, `8874baccf` | The semantic owner probe passes the owned store nodes `980a50514` gave the result plan. Two probe gates expect `Forward(values[0])` before a deep drop to be admitted, since `980a50514` copies the argument there (native admits it too). | — The it4 battery on `d646852be` failed ci-push steps 111 to 113 because the probe did not compile. |
| `2fd7a981f` | The owned local lifetime fact says why it is unproved; a payload-enum formal no longer reports the plain-array message. | — Two programs now name the missing flow summary (O4). |
| `f4ff972c8` | A local given to two constructor inputs takes a compiler Clone at each input another one follows: a later statement's input, or a later argument of the same call. An input another owner already copies competes with neither. | `constructor_owned_string_array_reuse_batch_landed_valid` on LLVM. Call hand-off differential: CLONE_ARGUMENT mismatches 15 to 0, agreed rows 45 to 46 and 140 to 145. |

## Stress positives on `d646852be`

General C and LLVM, ASan and LSan; outputs and exit codes compared with
native C. `refused` is a CODEGEN or MIR refusal.

| Program | Native leak | General C | General LLVM | Default C leak (baseline) |
|---|---:|---|---|---:|
| s02 alias web | 73,516 B | equal, 53,336 B | equal, 53,304 B | 96,324 B |
| s04 collections mix | 342,317 B | equal, 66,243 B | equal, 66,243 B | 340,267 B |
| s08 Option and Result | 11,958 B | equal, no leak | equal, no leak | 11,136 B |
| s03, s09, s14 | — | refused | refused | refused |

The other twelve were admitted before and keep their leaks, except s18,
which goes from 1,574 to 1,100 bytes with `7516195fe`. On `415747ba2` the
general route refused s02, s04 and s08 as well. No admitted program
reports a memory error.

## Sweep

2,746 programs on `d646852be` against `415747ba2`. Default C 1,548 / 477 /
3 / 75 (+5) and default LLVM 1,294 / 734 / 0 / 45 (+8). No program moved
back. On `f4ff972c8` (its driver built from the same sources, comments
aside) LLVM is 1,295 / 733 / 0 / 45: the three-constructor program moves
to equal. C is unchanged and no program moves back.

With default C's claim widened to programs with declarations (the round
trip's share), 35 programs go from equal to refused, the same count as on
`980a50514`. They fall into eleven missing facts, two or three programs
each. Examples: a callee that keeps none of a `ref` formal's Strings in its
inout argument; an owned parameter rebound in a loop; an identity cell
declaration inventory. Three causes are pinned:

- An `Array<String>` local read after its last constructor takes no Clone
  there in the self-host MIR; native's `default_aggregate_move_owner`
  (1,097 lines with its walk and rule) lands one (`SELF_LATER_USE_NOT_READ`
  in `src/semantic/call_handoff_rule.def`). `f4ff972c8` lands the copies
  between two constructors, except where a loop reaches an input again
  (`SELF_CONSTRUCTOR_TWICE_NOT_COPIED`). A named struct literal field is
  not a constructor input (`SELF_STRUCT_LITERAL_INPUT_UNSEEN`).
- A by-value formal of a payload enum holding storage needs the MIR
  parameter flow summary, which the self-host producer does not write
  (work list O4).
- Four signatures fall outside the route envelope's signature predicates:
  a record with an enum field returned, `Array<String>` returned beside a
  `ref String` formal, a `ref` record holding a HashMap and a
  `mutable-identity` zone formal.

## Gates

| Gate | Result |
|---|---|
| `selfhost_compiler_clone_carriage_owner.sh`, new `explicit_clone_owned_push` | Passes on general C and LLVM under ASan with leak detection; the driver before `c840c73cf` refuses it |
| `direct_mir_general_route_match_binding_local_ref_owner.sh`, new `call_subject_push` | Equal on four legs; the driver before `615b7e344` refuses it on default LLVM |
| `direct_mir_general_route_collection_value_owner.sh`, new `map_loop_birth` | Equal on five legs, no leak under ASan on general C and LLVM; the driver before `824632f16` refuses it on default LLVM |
| `element_release_loan_refusal_owner.sh` | Three negatives now pass a String local loan, which the general route still refuses; two new admitted programs |
| Ownership set of 17 gates and the collection lane's stress judge, the record sharing guard, enum result | All pass on `d646852be` |
| `direct_mir_scalar_logical_record_collection_fields_owner.sh` (no push job runs it) | Fails with `constructor input has no hand-off fact` on `415747ba2` as well. With `f4ff972c8` its program fails on `owned local taken by a record or call result is already held by another owner`: an `Array<Int>` local also goes to both records, and the constructor owner copies only `Array<String>` |
| `direct_mir_array_string_cleanup_fact_owner.sh`, `selfhost_compiler_clone_carriage_owner.sh` | `constructor_twice` now runs (the first input takes a copy, the second the local); a binding reaching three records across an `if` runs on C and LLVM with leak checking. `constructor_loop` stays refused |
| Nine manual semantic probe gates (`tests/repo/manual_gate_inventory.tsv` and an orphan) | Fail with the same first failure on `f76734bb2` and on `4639b5e3a` |
| `direct_mir_owned_collection_execution_owner.sh` (no push job runs it) | Its 120 s probe compile takes 272 s on the base tree and 277 s with `824632f16` |

## Results

Integration battery on `f4ff972c8` (it5, test drivers, ~110 minutes):

| Step | Result |
|---|---|
| Codegen bootstrap | `gen2 == gen3`, 132,990 lines |
| `ci-push-linux` | 172 of 173 steps pass. Step 136, `direct_mir_aggregate_storage_retirement_owner.sh`, fails: its program reaches the owned local lifetime through the HashMap check (readiness 27), which dies on the storage release fact before readiness 28 reports it. The program now carries clones from `f4ff972c8`. Fixed by `dc037900b` |
| Both sanitizer jobs, seed-step targets, record field Array ABI | Pass |
| Native oracle emission | 857,286 lines, 0 errors |
| Platform driver shard | Pass, 285 MIR fixtures on both lanes |
| Full driver bootstrap | Fails at `gen2_emit`: the seed driver's MIR-to-AST round trip of its own source refuses it with `aggregate_release_plan_unproved` (`shared_demand_chain`). The [12-17 record](2026-12-17_returned_views_vacant_copies_and_envelope_revert.md#full-driver-bootstrap) follows it |

`f4ff972c8` is therefore not pushed on its own.
