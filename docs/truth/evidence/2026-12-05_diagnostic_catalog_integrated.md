# `diagnostic.catalog` closure integrated

Observed 2026-12-05 KST in WSL `Ubuntu-C-WSL` tree `/root/ts4`, detached at
local main `6d64455d5`. It carries one commit on top of `a4aa10215` (CI
green, run 47353543383): the typed diagnostic identity that closes
`diagnostic.catalog` ([evidence](2026-12-05_diagnostic_catalog_typed_identity.md)).

Test-profile driver `/root/ts4-drv-int10`, SHA-256 prefix `d7b8c4ef`.
Baseline rows `int9_*`.

## Results

- Native build; codegen bootstrap gen2 == gen3 (128,207 lines, 1,031 s);
  driver build (234 s).
- Static gates PASS: component contract and caps, language registry, SoT
  edge (`CLOSED=67 BRIDGE=11 ACTIVE=2`) and adequacy, gate reachability (906
  scripts, undeclared 0).
- 20 gate scripts PASS, the ones of the
  [previous integration](2026-11-30_parser_and_loops_integrated.md) and the
  diagnostic catalog checker parity among them.
- 11 make targets PASS: `diagnostic-identity-typed-test-smoke`,
  `diagnostics-json-test-smoke`, `package-module-resolver-test-smoke`,
  `module-source-snapshot-test`, `runtime-none-contract-test-smoke`,
  `backend-fail-closed-test-smoke`, `test-rir`,
  `rir-resource-flow-identity-test-smoke`, `slot-contract-test-smoke`,
  `runtime-panic-codegen-test-smoke` and
  `self-host-mir-receiver-carriage-admission-test-smoke`.
- The installed driver compiling the compiler: zone sync PASS (1,295 s),
  preparation contract PASS (888 s), full driver fixpoint PASS (gen2 ==
  gen3, 229,168 lines; see below).
- Sweep of 2,746 programs against `int9`: default C 1,468 equal, 552
  refused, 8 other output, 72 admitted though native refuses; default LLVM
  1,065, 962, 1 and 43. No row changed class on either target.

## The full fixpoint ran twice

The first run of `make self-host-driver-bootstrap-full-test-smoke` exited 2
with `profile receipt validation failed`. The validation layout had started
the native oracle emission (`PGY_SELFHOST_DRIVER_BOOTSTRAP_PART=oracle`) in
the same tree at the same time. Both write
`.tmp/self_hosted/driver/bootstrap`, so the profile receipt held 18 phase
rows where the validator requires 16: `driver_oracle_emit` and
`driver_oracle_compile` appeared twice. In that run gen2 == gen3 held at
229,168 lines and the MIR seed equalled the MIR oracle.

The target was then run alone in the same tree at the same revision, with a
clean checkout. It passed in 3,083 s: the receipt validated, and gen2 ==
gen3 at 229,168 lines. The full target already contains the oracle
emission, so the separate oracle step is removed from the validation layout.

## Not covered

- Rocq: the box has none (`PGY_ALLOW_MISSING_COQ=1`). The change touches no
  proof.
- Windows and macOS builds, which CI runs.
