# OPEN 2026-11-30: what replaces the lent-beside-inout guard where the String-store landing does not reach

Asked by: the Claude fix lane implementing
[stores into handed storage are copied](2026-11-29_stores_into_handed_storage_are_copied.md).
Answered 2026-11-30 with option 1, in two slices:
[decision](2026-11-30_front_end_owns_ref_loan_escapes.md). At the time of asking, nothing was landed: the decision's items 2 and 3 do not fit
together as written, so the code stays on the scratch branch
`ir-store-half-attempt` (`67b79ecfb`, on `128ce35e4`).

## What the scratch commit does, and what it measures

- Item 2: the String-store landing owner also lands a compiler Clone for a
  push, set or indexed store of a borrowed String into an Array<String>
  that a member path of an inout formal, or a local taking one, names
  (`ast_collection_handed_storage_owner.pgy`). The canonical codegen
  program's MIR gains 49 Clone sites (63 to 112, in 18 routines, including
  the `""` pushes of the two graph attach routines).
- Item 3: direct MIR's lent-beside-inout guard is deleted.
- Item 4: S2's ordinal fix, without 8e08acfee's withheld release.
- With its driver: codegen bootstrap gen2 == gen3 (127,353 lines), full
  driver fixpoint (223,536 lines), zone sync and preparation contract
  PASS; the new store-copy gate (11 programs), the loan gate and
  `rebind-member-ordinal` PASS and fail on the loan-commit driver;
  `ref_loan_stored_into_inout_output_landed_valid` runs equal to native.

## Why it does not close

Item 3 rests on the front end owning "what a callee keeps of a ref loan in
an inout output". The landing owns direct String stores only. With the
guard deleted, a ref loan's String reaches an inout output by paths no
landing sees, and each of these is a heap-use-after-free on C and LLVM
with the scratch driver; the loan-commit driver refuses all of them:

- a String field store: `out.title = index.labels[0]`;
- an array literal: `out.names = [index.labels[0]]`;
- a String result: `out.title = Pick(index)` with
  `Pick(ref index) -> String { return index.labels[0]; }`;
- an array the callee builds from the loan and returns, stored whole:
  `out.names = Lend(index)` (the `lent_beside_inout` case of
  `direct_mir_array_string_cleanup_fact_owner.sh`, which now fails);
- in the 2,746-program sweep, LLVM rows of
  `function_param_flow_summary/array_push_loan_inout_landed_valid` and
  `ref_loan_local_stored_into_inout_output_landed_valid` move from
  refused to admitted with wrong output.

Only the direct push (`ArrayPush(out.names, index.labels[0])`) is
copied and runs clean.

## Options

1. A loan-escape owner in the front end: follow a ref loan's Strings
   through String fields, array literals, String results, returned arrays
   and records into storage that outlives the lender (an inout output, a
   returned value), and land a copy where they escape; then delete the
   guard. Cost: a new owner beside the existing getter-loan proof, and
   Clones at each escape in the canonical compiler (not measured).
2. Keep the guard; land the store landing and S2's ordinal fix. Cost:
   with S2 the guard refuses `ref_loan_stored_into_inout_output_landed_valid`
   on LLVM (an equal row lost against the loan commit) and S2's
   `lent_beside_local_output` fixture.
3. Keep the guard; land the store landing alone. Cost: the 49 compiler
   Clones; S2 stays reverted. The direct `""` and borrowed stores into an
   inout field stop freeing a literal at the caller's release.
4. Make the guard read a callee summary published in MIR: per ref formal,
   whether any String of it can reach an inout argument uncopied. It needs
   the escape facts of option 1 and keeps a backend check.

## Costs of the store landing itself (all options but 4)

- A copy stored into a caller field whose elements the caller does not own
  (built from a borrowed or empty literal) leaks instead of freeing a
  literal.
- An element that a set or indexed store replaces in a member path is not
  released (no owned-store receipt reaches a member path), so it leaks.
