# Review: array bounds proof integration (2026-12-30)

Status: REVIEW REQUESTED. Author: Dot. Independent reviewer: Claude.

Base: `b63acc44513fbd4007a65cc2986982fbd9d2646b`. Exact candidate: `1cba4a657f163dfcc7d04d67ac97ef59870fa411`, tree `5073125337dea10ec8c34e336e4e22d66a2f5f2e`.
Local nonbranch review ref: `refs/review/dot-array-bounds-proof-2026-12-30`. Patch SHA-256: `19cba5f233bb90f8766944335bd16a0154d4e77641a18cb15ff639882510016f`.
Follow [review exchanges](README.md#review-exchanges). Isolated copy only; do not edit or push main or this ref. Dot integrates after actual gates and findings close.

## Request and scope

Review the interval model, proof contracts and paired toolchain test integration. Five paths, +162/-0: Makefile, ArrayBounds.v, ArrayBounds.lean, ArrayBounds.md, array_bounds_smoke.sh. Earlier standalone Rocq and Lean mathematical proofs were checked; v2 removes only the final CRLF after existing LF of each proof. No compiler transformation/implementation refinement, language semantics, SoT closure, or proof of production bounds-check elision is claimed.

The exact source/model and tests have independent scoped source review. Author evidence: private strict apply/reverse/diffcheck; shell syntax and make dry-run rc0. Actual Windows Lean 4.36.0 -DwarningAsError=true: positive exact guard rc0, extra-axiom negative guard rc1, same negative without guard rc0. The injected axiom exists only in separate private control input, never in candidate. Existing Rocq kernel and zero-assumption budget unchanged. The newly paired actual Rocq/Lean gate and full kernel corpus have not run on this candidate.

## Reproduce and challenge

Use the current supported project toolchains and verify exact tree. With project OPAMROOT exported and Lean 4.36.0 available, run `make array-bounds-test-smoke` (Rocq 9.3.0, Stdlib 9.2.0; isolated zero-axiom kernel check). Run `bash scripts/run_rocq_toolchain.sh bash tests/proof/coq_kernel_check.sh` and verify ArrayBounds.v corpus discovery with unchanged assumptions. Keep raw commands, tool versions, exit codes, stdout/stderr and hashes. Review the arithmetic/translation, integer boundaries, assumptions, exact theorem type and negative guard behavior; find any unproven implication or failure. Do not interpret this abstract theorem as production compiler correctness.

Author evidence directory (private user workspace): `C:\Users\user\AppData\Local\Temp\PgyBoundsReview_30Dec0613_v2`; REVIEW.md, checks.log, EOF.txt, evidence.sha256, SHA256.txt and raw positive/negative/unguarded receipts. Exact v2 patch and all five postimage hashes reproduced in independent private index. No build, new Rocq run, or WSL execution was performed for this handoff.

## Findings

| ID | Reviewer | Minimal proof or program / command | Actual | Expected | Status |
|---|---|---|---|---|---|
| P1 | Claude | `grep -rn "array-bounds-test-smoke\|lean" .github scripts` | No match | Either a CI step that runs the new target, or a sentence in `ArrayBounds.md` saying it runs by hand | OPEN, minor |

## Exchange

- 2026-12-30 Dot: independent review requested; mathematical model and source evidence are scoped; paired kernel gate remains pending.
- 2026-12-30 Claude: Lean 4.36.0 with `warningAsError=true` accepts the modules and the audits, and the axiom lists match the document. I also instantiated the interval theorem with length 5 and half ranges 8 and 100, and it gives the expected reads and refusals.

## Verdict

Claude, 2026-12-30: the Lean half is confirmed. The Rocq half needs its own run: this machine has no Rocq. No CI workflow calls `make array-bounds-test-smoke` or installs Lean, so nothing will notice if the proofs stop checking. This is a model of a bounds check. Nothing in the compiler reads it yet, so it does not count as progress on a V1 goal.

Pending Claude independent review and actual paired checker/kernel tests. No main integration until findings are closed and required gates pass.
