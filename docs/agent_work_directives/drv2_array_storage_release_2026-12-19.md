# Fixed DRV-2 Array storage release (readiness 28), 2026-12-19

Status: landed. Slice 1 ([record](../truth/evidence/2026-12-19_readiness28_release_paths.md)),
then slices 2 and 3 as one rule
([record](../truth/evidence/2026-12-22_readiness28_storage_sharing.md)).
Base revision: `0ccae4179`. One lane (this session); no parallel tracks.

## Objective card

- Objective: the fixed DRV-2 input
  (`9d809a103efffbf6c3227fe0a1671e5be73a0a02893a51b58c93a8c01c5cf183`)
  passes readiness 28 (`DirectMirArrayStorageReleaseLifetimeReady`) on both
  general targets without a weaker release rule.
- Priority: release safety on untrusted MIR, then one owner for the decision,
  then fewer refusals, then patch size.
- Fact owner: `direct_mir_array_storage_release_lifetime_owner.pgy`, over
  the sharing classes of `direct_mir_storage_share_*_owner.pgy` and the
  judgement of `direct_mir_storage_release_judgement_owner.pgy`.
- Last consumer: the program-extension readiness walk; a refusal stops the
  general emitter before C or LLVM text exists.
- Forbidden: trusting the source verdict, routine-name or module exemptions,
  skipping readiness 28 for compiler-internal retirement, copies the MIR
  lacks.
- Gates: `public_array_drop.sh` (executed positives and forged-MIR
  refusals at `program_readiness=28`), the fixed DRV-2 census, the
  integration battery.

## Failure set on the fixed input

A scratch driver that only logs readiness 26 and logs every readiness-28
site found 72; the reasons split into five groups.

| Group | Sites | Cause |
|---|---:|---|
| A | 7 | A release on one path, the binding returned in a record on a disjoint path; any escape anywhere refused |
| B | 4 | The releasing call's own Array result was read as an alias |
| C | 4 | A field moved out of an `inout` record, the field replaced, the local retired by a call |
| D | 36 | The releasing call is the whole return expression, so it has no operation row; 28 pass an Array, 8 a record |
| E | 21 | The retiring formal takes a record that is not a single-use fresh literal |

## Slice 1 (landed): A, B, D

- An escape, alias or return use of the released binding refuses only when
  its position can reach the release in the routine CFG (a back edge
  counts). A use after the release stays the after-drop walk's case.
- In the releasing operation itself an escape still refuses; its own Array
  result is admitted when the binding is used once there.
- A call that is a whole return expression releases at the end of its
  block; any other operand of that expression is evaluated before it, and an
  escape in that expression refuses. Record formals stay refused there.
- Result on the fixed input: 72 to 33 sites. A, B and the 28 Array sites
  of D close; the 8 record sites of D join E (29).

## Slices 2 and 3: one sharing rule for E and C

The binding rule asked what one name does. Groups E and C need to know what
else holds the storage, across calls, so the binding rule is replaced, not
extended.

- Fact: every routine is read once, callee first. Each value joins the class
  of the place it lands in, so two values that stay in different classes hold
  different backings. A routine leaves its callers a summary: what its
  formals and result share, what it reads and what it releases. Routines that
  call each other share one pass and may not release a formal.
- An empty Array literal has no backing on either backend, so a local that
  only holds one joins nothing.
- An expression kind no rule names makes its operands and its result unknown.
  Unknown storage is never released and counts as naming any storage.
- A release is admitted when all of these hold:
  - the backings it frees are known and distinct;
  - what the callee reads stays apart from what it frees, as in the callee's
    own judgement;
  - no binding that may name a freed backing is read later on any path, or
    elsewhere in the releasing statement;
  - no element, payload or cell leads to a freed backing;
  - a formal that leads there is `own`, or a record moved in by value, or an
    `inout` record whose field was given `[]` before the release in that block.
- A caller's locals that hold freed storage leave the scope-exit cleanup.
- Old path to delete: the binding, member, escape and propagation walks of the
  release owner and the fresh-aggregate rule of the aggregate owner.

### Expectations that change

The two programs of `direct_mir_aggregate_storage_retirement_owner.sh` were
safe: the caller never touches the record again, whether the callee frees all
of its Arrays or some. DRV-2 has both shapes. The gate now runs both shapes
on a small record, because a program that imports the AST-arena owner is
still refused later, by the owned-local lifetime. Two forged inputs of
`public_array_drop_mir_mutations.py` free nothing twice and read nothing
freed, so they run too, and two unsafe ones take their place.

### Falsifiers

A field read after the release; a field or a copy of the record kept past it;
two freed fields built from one Array; a second release; a release repeated by
a loop; a forwarded record used after the call; a record taken out of an Array;
a callee that reads another argument sharing the storage; an `inout` record
whose freed field is still named by a local or by another field.

### Left open

A record given to a releasing routine leaves its caller's scope-exit cleanup
whole. The Arrays that routine does not free leak, and so does the record on
a path that never reaches the call. The per-exit release recipes planned for
returned fields can free the rest.
