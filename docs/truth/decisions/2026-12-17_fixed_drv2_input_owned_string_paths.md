# Regenerate fixed DRV-2 MIR with owned String result paths

Status: ACCEPTED on 2026-12-17 KST. The user approved regenerating the
fixed input with the producer that plans owned Option payload and record
field paths, so the copies it writes for their literal leaves are in the
replayed MIR.

The source and limits are unchanged: the import closure of
`src/self_hosted/compiler/driver/driver_rung2_main.pgy` at
`a1608bfb31aca94b4772a5ec45f3e74f90330adf` (root SHA-256
`dae71bb477c545ded203d6bfdf56976004152aea3891d48ef40cb82499b5325c`),
published with `--emit-mir-json-verified` by the release self-host driver
of `a68e7127f`, 14 GiB of address space and 1,800 s per process.

The regenerated input is 377,264,796 bytes, SHA-256
`9d809a103efffbf6c3227fe0a1671e5be73a0a02893a51b58c93a8c01c5cf183`.
It replaces `3233381a…` as the replay input. Against MIR the previous
producer wrote from the same source it adds 31 compiler `Clone`s in 16
routines and drops one argument `Clone` whose String local is now owned
([record](../evidence/2026-12-17_string_result_field_paths.md)). The
[2026-12-10 decision](2026-12-10_fixed_drv2_input_carries_local_refs.md)
continues to govern how a fixed input is regenerated.
