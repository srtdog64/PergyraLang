# diagnostic.catalog: typed diagnostic identity in the native driver

Observed 2026-12-05 on main `a4aa10215` plus this change, in WSL
`Ubuntu-C-WSL` tree `/root/dc`. Baseline: native `bin/pgy` and `bin/pgy-lsp`
built from `a4aa10215` (`/root/dc-base`), driver `/root/ts4-drv-head`, sweep
rows `/root/sweep/int9_{c,l}.tsv`. New driver: test profile, built in
`/root/dc` from this change. Results kept in `/root/dc-results/`.

## What was wrong

The native driver read diagnostic identity back out of message text:
`driver_diag_code_from_message` (any catalog code anywhere in the text),
the "parse error in" prefix for the stage, and `driver_extract_line_col`
for the position. The LSP reported every parse failure as
`PGY_PARSE_SYNTAX` with the line read from text. On `a4aa10215`, with
`--native-pipeline --backend=c --error-format=json`:

| input | a4aa10215 | this change |
|---|---|---|
| syntax error in `PGY_AIR_INVARIANT_INVALID_probe.pgy` | stage `air_verify`, `PGY_AIR_INVARIANT_INVALID` | stage `parse`, `PGY_PARSE_SYNTAX`, 2:18 |
| `import "PGY_PARSE_SYNTAX_absent.pgy";` (missing) | stage `parse`, `PGY_PARSE_SYNTAX` | stage `module_load`, no code |
| unterminated `"""` string | `PGY_LEX_INVALID_TOKEN`, location null ("multiline" matched "line ") | `PGY_LEX_INVALID_TOKEN`, 4:1 (the error token) |
| `~` in a body, native LSP dump | `PGY_PARSE_SYNTAX`, `parse:unexpected_token` | `PGY_LEX_INVALID_TOKEN`, `lex:invalid_token` |

## Change

- Parser: the first error records kind, code, cause, fix and token position
  (`ParserFailureSite`, `parser_get_error_site`). A `TOKEN_ERROR` site is
  lexical; any other is syntax.
- Module loader: `PgySourceLoadFailure` (stage, code, line, column,
  message) replaces the message-only out-parameter from
  `parse_program_file` to `module_loader_load_program_with_graph`.
  Declaration composition passes the composition parser's site.
- AIR: `air_verify` and `air_synthesize` return
  `PGY_CODE_AIR_INVARIANT_INVALID` when `air_validate` refused the graph.
- Runtime-none: `runtime_none_validate_ast` returns the rejected surface's
  line and column; the driver passes the code.
- Driver: `driver_diag_code_from_message`, `driver_extract_line_col`, the
  prefix stage guess and two unused emitters are deleted.
  `driver_emit_single_diag_json_full` and `driver_emit_stage_fail` take
  code and position; the emitter refuses an uncoded lex/parse failure
  (driver stage, `driver:diagnostic:identity_missing`, returns false). The
  AIR drift path passes its site position.
- LSP: publishes `parser_get_error_site`.
- Semantic stdlib `use` preload: a known module that fails to load or
  append is a `module_load:stdlib_use:unresolved` refusal at its `use`
  instead of a silent drop. Unknown names stay with the type checker's
  `PGY_SEM_UNDEFINED_SYMBOL` refusal and are no longer loaded first.

Stage failures whose text carried "line N" (MIR SSA use-edge validation,
MIR lifecycle) now publish `location: null`; their position had come only
from text. No gate read it.

## stdlib `use` measurement

A scratch build of `a4aa10215` printed a line whenever
`semantic_preload_stdlib_uses` reached a `use`. All 2,746 sweep programs
ran to the semantic stop (`--native-pipeline --capability-manifest`):
0 reached it. Ten have a `use` line (`examples/calendar_working`,
`compliance_obligation_probe`, `finance_ledger_probe`,
`iot_device_adapter_probe`, `spray_device_probe`, and five files of
`shopping_mall_checkout_refund`); the module loader splices every `use`
before semantic analysis. No native-admitted program depends on the drop,
so it fails closed. Only ASTs that skip the loader (LSP, unit tests) reach
it.

## Gates

New `make diagnostic-identity-typed-test-smoke`
(`tests/language/diagnostic_identity_typed_smoke.sh`, wired into
`scripts/ci_push_linux_steps.sh`): passes on this change. Against the
`a4aa10215` `pgy` and `pgy-lsp`, cases 1, 2, 3b and 4 fail; 3a (`~`,
2:6) passes there too and stays as a control. The emitter unit
(`tests/compiler/driver_diag_identity_unit.c`) does not compile against
`a4aa10215`, whose emitter returns void and has no refusal.
`tests/compiler/module_source_snapshot_unit.c` now checks the typed
stage, code and position: 51 checks, 0 failures.

Passing on this change: `test-all` (all suites 0 failed),
`diagnostics-json`, `package-module-resolver`, `runtime-none-contract`,
`parser-imported-intent-composition`, `layered-diagnostics-contract`,
`backend-fail-closed`, `native-unsafe-negative-refusal`, `module-test`,
`parser-lexer-diagnostic`, the public AST/tokens/MIR/parser-callable/
LLVM-IR/artifact JSON receipt gates, `self-host-diagnostic-catalog-parity`,
`default_route_diagnostic_position_owner.sh`. The public AST gate's native
oracle still reports `parse`, `PGY_PARSE_SYNTAX` at 1:3 and 1:1.

Static: SoT registry gate, edge and adequacy smokes
(`CLOSED=67 BRIDGE=11 ACTIVE=2`), component contract, language registry,
gate reachability (undeclared=0), gate subject, build source inventory,
diagnostic registry. `production-header-size` and `test-inc-size` fail on
`a4aa10215` with the same violations; this change adds none.

## Checks

- Native build rc 0; codegen bootstrap gen2 == gen3 (128207 lines);
  test-profile driver build rc 0; oracle emission rc 0 (809025 lines).
- `self-host-driver-bootstrap-full-test-smoke` rc 0 (gen2 == gen3,
  229168 lines), `self-host-domain-runtime-zone-sync-test-smoke` rc 0,
  `self-host-preparation-contract-test-smoke` rc 0
  (`PGY_ALLOW_MISSING_COQ=1`, no `bin/pgy.exe`).
- Sweep, 2,746 programs, against `int9`: C 1468 equal / 552 refused /
  8 other output / 72 admitted though native refuses, identical; LLVM
  1065 / 962 / 1 / 43, identical. One row differs:
  `tests/cases/function_param_flow_summary/array_push_loan_past_owner_landed_valid.pgy`
  (LLVM, compiled and exited 0 both times, output hash differs). Its output
  is a few non-text bytes that change on every run under both this driver
  and `ts4-drv-head` (three runs each, six hashes): pre-existing
  nondeterminism, not this change.
