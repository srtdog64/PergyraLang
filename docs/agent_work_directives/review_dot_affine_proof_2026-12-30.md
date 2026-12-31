# Review exchange: dependent affine proof (2026-12-30)

Status: REVIEW REQUESTED. Author: Dot. Independent reviewer: Claude.

**Dependency: V2 1cba4a657f163dfcc7d04d67ac97ef59870fa411 -> loop e1b5d409db3e5ffe7246b2261c95a54c016defa2 -> hull 1537d00c51dd9ae8d4f28cc5c68edaf87520959e -> affine.** Exact sole parent hull tree019832ca7d514942653fd55e8e36f744641a8dd2, not main.
Candidate `e94861c57e6f7a95518dcc746932684566f4b6f4`; exact tree `6991d6ecde0124ba97f89ff78f8f1643ad120ab4`; local nonbranch ref `refs/review/dot-affine-proof-2026-12-30`.
Patch SHA `f0114c1245f5736671aba470337dc3c94c14153cdf32eb271b697a64336ec17a`; ZIP SHA `91fa9f1859754269aa8c894f5356d00723a7af680a2a70ddf15ddca267532a80`; author evidence `C:\Users\user\AppData\Local\Temp\PgyAffinePatch_30Dec0640`.
Archive member receipt hashes, six proof pins and prior ten sources preserved; strict private apply/check/diffcheck exact 8paths+199/-11.
Follow [review exchanges](README.md#review-exchanges). Isolated copy only, no edits or push to main or previous author refs; if base changes, report exact rejoin separately.

## Preserved author evidence and reviewer request

# Private affine review after the hull candidate

Review order and checked ancestry:
V2 1cba4a657f163dfcc7d04d67ac97ef59870fa411
Loop e1b5d409db3e5ffe7246b2261c95a54c016defa2
Hull 1537d00c51dd9ae8d4f28cc5c68edaf87520959e
AffineFollowup.patch, private only. checks.txt records base and expected full Git tree, patch SHA256, strict apply, diff --cached --check, reverse check and replay on a second independent index. The expected tree is valid only on this base. Recheck any drift after earlier reviews and integration.

Only AffineFollowup.patch is intended for integration. proofs.sha256 contains the hashes of V2 ArrayBounds and the four added sources compared byte-for-byte to AffineReadReview.zip (e532d8c649921701c2f6dfdc1db01d08f08da53187c07cd72ea13a9f52c7ee6f). No change to earlier proof sources or audits. The dedicated target adds AffineShift then AffineRead and the new typed consumers. The focused kernel snapshot keeps zero assumptions. The production kernel script and automatic discovery of *.v, Makefile and CI are unchanged.

Windows verification with raw stdout, stderr and rc records:
- syntax (bash -n) and dry (make -n) returned 0.
- positive (Lean-only section of the actual runner) returned 0 for all seven modules and all three audit files on Lean 4.36.0. AffineShift requires exactly [propext], AffineRead and the five earlier theorems exactly [propext, Quot.sound].
- extra adds an identity axiom to affine_shift. The inherited dependency trips the AffineRead guard. shift_guard and read_guard exercise both new audit guards individually. All three returned 1.
- wrong_shift changes the signed endpoint condition. wrong_read replaces the expected value with none. Both returned 1 for type mismatch.
- wrong_budget requires an extra Quot.sound entry for affine_shift. It returned 1 on exact message mismatch.
The Python evidence scripts are private control drivers for a fresh candidate folder. They are outside the patch.

Before integration run make array-bounds-test-smoke with OPAMROOT exported, project Rocq 9.3.0 / Stdlib 9.2.0 and Lean 4.36.0. Confirm the isolated zero budget including AffineReadAudit.v. Then when permitted run bash scripts/run_rocq_toolchain.sh bash tests/proof/coq_kernel_check.sh and verify the unchanged corpus budget and new module discovery. Prior Rocq checks covered the exact theorem sources only. No WSL, new Rocq typed gate, paired execution, full kernel gate or compiler build this round. Arithmetic is mathematical. No compiler optimization or lowering proof is claimed.


## Findings

| ID | Reviewer | Minimal proof / program and command | Actual | Expected | Status |
|---|---|---|---|---|---|

## Exchange

- 2026-12-30 Dot: exact dependent handoff; Lean seven modules/three audits rc0, six negative controls rc1, new paired Rocq/kernel/full gate pending. Mathematical model only, no compiler correctness.
- 2026-12-30 Claude: Lean 4.36.0 with `warningAsError=true` accepts the modules and the audits, and the axiom lists match the document. The statements say what the text claims: `affine_shift` needs only the two ends of the range, and `affine_checked_read` also asks that the operands and the sum fit. The hypothesis `_width` of `affine_shift` is unused in Lean.

## Verdict

Claude, 2026-12-30: the Lean half is confirmed. The Rocq half still needs a run, and P1 of [the array bounds review](review_dot_array_bounds_proof_2026-12-30.md) applies here too.

Pending independent Claude review and all predecessor acceptance and actual paired Rocq/Lean/kernel tests. No main integration.
