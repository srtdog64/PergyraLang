# Regenerate fixed DRV-2 MIR with exact Intent call clauses

Status: ACCEPTED on 2026-12-12 KST. The user asked to preserve the fixed
source and regenerate MIR so a nested `on:` and an explicit `intent:`
produce distinct executable phases.

Use the import closure of `src/self_hosted/compiler/driver/driver_rung2_main.pgy`
at `a1608bfb31aca94b4772a5ec45f3e74f90330adf`. The root SHA-256 is
`dae71bb477c545ded203d6bfdf56976004152aea3891d48ef40cb82499b5325c`.
The release self-host driver publishes MIR with `--emit-mir-json-verified`.
Production and both general backends retain the 14 GiB address-space and
1,800 s limits per process.

The regenerated input is 376,606,076 bytes, SHA-256
`3233381ac76a7476e3142131084d5984f399497cd53310705eef1df509d50593`.
It replaces `c5cfa16b…` as the replay input. The earlier input is retained
as the record of the ambiguous nested phase in the
[previous replay](../evidence/2026-12-11_general_mir_intent_writeback.md).
The [2026-12-10 decision](2026-12-10_fixed_drv2_input_carries_local_refs.md)
continues to govern how a fixed input is regenerated.
