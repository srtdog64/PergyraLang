# Measurements

Owner: Claude lane (GPT root lane's work since 2026-11-19).
Checked 2026-12-11 KST. Each run records its own source and executable.

## Fixed DRV-2

Since 2026-12-10 the fixed input is 376,606,235 bytes, SHA-256
`c5cfa16b7bf9b8185b49bc464aaf4aa9b9c7ea37389ff9f3bf863ddd351f29a6`,
published at `a1608bfb3` ([decision](../decisions/2026-12-10_fixed_drv2_input_carries_local_refs.md)).
Every run keeps a 14 GiB address-space limit and 1,800 s per target.

| Driver | Target | Wall time | User time | Peak RSS (KiB) | Outcome |
|---|---|---:|---:|---:|---|
| `a1608bfb3` | W1, producer | 0:58.22 | 53.00 s | 5,446,636 | Published the input |
| `a1608bfb3` | C / LLVM | 1:05.55 / 1:09.94 | 63.84 / 64.10 s | 3,273,852 / 3,273,692 | Exit 1 at collection ownership transition 7703, `DirectMirScalarProgramAppendExpression` |
| `f54450204` | C / LLVM | | 29.01 / 29.21 s | 2,663,384 / – | The same stop ([slice 4](../evidence/2026-12-10_scoped_reuse_slice_4.md); `34a326da5` in the same session: 37.08 / 40.45 s) |
| `492c18d37` | C | | 25.17 s | 2,967,704 | Passes 7703 and stops at `Clone(source_c)` in `CompileSourceToC`, about 1,140 routines later ([run](../evidence/2026-12-10_wrapped_array_returns_and_declared_option_locals.md)) |
| `99e84d553` | C / LLVM | 32.71 / 34.49 s | 30.42 / 32.25 s | 2,992,568 / 2,992,744 | Exit 1 at Intent LocalRefs in `CompilePergyraCArtifact`, row 8890 ([run](../evidence/2026-12-11_clone_caller_and_native_oracle.md)) |
| `2173001e5` | C / LLVM | 27.02 / 27.32–27.43 s | 24.23 / 24.37–24.75 s | 2,991,268 / 2,990,532–2,990,724 | Same Intent LocalRef refusal. Paired C base 28.67 s, two paired LLVM runs near 27 s ([run](../evidence/2026-12-11_direct_mir_local_ref_lane_scan.md)) |

[Run](../evidence/2026-12-10_fixed_drv2_input_regenerated_at_a1608bfb3.md). On the previous input `c235d085…` the same routine was 7689; DRV-2
rounds 1 and 2 took its C run from 79.10 s user and 10.7 GiB to 54 to 63 s and 3.1 GiB
([round 1](../evidence/2026-12-09_drv2_builtin_table_and_immediate_dominators.md), [round 2](../evidence/2026-12-09_drv2_per_lookup_allocations.md)).
The refusal occurs within the memory limit. Graph planning holds the peak (1.75 to 3.11 GiB); the driver's own emitted C releases almost no Arrays. Stops on older inputs are kept separate. The [ordinary-mode retest](../evidence/2026-12-11_scoped_reuse_ordinary_mode_followup.md) measured 75.20 seconds before the logical-record verification patch and 74.64 seconds after, with byte-identical output.

## Default-route parity

2,746-program sweep on `c8f70406d` ([run](../evidence/2026-12-10_wrapped_array_returns_and_declared_option_locals.md)).
Columns cover the 2,028 programs the 2026-11-24 native rows admit.

| Target | Runtime equal | Refused by self-host | Other output | Admitted though native refuses |
|---|---:|---:|---:|---:|
| Default C | 1,531 | 494 | 3 | 74 |
| Default LLVM | 1,093 | 935 | 0 | 42 |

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
