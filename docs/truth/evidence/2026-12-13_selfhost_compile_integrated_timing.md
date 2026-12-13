# Installed driver compiling the compiler: timing of the 2026-12-13 landing

Observed on 2026-12-13 KST in WSL `Ubuntu-C-WSL` (16 CPUs, 31 GB) with no
other job running (load 1.00 before the first run). This times main before
and after `3e6b21d3f`. The 104 commits between them include the four
[parallel lanes](2026-12-13_selfhost_compile_parallel_lanes.md),
[round 12](2026-12-13_selfhost_compile_routine_container_record.md) and the
lanes' base commits above `33aa4950b`.

Both drivers are release builds from their own tree's codegen bootstrap:

| Driver | Tree | SHA-256 |
|---|---|---|
| Base | `a2a5165df` | `4424d9f968086acd…` |
| New | `0162807e5`, whose `src`, `Makefile` and `scripts` equal `3e6b21d3f` | `0b1bcbbeea5885e8…` |

W1 compiles the `ccbd03707` tree's driver source to MIR. W2 compiles MIR
`fca13cfa…` (373,884,940 bytes) to C. These are the workloads of the
[2026-12-12 record](2026-12-12_selfhost_compile_extents_map_value_arena_refs.md).
Both drivers wrote MIR `fca13cfa…` in every W1 run. In W2 the base wrote C
`d9104689…` and the new driver C `e5dce2b0…`; round 12's base `909a490d9`
already wrote `e5dce2b0…`.

## Time and peak RSS

Pass 1 ran new then base, pass 2 base then new. Wall / CPU (user + system)
in seconds, peak RSS in KiB:

| Run | Base W1 | New W1 | Base W2 | New W2 |
|---|---:|---:|---:|---:|
| Pass 1 | 49.55 / 49.76 | 34.18 / 34.19 | 62.10 / 62.02 | 35.06 / 34.82 |
| Pass 2 | 45.13 / 44.69 | 30.13 / 30.08 | 62.16 / 62.07 | 37.43 / 37.41 |
| Mean | 47.34 / 47.23 | 32.16 / 32.14 | 62.13 / 62.05 | 36.25 / 36.12 |
| Peak RSS | 5,369,152 | 3,625,828 | 6,322,524 | 4,402,800 |

W1 falls 32.1% in wall time and W2 41.7%. Peak RSS falls 32.5% in W1 and
30.4% in W2. Each driver's two runs agree within 0.2 MiB.

## Compile ratio

clang 18.1.3 compiled the new driver's C `e5dce2b0…` with
`-x c -std=c11 -fwrapv -fno-strict-aliasing -I src -I src/runtime -pthread -w`,
three times per level after the driver runs:

| Level | Runs, wall s | Mean wall / CPU, s |
|---|---|---:|
| -O2 | 99.69, 95.78, 97.44 | 97.64 / 97.58 |
| -O0 | 13.77, 13.24, 13.43 | 13.48 / 13.51 |

(W1 + W2 + clang) / clang for the new driver: -O2 1.70 wall (1.70 CPU),
-O0 6.07 wall (6.05 CPU). The previous row was 1.90 and 7.70 against clang
on `d9104689…`, measured in another session; clang time is not compared
across sessions here.
