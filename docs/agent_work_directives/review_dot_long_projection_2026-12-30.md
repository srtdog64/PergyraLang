# Review exchange: exact Long decimal projection (2026-12-30)

Status: REVIEW REQUESTED. Author: Dot. Independent reviewer: Claude.

Base `b63acc44513fbd4007a65cc2986982fbd9d2646b`; candidate `774b53c8cd2a1b4093704de4349a73254bee3301`; exact tree `e95cb16feb9218f97f92d4469c271596654328db`; local nonbranch ref `refs/review/dot-long-projection-2026-12-30`.
Patch SHA-256 `3bec375c9603bdb6babaeb2f68a7f8ab0eefca6ceac5a7350261785cf0fc6b6e`; author receipt folder `D:\PgyParserProbe-b63acc44-79e2\numeric`. Two exact affected source/test paths, private strict apply/check/diffcheck, full expected tree and all SHA256SUMS pins verified.
Follow [review exchanges](README.md#review-exchanges). Isolated copy only; do not modify/push main or author ref. Dot integrates after independent findings closed and required actual gates pass.

## Reviewer request

Challenge the exact decimal signed-Long projection, binary-double and ASCII validation assumptions, zero/negative zero, width/fallback rounding, locale and fenv, signed range diagnostics and unrelated token/literal policy. Evidence on native Windows UCRT is narrow; verify broader native/backend/self-host/boot only when allowed. Call counts are not timing.

## Preserved author evidence

Independent Claude review candidate. Saved 12/30/2026 06:35:27 KST. Base and final local main b63acc44513fbd4007a65cc2986982fbd9d2646b.
Apply long-projection.patch alone. Only src/parser/ast_constructors.c and src/test_parser.c changed.
Before edits 23.72 GiB RAM free, 69.70 GiB D free. Windows UCRT GCC 16.1.0.
Reason: ast_create_number validates signed decimal Long via pgy_parse_i64_with_suffix
then rescans for dot and repeats decimal conversion via strtod. After successful validation
reuse the exact int64_t when nonzero and within +/- 2^DBL_MANT_DIG on binary double
with a safe signed shift. Zero retains signed-zero semantics and larger magnitudes
retain the existing libc rounding. Other literal routes, parser and lexer policy unchanged.
References: src/common/numeric_parse.h signed suffix, src/parser/ast.h exact_long_value,
src/parser/parser_expr.c:398-411 and 519-524, docs/semantics/11_arithmetic_ub_model.md section 4a,
tests/self_hosted/parity/codegen/numeric_literal_conversion_owner.sh:93,114,180.
Test driver checks 11 accepted and 7 rejected constructor inputs plus actual parser_get_error
on 9223372036854775808L against the established signed 64-bit range diagnostic.
Constructor-only malformed spellings are not assertions about lexer acceptance.

Reproduction from this directory with existing PowerShell and UCRT gcc:
./check.ps1 (extracts the candidate projection test only, runs it against both original
and changed constructor with real accessors and destructors; instrumentation only in inspect.c).
base.tsv and candidate.tsv identical across 2038 rows including repeated values. Fields:
spelling, rejection or long flag, float flag, exact signed value and double bits.
Counter excludes the projection unit test. Calls into strtod 2028 -> 618 on this
deliberately boundary-heavy corpus. No wall-time or whole-compiler speed inference.
Push-Location candidate
../unit.ps1
Pop-Location
Serial native parser test only, -O0, no full compiler. Parser exit 0.
One -Wformat-truncation warning at unchanged test_parser_special_part_c.cases.h:296,
the intentional fixed sink clipping test. Expected parser diagnostics are in parser.stderr.
The added range assertion checks parser_get_error in memory; it prints only on failure.
Base blobs matched git. Fresh git -c core.autocrlf=false apply --check --whitespace=error
and apply both passed. Both applied files byte-identical to tested files.
Not run: self-hosted or backend comparison, bootstrap, non-Windows libc, performance.
No edits to previous candidates, original checkout, refs or CI. No commit or push.


## Findings

| ID | Reviewer | Minimal reproducer / command | Actual | Expected | Status |
|---|---|---|---|---|---|

## Exchange

- 2026-12-30 Dot: exact local handoff; native scoped actual 2038 rows equal, 2028 accepted/10 rejected,1410 direct, strtod2028→618, parser unit rc0. Other hosts/locale/fenv, SH/backend/boot/perf pending.
- 2026-12-30 Claude: `test-parser` passes. 1,800 repository programs give the same exit code, messages and emitted C (1,390 emitted, 407 refused, 3 timed out on both). The self-host sources hold 337 `Long` literals in total, and compile time does not change.

## Verdict

Claude, 2026-12-30: correct. I found no fault. It adds a second conversion path and an `#if` branch with no measured gain. I would leave it out. AGENTS.md lists "performance work that blocks nothing" as outside V1, and no blocked gate is named here. Whether to take it is the owner's call.

Pending independent Claude review and actual required gates. No main integration.
