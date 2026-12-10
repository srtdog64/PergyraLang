# Wrapped Array returns and declared Option locals

Observed on 2026-12-10 KST in Ubuntu-C-WSL (16 cores). Base: `f54450204`
([slice 4](2026-12-10_scoped_reuse_slice_4.md)). Each DRV-2 run used the
14 GiB address-space limit (`prlimit --as=15032385536`) and 1,800 s;
`/usr/bin/time -v` gave times and peak RSS.

## Commits

- `4904ece53` lets the owned `Array<String>` move flow prove a return
  that reaches the moved local through a call. The call counts when its
  callee returns that argument whole: one block, no operations or
  successors, the formal read once, and the formal reaching the result
  root only through constructor fields and calls with the same proof
  (depth 16). Every return that reads the local must pass this proof and
  the eager last-use check, and every path from the definition must reach
  one of them. This was the stop of the fixed DRV-2 input,
  `DirectMirScalarProgramAppendExpression` at collection ownership
  transition 7703: it returns its member-moved types and literals at two
  returns, each through a builder call. The new fixture
  `direct_mir_string_array_wrapped_result_returns` runs both returns on C
  and LLVM under ASan; the same program with a builder that also logs
  stays refused on both targets.
- `bb411dbad` moves the three returned-path proofs into
  `direct_mir_scalar_program_returned_value_path_owner.pgy`.
  `4904ece53` had taken the move flow owner to 505 lines against its
  421-line cap in the component smoke, a push CI step.
- `492c18d37` writes the declared type of a `let` or `var` binding into
  the self-host MIR source locals; the initializer's type is used only
  when there is no declared type. `var x: Option<Receipt> = None;` was
  written as `Option<Unknown>`, while native MIR and the declaration
  lowering used `Option<Receipt>`.

## Fixed DRV-2 (input `c5cfa16b…`)

Release drivers built from each tree. Every run stops on both targets
with the same message per row.

| Driver | C user | Peak RSS (KiB), C | Stop |
|---|---:|---:|---|
| `f54450204` | 29.01 / 29.20 s | 2,663,384 | collection ownership transition 7703 |
| `4904ece53` | 25.59 s | 2,968,336 | `stage=builtin-call` at row 142659: `Clone(source_c)` in `CompileSourceToC` (routine row 8845) |
| `492c18d37` | 25.17 s | 2,967,704 | the same |

The run now admits about 1,140 routines more than `f54450204` before it
stops; the peak RSS rises with the planned routines. The same stop with
the old driver is not available for a like-for-like comparison.

## Census past the first stop

A scratch copy of the routine admission owner, built on `4904ece53`, logs
a refused routine from ordinal 8840 on and admits it with its partial
storage; an ownership refusal would end the census. The two later commits
change the producer and move code without changing it, so the backend
result holds for them. On the fixed input it logged, in order:

1. `Clone(source_c)` in `CompileSourceToC` and `Clone(source_llvm)` in
   `CompileSourceToLlvm` (`stage=builtin-call`). The general route refuses
   `Clone` of a zone or world cell.
2. `local_inventory` at `DriverSourceMirStdoutReceiptOrDie` (row 8859): an
   `Option<Unknown>` local with a record payload, written by the old
   producer. `492c18d37` fixes the producer; the input keeps the row.
3. The value type plan of the first of the 15 intents (rows 8890 to 8904)
   stops the run (`stage=inputs`). The general route does not lower
   intents.

No ownership refusal was logged between row 7703 and the intents.
Routines after a logged refusal were admitted with partial storage, so a
refusal that depends on them could be hidden.

The backend tolerance for `Option<Unknown>` source locals stays while the
fixed input carries such rows. Without it the run stops at a declaration
conflict on routine 356.

## Validation of `c8f70406d`

Native build, codegen bootstrap gen2 == gen3 (130,864 lines, 809 s),
driver build (test profile, 76 s), then in parallel:

- The `ci-push-linux` completion and executed step count were unrecorded.
- The native oracle emission (827,089 lines, 723 s) and the
  2,746-program sweep: C 1,531 equal, 494 refused, 3 other output, 74
  admitted though native refuses; LLVM 1,093, 935, 0 and 42. Two LLVM
  programs moved from refused to equal against `f54450204`:
  `backend_compare/result_custom_error/main.pgy` and
  `function_param_flow_summary/option_none_local_argument_valid.pgy`. No
  other program changed class.
- DRV-2 C and LLVM with the test-profile driver stop at row 142659
  (C 357.87 s and LLVM 357.99 s user under the parallel load; 2,969,800
  and 2,970,568 KiB).

Leaks that stay open (work list O5): on this route the caller's record
locals of the wrapped-return fixture leak 250 bytes in 18 allocations
with one direct return as well, on `f54450204` too.
