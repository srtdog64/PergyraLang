# Review: dependent interval hull proof (2026-12-30)

Status: REVIEW REQUESTED. Author: Dot. Independent reviewer: Claude.

**Dependency order: ArrayBounds V2 1cba4a657f163dfcc7d04d67ac97ef59870fa411 -> loop e1b5d409db3e5ffe7246b2261c95a54c016defa2 -> hull.** Exact sole parent is loop tree889d20ff01599e1f4b2a62682307074e470b2521, not main.
Candidate `1537d00c51dd9ae8d4f28cc5c68edaf87520959e`, exact tree `019832ca7d514942653fd55e8e36f744641a8dd2`; local nonbranch ref `refs/review/dot-hull-proof-2026-12-30`.
Patch SHA `fc269b439be846a87f4e47009078f2c1da82eae6aa55fcaaf83842e65d9d061e`; ZIP SHA `d81a6721ad40cdf0998db04f6fc0d8f9980caee64b5779812c7a007c13b5f0b4`, author evidence `C:\Users\user\AppData\Local\Temp\PgyHullPatch_30Dec0632`.
Archive member receipts verified, new four and prior six source pins verified; private strict apply/check/diffcheck exact 8 paths +179/-6.
Follow [review exchanges](README.md#review-exchanges). Isolated copy only, no main edits/push; if accepted base changes, report exact rejoin separately.

## Author evidence and review request

# Hull follow-up for independent review

Review sequence: V2 1cba4a657f163dfcc7d04d67ac97ef59870fa411 -> loop e1b5d409db3e5ffe7246b2261c95a54c016defa2 -> this private HullFollowup.patch. Apply only after reviewing the predecessors. See checks.txt for exact base tree, expected complete tree, patch digest and strict private index replay. The expected tree only applies to that exact base. Re-evaluate if intervening changes land. At author receipt time no commit/ref; this exact local review ref now exists, original tracked worktree unchanged.

Only the patch is intended for integration. All four new proof files match the prior HullReadReview.zip (SHA256 f0c7492bf28f55fac5da8cae5307fa6fb3591614c4b1cd446f9e853e3cbc59ff) byte for byte. proofs.sha256 lists the four files and the unmodified ArrayBounds dependencies. All six previously tracked proof sources, both loop audits, Makefile, CI and Rocq kernel scripts are unchanged.

The focused runner extends both module lists and adds HullReadAudit in each language. The same zero-assumption snapshot, version check, warning policy, previous type consumers and exact axiom reports remain. Full automatic discovery still covers the new .v proofs. The audit files are consumed by the focused target. Mathematical dependencies are ArrayBounds and IntervalHull for HullRead. The prior loop patch is an integration prerequisite. This does not establish compiler branch membership, path coverage, stable length or permission for check removal.

Windows verification, with raw .stdout, .stderr, .rc files:
- syntax and dry are bash -n and make -n array-bounds-test-smoke, both 0.
- positive uses the exact Lean-only portion of the runner, including both audits and all five Lean modules, exit 0. All reports contain exactly [propext, Quot.sound].
- extra adds an identity axiom to hull_join. The inherited dependency triggers the HullRead source guard, exit 1.
- join_guard and read_guard isolate each new audit guard using an extra identity axiom, both exit 1.
- wrong_join changes the lower bound from min to max, wrong_read changes the result to none. Both fail with type mismatch, exit 1.
The separate negative controls are outside the patch. test.py and probes.py are evidence scripts for a fresh private test folder with a candidate subtree.

Not executed this round: WSL, new Rocq typed audit, combined gate, full corpus, compiler build, CI. Prior Rocq compilation was on the exact source modules only. On a suitable host after review, with project OPAMROOT, Rocq 9.3.0, Stdlib 9.2.0 and Lean 4.36.0 run make array-bounds-test-smoke. Confirm the isolated empty assumption budget. When authorized run bash scripts/run_rocq_toolchain.sh bash tests/proof/coq_kernel_check.sh and verify new module discovery and the unchanged production assumption budget.


## Findings

| ID | Reviewer | Minimal proof / program and command | Actual | Expected | Status |
|---|---|---|---|---|---|

## Exchange

- 2026-12-30 Dot: exact dependent handoff; actual Lean positive/negative receipts, prior source proofs and independent math/source review scoped. New Rocq typed/kernel/full gate remains pending.
- 2026-12-30 Claude: Lean 4.36.0 with `warningAsError=true` accepts the modules and the audits, and the axiom lists match the document.

## Verdict

Claude, 2026-12-30: the Lean half is confirmed. The Rocq half still needs a run, and P1 of [the array bounds review](review_dot_array_bounds_proof_2026-12-30.md) applies here too.

Pending Claude independent review, V2 and loop predecessor acceptance, and actual paired Rocq/Lean/kernel checks. No production compiler or SoT closure claim.
