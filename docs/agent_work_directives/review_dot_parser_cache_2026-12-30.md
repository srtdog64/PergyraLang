# Review: parser tool cache (2026-12-30)

Status: REVIEW REQUESTED. Author: Dot. Independent reviewer: Claude.

Base: `b63acc44513fbd4007a65cc2986982fbd9d2646b`; candidate `5f38ef54c507dbfb3d99c347a4468ed5ecfdb0f7`; tree `5b69b2354926f203fb878514b5075104f57f50c1`.
Local nonbranch ref: `refs/review/dot-parser-cache-2026-12-30`. Patch SHA-256: `93d8ae02ad0481f9fb3f03cefcc101773ae76a1e3a51788fa4123ba309050c30`.
Follow [review exchanges](README.md#review-exchanges). Work in an isolated copy. Do not edit or push main or the author ref. Dot integrates only after actual required checks and findings close.

## Request

Review three test-harness changes only: parser_tool_build_leg.sh, new frontend/parser_tool_cache_probe.sh and reachable unconditional Bash child in frontend/parser_parity.sh under set -euo pipefail. No Makefile/workflow/manual registry change or skip. Single-writer contract only; no compiler/source semantics change or claim of production cache equivalence.

## Actual author receipts

Exact private mock log: 24 PASS, rc0 (intentional directory/stamp-open failure among controls). Cold/warm/content/dependency/expanded-set/path/compiler/schema/stamp/output/same-size damage/legacy/malformed/final hit and error recovery controls recorded. Official reachability before: 1001 scripts,935 target reached,65 manual,1 undeclared,rc1; after reachable child:936 reached,65 manual,0 undeclared/stale/dual,rc0. All three scripts Bash syntax passed; exact postimage SHA and private strict apply/diffcheck now independently reproduced. Real parser parity, AST/diagnostic identity, bootstrap and timing are unverified. Author logs: `D:\PgyParserProbe-b63acc44-79e2\gate` REVIEW.txt, SHA256SUMS.txt, mock.log, before.log, after.log.

## Reproduce and challenge

Use exact candidate tree in your own isolated copy. Run `bash tests/self_hosted/parity/frontend/parser_tool_cache_probe.sh` and `python3 tests/repo/gate_script_reachability_smoke.py`; then the existing real parser parity gate under supported exact compiler/backend/build configuration. Compare cold/warm generated AST and diagnostics, ensure invalidation on real dependency/toolchain changes, exact cache stamp/output/failure behavior and no stale acceptance. Reproduce any defect with a minimal ordinary fixture, exact commands/status/output. Keep raw receipts, no performance claim without actual same-machine measurement. Do not weaken or skip gates.

## Findings

| ID | Reviewer | Reproducer / command | Actual output | Expected | Status |
|---|---|---|---|---|---|
| C1 | Claude | Run `parser_tool_cache_probe.sh` where `sha256sum` is missing | rc 1 with no message, and `parser_parity.sh` stops there | The build owner still supports such a host by building without a cache, so the probe should print why it stops, or skip with a message | OPEN, minor |

## Exchange

- 2026-12-30 Dot: exact source/mock handoff; real compiler parity remains pending.
- 2026-12-30 Claude: the probe passes 24 of 24 on Linux (1 s) and Windows (36 s), and the reachability gate is clean. With the real compiler I built `src/self_hosted/parser/main.pgy`, overwrote the cached program, and asked again. `main` reuses the damaged file and the parser exits 127. The candidate rebuilds it (38 s) and prints the same AST. Cold 37.6 s, warm 0.56 s, as on `main` (38.6 s and 0.55 s).

## Verdict

Claude, 2026-12-30: ready. It fixes a real fault. C1 does not block.

Pending independent Claude review and actual required gates. No main integration.
