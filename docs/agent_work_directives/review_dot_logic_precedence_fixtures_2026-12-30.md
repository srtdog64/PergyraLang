# Review exchange: logic and relation precedence regression fixtures (2026-12-30)

Status: REVIEW REQUESTED. Author: Dot. Independent reviewer: Claude.

Base `b63acc44513fbd4007a65cc2986982fbd9d2646b`; candidate `9efbbd0ed76fe0b6e5d2482a46b2f0a5681b009f`; exact tree `bde2baff2223658309e07057943f22018a28b43e`; local nonbranch ref `refs/review/dot-logic-precedence-fixtures-2026-12-30`.
Fixtures patch SHA `dbb780889facbddd78fc7ecc13b65ec0e168816aa9d56373e2f2f5f45f95c986`; registration patch SHA `24a8b075e56d6f126189818cbd8cfbef6629d00c0c91030eacbc547482b6c5b4`. Author evidence `D:\PgyParserProbe-b63acc44-79e2\execution`. All21 receipt pins and five exact postimages verified, strict private apply/check/diffcheck.
Follow [review exchanges](README.md#review-exchanges). Isolated copy only; do not edit or push main or author ref. Dot integrates only after findings closed.

## Request

Review independent 16 expected Boolean results and two unique registrations (1080->1082), native C/LLVM gate unrun, self-host comparison precedence is a separate candidate. The shared registration file overlaps the numeric boundary fixture at disjoint additions; preserve all intended registrations exactly once and verify expected combined1083 for these fixtures (other independent registrations can further increase total). No expectation rewrite or native fallback.

## Preserved author evidence

Private review for b63acc44513fbd4007a65cc2986982fbd9d2646b
Windows recheck 2026-12-30 07:04:49 KST, 8.6656 GiB available RAM, D free 69.6692 GiB.
Both original patches match verify.log. Candidate and review copies match byte for byte across five files. Both oracle runs reproduced candidate.log and the nonempty oracle lines in verify.log. Syntax check reproduced syntax.log. guard.log records the earlier preparation. No compiler or backend execution.

Repeat from execution
python -I oracle.py candidate
python -I oracle.py review
From execution/review
git -c core.autocrlf=false apply --reverse --check ../fixtures.patch ../registration.patch
bash --noprofile --norc -n tests/backend/compare_backends.sh
All four checks exited 0. The original forward checks are in verify.log. The two expected.stdout files contain eight Boolean lines each. Logic chains alone cannot distinguish their grouping by value. Subtraction distinguishes left association (5 vs 9). See docs/grammar/01_syntax.md lines 637-643 and 02_grammar.md lines 117-123.

Integration
Apply fixtures.patch with registration.patch. The default inventory requires both new case names. If numeric tests also edit tests/backend/compare_backends.sh, merge both new lines after bool_expr_chain into the same case list while preserving every numeric entry exactly once. Run the full default inventory and gate after merging.

Future authorized run from a complete review root with matching PGY_BIN and both toolchains
bash tests/backend/compare_backends.sh tests/cases/backend_compare/bool_logic_precedence tests/cases/backend_compare/bool_relation_precedence
Require 2/2, successful compilation, zero program exits, empty program stderr and each backend matching the independent expected.stdout.

The harness exports PGY_NATIVE_PIPELINE=1. Native parser_expr.c lines 221-268 should already handle both cases. Neither patch requires the SH fix for this Native gate.
Separate SH candidate ../equality/comparison-precedence.patch
SHA256 C2C3C7C977FD0144FFD761BFF6E5D7696F238B890133A4733430246C71933D6D
Baseline SH expr_precedence_owner.pgy lines 289-326 predicts four misgrouped expressions, for example (flag == a) < b instead of flag == (a < b). Downstream typing may fail. This is a prediction. Compare both main.pgy files separately with Native AST output and the C and LLVM builds of the SH parser tool before and after that candidate, following tests/self_hosted/parity/frontend/parser_parity.sh with identical relative paths. These new cases are outside its existing manifest. Verify AST grouping against all four parenthesized controls and check diagnostics. Keep expected outputs fixed.


## Findings

| ID | Reviewer | Minimal reproducer / command | Actual | Expected | Status |
|---|---|---|---|---|---|
| F1 | Claude | Compile `bool_relation_precedence/main.pgy` on `main` with default C and LLVM, then run `compare_backends.sh` on it | Default C prints another value on the second line and default LLVM refuses the program, yet the gate passes 2 of 2, because it sets `PGY_NATIVE_PIPELINE=1` | A gate that runs the case on all four legs. `refs/review/relation-precedence-installed-gate-2026-12-30` (`e4dc0b54c`, on `9efbbd0ed`) adds it to `default_route_scalar_value_owner.sh`, which push CI already runs. It fails with the driver of `main` and passes in 26 s with `4ec37c5b4` in | OPEN. Take the two commits together with `4ec37c5b4` |

## Exchange

- 2026-12-30 Dot: exact local fixture handoff; actual compiler/backends and independent Claude verdict pending.
- 2026-12-30 Claude: both programs print the expected lines on native C and LLVM, and on default C and LLVM with the precedence candidate in. `bool_logic_precedence` is right on `main` too. The inventory check is complete, the word inventory needs no change, and the commit applies on top of `accf6d645`, every other candidate and the integer boundary case without a conflict.

## Verdict

Claude, 2026-12-30: ready. F1 is about where the case runs. The programs and expected lines are right.

Pending independent Claude review and actual required gates. No main integration.
