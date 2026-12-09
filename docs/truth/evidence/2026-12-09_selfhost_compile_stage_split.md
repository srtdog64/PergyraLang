# Installed driver compiling the compiler: time per stage (S3)

Observed on 2026-12-09 KST in WSL `Ubuntu-C-WSL` (16 CPUs, load under 1.2 on
every run). This is item S3 of the V1 compile-speed plan (decision commit
`2603f5902`, not yet on main): a measurement with no code change. It splits
W1 and W2 into the plan's steps.

- Driver: main `ccbd03707`, built by `make self-host-compiler`, SHA-256
  `b7d31d2486cdc39323550142783d32d3b440eccf501d13db3cb9f90487c50928`.
- W1: `--emit-mir-json-verified src/self_hosted/compiler/driver/driver_bootstrap_main.pgy --pressure-owned-full-fixpoint`
  on the `ccbd03707` tree. Both runs wrote MIR `ead8b658…`.
- W2: `--mir-json IN --observe-mir-consumer-stages`, IN the fixed
  371,614,338-byte MIR `59a16573…`. Both runs wrote C `765d3bcd…`
  (230,824 lines). Round 6's driver wrote `9a0b51cb…` from the same MIR; the
  20 commits that landed in `ccbd03707` changed the C.

Every run kept the 1,800 s deadline and the 14 GiB address-space limit.

## Method

Both workloads print a line at the start and end of each driver stage. A
wrapper read the driver's merged, line-buffered output. On each line it
recorded the wall time, the driver's CPU time (user + system from
`/proc/PID/stat`, 10 ms ticks) and its RSS. A stage's time is the CPU between
its start and done lines. A stage nested in another is counted inside it.
Numbers are the mean of two runs; the two runs differed by at most 1.6 s per
stage.

## W2: MIR to C

| Plan step | Stage markers | CPU s | Share | RSS at done, MiB |
|---|---|---:|---:|---:|
| 4. JSON admission | `consumer:input` | 10.22 | 10.7% | 873 |
| | of which routine index | 6.57 | | |
| | of which file read, schema, declaration index | 2.31 | | |
| 5. AST rebuild from MIR | `consumer:mir-to-ast` | 19.81 | 20.8% | 2,877 |
| 6. Second semantic pass | `expression-graph`, `semantic`, `verify`, `assignment-binding` | 46.55 | 48.8% | 6,063 |
| | of which expression graph | 8.96 | | 3,674 |
| | of which body types | 35.03 | | |
| | of which collection ownership verdict | 24.46 | | 5,669 |
| 7. Emission | `generic-specialization`, `codegen-view`, `c-emission` | 18.31 | 19.2% | 7,180 |
| | of which codegen view | 5.74 | | 6,161 |
| | of which C text | 12.21 | | 7,180 |
| Outside the stages | process start and exit | 0.53 | 0.6% | |
| Total | | 95.40 | | peak 7,180 |

Wall time 1:33.42, user 87.81 s, system 7.59 s, peak RSS 7,351,808 KiB
(means).

## W1: source to MIR

| Plan step | Stage markers | CPU s | Share | RSS at done, MiB |
|---|---|---:|---:|---:|
| 1. Parse | `ast` | 4.05 | 6.2% | 1,480 |
| 1. Semantic analysis | `semantic`, `verify` | 42.02 | 64.7% | 4,428 |
| | of which body types | 39.18 | | 4,315 |
| | of which collection ownership verdict | 28.89 | | 4,014 |
| 2. Typed MIR | `mir-facts` | 13.13 | 20.2% | 5,166 |
| | of which 8,900 routine lowerings | 11.20 | | |
| 3. JSON serialization | `json-write` | 5.03 | 7.7% | |
| Outside the stages | between stages, exit | 0.70 | 1.1% | |
| Total | | 64.91 | | peak 5,416 |

Wall time 1:03.48, user 58.31 s, system 6.60 s, peak RSS 5,545,562 KiB
(means).

## What the split shows

- Steps 5 and 6 take 66.4 CPU s, 69.6% of W2 and 41% of W1 + W2 (160.3 s).
- The body-type owners run once in each workload on the same program: 39.2 s
  in W1 and 35.0 s in W2. The collection ownership verdict alone is 53.4 s,
  33% of W1 + W2. A faster owner there speeds both workloads; S4 removes
  W2's copy.
- With steps 5 and 6 removed, W1 + W2 would still be about 94 CPU s. With
  this C, the V1 target allows Pergyra 9.2 s (0.1 × clang `-O2`).
- W2's second semantic pass raises RSS from 2,877 MiB to 6,063 MiB; emission
  takes it to the 7,180 MiB peak. W1's body types raise it from 1,738 MiB to
  4,315 MiB.

## Ratio on this driver

clang 18.1.3, flags of the ratio rows, on C `765d3bcd…`: `-O2` 1:32.24
(user 91.28 s, 810 MiB), `-O0` 0:12.51 (user 12.11 s). With W1 and W2 above,
the ratio is 2.70 at `-O2` and 13.54 at `-O0`. W1 here reads the
`ccbd03707` tree, so it is not comparable with the earlier rows of
measurements, which read each round's base tree.
