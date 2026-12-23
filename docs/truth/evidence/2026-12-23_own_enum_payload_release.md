# Which enum formals take their payload over · 2026-12-23 KST

A routine on the general routes no longer frees enum payloads it does not own.
Tree: WSL `/root/d26`, `50c0cd279`, `00375f52d` on `1df7b6274`.
[Directive](../../agent_work_directives/own_enum_payload_release_2026-12-23.md)

## The defect on `main`

An `own` payload-enum formal released every payload field at each exit. Two
facts were missing:

- whether the caller owned what it put in the enum: a string literal, the
  text of a local and a borrowed formal were released as well;
- whether the payload left the callee inside a record, an `Option`, another
  enum or an `inout` place.

A String read out of a by-value enum counted as the caller's own for the same
reason. The driver at `1df7b6274` gives a memory error under ASan for 29 of
the 49 programs the new gate runs, on both targets.

The compiler itself met this in `DriverSourceCProducePayloadAdmitted`. Built
by the general C route, it stopped with `munmap_chunk(): invalid pointer` on
an invalid machine manifest, where it should print
`source C machine declaration is invalid`. The bootstrap job installs that
build for its last steps.

## Gate

`direct_mir_own_enum_payload_owner.sh` runs 49 programs on general C and LLVM
under ASan and LSan, 17 of them without a leak, and checks that three
programs that change or drop a borrowed payload are refused.

Four of the 49 were refused before: one passes a local to an `own` enum
formal, two hand a formal on twice or on one path only, and one has a payload
that names another enum. Each prints what native prints.

## What still leaks

A payload the callee only borrows is never released: its caller builds it
inside the argument and keeps no name for it. 32 of the 49 programs leak 3 to
57 bytes.

## A copy of a lent Array

The new owner returns a `Clone` of an Array in a `ref` record, and the general
routes refused that: `owned array result has no fresh or transferred storage
owner`. The storage flow of `5a8b9c435` counted the lent Array's elements as
storage of the result. It now looks at the storage of the returned Array
alone. Four such programs run in `direct_mir_stale_storage_access_owner.sh`
without a leak. The forged borrowed return in
`direct_mir_scalar_owned_array_bool_return_lifetime_owner.sh` is still
refused.

## Two drivers over the sweep list

2,746 programs on C and LLVM: no program changed its output, its leak or its
refusal.

## Integration

One battery ran on the last commit of this landing. Its record and the fixed
DRV-2 replay are in [the release deletion run](2026-12-23_compiler_without_manual_releases.md#integration).
