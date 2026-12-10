# Fixed MIR-to-C ordinary-mode timing follow-up

Observed on 2026-12-11 KST in Ubuntu-C-WSL. This repeats the ordinary
mode comparison of the [logical-record verification patch](2026-12-11_scoped_logical_record_verification.md).
The parent is `8f2bf758c0688adddf94dd676481fbb68ae0428a`. The executables
and fixed `c5cfa16b…` MIR match that record. The native compiler, codegen
seed, GCC release flags and target manifests match between the two builds.

Six serial `--mir-json` runs used CPU 2, the same directory, the 14 GiB
address-space boundary and the 1,800 s timeout. Every run exited 0 and
its C artifact matched the prior output byte for byte.

| Order | Driver | Wall (s) | User (s) | System (s) | Peak RSS (KiB) |
| --- | --- | ---: | ---: | ---: | ---: |
| 1 | Base | 70.36 | 65.73 | 6.61 | 6,427,752 |
| 2 | Patched | 74.91 | 68.16 | 6.47 | 6,427,892 |
| 3 | Patched | 71.69 | 65.18 | 6.05 | 6,427,552 |
| 4 | Base | 77.29 | 68.20 | 6.27 | 6,428,152 |
| 5 | Base | 75.20 | 68.05 | 6.76 | 6,427,944 |
| 6 | Patched | 74.64 | 68.25 | 6.30 | 6,427,660 |

The base median wall time was 75.20 s. The patch median was 74.64 s.
The increase in the earlier uninstrumented W2 pairs was not repeatable.

Both installed binaries also exited normally under GDB without hitting
`DirectMirScalarProgramRouteAdmissionFromAdmitted` or
`DirectMirScalarProgramLogicalRecordFactReplayReady`. The start of the
MIR-to-C route declines direct scalar substitution for a program with
declarations. The preceding stage traces confirm MIR-to-AST execution.
The logical-record verification work was therefore outside this W2 run.
The checks establish run-to-run variance. They do not identify a
particular scheduler or hardware cause for the earlier time difference.

Raw timing, hashes and breakpoint logs are in
`/root/pgy-reuse-w2-20261211.6AQQjj`.
