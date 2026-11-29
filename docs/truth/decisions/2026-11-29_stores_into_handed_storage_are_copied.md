# 2026-11-29: a callee copies what it stores into storage it was handed

Decided by: the user, on 2026-11-29 ("장기적으로 더 나은거 선택해"),
answering the [OPEN question](2026-11-29_open_stores_into_handed_storage.md)
with its option 1, the one the Claude lane recommended. Recorded by the
Claude lane. The user can overturn it.

## Rule

1. The release half is in force
   ([evidence](../evidence/2026-11-29_inout_field_loan.md)). A callee
   releases nothing it was handed through a by-value, inout or ref formal. A
   field taken from an inout formal is a loan of the caller's storage, and a
   write-back of it returns the same storage.
2. The store half goes to the self-host front end. A callee that stores a
   borrowed String into storage it was handed, or keeps a String of a ref
   loan past the call, stores an independent copy. The String-store landing
   owner (decision 2026-10-23, store landing) lands a compiler `Clone` at
   that store, recorded in MIR. This applies decisions 2026-10-22 and
   2026-10-23 to stores into handed storage; it adds no new kind of copy.
3. Direct MIR's lent-beside-inout guard (`owned_local_call_carriage_owner.pgy`)
   answers a question the front end now owns. It is deleted, with a
   behavioral negative gate: a keep of a ref loan's String in an inout
   output is copied or refused, never left aliased.
4. S2's ordinal fix (a member rebind's member ordinal is not a local row)
   lands with it, without the withheld release of `8e08acfee`.

## Accepted costs

- One copy per such store, including in the canonical compiler: one `""`
  copy per appended graph row in `SemanticAstIterationSyntheticGraphRootsAttach`
  and `SemanticAstMatchMaterializationFactsAttach`, and every other such
  store, counted when it lands.
- The compiler's own MIR gains these Clones. The landing must show that the
  installed driver still compiles the compiler: the full driver fixpoint,
  zone sync and preparation contract targets.

## Rejected

- Withholding a release by holder kind (option 2) and leaving a borrowed
  literal in storage the caller releases (options 2 and 3): an exemption and
  a crash.
- Keeping S2 reverted (option 4): rows a member rebind blocks stay
  unreleased.

Replaces: the [OPEN question](2026-11-29_open_stores_into_handed_storage.md).
