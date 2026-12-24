# Measurements

Owner: Claude lane (GPT root lane's work since 2026-11-19).
Checked 2026-12-24 KST. Each run records its own source and executable.

## Fixed DRV-2

The active input is 377,264,796 bytes, SHA-256 `9d809a103efffbf6c3227fe0a1671e5be73a0a02893a51b58c93a8c01c5cf183`.
It uses the source at `a1608bfb3`, with a 14 GiB address-space limit and
1,800 s per process. [Decision](../decisions/2026-12-17_fixed_drv2_input_owned_string_paths.md)

| Driver | Target | Wall time | User time | Peak RSS (KiB) | Outcome |
|---|---|---:|---:|---:|---|
| `84c72ad9…` (`a68e7127f`), release | W1, producer | 36.72 s | 30.90 s | 3,692,072 | Published the regenerated input; the `d3442084f` driver published it byte-identical in 25.11 s |
| `dea115a8…` (`1c7d88cfc`), release, both targets side by side in one idle session, one run each | C / LLVM | 2:09.26 / 2:11.64 | 121.39 / 121.98 s | 5,398,348 / 7,506,012 | Both emit the program; [record](../evidence/2026-12-23_cell_state_and_try_exits.md#fixed-drv-2) |
| `d36b5b46…` (`2d296c23c`), release, both targets side by side in one idle session, second of two runs | C / LLVM | 2:14.21 / 2:14.87 | 128.15 / 126.99 s | 5,332,308 / 7,658,108 | Both emit the program; [record](../evidence/2026-12-24_tagged_fields_and_array_bounds.md#fixed-drv-2) |
| `9deaf50f…` (`57598a885`), release, both targets side by side in one idle session | C / LLVM | 0:36.23 / 0:38.67 | 34.25 / 35.04 s | 5,328,452 / 7,868,800 | Both emit the program; [record](../evidence/2026-12-24_static_text_and_loans.md#fixed-drv-2) |

Runs on the previous input `3233381a…` ([decision](../decisions/2026-12-12_fixed_drv2_intent_clause_mir.md)): the [12-12 replay](../evidence/2026-12-12_opaque_zone_call_carriage.md) (106.90 / 106.62 s, before the release profile), the test-profile runs for [`375695df…`](../evidence/2026-12-14_queue_and_literal_general_emitter.md#drv-2), the [match guard pairs](../evidence/2026-12-16_match_guard_general_route.md#drv-2), the [lent result pairs](../evidence/2026-12-16_lent_string_result_formals.md#fixed-drv-2), the [12-17 pairs](../evidence/2026-12-17_returned_views_vacant_copies_and_envelope_revert.md#results), the [String result pairs](../evidence/2026-12-16_string_result_provenance_and_allocator_text.md#drv-2) and the [path pairs](../evidence/2026-12-17_string_result_field_paths.md#fixed-drv-2-input-3233381a);
its production is in the [earlier replay](../evidence/2026-12-12_intent_clause_fixed_drv2.md).
The input before it, `c5cfa16b…`, has separate records for
[7703](../evidence/2026-12-10_fixed_drv2_input_regenerated_at_a1608bfb3.md),
[8890](../evidence/2026-12-11_direct_mir_local_ref_lane_scan.md), and
[8891](../evidence/2026-12-11_general_mir_intent_writeback.md).

## Default-route parity

2,746-program sweep on `57598a885` ([run](../evidence/2026-12-24_static_text_and_loans.md#integration)). The rows on `2d296c23c` were C 1,607 / 418 / 3 / 81 and LLVM 1,556 / 471 / 1 / 62 ([run](../evidence/2026-12-24_tagged_fields_and_array_bounds.md#integration)). The rows on `1c7d88cfc` were C 1,571 / 454 / 3 / 81 and LLVM 1,501 / 526 / 1 / 60 ([run](../evidence/2026-12-23_cell_state_and_try_exits.md#integration)). The rows on `87b9d67b1` were C 1,567 / 458 / 3 / 81 and LLVM 1,441 / 586 / 1 / 56 ([run](../evidence/2026-12-23_tagged_option_result.md#integration)). The rows on `00375f52d` were C 1,561 / 464 / 3 / 77 and LLVM 1,399 / 628 / 1 / 51 ([run](../evidence/2026-12-23_compiler_without_manual_releases.md#integration)). The rows on `4060f50bf` were C 1,548 / 477 / 3 / 74 and LLVM 1,295 / 733 / 0 / 45 ([run](../evidence/2026-12-17_returned_views_vacant_copies_and_envelope_revert.md#results)).
Columns cover the 2,028 programs the 2026-11-24 native rows admit.

| Target | Runtime equal | Refused by self-host | Other output | Admitted though native refuses |
|---|---:|---:|---:|---:|
| Default C | 1,615 | 410 | 3 | 83 |
| Default LLVM | 1,562 | 465 | 1 | 62 |

In the last column, `array_destructure.pgy` (LLVM) and `string_utils.pgy` are stale native rows, and two LLVM `_invalid` programs take a copy the self-host lands. `direct_mir_*` sources, general emitter owners included: 745 files, 69,536 lines at `57598a885` (743, 69,319 at `2d296c23c`; 808, 73,956 at `1c7d88cfc`).

## Self-host compile

Installed driver compiling the compiler, one same-session pair per row: same MIR and C, peak RSS within 0.9% (rounds [2](../evidence/2026-12-08_selfhost_compile_repeated_work.md), [3](../evidence/2026-12-08_selfhost_call_identity_index.md), [4 and 5](../evidence/2026-12-09_selfhost_sealed_lookups_and_subtree_ranges.md), [6](../evidence/2026-12-09_selfhost_collection_scan_reuse.md), [7](../evidence/2026-12-09_selfhost_collection_ordered_lookups.md)). From round 7 the row is the mean of two pairs and peak RSS may not rise.
Ratio: (W1 + W2 + clang on the emitted C) / clang, new driver, by wall time and, from round 7, by CPU time (user + system) in parentheses. clang 18.1.3 on that C: through round 6, -O2 108.96 s, -O0 18.15 s (round 3); from round 7, C `765d3bcd…`, -O2 92.24 s wall / 92.40 s CPU, -O0 12.51 / 12.78 s ([S3](../evidence/2026-12-09_selfhost_compile_stage_split.md)), and W1 reads the `ccbd03707` tree. From rounds 8, 10 and 11 ([evidence](../evidence/2026-12-12_selfhost_compile_extents_map_value_arena_refs.md)), W2 reads MIR `fca13cfa…` and clang compiles C `d9104689…`: -O2 120.98 s wall / 121.65 s CPU, -O0 16.31 / 15.61 s; that row is not comparable with the rows above it. The last row ([timing](../evidence/2026-12-13_selfhost_compile_integrated_timing.md)) is one quiet session with release drivers: clang compiles the new C `e5dce2b0…`, -O2 97.64 s / -O0 13.48 s wall, and peak RSS falls 32.5% in W1 and 30.4% in W2. Load moves the ratio between rows more than a round does: round 5's driver gave 3.12 in its own session and 2.85 in round 6's. V1 target: 1.1 at -O2.

| Change | W1: source to MIR | W2: MIR to C | Ratio, -O2 / -O0 |
|---|---:|---:|---:|
| `e70595142` → `cc703bbb3` | 2:05.03 → 1:35.03 | 3:23.11 → 2:41.74 | 3.36 / 15.15 |
| `6e67ed3ba` → `179a14de5` | 1:40.54 → 1:49.05 | 3:08.69 → 2:14.14 | 3.23 / 14.40 |
| `179a14de5` → `8611badb4` | 1:49.05 → 1:44.53 | 2:14.14 → 2:06.62 | 3.12 / 13.74 |
| `8611badb4` → `58bcc68b9` | 1:26.30 → 1:24.38 | 1:55.48 → 1:52.35 | 2.81 / 11.84 |
| `ccbd03707` → `00fef5ec3` | 1:05.73 → 0:58.87 | 1:39.50 → 1:33.93 | 2.66 / 13.21 (2.69 / 13.19) |
| `acaeaf623` → `33aa4950b` | 0:53.95 → 0:45.00 | 1:39.32 → 1:04.34 | 1.90 / 7.70 (1.93 / 8.27) |
| `a2a5165df` → `3e6b21d3f` | 0:47.34 → 0:32.16 | 1:02.13 → 0:36.25 | 1.70 / 6.07 (1.70 / 6.05) |

## Corpus re-baseline

On 2026-12-05 the list was rebuilt from `git ls-files` at `b06b11a85`:
2,754 programs, 8 more than 2026-11-24. The native LLVM oracle from
`6d64455d5` admits 2,035 and refuses 719. A failed link deletes the shared
runtime object and breaks the links beside it on a cold cache; the five
examples the 2026-11-24 rows refuse fit that cause. Three `qubit` examples
vary per run. The sweeps above use the 2026-11-24 rows; next: `native_v2.tsv`.
