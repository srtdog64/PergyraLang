# Release of storage that crosses an own or inout formal, 2026-12-23

Status: landed on 2026-12-23 as `d89e7b79c`;
the run record is in [the evidence](../truth/evidence/2026-12-23_inout_and_own_storage_release.md).
Base revision: `4be9fb6f0`. One lane (this session); no
parallel tracks.

## Objective card

- Objective: the general C and LLVM routes free storage a call hands back
  through an `own` or `inout` formal exactly once. Today an `own` formal the
  callee only reads is never freed, a caller frees storage its callee left in
  an `inout` place without owning it, and the texts a callee pushes into an
  `inout Array<String>` are never freed.
- Priority: memory safety, then leaks, then patch size.
- Fact owners: `direct_mir_array_storage_read_proof_owner.pgy` for an `own`
  formal its callee only reads; `owned_formal_store_owner.pgy` for what a
  store leaves in an `inout` formal; the call-fill owner for the elements a
  callee pushes. Releases stay with `owned_local_lifetime_owner.pgy`.
- Last consumer: the exit release plan and the member replacements of both
  backends.
- Forbidden: copies the MIR lacks, a routine or module exemption, a store the
  walk does not know counted as new storage, a runtime comparison of pointers.
- Gates: `direct_mir_own_formal_release_owner.sh`,
  `direct_mir_inout_store_release_owner.sh`,
  `direct_mir_inout_call_fill_owner.sh`, the existing cleanup gates, the
  2,746-program comparison under ASan and LSan, the fixed DRV-2 replay, the
  integration battery.

## Reproduction

`func Label(inout tag: Tag) { tag.name = "static"; }` and a caller that built
`tag.name` fresh: the caller's exit frees a string literal. This is a memory
error on `main`. 42 of the 93 programs of the store gate end that way.

## Rules

1. A callee that only reads its own `own` formal leaves the storage in the
   caller's frame. The caller's exit release applies as after a read.
2. A store into an `inout` formal leaves the formal's own storage, new
   storage, a new Array of Strings another place owns, or another owner's
   storage. A place whose member may end up in the last two keeps its recipe
   without that member. The members spread from each formal to every place
   handed to it, through any number of calls.
3. Storage two places take is another owner's for both.
4. An owned set, an owned pop, a drop, or a String result that would reach a
   withheld String is refused. The flow does not say which store came first.
5. A local `Array<String>` that a callee fills through an `inout` formal owns
   those texts: the store copies a borrowed text. The exception is a local
   whose elements the routine lends out of a statement, which keeps the
   earlier rule.

## Chain

1. The own-read proof runs on the sealed plan, before the lifetime.
2. The store owner classifies every store into an `inout` formal per storage
   leaf, then spreads the withheld members from formals to callers. Results
   built from a withheld local are computed again.
3. Every recipe of a local, a result, or a constructor hand-off goes through
   the withheld members. Member replacements keep the mode the value was
   built with.
4. The call-fill fact is sealed in graph admission, before the transition
   fact's readiness checks read it.

## Not in this slice

An `own` formal grown inside the callee, or partly moved into a result; an
`own String`; releasing the old value at a store into an `inout` member; a
per-path answer. These keep or leak the storage.
