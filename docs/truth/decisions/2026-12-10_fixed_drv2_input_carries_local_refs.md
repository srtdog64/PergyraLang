# Regenerate the fixed DRV-2 input so it carries the new LocalRefs

Status: ACCEPTED on 2026-12-10. Answers the
[2026-12-09 OPEN question](2026-12-09_open_fixed_drv2_input_for_new_local_refs.md).

Decided by the user. The Claude lane recommended choice A (regenerate once,
now that both fields have landed), and the user answered "A로 하고".

## Rule

The [2026-12-09 rule](2026-12-09_fixed_drv2_input_regenerated.md) stays:
the fixed input is the verified MIR that the release-profile self-host
driver of a named commit publishes from
`src/self_hosted/compiler/driver/driver_rung2_main.pgy` with
`--emit-mir-json-verified`, inside the 14 GiB address-space and 1,800 s
process boundary.

The new fixed input is 376,606,235 bytes, SHA-256
`c5cfa16b7bf9b8185b49bc464aaf4aa9b9c7ea37389ff9f3bf863ddd351f29a6`. The
release driver of main `a1608bfb3` (SHA-256 `3ac451b7…`) published it
([run](../evidence/2026-12-10_fixed_drv2_input_regenerated_at_a1608bfb3.md)).
It carries `expr1_local_refs` on 82 rows and 6 match payload LocalRefs. It
replaces `c235d085…` (375,653,097 bytes), which predates both fields.

[measurements.md](../state/measurements.md) names the current input. Stops
on `c235d085…` (last 7689) are not compared with stops on the new input.
Both name `DirectMirScalarProgramAppendExpression`; the number differs
because the compiler gained routines before it.

The input is regenerated again only by a later decision.

## Why

On `c235d085…` the general route refuses every routine that reads a loop,
foreach or match binding through a field the input lacks, whatever the
driver does. The compiler emits the new bytes itself, so the input needs no
separate check, and one regeneration covers both fields.

Replaces: [2026-12-09](2026-12-09_fixed_drv2_input_regenerated.md) as the
record of the current input; its rule stays.
