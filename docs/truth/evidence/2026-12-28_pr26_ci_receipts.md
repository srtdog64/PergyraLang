# CI receipts of PR #26 · 2026-12-27 to 2026-12-28

These checkpoints were written while
[PR #26](https://github.com/srtdog64/PergyraLang/pull/26) was open. They
stood in the state files for the main branch, the blocker and the
measurements, and are kept here as written.

## Current integration checkpoint (2026-12-27 11:09 KST)

- Published main: [1680b0b98](https://github.com/srtdog64/PergyraLang/commit/1680b0b9894de986e7c636822232603fe5e2c0a2), [push run 52032750826](https://github.com/srtdog64/PergyraLang/actions/runs/52032750826) completed successfully, 36 of 36 jobs.
- Open integration [PR #26](https://github.com/srtdog64/PergyraLang/pull/26): head `754d5d3dc9571f64482a8a6231d617fcf67e936d`, base `1680b0b9894de986e7c636822232603fe5e2c0a2`, synthetic merge `807906aaeedfe32e296ed67668f68b701233d80d`. [Run 52040864051](https://github.com/srtdog64/PergyraLang/actions/runs/52040864051) was still in progress at the check, with 2 succeeded, 4 failed, 9 skipped, and 1 running. Codegen bootstrap, Windows, and macOS fast jobs failed; the dependent Linux full-path evidence join failed. The two allocated platform jobs repeat the same ten native private-diagnostic assertions (3411 passed, 10 failed), while the new Windows rooted-write ABI step passed. Codegen gen1 refused the same formal-element-use boundary (current source node 162426; Array<String>); it is not an infrastructure cancellation. This is not a green integration result.
- The integration head preserves exact committed PR #21, PR #25, and record-array/declaration worker ancestry. That ancestry is not proof their historical platform jobs passed. Main has not merged this integration head.
- [Owner registry](../../semantics/sot_owner_spine_registry.md): 67 CLOSED, 11 BRIDGE, 2 ACTIVE (80 authority rows). The remaining typed producer/consumer gaps, codegen fixed point, general C/LLVM parity, and complete collection ownership proof are still open. Independently verified candidate slices must be rerun on the joined revision; the current checkpoint does not declare V1 complete.

## Current integration checkpoint (2026-12-28 16:00 KST)

This dated observation supersedes the earlier checkpoint for current status only.

- Published main: [f19f4637](https://github.com/srtdog64/PergyraLang/commit/f19f4637d16188c93df85f6e5cfc88c9e5b55533). [Push run 52179275160](https://github.com/srtdog64/PergyraLang/actions/runs/52179275160), attempt 2, completed successfully, including macOS.
- Open [PR #26](https://github.com/srtdog64/PergyraLang/pull/26): head `e96b5205e4ae10a438a075383a419b2e35dc029e`, base `f19f4637d16188c93df85f6e5cfc88c9e5b55533`, synthetic merge `74df547df17b1b288ee19b46d3dd61481e021868`. [Run 52238202134](https://github.com/srtdog64/PergyraLang/actions/runs/52238202134) was still in progress: 28 succeeded, 7 running, zero failures observed. Codegen bootstrap, Windows, macOS, Rocq, integrated toolchain, 20 backend comparisons and algorithm ownership LSan passed. Installed source, preparation, contracts-a, gates, native oracle, sanitizer and final Linux jobs were still running. This is not a completed green result.
- Previous PR head `9cc6d69f406d8fa85571ad893fba351fcfaf85ea`, [run 52227333996](https://github.com/srtdog64/PergyraLang/actions/runs/52227333996), completed with 31 successes, 5 failures and 1 skipped job. Both installed source routes passed; a separate typed action emission, ownership preparation, contracts aggregate, gates and final Linux still failed. The fixed-point join was skipped. See [blocker](#failing-jobs-on-the-previous-head-2026-12-28-1600-kst) and [measurements](#installed-source-ci-receipts-2026-12-28).
- The [owner registry](../../semantics/sot_owner_spine_registry.md) still has 67 CLOSED, 11 BRIDGE, 2 ACTIVE (80 authorities); the static authority-edge check reports 146 derived carriers. No authority is promoted here. Main has not merged PR #26. V1, complete parity and the latest fixed-point join remain unverified.

## Failing jobs on the previous head (2026-12-28 16:00 KST)

The earlier source-OOM observation is historical, not the current installed
source failure. On previous head `9cc6d69f406d8fa85571ad893fba351fcfaf85ea`,
[installed-source job 161522803849](https://github.com/srtdog64/PergyraLang/actions/runs/52227333996/job/161522803849)
verified both source routes within the existing process boundary. A separate
source-C stdout manifest action failed at definition-projection for
`dev: DeviceSlot<Int>`; its diagnostic is not an LLVM OOM.

The same revision had these separately observed blockers:

- [Preparation 161522803852](https://github.com/srtdog64/PergyraLang/actions/runs/52227333996/job/161522803852):
  a compound-array negative unexpectedly emitted C (rc 0, 3,802-byte
  artifact, one free-matching line and zero retire-matching lines). This is
  a failed refusal oracle, not evidence of an executed invalid free.
  The enum provenance gate reached a Python StopIteration after the prior
  code-generation refusal disappeared; the full gate did not pass.
- [Gates 161522803862](https://github.com/srtdog64/PergyraLang/actions/runs/52227333996/job/161522803862):
  six of 69 steps failed. The first admitted growth metamorphic case
  exposed 19 bytes in two allocations under native-C LSan. Later
  backend legs were not reached. Source-C and MIR-C differ;
  the observed direct-substitution decline is
  `declared-current-formal-missing`. Other failures include builtin
  admission and malformed structured diagnostics.
- [Final Linux 161524143076](https://github.com/srtdog64/PergyraLang/actions/runs/52227333996/job/161524143076):
  18 of 149 steps failed. A newly reported readonly-map fact-phase unit
  failure had no specific assertion in its published log. The prior 17
  targets remained red, including list element admission, region
  cleanup verification, repeated storage growth, declaration/receiver
  identity, and general value/type/operation coverage.

The subsequent PR head and its ongoing jobs are recorded in
[main](#current-integration-checkpoint-2026-12-28-1600-kst).
Source-only repair and diagnostic candidates must retain existing refusal
oracles and be tested by their actual compiler/runtime consumer before
changing the registry. Current formal, scheduler, ownership, C/LLVM
generality and frozen DRV-2 closure are separate obligations. A passed
installed source pair alone does not close V1.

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
[16:00 checkpoint](#current-integration-checkpoint-2026-12-28-1600-kst).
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
