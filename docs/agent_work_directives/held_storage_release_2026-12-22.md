# Releases of storage another place still holds, 2026-12-22

Status: landed on 2026-12-22 as `1057e8640`
([record](../truth/evidence/2026-12-22_held_storage_release.md)). Base revision:
`70db392a2`. One lane (this session); no parallel tracks.

## Objective card

- Objective: no program the general C and LLVM routes admit ends storage
  that another place still names.
- Priority: memory safety, then the admitted set of main, then fewer leaks,
  then patch size.
- Fact owner: the owned-local lifetime
  (`owned_local_lifetime_owner.pgy`), which gives each local its scope-exit
  release. The holder graph it reads is new.
- Last consumer: the scope-exit and reassignment releases the C and LLVM
  emitters print from the lifetime fact.
- Forbidden: refusing programs main admits and native runs, copies the MIR
  lacks, runtime ownership flags, routine-name exemptions.
- Gates: `direct_mir_held_storage_release_owner.sh` (new, executed under
  ASan on both targets), the existing sanitizer gates, the 2,746-program
  sweep, the fixed DRV-2 replay, the integration battery.

## The defect

The lifetime marks the one local a hand-over or an unproved use names. What
that local was built from keeps its own release. A record built from a local
Array or String therefore leaves with storage the local still frees when the
record is:

- given to an `own` formal;
- pushed or set into an Array the caller sees, or stored in an `inout`
  record;
- wrapped in a returned Option or in another returned record;
- assigned to a local declared outside the loop that built it.

A record forwarded by a callee and then grown through its new name leaves
the first name with the old backing. Its release is then a double free.

The same programs fail with a driver built on 2026-12-10, so no recent
change introduced it.

## Chain

1. `direct_mir_array_storage_call_preservation_owner.pgy` proves which
   formals their callee only reads. It now also answers for an `own` formal,
   under a separate key that only the holder graph reads.
2. `owned_storage_holder_owner.pgy` (new) records which places keep a
   value's storage: locals, formals, the return, and anywhere outside.
3. `owned_storage_growth_owner.pgy` (new) follows each Array growth to the
   names it leaves with the old backing.
4. `owned_held_release_owner.pgy` (new) withdraws a release when the storage
   reached the return or the outside, survives the loop pass that made it,
   or is stale.
5. `owned_local_lifetime_owner.pgy` computes its marks, recipes and refusals
   as before and applies the withdrawal last. A result is not counted as
   fresh when its storage is also held outside.

## Cost

Withdrawn storage is not released. A program that ran with a double free now
leaks that storage once per call. A few programs whose release happened to
be the last use also leak now; the record lists them.

## Not in this change

- Handing the release to the new holder. The result of a call has no recipe
  when its use is unproved, so nothing can take the release over yet.
- A routine that returns its own `own` record formal. Its caller frees the
  Strings of the result, and a static one was never allocated.
- Reads of a stale name. Three of 1,600 random programs still read an Array
  after a growth moved it: a record pushed into an `inout` Array and then
  grown, and an `inout` record wrapped in a local record and then grown.
  The native compiler copies the record at the hand-over; the MIR from the
  self-host producer has no copy there. The producer has to add it, or the
  general route has to refuse the read.
