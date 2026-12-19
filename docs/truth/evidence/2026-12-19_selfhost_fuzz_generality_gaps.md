# Self-host refusals from the composed fuzz · 2026-12-19 KST

Finding 5 of the [composed fuzz record](2026-12-19_composed_ownership_fuzz.md):
on seeds 13, 14, 15, 18 and 20 (60 cases each) a default route refused 110
times where native C admitted the case. This run finds which self-host
owners withheld the rows, fixes two of them and measures again.

## Setup

- Base `199a433cd`. gcc 13.3.0 in WSL Ubuntu 24.04, native `pgy` built from
  the base tree.
- Base driver: built from the base tree. On the five seeds it refuses the
  same cases as `/root/sweep/driver_g4` in the composed fuzz record.
- Final driver: base plus the two changes below.
- Command per seed: `PGY_FUZZ_BACKEND_RUN_ORACLE=1 PGY_FUZZ_KEEP_DIR=1
  PGY_FUZZ_SEED=<s> PGY_FUZZ_COUNT=60 PGY_BIN=<native> PGY_SELF_DRIVER_BIN=<driver>
  bash tests/self_hosted/parity/frontend/fuzz_backend_parity_generator_parity.sh`.

## Changes

1. `for x in ns` over an Array<String> formal is an element read.
   `ast_collection_formal_use_owner.pgy` blocked any formal a `for`
   statement iterated, so the caller's argument lost its ownership row at
   the call. The generator's `JoinAll` helper iterates its formal, so every
   owned call result passed to it became unknown. Default LLVM then had no
   cleanup row for that result (27 refusals), and both routes found the
   clone row inconsistent (13 each). The owner now records the root as an
   element read after the walk. `ast_string_formal_source_text_containment_owner.pgy`
   follows the loop binding's text like an index read of the same formal.
   A formal the callee also changes or forwards stays blocked.
2. A whole rebind of an inout Array formal is not an indexed store.
   `direct_mir_scalar_program_indexed_assignment_fact_owner.pgy` claimed
   `xs = Clone(xs)` as an indexed assignment and then failed its target
   (`stage=indexed_assignment_target`, case 14/24). It now leaves an
   assignment whose target is exactly the formal's leaf to the value
   definition path.

## Native soundness

The fuzz runs native C and default C under ASan and UBSan; no run had a
report. Seven reproducers that rebind an inout Array formal (Clone, alias
and literal rebinds) run with no ASan error on the general route's C and
LLVM with `detect_leaks=0`. With leak detection, the general route leaks
the storage that the rebind replaces, and native C leaks in six of the
seven as well (LSan: 1 to 6 objects each; the seventh was not checked on
native). The leak is shared with native, so it is not a generality gap.

## Counts

Refusals per leg, all 300 cases, then the cases native C admits:

| Driver | default C | default LLVM | native C admits, a default leg refuses (LLVM / C / cases) |
|---|---:|---:|---|
| Base | 59 | 107 | 71 / 39 / 71 |
| Final | 44 | 54 | 33 / 26 / 33 |

Per seed, default C / default LLVM: base 10/17, 14/27, 13/21, 14/22,
8/20; final 8/10, 7/8, 11/12, 11/15, 7/9. Native C refuses the same 52
cases with both drivers. A seed took 208 to 348 s with the base driver and
146 to 191 s with the final one, under load from other jobs.

Groups where native C admits (refusals on default C + default LLVM):

| Refusal | Base | Final |
|---|---:|---:|
| `direct MIR Array<String> cleanup requires an admitted ownership row` | 0 + 27 | 0 + 2 |
| `MIR collection ownership rows are missing or inconsistent` | 13 + 13 | 0 |
| `receipt identity did not attach exactly once` | 4 + 4 | 0 |
| `stage=indexed_assignment_target` | 0 + 1 | 0 |
| `borrow_boundary_escape` ArrayPush, Array<String> | 5 + 5 | 2 + 2 |
| `borrow_boundary_escape` unproved_inout_copy_entry | 4 + 4 | 2 + 2 |
| `borrow_boundary_escape` unproved_indexed_read_entry | 0 | 9 + 9 |
| `borrow_boundary_escape` unproved_exclusive_sink_entry (record) | 8 + 8 | 8 + 8 |
| `borrow_boundary_escape` exclusive_root_shared (record) | 5 + 5 | 5 + 5 |
| LLVM: owned local taken again on each pass of a loop | 0 + 1 | 0 + 2 |
| LLVM: owned local already held by another owner | 0 + 1 | 0 + 1 |
| LLVM: member path mutation changes storage another holder names | 0 + 1 | 0 + 2 |
| LLVM: record storage released after a member path grew it | 0 + 1 | 0 |

Two cases moved to a later refusal: 14/10 now runs on default C and stops
on default LLVM at the member path holder (finding 2 of the composed
record), and 18/58 stops on default LLVM at the loop-pass check.

### Newly refused

