# OPEN (2026-12-09): regenerate the fixed DRV-2 input for the new LocalRef fields?

Status: OPEN, waiting for the user.

## The question

The [2026-12-09 decision](2026-12-09_fixed_drv2_input_regenerated.md) fixed
the DRV-2 input at SHA-256 `c235d085…`, published at `ccbd03707`, and says
it is regenerated again only by a later decision.

Two changes add LocalRefs the input predates:

- `1213d96b0` writes `expr1_local_refs` on a row whose expr1 graph (an
  assignment target or a collection mutation's index) reads a loop, foreach
  or match binding. Rows without such a read keep their bytes.
- `009c874b3` gives each match payload binding the LocalRef
  `match:<case InstructionId>:<payload ordinal>`. Before it, a binding had
  no LocalRef and, in a routine whose LocalRefs are required, the general
  route refused every read of it.

The general route reads both and does not guess a missing ref from
spellings; that is the read path the fields replace. On `c235d085…` every
routine that reads such a binding under required LocalRefs is refused
whatever the driver does. The first stop is still collection ownership
transition 7689, `DirectMirScalarProgramAppendExpression`, which the fields
do not touch, so today's stop is the same on both inputs: the input
published by the `1213d96b0` driver stops there as 7695, and the input
published by the `101942109` driver as 7703
([run](../evidence/2026-12-09_general_route_record_walks_and_binding_local_refs.md)).
The input published by `f2fbd4d75` stopped earlier, at the match lowering
`009c874b3` had added; `101942109` repairs it.

## Choices

- **A. Regenerate once, now that both fields have landed.** Publish the
  MIR of the canonical program again with the release driver of the landed
  commit, under the same 14 GiB and 1,800 s boundary, and make it the
  fixed input. The finish line moves to a new SHA-256. Stops on `c235d085…`
  are not compared with stops on the new input.
- **B. Keep `c235d085…`.** The general route never admits the routines that
  need the new refs on it, so the fixed input cannot reach the finish line
  until it is regenerated anyway.

Recommendation: A, for the reason the 2026-12-09 decision gives: the
compiler emits the bytes itself, and one regeneration covers both fields.
