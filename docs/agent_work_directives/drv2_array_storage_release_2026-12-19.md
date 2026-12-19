# Fixed DRV-2 Array storage release (readiness 28), 2026-12-19

Status: slice 1 landed ([record](../truth/evidence/2026-12-19_readiness28_release_paths.md));
slices 2 and 3 planned.
Base revision: `08797a87c`. One lane (this session); no parallel tracks.

## Objective card

- Objective: the fixed DRV-2 input
  (`9d809a103efffbf6c3227fe0a1671e5be73a0a02893a51b58c93a8c01c5cf183`)
  passes readiness 28 (`DirectMirArrayStorageReleaseLifetimeReady`) on both
  general targets without a weaker release rule.
- Priority: release safety on untrusted MIR, then one owner for the decision,
  then fewer refusals, then patch size.
- Fact owner: `direct_mir_array_storage_release_lifetime_owner.pgy` (binding
  and call releases) and `direct_mir_array_storage_aggregate_argument_owner.pgy`
  (record arguments of retiring formals).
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

## Slice 2 (planned): E, record arguments

- 15 sites pass an `own` record formal on to a retiring formal, 8 of them
  as a whole return expression; 14 pass a local used more than once
  (`traversal_artifact`, a routine build).
- Needed facts: the record and every local that may share its Array fields
  (constructor operands, field reads, non-plain call results) are not used
  after the release on any path, and do not escape on a path that reaches
  it; the retired fields are distinct backings. The last needs a return
  summary: `SelfMirAstArenaNonTraversalStorageRetireAfterDomainProjection`
  rebuilds the artifact from moved fields and shares one empty String Array
  between two fields it does not retire.
- Falsifiers to add first: a field read kept past the release, two retired
  fields built from one Array, a forwarded record used after the call.

## Slice 3 (planned): C

- `SemanticAstIndexedStringBorrowStateRetire` moves four fields of
  `inout state` into locals, assigns `[]` to each field, then retires the
  locals. It needs the slice-2 caller fact (no alias of the field outside
  the record) plus a replacement-before-read check in the callee.