Default C now refuses 10 cases it admitted at base, 7 of which native C
admits (13/9, 14/11, 14/32, 15/8, 15/56, 18/53, 20/50). Each passes an
`Array<String>` that an earlier statement reassigned from a call
(`n = Names(k)`) to the for-loop helper. The blocked effect skipped the
caller's liveness check at the call; the read effect takes it, and the
binding's liveness after a reassignment is not proved
(`unproved_indexed_read_entry`). The base driver gives the same refusal
when the helper reads `ns[i]` in a `while` loop. The blocked effect also
admitted a call after `ArrayDropOwnedStrings` that native refuses; the
iteration gate keeps that program as a negative case.

### Push seeds

The refusal baseline for seeds 1, 42 and 1001 is rewritten with the final
driver: 8 rows are now admitted (seed 1 case 2 on both default legs; seed
42 cases 1, 7 and 8; seed 1001 cases 2 and 3), and seed 1 case 5 is
refused on default C (an `Array<String>` reassigned in a loop, then
iterated). `make fuzz-backend-parity-matrix-test-smoke` passes with the
new baseline (36, 41 and 42 s).

## Gates

| Gate | Base driver | Final driver |
|---|---|---|
| `tests/self_hosted/parity/ownership/formal_iteration_element_read_owner.sh` (new) | fail, default C refuses the iterating program | pass, 2 s |
| `tests/self_hosted/parity/direct_mir/direct_mir_inout_formal_rebind_owner.sh` (new) | fail, default C refuses the rebind program | pass, 2 s |
| `tests/self_hosted/parity/ownership/element_release_loan_refusal_owner.sh` | | pass, 11 s |
| `tests/self_hosted/parity/direct_mir/direct_mir_general_route_collection_iteration_owner.sh` | | pass, 15 s |
| `tests/self_hosted/parity/ownership/collection_replacement_cleanup_owner.sh` | | pass, 92 s |
| three indexed-assignment gates (`direct_mir_scalar_array_string_dynamic_`, `_array_int_value_result_`, `_nested_logical_record_array_string_`) | | pass, 1 to 2 s |
| `make self-host-collection-inout-effect-test-smoke` | | pass, 159 s |
| `make self-host-collection-owned-result-test-smoke` | | pass, 1 s |
| `make self-host-collection-descriptor-effect-test-smoke` | | fail, below |
| `make self-host-codegen-bootstrap-test-smoke` (through `/root/heavy.sh`) | | fail at the last step, below; 1240 s |

`direct_mir_scalar_value_result_logical_record_array_int_indexed_assignment_owner.sh`
("LLVM artifact did not consume all three-member paths") and
`direct_mir_scalar_local_array_int_indexed_direct_call_owner.sh`
("producer local indexed-assignment fact drifted") fail with both drivers.

The descriptor-effect gate stops at its first step: native `pgy` compiles
`tests/self_hosted/fixtures/collection_descriptor_effect_identity_unit.pgy`
under `timeout 120`. On this machine that compile took 139 s (C) and 149 s
(LLVM) from the changed tree and 148 s and 158 s from the base sources,
1.0 GB peak each, at load average 4 to 5. The new import in the containment
owner adds no file to the unit's import closure (567 files either way).
At these times the gate stops before its checks with either source tree,
so this run has no result from it.

The codegen bootstrap reaches `fixpoint ok: gen2 == gen3 (133733 lines)`,
and gen2 builds the tools and `mir_lower` with output equal to the
oracle-built ones. Its last step, gen2 compiling the fuzz generator, stops
with `for-each collection type fact is outside the bounded graph subset`.
`composed_program_owner.pgy` (lines 281 to 293, added in `199a433cd`)
iterates member paths (`for array_id in scope.arrays`), and
`stmt_emit.pgy` (line 497) takes only an identifier as a for-each
collection. Neither file is changed here. This run did not build gen2
from the base sources, so the same stop on `199a433cd` is inferred, not
measured.

## Open

1. **Reassigned `Array<String>` bindings.** 15 of the 33 remaining cases
   and the 7 newly refused ones reassign a binding from a call
   (`n = Names(k)`, `n = Clone(m)`) and then read, push, pass inout or
   drop it. `ast_collection_owned_result_definition_owner.pgy` proves
   fresh owned results only for initial definitions, so the binding's
   ownership after the assignment is unknown. A same-block
   `n3 = Clone(m)` passes the semantic pass and then fails direct MIR
   transition admission on both routes
   (`stage=collection_ownership_transition ... definition operation=1`).
   One in a loop or `if` needs a join over the definitions that reach the
   use. Falsifier: `var n3 = Names(1); while i < 2 { n3 = Clone(m); ... }
   Log(JoinAll(n3));`.
2. **Record exclusivity.** `unproved_exclusive_sink_entry` (8) and
   `exclusive_root_shared` (5) from
   `ast_collection_exclusive_argument_boundary_owner.pgy`: an inout call
   on a record after a copy of it, `H0(Clone(a1), s, a1, 7)`, and
   `Wrap(a1, "x4")`. Not investigated.
3. **Default LLVM only.** Loop-pass hand-off (13/24, 18/58), already held
   (13/15), member path holder (14/10, 20/2; finding 2).
4. **`bs = Clone(bs)` on an inout `Array<Bool>`** fails default LLVM with
   `program_readiness=27`: `DirectMirScalarProgramCollectionCloneOwnersReady`
   needs a sealed Clone recipe for `Array<Bool>`. Default C runs it.
