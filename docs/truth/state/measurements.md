# Measurements

Owner: Claude lane (GPT root lane's work since 2026-11-19).
Checked 2026-12-28 KST. Each run records its own source and executable.
[Current source and fixed replay](../evidence/2026-12-26_compiler_scale.md) · [Ownership stress](../evidence/2026-12-26_ownership_review.md#stress-measurements) · [CI](main.md)

## Fixed DRV-2 (historical source anchors)

The [fixed input](../decisions/2026-12-17_fixed_drv2_input_owned_string_paths.md) from `a1608bfb3` is 377,264,796 bytes, SHA-256 `9d809a103efffbf6c3227fe0a1671e5be73a0a02893a51b58c93a8c01c5cf183`. Limits per process are 14 GiB and 1,800 seconds.

| Driver | Target | Wall time | User time | Peak RSS (KiB) | Outcome |
|---|---|---:|---:|---:|---|
| `84c72ad9…` (`a68e7127f`), release | W1, producer | 36.72 s | 30.90 s | 3,692,072 | The `d3442084f` driver reproduced the published input byte for byte in 25.11 s. |
| `d36b5b46…` (`2d296c23c`), release, both targets side by side in one idle session, second of two runs | C / LLVM | 2:14.21 / 2:14.87 | 128.15 / 126.99 s | 5,332,308 / 7,658,108 | Both emit the program; [record](../evidence/2026-12-24_tagged_fields_and_array_bounds.md#fixed-drv-2) |
| `9deaf50f…` (`57598a885`), release, both targets side by side in one idle session | C / LLVM | 0:36.23 / 0:38.67 | 34.25 / 35.04 s | 5,328,452 / 7,868,800 | Both emit the program; [record](../evidence/2026-12-24_static_text_and_loans.md#fixed-drv-2) |
| `876a24ad…` (`dd8683aeb`), release, both targets side by side | C / LLVM | 0:41.51 / 0:44.01 | 36.77 / 38.01 s | 5,323,048 / 7,870,492 | Both emit the program; [record](../evidence/2026-12-24_channels_and_parallel.md#fixed-drv-2) |
| `3afb6e74…` (`9b3375d6a`), release driver with tests at `fe1169f82` | C / LLVM | 1:06.77 / 1:14.68 | 48.52 / 48.99 s | 5,293,672 / 7,243,644 | Both emitted. See the [direct source failures](../evidence/2026-12-26_compiler_scale.md#direct-source-requests). |

Runs on the previous input `3233381a…` ([decision](../decisions/2026-12-12_fixed_drv2_intent_clause_mir.md)): the [12-12 replay](../evidence/2026-12-12_opaque_zone_call_carriage.md) (106.90 / 106.62 s, before the release profile), the test-profile runs for [`375695df…`](../evidence/2026-12-14_queue_and_literal_general_emitter.md#drv-2), the [match guard pairs](../evidence/2026-12-16_match_guard_general_route.md#drv-2), the [lent result pairs](../evidence/2026-12-16_lent_string_result_formals.md#fixed-drv-2), the [12-17 pairs](../evidence/2026-12-17_returned_views_vacant_copies_and_envelope_revert.md#results), the [String result pairs](../evidence/2026-12-16_string_result_provenance_and_allocator_text.md#drv-2) and the [path pairs](../evidence/2026-12-17_string_result_field_paths.md#fixed-drv-2-input-3233381a);
its production is in the [earlier replay](../evidence/2026-12-12_intent_clause_fixed_drv2.md).
The input before it, `c5cfa16b…`, has separate records for
[7703](../evidence/2026-12-10_fixed_drv2_input_regenerated_at_a1608bfb3.md),
[8890](../evidence/2026-12-11_direct_mir_local_ref_lane_scan.md), and
[8891](../evidence/2026-12-11_general_mir_intent_writeback.md).

## Default-route parity

2,746-program sweep on `acf012fd0` ([run](../evidence/2026-12-27_growth_after_record.md#integration)). The rows on `41de78aa5` were C 1,672 / 353 / 3 / 63 and LLVM 1,622 / 403 / 3 / 48 ([run](../evidence/2026-12-26_parallel_join_and_caller_storage.md#integration)). The rows on `dd8683aeb` were C 1,655 / 370 / 3 / 87 and LLVM 1,602 / 425 / 1 / 66 ([run](../evidence/2026-12-24_channels_and_parallel.md#integration)). The rows on `57598a885` were C 1,615 / 410 / 3 / 83 and LLVM 1,562 / 465 / 1 / 62 ([run](../evidence/2026-12-24_static_text_and_loans.md#integration)). The rows on `2d296c23c` were C 1,607 / 418 / 3 / 81 and LLVM 1,556 / 471 / 1 / 62 ([run](../evidence/2026-12-24_tagged_fields_and_array_bounds.md#integration)).
Columns cover the 2,028 programs the 2026-11-24 native rows admit.

| Target | Runtime equal | Refused by self-host | Other output | Admitted though native refuses |
|---|---:|---:|---:|---:|
| Default C | 1,672 | 353 | 3 | 63 |
| Default LLVM | 1,622 | 403 | 3 | 48 |

The other output of `panic_stencil_alias.pgy` is a copy the self-host lands. In the last column, `array_destructure.pgy` (LLVM) and `string_utils.pgy` are stale native rows, and two LLVM `_invalid` programs take a copy the self-host lands. `direct_mir_*` sources, general emitter owners included: 782 files, 73,083 lines at `47007573c` (755, 70,422 at `dd8683aeb`; 745, 69,536 at `57598a885`; 808, 73,956 at `1c7d88cfc`).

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

## Installed-source CI receipts (2026-12-28)

These are individual hosted source-request measurements, not repeated
alternating benchmark pairs. The installed driver compiled the compiler's
current source under the same 14 GiB and 1,800 s process limits; they are
distinct from the frozen DRV-2 input measurements above.

| PR head | Installed-source job | C wall / peak RSS (KiB) | LLVM wall / peak RSS (KiB) | Source emission |
|---|---|---:|---:|---|
| `0aac8f85` | [161484046809](https://github.com/srtdog64/PergyraLang/actions/runs/52212961243/job/161484046809) | 67.93 s / 12,468,284 | 70.30 s / 13,574,820 | Both verified |
| `9cc6d69f` | [161522803849](https://github.com/srtdog64/PergyraLang/actions/runs/52227333996/job/161522803849) | 101.91 s / 12,471,060 | 102.35 s / 13,537,384 | Both verified |

Both jobs failed later on the separate `DeviceSlot<Int>` definition-projection
stdout manifest action. The latter job explicitly reports that LLVM source
did not abort under the required process boundary. Peak RSS is not virtual
address-space headroom; no successful-run VmPeak is supplied by these logs.
The `9cc6d69f` raw job log is 40,669 bytes, SHA-256
`10bfdedf9964ee65acc6404c1bcd7c83bce775aeb4359242e7e5a0354969ceb2`.
The new head's installed-source job was still running at the
[16:00 checkpoint](main.md#current-integration-checkpoint-2026-12-28-1600-kst).
Do not infer a speedup or memory closure from these isolated samples.

The 2,746-program parity sweep in this file remains the historical measured
corpus, not a current exhaustive run on PR #26. Its counts must not be
reported as current coverage; a fresh native oracle and matched C/LLVM
execution corpus are still required. The immutable frozen DRV-2 source
anchor also needs its own verified current replay.

## Local abstract task-claim Lean check (2026-12-28, after the 16:00 checkpoint)

The exact [AsyncTaskClaimCore.lean](../../semantics/proofs/AsyncTaskClaimCore.lean)
at PR head `8f19dd43e001c82cc1548b4882054af9bd9526b2` was checked with the
existing Windows Lean 4.36.0 executable (x86_64-w64-windows-gnu, release,
toolchain commit `611c117bfaf7b7ae1cfcf246ce6fba31e8f509e9`).
The proof source is Git blob `a0416ccdf6f463844572db33460579d3ca99ac8a`,
7,650 bytes, SHA-256 `d2b2a827bc5775f97e6d87a07d30660329cbb93691a85ef6042bb2f9c5a30939`.
The executable SHA-256 is
`f567cc855e5f8006f65076bc813711d581edae54f1d1d138462e7114351b532`.

An isolated direct invocation, `lean.exe AsyncTaskClaimCore.lean`, returned
exit code 0 in 29.044 s with empty stdout and stderr. Minimum observed host
free memory was 25.927 GiB; this is not a process peak RSS measurement.
No new installation, WSL action or full repository build was required.

This is actual standalone acceptance of the 13 abstract task claim/lifecycle
theorems, with explicit trusted minted and observed-return premises. It is
not a zero-axiom audit, a registered Lean CI harness result, a proof of
scheduler/atomicity or compiler/runtime refinement, or an execution parity
receipt. The existing Rocq proof corpus has its own separate observed results.
The earlier 16:00 CI checkpoint remains historical; no SoT row is closed by
this local check.

## Terminal integration CI measurement receipt (2026-12-28, 17:50 KST)

At PR head `8f19dd43e001c82cc1548b4882054af9bd9526b2` on main
`f19f4637d16188c93df85f6e5cfc88c9e5b55533`, the authenticated
[PR run 52248476059](https://github.com/srtdog64/PergyraLang/actions/runs/52248476059)
terminated with 30 successful jobs, five failed jobs, one skipped fixed-point
join and one cancelled macOS job (no runner was allocated). Main
[run 52179275160, attempt 2](https://github.com/srtdog64/PergyraLang/actions/runs/52179275160)
was successful. The PR's integrated toolchain, Windows, Rocq, all 20 backend
comparison jobs, algorithm ownership LSan, sanitizers, native oracle and
contracts-a passed; this is not a full green PR.

The installed-source [job 161592689100](https://github.com/srtdog64/PergyraLang/actions/runs/52248476059/job/161592689100)
verified C (92.13 s, peak RSS 12,473,132 KiB) and LLVM (93.08 s, peak RSS
13,540,760 KiB). The job also passed 16 Intent programs with 64 comparisons,
six admitted C/LLVM baselines and 121 refusal checks, then failed the separate
source-C stdout manifest action at `DeviceSlot<Int>` definition projection.
The raw log is 40,667 bytes, SHA-256
`abb1a9612fb5380393ed04a9dca084610afcdc56932ed9438dfaf42028bde172`.
These single hosted samples do not establish a stable speedup or virtual
address-space headroom; they are distinct from the frozen DRV-2 input.

The final [build-linux job 161594780402](https://github.com/srtdog64/PergyraLang/actions/runs/52248476059/job/161594780402)
reported 16/149 failing steps (previous head `e96b5205`: 18/149).
Its region-allocation gate (step 27) passed: seven call-duration concatenations
in two function regions on source C and direct C/LLVM from MIR sites were
freed on every exit including the `?` return and leak-free; 512 region
concatenations took at most eight mallocs on direct C and LLVM, escaping
concatenations stayed on the heap, and three forged sites were refused.
The readonly-map-query gate (step 125) passed its 24 C/LLVM positives,
26 copy-landed admissions, 32 analyze-only negatives and direct fact-phase
unit. Receipt directory: `.tmp/readonly-map-query.7X4ffy`.
Raw build log: 3,103,384 bytes, SHA-256
`6c7e216c22cca45da1c4368e08167fd08f8fbeff6cdf4671b17fdd901e3c6ea3`.

The separate [gates job 161592689209](https://github.com/srtdog64/PergyraLang/actions/runs/52248476059/job/161592689209)
still failed 6/69 steps (4, 10, 18, 32, 33, 68): builtin coverage, native
Grow-prefix C leakage (19 bytes in two allocations), malformed slot
diagnostic receipts, and source-C/MIR-C byte mismatch. Preparation failed
the enum provenance fixture's initial-constructor selection; tagged ordinal
admission/refusal passed. Neither historical corpus coverage nor any SoT
authority closure is inferred from this checkpoint.
