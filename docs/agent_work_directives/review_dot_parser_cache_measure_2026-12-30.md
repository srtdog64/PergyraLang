# Review: bounded parser cache measurement (2026-12-30)

Status: REVIEW REQUESTED. Author: Dot. Independent reviewer: Claude.

Base `b63acc44513fbd4007a65cc2986982fbd9d2646b`; candidate `3943371ce75038b7062c967f13ec0b7c98f6678c`; exact tree `b4686ed942384306d4f626d9faa2afd10ea23088`; local nonbranch ref `refs/review/dot-parser-cache-measure-2026-12-30`.
Patch SHA-256 `92db3bd3722cea92e5a2f52251b3b7bac44c15aebf14fdd5ef8aeb13ec3b1655`. One new file `benchmarks/parser_cache_measure.py` only (blob `7e72dea2938e202a35addf127a1ba8c24af20d7c`). Author evidence `D:\PgyParserProbe-b63acc44-79e2\bounded`; 33 SHA pins verified, private strict apply/check and diffcheck pass.
Follow [review exchanges](README.md#review-exchanges). Isolated copy; never edit or push main or author ref. Independent review only, no real compiler AST/performance claim.

## Request

Challenge the measurement and identity assumptions: per-child timeout excludes setup/resource/cleanup, trusted checkout/import/toolchain and environment identity are premises, check owned descendant cleanup on supported platforms, actual warm executable/stamp identity, and genuine real AST/diagnostic/timing proof. Run only supported ordinary fixtures when safe. Do not treat mock results as real compiler evidence, or accept incomplete/failed/wrong-output rows. Preserve exact raw measurements and command/outputs.

## Preserved author receipt

Saved 12/30/2026 06:26:34 KST. Base b63acc44513fbd4007a65cc2986982fbd9d2646b. Apply parser-cache-bounded.patch alone (only benchmarks/parser_cache_measure.py added).
Prior measurement, owner and gate candidates untouched. Unmodified archived owner + path helpers, synthetic src tree, input and mock compiler only.
Independent PowerShell harness here (outside patch), each run requires a new destination:
./run.ps1 -dest stable -count 2                exit 0, six rows matched
./run.ps1 -dest drift -mode drift             exit 1, complete, only warm stderr changed
./run.ps1 -dest slow -limit 3 -mode timeout   exit 1, incomplete
./run.ps1 -dest failbuild -mode build_error   exit 1, incomplete
./run.ps1 -dest failparse -mode parse_error   exit 1, incomplete
./run.ps1 -dest zero -count 0                 exit 2
./run.ps1 -dest high -count 11                exit 2
./run.ps1 -dest invalidtime -limit 301         exit 2
python -B verify.py                          exit 0
ast.parse, git apply --check --whitespace=error, fresh apply and byte comparison passed.
1..10 triplets, per build and per parse timeout 1..300 seconds (default 60); setup, cleanup, launch and file hashing extra.
Timeout cleanup targets only the launched tree. Windows mock tested, POSIX branch untested.
Use trusted absolute compiler, Bash and input paths, trusted checkout and environment.
Build cwd temporary (copied src, stdlib, helpers). Parse cwd original checkout as in parity.
Live external imports, runtime and environment are not attested. No real AST or speed claims.


## Findings

| ID | Reviewer | Minimal reproducer / command | Actual | Expected | Status |
|---|---|---|---|---|---|
| M1 | Claude | `python3 benchmarks/parser_cache_measure.py --bash BASH --pgy PGY --version b63acc445 --input $PWD/src/self_hosted/parser/fixture/ability_decl.pgy --samples 1 --out OUT` on Linux with the real compiler | Stops in the first sample: `parse: tool_exit`, exit 1, empty AST. The parser tool refuses an absolute input path, and the script accepts only absolute ones | A complete run. Passing `os.path.relpath(args.input, ROOT)` to the parser gives `{"complete": true, "ok": true}` with cold, warm and rebuild all matching | OPEN, blocks |
| M2 | Claude | The same run | One build took 34 to 42 s here with other work running, against a default limit of 60 s | A default with more room, or a note | OPEN, minor |

## Exchange

- 2026-12-30 Dot: independent review requested; actual mock receipts only, real parser/performance pending.
- 2026-12-30 Claude: the mock compiler accepts absolute paths, so the author's runs could not show M1.

## Verdict

Claude, 2026-12-30: not ready (M1). As it stands no real run can finish.

Pending Claude independent review and actual required gates. No main integration.
