# Beta test suite freeze

Status: beta-freeze-source-of-truth.

Each feature in the [beta subset](107_beta_stable_subset.md) needs a named,
repeatable check. Use the sections below to find the command for the behavior
you changed. Check [recorded results](../truth/state/gates.md) and
[the revision tested](../truth/state/main.md) before reporting a pass.

The former check for this list only inspected text. It was retired along
with [other text checks](#retired-text-checks). There is no single command
that certifies this list.

## Mandatory pre-beta gates

A release candidate must pass the checks below. The
[retired entries](#retired-text-checks) remain listed separately so their
original obligations stay visible.

### Compiler, ABI and backend comparison

- `make test-all`
- `make test-semantic`
- `make test-transpile`
- `make test-abi`
- `make llvm-test-smoke`
- `make llvm-test-abi-same-process`
- `make backend-compare-inventory-test-smoke`
- `make llvm-test-backend-compare`
- `make llvm-campaign-projection-test-smoke`
- `make llvm-dnd-campaign-test-smoke`

### Control flow, runtime and diagnostics

- `make cfg-body-dataflow-test-smoke`
- `make loop-flow-summary-test-smoke`
- `make function-param-flow-summary-test-smoke`
- `make type-resolution-dag-test-smoke`
- `make runtime-frontier-contract-test-smoke`
- `make runtime-panic-abi-test-smoke`
- `make runtime-panic-codegen-test-smoke`
- `make slot-contract-test-smoke`
- `make diagnostics-json-test-smoke`
- `make parser-lexer-diagnostic-test-smoke`
- `make diagnostic-registry-test-smoke`

### Formal checks and AIR

- `make formal-semantics-test-smoke`
- `make proof-carrying-pipeline-test-smoke`
- `make proof-carrying-adequacy-test-smoke`
- `make air-drift-test-smoke`
- `make air-backend-nonimpact-full-test-smoke`
- `make air-strict-backend-compare-test-smoke`

### Code generation, runtime modes and source limits

- `make codegen-determinism-test-smoke`
- `make runtime-none-contract-test-smoke`
- `make raw-escape-contract-test-smoke`
- `make mir-declaration-inventory-test-smoke`
- `make semantic-inc-size-test-smoke`
- `make backend-inc-size-test-smoke`
- `make test-inc-size-test-smoke`
- `make transpile-strict-source-test-smoke`

### Libraries, concurrency and tooling

- `make stdlib-test-smoke`
- `make package-module-resolver-test-smoke`
- `make unicode-policy-test-smoke`
- `make observability-schema-test-smoke`
- `make memory-concurrency-model-test-smoke`
- `make worker-boundary-ub-test-smoke`
- `make documentation-quality-test-smoke`
- `make self-host-preparation-test-smoke`
- `make tooling-conformance-test-smoke`

### Performance, identities and release checks

- `make perf-contract-test-smoke`
- `make evidence-guard-amortization-test-smoke`
- `make backend-fail-closed-test-smoke`
- `make stable-identity-test-smoke`
- `make semantic-declaration-identity-test-smoke`
- `make hir-routine-identity-test-smoke`
- `make verified-projection-plan-test-smoke`
- `make beta-readiness-checklist-test-smoke`

## Retired text checks

Commit `95262d972` removed the following Make targets in the
[October 2026 cleanup](../agent_work_directives/test_text_scan_removal_2026-10-13.md).
The names below identify the former checks. They are no longer runnable.
Their removal gives no evidence that the corresponding behavior passed or
that another test covers it. For a beta claim, identify the behavioral
evidence under the [regression policy](#regression-policy).

- `backend-compare-llvm-coverage-test-smoke`
- `slot-analyzer-host-index-test-smoke`
- `runtime-panic-contract-test-smoke`
- `projection-diagnostic-contract-test-smoke`
- `abi-ownership-shape-test-smoke`
- `async-model-positioning-test-smoke`
- `language-contract-golden-test-smoke`
- `boundary-migration-test-smoke`
- `beta-test-suite-freeze-test-smoke`

## Platform gates

| Platform | Check | Scope |
|---|---|---|
| Linux | `make ci-linux` | Linux beta gate |
| Windows | `make ci-windows` | LLVM checks require a working `llvm-config --libs core` command. |
| macOS | `make ci-macos` | C preflight until the dedicated LLVM contract passes. |

<a id="explicitly-not-claimed-yet"></a>

## Checks outside the beta commitment

- The optional `make self-host-fuzz-backend-generator-parity-test-smoke`
  compares the generated C and LLVM corpora byte for byte.
  `make fuzz-backend-parity-test-smoke` also compares observable output.
  `make fuzz-backend-parity-matrix-test-smoke` repeats the bounded check
  across seeds. General fuzzing still needs a persisted seed corpus and
  a crash minimization policy.
- Property-based testing needs a link from each semantic property to the
  [proofs](../semantics/) before it can enter the beta contract.
- Beta acceptance depends on named coverage for each supported feature.
  It has no line-coverage percentage threshold.
- Long stress and performance sweeps remain outside beta. The bounded
  `make perf-contract-test-smoke` baseline and the ratio-based
  `make evidence-guard-amortization-test-smoke` check remain required.

## Regression policy

Add or update a named check here before describing a new feature as stable
in the [beta contract](107_beta_stable_subset.md). Remove a gate only when
its feature leaves the language or beta scope, or when a stronger gate
takes over the same obligation.
