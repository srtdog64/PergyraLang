# Default C claim for programs with declarations · 2026-12-15 KST

Work list item G13, slice 1. The
[hand-off leak audit](../../audits/default_c_record_handoff_leak_localization_2026-12-15.md)
found that default source-to-C sends MIR that has declarations to the
MIR-to-AST round trip, whose C has no cleanup calls for the program's
collections. The general MIR emitter compiles the same MIR with no leak.
This record measures what happens when default C also sends those programs
to the general emitter.

## What landed

`DriverRung2ScalarCSubstitutionIfClaimed` no longer repeats the general
route's work. It used to build the call index, the route admission, the
scalar program emission and the topology attachment on its own. A claimed
program now goes through `CompileAdmittedDirectMirForTargetObserved`,
which is the dispatch `--mir-json-backend=c` uses. A refusal still ends
the compile. The claim itself is unchanged: programs with declarations
stay on the round trip, for the reason measured below.

## Setup

- Tree: `/root/ts4-pf2` (Ubuntu-C-WSL), base `5be9eccae`.
- Drivers: built with `self_host_compiler_build.sh`, test C profile (gcc
  `-O0`), using one codegen seed (`gen2.exe` `aeadebd2…`, receipt
  source `b16c469c…`). The base and candidate drivers share the seed and
  the native `bin/pgy`; the drivers differ only in the claim owner.
- Sweep: the 2,746-program list scored against the 2026-11-24 native rows
  (`cols.py`, `rowdiff.py`). Each row is one `bin/pgy FILE --backend=c`
  compile and one 10 s run. Leak checks use clang 18.1.3 with
  `-fsanitize=address,undefined` and LSan.

| Driver | Claim | Equal / refused / other / admitted though native refuses |
|---|---|---:|
| base `5be9eccae` (`8b89c916…`) | unchanged | 1,541 / 484 / 3 / 75 |
| wide (`6e9045ff…`) | declarations do not exclude a program | 1,502 / 524 / 2 / 74 |
| narrow (`b2a63d91…`) | a program with declarations needs every routine's control flow claimed | 1,541 / 484 / 3 / 75 |

The narrow claim moved no program: every program both drivers compile gets
byte-equal default C. The hand-off fixture fails the every-routine
condition, so the narrow claim was dropped.

**Landed driver.** Built from the landing commit's code (`4b4387cd…`), it
scores 1,541 / 484 / 3 / 75 with no class change and no program moved, and
passes the ownership stress gate. The integration run on `48fda3449`
(`/root/int_sq.sh`) passed `make ci-push-linux` (166 steps), the full
driver bootstrap (gen2 == gen3, 243,523 lines), the seed-step targets, the
record field ABI gate and both sanitizer jobs; its default C and default
LLVM sweeps match the base counts (LLVM 1,278 / 750 / 0 / 45).

## The wide claim

**Moved.** 80 programs whose output stays equal compile through the general
emitter instead of the round trip. Their leaks under LSan:

- 10 become leak-free;
- 52 leak less;
- 20 leak the same;
- 8 leak more.

In total the leaks go from 6,090 B to 4,246 B. The eight that leak more, in
bytes before and after:

| Program (`tests/cases/function_param_flow_summary/`) | Base | Wide |
|---|---:|---:|
| `array_handed_to_two_keeping_formals_landed_valid` | 16 | 40 |
| `borrowed_owner_loan_grown_landed_valid` | 4 | 28 |
| `by_value_getter_lend_mutated_landed_valid` | 38 | 62 |
| `clone_string_array_ref_input_result_valid` | 100 | 124 |
| `default_aggregate_move_reassign_valid` | 48 | 72 |
| `formal_string_store_landing_value_set_valid` | 52 | 64 |
| `formal_string_store_landing_value_source_valid` | 52 | 64 |
| `string_crossing_window_pair_landed_valid` | 37 | 41 |

**Hand-off fixture.** `loop_constructor_handoff_retirement.pgy` prints the
same output on both drivers. The base driver leaks 400 B in 15 allocations
with the fixture's own counts and 82,080 B in 3,078 allocations with
`Tally(..., 1024)`. The wide driver leaks nothing in either case.

**Lost.** 41 programs turn into refusals: 39 that were equal, one with
other output and `mir_speculation_facts`, which native refuses. All 41
are also refused on default LLVM by the base driver, which compiles them
through the same general emitter. The round trip hides these gaps on C.

| Refusal | Programs |
|---|---:|
| routine admission `collection_ownership_transition` (no recorded cause) | 7 |
| `Array<String>` cleanup requires an admitted ownership row | 6 |
| verified plan `program_readiness` failed at `program-extension` | 4 |
| callable route envelope: a parameter or return type it does not carry (`Arena`, `Facts`, `Failure`, `Array<String>`) | 4 |
| owned local lent to a ref formal while an inout argument of the same call may hold its Strings | 3 |
| `Array<String>` cleanup refuses storage another holder still has | 2 |
| `Array<String>` constructor input has no hand-off fact | 2 |
| `Array<String>` return hand-off has no exclusive exit recipe | 2 |
| identity cell declaration inventory is invalid | 2 |
| owned array result has no fresh or transferred storage owner | 2 |
| owned parameter replacement has no retirement proof (`Build`) | 2 |
| one each: return hand-off ambiguous, returned storage missing its hand-off, replacement without its ownership row, `record-clone-source`, `empty-array-literal-type` | 5 |

Of these, 35 are in `tests/cases/function_param_flow_summary/`. The other
six:

- `backend_compare/empty_literal_typed_site`;
- `backend_compare/enum_payload_tobject_array_fields`;
- `backend_compare/function_prototype_before_hosted_bodies`;
- `backend_compare/map_clone_deep`;
- `raw_view_ownership/node_projection_probe`;
- `unknown_string_store`, with two programs.

The `collection_ownership_transition` refusal is raised for the whole
routine (`block=-1 row=-1`) and keeps no reason. Fixing that cluster starts
with making the transition append record why it failed.

**Ownership stress gate.** The base and narrow drivers pass against
`baseline.tsv`. The wide driver fails:

- `s02_alias_web` on default C goes from a 96,324 B leak to refused;
- `s11_string_field_reader` drops from 13,470 B to 0;
- `s12_escape_traps` drops from 37,902 B to 4,982 B.

`s04` and `s08` are not claimed and stay on the round trip.

## Next

Widen the claim when the general emitter admits these 41 programs and
`s02`. Each fix also counts on default LLVM, where all 41 are refused
today. The eight programs whose leak grows on the general emitter are O5
inputs.
