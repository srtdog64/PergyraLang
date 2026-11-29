# OPEN 2026-11-29: what a callee stores into, or keeps from, storage it was handed

Asked by: the Claude fix lane re-landing the reverted inout field copy
(`5729cb96f`) and S2 rebind ordinal (`8e08acfee`) commits, after the
coordinator asked for one ownership contract instead of exceptions.
Answered 2026-11-29 by the user with option 1:
[decision](2026-11-29_stores_into_handed_storage_are_copied.md).

## The contract that landed, and its other half

The release half landed
([evidence](../evidence/2026-11-29_inout_field_loan.md)): a callee
releases nothing it was handed through a by-value, inout or ref formal. A
field taken out of an inout formal into a local, directly or through a
local alias, is a loan of the caller's storage, and a write-back of the
local puts the same storage back. Decision 2026-10-23 stays the only way a
callee releases a field (an exact fresh replacement, then an `own`
hand-off). That covers the use-after-free 5729cb96f fixed and the
compiler's take-grow-write-back routines without a copy or an exemption.

The store half has no self-host owner: whatever a callee stores into
storage it was handed, or keeps from storage it was lent, must be owned the
way that storage's owner owns its elements. Decisions 2026-10-22 (a String
element a callee may keep is copied) and 2026-10-23 (store landing remains
separate: the String-store landing owner lands a Clone where a stored
result has no independent-result proof) say so, but the self-host front end
lands no copy in either of these shapes:

1. A String a callee keeps from a ref loan in an inout output.
   `Fill(ref index, inout out) { ArrayPush(out.names, index.labels[0]); }`
   is admitted with no Clone. Only direct MIR's lent-beside-inout guard
   (`owned_local_call_carriage_owner.pgy`) keeps the caller from releasing
   `index` while `out` holds its String.
2. A borrowed String a callee stores into storage its caller owns.
   `ArrayPush(pair.value, "")` through an inout formal, directly or into a
   loan of the field that is written back, leaves a literal in an array
   the caller releases with its elements: the release frees the literal
   (SEGV on C and LLVM, with the driver of reverted main and with the loan
   driver alike). The canonical compiler does this:
   `SemanticAstIterationSyntheticGraphRootsAttach` and
   `SemanticAstMatchMaterializationFactsAttach` push `""` into the caller's
   `call_target_names` and `call_return_type_names` for each appended row.
   It is safe today only because the source C route, which builds the
   compiler, releases nothing.

## Why S2 waits on it

S2's first part is a plain bug fix: the owned-local lifetime owner read a
member rebind's member ordinal as a local row, so a rebind of member k in
any routine left program-wide local row k unreleased. With it, callers
release records the block used to leave alone, and both store-half gaps
show:

- shape 1: `ref_loan_stored_into_inout_output_landed_valid` (whose callee
  does copy, in `CarriersFrom`) is refused on C and LLVM by the guard, which
  cannot see the copy. 8e08acfee hid this by withholding the release when
  the inout holder is a value local of the caller (a leak, 34 B, and an
  exemption by holder kind);
- shape 2: the loan gate's take-grow-write-back fixture with a `""` push
  frees the literal at Main's exit (SEGV on C and LLVM) with either S2
  variant; with only owned pushes it runs clean and LeakSanitizer-clean.

## Options

1. Land the store half in the front end: the String-store landing owner
   lands a Clone where a callee stores a borrowed String into storage it was
   handed, or keeps a String of a ref loan past the call. Direct MIR's
   lent-beside-inout guard then answers a question the front end owns; it
   is deleted with a negative gate (shape 1 stays copied or refused), and
   S2 lands without the withheld exemption. Cost: one Clone per such store
   (in the canonical compiler, one `""` copy per appended graph row in the
   two attach routines, plus every other such store, counted when it is
   implemented) and a new landing site in a decided owner.
2. Land S2 as 8e08acfee did (withheld lent local) and leave shape 2: the
   S2 positive keeps its 34 B leak, and the take-grow-write-back shape with
   a borrowed push crashes where the caller releases its record.
3. Land only S2's ordinal fix: shape 1 is refused (measured below) and
   shape 2 crashes as in option 2.
4. Keep S2 reverted (now): a member rebind's ordinal keeps blocking local
   rows (32-41 B per record in the fixtures); nothing is refused or freed
   twice.

## Measured

Sweep of the 2,746 programs (default route) with scratch drivers of the
loan commit plus S2, against the loan commit alone:

- option 3 (ordinal fix only): LLVM loses one equal row,
  `ref_loan_stored_into_inout_output_landed_valid` (refused by the
  lent-beside-inout guard); C unchanged;
- option 2 (8e08acfee): LLVM gains one row,
  `formal_string_store_landing_map_array_set_valid` (admitted because the
  lent local is withheld); C unchanged. That row is the one int3 had.

The general route does not admit the canonical codegen program on the
reverted driver either (refused at routine admission, stage
`collection_ownership_transition`, ordinal 1972), and the compiler builds
on the source C route, which releases nothing. So no option changes the
compiler's own build today; option 1 would add its Clones to the
compiler's MIR, which option 2 and 3 do not.
