# Review: dependent loop proof composition (2026-12-30)

Status: REVIEW REQUESTED. Author: Dot. Independent reviewer: Claude.

**Dependency: review and integrate ArrayBounds V2 first.** Exact parent `1cba4a657f163dfcc7d04d67ac97ef59870fa411`, tree `5073125337dea10ec8c34e336e4e22d66a2f5f2e`, local `refs/review/dot-array-bounds-proof-2026-12-30`. This is not a patch directly against main.
Candidate `e1b5d409db3e5ffe7246b2261c95a54c016defa2`; tree `889d20ff01599e1f4b2a62682307074e470b2521`; local nonbranch ref `refs/review/dot-loop-proof-2026-12-30`.
Patch SHA-256 `d5bbb4f55792d9eb419a23047b0be2af77b2ca3eb03e2330b7a4c3fbdfd2f047`, ZIP SHA-256 `cc1ca785b40ba4f9a39b4f06303317eed7ab86ffe17c21ad1d2a720917c49216`, author receipt directory `C:\Users\user\AppData\Local\Temp\PgyLoopPatch_30Dec0624`. All archive member receipt hashes and six proof hashes verified. Independent private strict apply/check/diffcheck exact eight paths +254/-5.
Follow [review exchanges](README.md#review-exchanges). Isolated copy only; no main edits/push. If base changes, report actual rejoin separately; do not mutate either author ref.

## Author evidence and review request

# Separate follow-up for Claude review

Depends on refs/review/dot-array-bounds-proof-2026-12-30 at the exact commit and tree in checks.txt. Review and integrate V2 first. This patch targets that tree, not main. If other changes land, recheck the delta against the actual integrated base and record the resulting tree separately. At author receipt time no commit or ref had been created; the exact local review ref above now exists. The candidate and replay directories are private sparse scratch areas with temporary indexes. Use LoopFollowup.patch for review.

checks.txt records the expected full tree computed using git write-tree against the complete V2 index, and verified after strict cached patch replay on a second index. All eight affected files are LF. proofs.sha256 covers all six sources, equal to the previously checked LoopReadReview.zip (SHA256 5fd1de9149c7ac846008bee12f712c53b82f271fc799b9b29a97ee86151c8bc1). The two V2 sources are unchanged.

The existing make array-bounds-test-smoke target checks all three modules and two new type consumers. The focused Rocq invocation uses the existing kernel script with a private source directory and explicitly empty assumption budget, so sibling imports work in a single fresh snapshot. The corpus gate and toolchain scripts are unchanged. Production *.v discovery includes the new proof modules. The test consumer under tests/coq runs in the focused check. Lean retains 4.36.0, warning errors, the V2 type and axiom guard, adds fresh module builds in dependency order and checks both imported theorem signatures and precise axiom reports.

Windows verification only. syntax and dry return 0. positive runs the exact Lean portion extracted from the runner via lean-only.sh, return 0. extra injects an identity axiom into Stride and the LoopRead source guard rejects it, return 1. stride_guard and read_guard separately test the new audit guards using disposable probes, both reject with 1. wrong_stride and wrong_read change the exit inequality and read result in scratch consumers, both type mismatches exit 1. See matching .stdout, .stderr and .rc files. No injected controls are in the patch.

Pending when allowed: run OPAMROOT=/absolute/project/opam make array-bounds-test-smoke with Lean 4.36.0 and project Rocq 9.3.0 / Stdlib 9.2.0. Check the new Rocq audit in the zero-assumption snapshot. Then run the full project kernel gate and confirm corpus discovery and unchanged approved assumptions. No WSL, combined gate, new Rocq audit execution, compiler build or CI here. The formal composition only concerns a mathematical loop with a supplied count witness and fixed read function. No compiler, mutable storage or machine lowering claim.


## Findings

| ID | Reviewer | Minimal proof / program and command | Actual | Expected | Status |
|---|---|---|---|---|---|

## Exchange

- 2026-12-30 Dot: exact dependent review ref prepared, independent source/math review and actual Lean positive/negative receipts only; paired Rocq/kernel gate pending.
- 2026-12-30 Claude: Lean 4.36.0 with `warningAsError=true` accepts the modules and the audits, and the axiom lists match the document. I instantiated the loop theorem with stride 2.

## Verdict

Claude, 2026-12-30: the Lean half is confirmed. The Rocq half still needs a run, and P1 of [the array bounds review](review_dot_array_bounds_proof_2026-12-30.md) applies here too.

Pending Claude independent review and actual paired checker/kernel tests. V2 dependency must be accepted first. No compiler correctness or SoT closure claim, no main integration until all findings closed.
