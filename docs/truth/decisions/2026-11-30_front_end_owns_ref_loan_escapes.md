# 2026-11-30: the front end owns what a callee keeps of a ref loan, in two slices

Decided by: the Claude lane on 2026-11-30, applying the user's standing
instruction for this decision family ("장기적으로 더 나은거 선택해",
2026-11-29, given for the [store half](2026-11-29_stores_into_handed_storage_are_copied.md)).
Answers the [OPEN question](2026-11-30_open_ref_loan_keeps_the_store_landing_misses.md)
with its option 1. The user can overturn it.

## Rule

1. One owner decides what a callee keeps of storage it was lent through a
   `ref` formal: the self-host front end. Every path by which a ref loan's
   String or Array reaches storage that outlives the call gets a copy or a
   refusal there. That covers a direct store, a String field assignment, an
   array literal, a String result and a returned array or record. Direct MIR's
   lent-beside-inout guard is deleted only once that owner covers every
   path the guard refuses today. A behavioral gate proves it: each of
   `out.title = index.labels[0]`, `out.names = [index.labels[0]]`,
   `out.title = Pick(index)` and `out.names = Lend(index)` is copied or
   refused, never left aliased.
2. Slice 1 lands first, with the guard kept. It is the String-store landing
   for stores into handed storage (decision 2026-11-29, item 2). It removes
   the existing crash of a borrowed literal pushed into a caller's array.
   S2 stays reverted in this slice.
3. Slice 2 is the loan-escape owner for the remaining paths, then the
   guard's deletion and S2's ordinal fix without the withheld release.

## Rejected

- Option 4, the guard reading a per-formal escape summary published in MIR.
  It needs the same escape facts as option 1 and keeps a second consumer of
  one decision.
- Options 2 and 3 as end states. Each keeps the guard as the owner of a
  front-end question.

## Accepted costs

- Slice 1 adds 49 compiler `Clone` sites to the canonical codegen program's
  MIR (63 to 112, in 18 routines), measured on the scratch branch.
- Two known leaks of slice 1 stay recorded, not hidden: a copy pushed into
  a caller array built from a borrowed or empty literal, and an element a
  set or indexed store replaces through a member path.

Replaces: the [OPEN question](2026-11-30_open_ref_loan_keeps_the_store_landing_misses.md).
