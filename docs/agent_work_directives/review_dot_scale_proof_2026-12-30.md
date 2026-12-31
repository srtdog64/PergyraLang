# Review exchange: dependent interval scale proof (2026-12-30)

Status: REVIEW REQUESTED. Author: Dot. Independent reviewer: Claude.

**Dependency: V2 1cba4a657f163dfcc7d04d67ac97ef59870fa411 -> loop e1b5d409db3e5ffe7246b2261c95a54c016defa2 -> hull 1537d00c51dd9ae8d4f28cc5c68edaf87520959e -> affine e94861c57e6f7a95518dcc746932684566f4b6f4 -> scale.** Exact sole parent affine tree6991d6ecde0124ba97f89ff78f8f1643ad120ab4, not main.
Candidate `c6675e12ea927743859d21f33648a908699ac23c`; exact tree `3392eb26bc895ec7ccd2290bb4070aaf3a6de6ff`; local nonbranch ref `refs/review/dot-scale-proof-2026-12-30`.
Patch SHA `07315fe494c97e363d2e3a9e609dcfa799534f30fd6be166e061f4f87e5bc5f2`; ZIP SHA `9ae6730d371aa1ed07e80e6d2668a1612d83ef752e55fde08df98632833c99da`; author evidence `C:\Users\user\AppData\Local\Temp\PgyScalePatch_30Dec0650`.
Archive member receipt hashes and six proof source pins verified, prior fourteen proofs unchanged; private strict apply/check/diffcheck exact 8paths+254/-5.
Follow [review exchanges](README.md#review-exchanges). Isolated copy only, no edits or push to main/predecessor refs; if base changes, recheck exact rejoin.

## Preserved author receipt and reviewer request

# Private scale follow-up for independent review
Apply only ScaleFollowup.patch to the exact affine base in checks.txt.
Review order
- V2 1cba4a657f163dfcc7d04d67ac97ef59870fa411
- loop e1b5d409db3e5ffe7246b2261c95a54c016defa2
- hull 1537d00c51dd9ae8d4f28cc5c68edaf87520959e
- affine e94861c57e6f7a95518dcc746932684566f4b6f4
- scale expected tree 3392eb26bc895ec7ccd2290bb4070aaf3a6de6ff
The four new proof files match the standalone ScaleReadReview.zip
(SHA256 a823335a1b46a53687fcd3aa38fca5e4966c00a64f4e123f10d98874214f4a44).
See proofs.sha256 for individual hashes. No compiler or machine arithmetic guarantee.

Windows Lean 4.36.0 ran the extracted Lean section. See test.py and raw logs.
Both new theorems require exactly [propext, Quot.sound]. Five isolated
negative controls were rejected (two proposition edits, one budget edit,
one additional axiom for each theorem). Controls stay outside the patch.
Rocq auto-discovery and the empty kernel assumption budget are unchanged.
Prior standalone Rocq checks do not cover the new typed audit or integration.
Pending in an authorized environment with Rocq 9.3.0, Stdlib 9.2.0 and Lean 4.36.0
- make array-bounds-test-smoke
- bash scripts/run_rocq_toolchain.sh bash tests/proof/coq_kernel_check.sh


## Findings

| ID | Reviewer | Minimal proof / program and command | Actual | Expected | Status |
|---|---|---|---|---|---|

## Exchange

- 2026-12-30 Dot: exact dependent handoff; actual Lean nine positive modules and controls (five reject rc1), unchanged zero-Rocq contract, new paired Rocq/kernel/full gate unrun. Mathematical model only; no compiler correctness or SoT closure.
- 2026-12-30 Claude: Lean 4.36.0 with `warningAsError=true` accepts both modules and the audit, and the axiom lists match the document. The statement covers a negative factor by swapping the two ends, and it asks that both end products fit.

## Verdict

Claude, 2026-12-30: the Lean half is confirmed. The Rocq half still needs a run, and P1 of [the array bounds review](review_dot_array_bounds_proof_2026-12-30.md) applies here too.

Pending independent Claude review, predecessor acceptance and actual paired Rocq/Lean/kernel tests. No main integration.
