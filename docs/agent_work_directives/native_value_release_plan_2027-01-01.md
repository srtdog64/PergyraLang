# Native releases each value by its own evidence

Status: `ACTIVE` since 2027-01-01, when the user said to start. Done so far:
[number Arrays](../truth/evidence/2027-01-01_native_number_array_release.md),
then [texts, records, loop and `match` values, and values without a name](../truth/evidence/2027-01-02_native_text_and_record_release.md),
then [Arrays with parts, slices, methods, object fields, and `Option`, `Result` and enum values](../truth/evidence/2027-01-02_native_part_object_and_tag_release.md).
Maps, tuples and values taken apart are next, then lists, queues, sets and channels.
Base revision: `30d984c4c` (source equal to `98330e036`)
Decision owner: repository owner
Integration owner: Claude
Outputs: implementation candidates, in small landings.

It serves [V1's first condition](../truth/decisions/2027-01-01_no_leaks_is_the_first_v1_condition.md)
on native C and LLVM. The ownership contract is
[section 5 of Ownership Clean](../semantics/27_ownership_clean.md#5-mir-ownership-contract-c2).
This file orders the work and owns no rule.

## Objective card

- **Objective.** A local value is released at its last holder's end on every
  exit, whatever else its function contains.
- **Priority.** No double free and no read of freed storage, then no leak, then
  one plan for both backends, then deleted code.
- **Fact owner.** Native MIR: `MIRValueSummary`, `binding_syntax_id`, `live_in`
  and `live_out`. The type decides how to release. The evidence of the value
  decides whether it may be released.
- **Last consumers.** `src/codegen/c/transpiler_mir_terminator_emit.c`,
  `transpiler_mir_block_emit.c`, `transpiler_defer_emit.c` and
  `src/codegen/llvm/llvm_string_result.c`, `llvm_mir_block_exprs_emit.c`. They
  emit the plan and decide nothing.
- **Forbidden.** A longer list of known statements, an analyzer per type, a
  backend that decides a release, a manual release added to a program, a
  refusal in place of a leak, and a weaker existing check.
- **Gate.** Native unit suites, every corpus program on native C and LLVM with
  its old output, AddressSanitizer and LeakSanitizer, and the step programs
  below at ten times the repetitions.

## What stops releases today

Read in the source and, for the first two, measured in the
[baseline](../truth/evidence/2027-01-01_leak_baseline.md#native-gives-up-the-releases-of-a-whole-function).

1. `mir_string_result_local_reader` (`src/compiler/mir/mir_string_result_local.c`)
   walks the whole function and stops at the first statement it does not know.
   A `defer` or a collection ownership receipt also stops it.
2. The fallback for one value, `closed_local_result`, leaves out every function
   with a loop and every use other than a log call. Its loop counterpart
   `closed_loop_carrier_result` also allows only log calls as readers, and at
   most 64 versions.
3. `mir_string_partial_roots_closed` (`mir_string_leaves.c`) refuses functions
   over 4,096 instructions, and those with cleanup, rollback, invalidation or
   `defer`. The release fades as a program grows.
4. Methods get no plan: `mir_string_result_local_results` returns at once when
   the routine has an owner.
5. Nothing releases the old value at `e.name = ...`, `xs[0] = ...` or
   `self.name = ...`.
6. Number Arrays have no release at exit outside the loop cleanup in
   `mir_loop_collection_cleanup_synthesis.c`.

## Rules already decided

- A static text that moves into owned storage is copied there, so an owned
  String is always heap storage
  ([5.4](../semantics/27_ownership_clean.md#54-drop-and-copy-glue)).
- A type's deep copy must be right before its first release is emitted. The
  same section forbids a release while two holders still share storage.
- Replacing a value: evaluate the right side while the old value lives, make
  the new value independent, store it, then release the old one. Self
  assignment and a right side that reads the old value follow the same order.

## Steps

| Step | Change | Done when |
|---|---|---|
| 1 | Measure again with a native compiler built from the base | The 400-program sample, the step programs and the game's four cases have new rows |
| 2 | One plan per value for local texts and number Arrays, by use and liveness | A statement that does not touch the value no longer changes the result, with a loop, a `defer` or a method call beside it |
| 3 | Release on replacement: locals, fields, elements | Each replacement step keeps its memory at ten times the repetitions |
| 4 | `inout`, returned values, records | The game's `own`, `call` and `packet` cases stay flat as `drop` does |
| 5 | Nested Arrays, classes, subjects, `Option`, `Result`, enums, maps | The same checks on those types |
| 6 | The same contract on the self-host legs, and the AST round trip removed | Zero leaks and zero double frees on all four legs |
| 7 | Delete the function-wide predicates and fallbacks the plan replaces | The names in the list above are gone and the gates still pass |

Each step deletes what it replaces as soon as its last consumer has moved. A
step lands alone. Step 1 uses the same source for both compilers, because the
first baseline compared native `7a2c9e548` with a driver of `98330e036`, and
four native source commits lie between them.

## Cases to run first

- The game's `docs/app/pergyra-compiler-cases/watch_array.pgy` (the folder is
  `E:\Adventurer's Inn`, read only). Its `own`, `call` and `packet` cases grew
  from 4 MB to 40 MB between 50,000 and 750,000 rounds. `drop`, with a manual
  `ArrayDrop`, stayed at 1.3 MB.
- The 27 step programs of the baseline, on all four legs.
- Cases that must stay safe: one storage reached by two names, a value returned
  on one branch and released on the other, `e.name = e.name + "!"`, `x = x`, a
  value captured by a task, a value handed to `own`, a value read in a `defer`.

## Unknown until measured

- How many corpus programs still share storage between two holders on native.
  Step 2 turns such a program from a leak into a double free. Count them under
  AddressSanitizer with the release switched on before choosing its scope.
- Who owns memory passed through `extern "C"` to the engine and the renderer.
  Nothing has measured it.
- The cost in compile time and run time.

The [review](review_native_value_release_plan_2027-01-01.md) holds what the
other AI answered to this plan.
