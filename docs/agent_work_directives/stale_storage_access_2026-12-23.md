# Access to storage another name has grown, 2026-12-23

Status: landed on 2026-12-23 as `cc53de587`; the run record is in
[the evidence](../truth/evidence/2026-12-23_stale_storage_access.md). Base revision: `2e5a40c4e`. One lane (this session); no
parallel tracks.

## Objective card

- Objective: the general C and LLVM routes admit a program exactly when no
  name reaches storage that was moved or released under another name, and
  release storage only where one owner is proved.
- Priority: memory safety, then admitting the fixed DRV-2 input, then one
  analysis in place of several use walks, then patch size.
- Fact owner: `owned_stale_storage_access_owner.pgy`, a flow analysis of what
  each name holds at each point, with one summary per routine. Releases stay
  with `owned_local_lifetime_owner.pgy`.
- Last consumer: the projection of the verified plan, which asks for the
  lifetime once per compile.
- Forbidden: copies the MIR lacks, the source verdict as a permit, routine
  or module exemptions, a second growth rule beside the new one, a release
  without a proof.
- Gates: `direct_mir_stale_storage_access_owner.sh`, the existing sharing,
  collection field and cleanup gates, random ownership programs judged by
  ASan and by native output, the 2,746-program sweep, the fixed DRV-2 replay,
  the integration battery.

## Reproduction

The fixed input stops at 183 collection field writes, then at releases with
no proved owner. The write rule asks for one exclusive owner of the written
record and finds none when the record is passed on, returned inside another
record, or read again through a different field. No write in the input
reaches a stale name.

The same rule set admits seven shapes that read freed storage. In each one a
record is stored in an Array or in an `inout` formal and its member Array is
grown afterwards; the MIR has no copy at the hand-over. It also admits a
`ref` formal's Array returned inside `Some(Pair(fact.ids))`, which the caller
releases and then reads.

The front end copies a String read from an Array before it is kept, except
when the read goes through a Slice. `Row { name: view[0] }` keeps the Array's
own text, and an `ArraySet` of that element frees it. The old rules refused
four corpus programs of this shape by accident: another holder of the Array
stopped its exit release. Without that refusal they read freed text.

## Rules

1. Growing an Array or a map can move its backing. Every other name of that
   backing is stale from then on. A stale name may be overwritten, returned or
   stored. Reaching the backing through it is refused: indexing it, iterating
   it, giving it to a builtin that reads it, passing it to a routine whose
   summary reaches that part, or asking the length of a name given whole to a
   call that grew it.
2. An exit releases storage only when the lifetime proves one owner there.
   Without that proof the storage stays and the program is admitted, because
   rule 1 already excludes a stale read.
3. A fact the MIR must carry is still required. An Array of Strings with no
   ownership row, a returned Array with no hand-off row, and a rewritten hand-off
   are refused. A row that says its element owner is unknown is an answer, and
   rule 2 applies to it.
4. A String a Slice reads is lent when its reader neither observes nor copies
   it. From then on no name of that Array may release an element in place: an
   owned set, an owned pop, an element drop, or a call whose summary does one.
   Exit releases follow rule 2. A String read through the Array itself is the
   producer's to copy, and its own rules refuse what it did not copy.

## Chain

1. `direct_mir_storage_share_program_owner.pgy` already gives the call
   order, the types that carry storage and the storage of formals.
2. The flow reads the plan's operations and expressions in block order. A
   value is a set of (place, storage token, part of the token). Tokens are the
   formals and the birth sites, each site split into its newest and its
   earlier passes.
3. A routine's summary holds what its result and `inout` formals hold at
   exit, the parts of its formals it grows, the parts it reaches, the elements
   it lends for longer than a statement and those it releases in place.
   Recursive groups repeat until their summaries settle.
4. The lifetime asks once, before it publishes releases, and runs once per
   compile.

## Deleted with it

- `owned_collection_field_lifetime_owner.pgy`'s use walks and
  `owned_local_call_carriage_owner.pgy`'s refusals;
- the separate HashMap lifetime and C HashMap cleanup owners: a map local is
  released by the same plan as every other local;
- `DirectMirOwnedRecordInputLentToGrowth` and
  `DirectMirOwnedRoutineGrowsByValueFormal`;
- the growth part of `DirectMirOwnedRecordInputGrownThroughMember`. Its
  in-place part stays: an element written through one name and read through
  another is a missing copy, and no backing moves.

## Verification

The plan is verified when admission seals it. The projection checks the
digest and reuses that verification; `--verify-reuse` replays the whole check
and dies on a difference. The gate compiles every admitted fixture in both
modes.

## Falsifying cases

- The seven admitted shapes, the grown `inout` rebind, and the random
  programs `f2_707`, `f2_946` and `f3_492` must be refused.
- A record rebuilt from its grown member, a member grown in a loop that
  makes a new Array each pass, and a caller that never touches the old name
  must run as native does.
- A place nested deeper than the analysis follows is refused by name.
- A Slice text kept in a record, an Array, a branch, a callee's result or
  beside an `inout` argument, and then released by a set or a pop, must be
  refused. A text that was only compared, measured or copied, a set of another
  Array, and a set before the read must run.

## Open

- Storage kept without a release. The evidence lists the bytes per fixture.
  The removal condition is a proof of the owner at that exit, first for the
  37 direct String returns of the fixed input, then the 33 rows O4 covers.
- The seven shapes and the Slice texts need producer copies. That changes the MIR and belongs to
  the O4 slice.
