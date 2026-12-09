# Measurements

Owner: Claude lane (GPT root lane's work since 2026-11-19).
Checked 2026-12-10 KST. Each run records its own source and executable.

## Fixed DRV-2

Since 2026-12-09 the fixed input is 375,653,097 bytes, SHA-256
`c235d08561a7cea40e4f233b9a7e44a55337b5fe3c700e0c4ba120e91362aed3`,
published at `ccbd03707` ([decision](../decisions/2026-12-09_fixed_drv2_input_regenerated.md)).
Every run keeps a 14 GiB address-space limit and 1,800 s per target.

| Driver | Target | Wall time (loaded) | User time | Peak RSS (KiB) | Outcome |
|---|---|---:|---:|---:|---|
| `ccbd03707` | W1, producer | 1:07.92 | 60.44 s | 5,544,020 | Published the input |
| `ccbd03707` | C / LLVM | 1:31.96 / 1:29.22 | 79.10 / 75.97 s | 11,195,864 / 11,195,812 | Exit 1 at collection ownership transition 7689 |
| `7e250161a` | C / LLVM | 1:13.28 / 1:13.59 | 68.47 / 68.82 s | 5,367,444 / 5,367,316 | Same stop |
| `e5aebda2a` | C / LLVM | 0:57.08 / 0:57.83 | 54.07 / 54.05 s | 3,260,692 / 3,260,756 | Same stop |
| `f2fbd4d75` | C, two runs | 0:56.75 / 0:56.73 | 55.14 / 54.66 s | 3,261,556 / 3,260,916 | Same stop; base `535f7d1c8` 54.73 / 54.33 s, 3,260,396 / 3,260,084 KiB, alternating. About 1 MB above base, holder not identified |
| `101942109` | C, four runs | 1:08.17 / 1:06.75 / 1:06.17 / 1:05.99 | mean 62.70 s | 3,261,136 to 3,261,472 | Same stop; base `535f7d1c8` mean 62.57 s, 3,260,124 to 3,260,532 KiB, alternating in a slower session |

Runs: [input](../evidence/2026-12-09_fixed_drv2_input_regenerated.md), [round 1](../evidence/2026-12-09_drv2_builtin_table_and_immediate_dominators.md), [round 2](../evidence/2026-12-09_drv2_per_lookup_allocations.md) (base `2ea719b44`: 5,368,272 KiB, 55.95 s), [`f2fbd4d75` and `101942109`](../evidence/2026-12-09_general_route_record_walks_and_binding_local_refs.md).
The stop never moved: at 3.1 GiB memory no longer stops the run, the refusal does. Graph planning holds the peak (1.75 to 3.11 GiB); the driver's own emitted C releases almost no Arrays. Rounds follow the [time and memory decision](../decisions/2026-12-09_compile_time_and_memory_together.md). Old-input stops (`ab7d3d61…`, last 7564) are not compared.

## Default-route parity

2,746-program sweep on `101942109` ([run](../evidence/2026-12-09_general_route_record_walks_and_binding_local_refs.md)).
Columns cover the 2,028 programs the 2026-11-24 native rows admit.

| Target | Runtime equal | Refused by self-host | Other output | Admitted though native refuses |
|---|---:|---:|---:|---:|
| Default C | 1,531 | 494 | 3 | 74 |
| Default LLVM | 1,091 | 937 | 0 | 42 |

`array_destructure.pgy` (LLVM, last column) is a stale native row.
`direct_mir_*` sources: 734 files, 67,875 lines.

## Self-host compile

Installed driver compiling the compiler, one same-session pair per row: same MIR and C, peak RSS within 0.9% (rounds [2](../evidence/2026-12-08_selfhost_compile_repeated_work.md), [3](../evidence/2026-12-08_selfhost_call_identity_index.md), [4 and 5](../evidence/2026-12-09_selfhost_sealed_lookups_and_subtree_ranges.md), [6](../evidence/2026-12-09_selfhost_collection_scan_reuse.md), [7](../evidence/2026-12-09_selfhost_collection_ordered_lookups.md)). From round 7 the row is the mean of two pairs and peak RSS may not rise.
Ratio: (W1 + W2 + clang on the emitted C) / clang, new driver, by wall time and, from round 7, by CPU time (user + system) in parentheses. clang 18.1.3 on that C: through round 6, -O2 108.96 s, -O0 18.15 s (round 3); from round 7, C `765d3bcd…`, -O2 92.24 s wall / 92.40 s CPU, -O0 12.51 / 12.78 s ([S3](../evidence/2026-12-09_selfhost_compile_stage_split.md)), and W1 reads the `ccbd03707` tree. Load moves the ratio between rows more than a round does: round 5's driver gave 3.12 in its own session and 2.85 in round 6's. V1 target: 1.1 at -O2.

| Change | W1: source to MIR | W2: MIR to C | Ratio, -O2 / -O0 |
|---|---:|---:|---:|
| `e70595142` → `cc703bbb3` | 2:05.03 → 1:35.03 | 3:23.11 → 2:41.74 | 3.36 / 15.15 |
| `6e67ed3ba` → `179a14de5` | 1:40.54 → 1:49.05 | 3:08.69 → 2:14.14 | 3.23 / 14.40 |
| `179a14de5` → `8611badb4` | 1:49.05 → 1:44.53 | 2:14.14 → 2:06.62 | 3.12 / 13.74 |
| `8611badb4` → `58bcc68b9` | 1:26.30 → 1:24.38 | 1:55.48 → 1:52.35 | 2.81 / 11.84 |
| `ccbd03707` → `00fef5ec3` | 1:05.73 → 0:58.87 | 1:39.50 → 1:33.93 | 2.66 / 13.21 (2.69 / 13.19) |

## Corpus re-baseline

On 2026-12-05 the list was rebuilt from `git ls-files` at `b06b11a85`:
2,754 programs, 8 more than 2026-11-24. The native LLVM oracle from
`6d64455d5` admits 2,035 and refuses 719. A failed link deletes the shared
runtime object and breaks the links beside it on a cold cache; the five
examples the 2026-11-24 rows refuse fit that cause. Three `qubit` examples
vary per run. The sweeps above use the 2026-11-24 rows; next: `native_v2.tsv`.
