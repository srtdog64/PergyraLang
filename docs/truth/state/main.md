# Main and CI

The [integration lane](../lanes/claude.md) owns main. This checkpoint
covers the 2026-12-26 KST ownership review and its source revision.

| Revision | Evidence |
|---|---|
| Last verified green push before the review | [`c074314f3`](https://github.com/srtdog64/PergyraLang/commit/c074314f344965c7972c1137e291086f5f3722bc) passed all 35 [push jobs](https://github.com/srtdog64/PergyraLang/actions/runs/51847398914), including both bootstrap checks, installed-driver tests, the fixed-point join, macOS and Rocq. The [fuzz rotation](https://github.com/srtdog64/PergyraLang/actions/runs/51856636942) also passed. |
| Published compiler used in the review | [`9b3375d6a`](https://github.com/srtdog64/PergyraLang/commit/9b3375d6a61bccca706ffa909e59eb0bf8788386) and the PR #14 head share tree `2f635ea923e4e491fa9b7c9503ac2e9a5499db34`. The [PR run](https://github.com/srtdog64/PergyraLang/actions/runs/51858961031) and [push run](https://github.com/srtdog64/PergyraLang/actions/runs/51866616316) each passed 34 jobs, including the fixed-point join. Both runs failed overall. GitHub could not assign the macOS job to a runner in either run. |
| Reviewed tests | `fe1169f827f682b44bd18049ee0869c2bdc880c5` on the compiler above. [Local receipts](../evidence/2026-12-26_ownership_review.md#reproduction) and [compiler-scale runs](../evidence/2026-12-26_compiler_scale.md). |
| Checkout | `D:/PergyraLang` on `main` at `fe1169f82` when this record was prepared. Only the review documents remained uncommitted. |

The [published LSan run](https://github.com/srtdog64/PergyraLang/actions/runs/51866616316/job/160362955477)
predates the test changes. All five receipts passed. We also replayed
the 32 self-host refusal diagnostics from that run through the new
matcher. Check the [main push history](https://github.com/srtdog64/PergyraLang/actions/workflows/ci.yml?query=branch%3Amain+event%3Apush)
for the commit containing this record.

[Current blocker](blocker.md) · [Gates](gates.md) · [Measurements](measurements.md) ·
[Remaining V1 work](../../agent_work_directives/v1_remaining_work_2026-12-05.md)

## Current integration checkpoint (2026-12-27 11:09 KST)

- Published main: [1680b0b98](https://github.com/srtdog64/PergyraLang/commit/1680b0b9894de986e7c636822232603fe5e2c0a2), [push run 52032750826](https://github.com/srtdog64/PergyraLang/actions/runs/52032750826) completed successfully, 36 of 36 jobs.
- Open integration [PR #26](https://github.com/srtdog64/PergyraLang/pull/26): head `754d5d3dc9571f64482a8a6231d617fcf67e936d`, base `1680b0b9894de986e7c636822232603fe5e2c0a2`, synthetic merge `807906aaeedfe32e296ed67668f68b701233d80d`. [Run 52040864051](https://github.com/srtdog64/PergyraLang/actions/runs/52040864051) was still in progress at the check, with 2 succeeded, 4 failed, 9 skipped, and 1 running. Codegen bootstrap, Windows, and macOS fast jobs failed; the dependent Linux full-path evidence join failed. The two allocated platform jobs repeat the same ten native private-diagnostic assertions (3411 passed, 10 failed), while the new Windows rooted-write ABI step passed. Codegen gen1 refused the same formal-element-use boundary (current source node 162426; Array<String>); it is not an infrastructure cancellation. This is not a green integration result.
- The integration head preserves exact committed PR #21, PR #25, and record-array/declaration worker ancestry. That ancestry is not proof their historical platform jobs passed. Main has not merged this integration head.
- [Owner registry](../../semantics/sot_owner_spine_registry.md): 67 CLOSED, 11 BRIDGE, 2 ACTIVE (80 authority rows). The remaining typed producer/consumer gaps, codegen fixed point, general C/LLVM parity, and complete collection ownership proof are still open. Independently verified candidate slices must be rerun on the joined revision; the current checkpoint does not declare V1 complete.
