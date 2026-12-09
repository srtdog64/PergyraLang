# Regenerate the fixed DRV-2 input with the current installed driver

Status: ACCEPTED on 2026-12-09. Answers the
[2026-12-08 OPEN question](2026-12-08_open_fixed_drv2_input_after_clone_calls.md).

Decided by the user. The Claude lane recommended choice A (regenerate),
and the user answered "그렇게해라".

## Rule

The fixed DRV-2 input is the verified MIR that the installed self-host
driver publishes from `src/self_hosted/compiler/driver/driver_rung2_main.pgy`
with `--emit-mir-json-verified`. The driver is built in the release profile
from a named commit, and it runs inside the 14 GiB address-space and
1,800 s process boundary. The input with SHA-256 `ab7d3d61…` was made this
way on `d9d6685fb`
([run](../evidence/2026-11-30_general_mir_record_array_phi.md)). The OPEN
file says the native compiler; that was wrong.

The new fixed input is 375,653,097 bytes, SHA-256
`c235d08561a7cea40e4f233b9a7e44a55337b5fe3c700e0c4ba120e91362aed3`. It was
published at `ccbd03707` by the release driver with SHA-256 `b83b651a…`
([run](../evidence/2026-12-09_fixed_drv2_input_regenerated.md)). It replaces
`ab7d3d61…` (363,248,436 bytes).

[measurements.md](../state/measurements.md) names the current input. The
earlier stops, 4439 to 7564, were measured on the old input and are not
compared with stops on the new one.

The driver does not learn to read the retired Clone site list again. The
input is regenerated again only by a later decision, for example when a
MIR format change makes the driver refuse it.

## Why

Choice B rewrites by hand a file the current compiler never emits, and the
rewrite would need its own check against what the compiler emits. In choice
A the compiler emits the bytes itself, so the input needs no separate
check.

Replaces: nothing.
