# Transaction compensation handlers and self-host JSON receipts

Observed 2026-11-29 KST in WSL `Ubuntu-C-WSL`. Probes and the first counts
ran on `92738ca7d` plus these changes (tree `/root/cr`, driver `drv-a1`);
the final validation ran on local main `6a570c9f6` (`92738ca7d` with the
inout field copy and S2 commits reverted) plus these changes (tree
`/root/cr-fin`, driver `drv-f1`, test profile, `-O0`). Baseline driver:
`/root/ts4-drv-int3`, the integrated driver of `996738224`; baseline rows
`/root/sweep/int3_{c,l}.tsv`. Native: `bin/pgy` of the same tree. Results
are kept in WSL `/root/cr-results/`.

## 1. Dropped `compensate` handlers

### What native does

Probes on native C and LLVM (`--native-pipeline`):

- A transaction whose `fail` can run, in a routine body (also in an `if`,
  a loop, a match arm, an `unsafe` block, a method, a generic instance, a
  routine nothing calls, a nested transaction): refused at C and LLVM
  emission, `PGY_MIR_TOPOLOGY_INVALID` ("STMT source-payload emission is
  retired"). All four corpus programs with a transaction
  (`examples/transaction_saga.pgy`, `examples/full_keyword_tour.pgy`,
  `slot_wrapper_transaction_compensation_{ref_valid,own_invalid}`) are
  refused by native.
- Admitted: a transaction with no `fail` (the body runs, the handlers never
  do: `1 3`), a `return` in the body, a `fail` in a `defer` or `parallel`
  body (the handler runs: `3 10`, `10 1`), an uninstantiated generic body.
- `type_checker_flow.c` checks every handler, in reverse order, in the scope
  enclosing the transaction, after the body; it publishes the handlers as
  executed only when a `fail` can run. A handler with a type error, an
  undefined callee, a wrong arity, a body local or a later local, or a
  borrowed slot handed to `own` is refused with that code. A `fail` outside
  every transaction is `PGY_SEM_TRANSACTION_CONTROL_INVALID`.

### What the default routes did

`stmt_owner.pgy` parsed each handler and discarded it, mirroring an AST
printer that did not print compensations. No self-host owner saw a handler.
Every program with a transaction stopped at the MIR producer with the
unnamed line "AST node is outside bounded MIR producer: node_id=N kind=97"
(`fail` outside a transaction: `kind=98`), on default C and LLVM alike. No
transaction program was admitted, so none ran without its compensation:
there was no miscompile. The cost was the checks: the six handler-fault
probes above and `slot_wrapper_transaction_compensation_own_invalid` were
refused by the MIR producer instead of with native's code, and under
`--error-format=json` every one printed "self-host JSON diagnostic receipt
is malformed".

### Change

- Parser: each `compensate EXPR;` becomes a `Compensation:` node after the
  body `Block:`, holding the handler as an expression statement (a call
  statement; any other handler is refused, `statement_kind_unsupported`).
  Its graph and source-location rows join the tree after the body's rows.
  Native `ast_print.c` prints the same node, so `pgy --native-pipeline
  --ast` and the self-host `--ast` agree on transaction programs.
- AST kind 106 `TypedAstKindTransactionCompensationTag`.
- The handler sits outside the body Block, so the semantic owners check it
  as a statement of the enclosing block: native's scope.
- Flow calculus: `fail` sets `fails` (native `FLOW_TXN_FAIL`); a
  transaction runs its body, marks its handlers reachable only when a `fail`
  can run, and falls through on that path. The borrowed handle escape owner
  reads those reachable rows and now refuses
  `slot_wrapper_transaction_compensation_own_invalid` with
  `PGY_SEM_BORROW_ESCAPE`, as native does.
- New `transaction_lowering_admission_owner.pgy`, called by the DRV-2 verify
  step after every semantic check and before MIR: a `fail` outside every
  transaction is `transaction_control_invalid`
  (`PGY_SEM_TRANSACTION_CONTROL_INVALID`); any transaction is
  `transaction_lowering_unavailable` (`PGY_MIR_TOPOLOGY_INVALID`, native's
  code for the `fail` case). The MIR producer still lowers no transaction;
  its unnamed refusal stays as the next guard. Inspection requests
  (capability manifest, DIR) do not call this owner and are unchanged.

### Lowering not built

A general lowering needs, in the MIR producer: a compensation block per
transaction that runs the handlers in reverse, an edge from each `fail` to
it (out of loops, with the release obligations a `break` has), the fall
through, and nested transactions; then the MIR to AST round trip of that
CFG. The emitters consume plain CFG. Programs it would gain are the ones
native admits: transactions with no reachable `fail` (handlers never run)
and a `fail` in a `defer` or `parallel` body. The corpus has none.
Estimate: 300 to 500 lines in the MIR producer and round trip, plus gates.
Stopped at fail-closed: every transaction is refused by name.

## 2. Malformed JSON receipts

### Cause

`SemanticDiagnosticPayloadForPublicBoundary[At]` returns an empty payload
when a code has no receipt identity (cause, fix) or no public code, and the
driver prints that empty line; the launcher then reports the receipt as
malformed. Twenty-one registered codes had no identity row, ten of them no
public code either, and a code the registry does not know (the text
renderer names it `unregistered_diagnostic_code`) had none:
`destructure_initializer_not_array` (the destructure program),
`initializer_type_unresolved` (the tuple program), `entrypoint_cardinality`,
`function_signature_invalid`, `statement_type_unresolved`,
`named_value_boundary_argument_required`, `generic_argument_type_invalid`
and fourteen more. Separately, a lambda body that failed to parse was
refused through the text projection with no position (`ParseExpr` in
`ParsePrimaryFact`), so its JSON request also printed text.

### Change

- Receipt owner: an identity row for every registered code, public codes in
  `diagnostic_code_owner.pgy` for the ten without one, and the receipt
  names an unregistered code as `unregistered_diagnostic_code`, as the text
  does. A code reporting a fact the checker lacks takes the public class of
  its construct and a cause naming that fact (`semantic:ast:admission`,
  `semantic:infer:no_source`, `semantic:entrypoint:cardinality`); a code that
  is native's rule takes native's identity (`semantic:move:source_not_named`,
  `semantic:generic:args_invalid`, `semantic:destructuring:arity_mismatch`).
  `SemanticVerdictPayloadContractReady` now requires a ready receipt for
  every registered code.
- Parser: the lambda body returns its invalid expression fact, so the caller
  holding the source context refuses it at its position. `ParseExpr` had no
  other caller and is removed.
- Eleven receipt-family gates (`public_*_json_diagnostic_receipt_owner.sh`:
  assign, binop, builtin arg, call arg, call arity, compare, let, logical,
  not operand, return, value parameter) required an empty payload for two
  fixtures whose code had no identity (`bad_import_enum_variant`,
  `function_signature_invalid`; `bad_issome_none_call`,
  `option_concrete_type_required`). Each now requires that fixture's own
  receipt (code, cause and fix), which still excludes the family's.

### Counts

Every corpus program the default routes refuse in the int3 rows (C 1,238,
LLVM 1,737 of `/root/sweep/list_all.txt`) was compiled again with
`--error-format=json` (rows `json_{base,f1}_{c,l}.tsv`):

| | C malformed | LLVM malformed |
|---|---|---|
| int3 driver | 334 | 499 |
| this change | 146 | 311 |

188 programs per backend moved from malformed to a well-formed receipt; none
moved the other way and no receipt that was already well-formed changed its
code. The C rows also hold 90 programs whose C link failed after the
self-host producer succeeded (no receipt is involved) and LLVM one with an
empty stderr.

The remaining malformed receipts have no receipt producer at all: the
driver prints a raw line on stdout and exits. Per program, with its first
line, in `json_remaining_f1_{c,l}.tsv`:

- C 129 and LLVM 289 `CODEGEN ERROR:` lines from `Die` in the code
  generator and the direct-MIR routes (largest groups: scalar CFG value type
  plan 119 LLVM, scalar CFG verified plan identity 37 LLVM, logical record
  LLVM field type 33 LLVM, scalar CFG routine admission 22 C and 12 LLVM,
  nominal record array usage 19 C, spawn call fact 16 C). The LLVM route
  refusals that already travel as a typed `CodegenRouteRefusal` are
  receipted (`PGY_LLVM_TYPE_UNSUPPORTED`); the C substitution and `Die` have
  no typed refusal consumer.
- C 17 and LLVM 22 MIR producer and DIR lines: DIR intent step target or
  transfer endpoint unresolved (7 each), MIR intent projection (2 each), MIR
  collection ownership rows (2 each), receiver carriage, match subject fact,
  defer assignment target (1 each), three `MIR-LOWER ERROR` lines (C), and
  "MIR machine-layer projection is invalid" (8, LLVM).

## Gates

Both run in the self-host gates shard of `scripts/ci_push_linux_steps.sh`.

- `tests/self_hosted/parity/semantic/transaction_compensation_owner.sh`:
  seven programs (fixtures `transaction_compensation_refused`,
  `transaction_compensation_handler_{type_error,undefined,body_local}`,
  `transaction_fail_outside`, and the two corpus
  `slot_wrapper_transaction_compensation_*`). Native C and both default
  routes refuse each with the same first public code in a well-formed JSON
  receipt (`PGY_MIR_TOPOLOGY_INVALID` twice, `PGY_SEM_TYPE_MISMATCH`,
  `PGY_SEM_UNDEFINED_SYMBOL` twice, `PGY_SEM_BORROW_ESCAPE`,
  `PGY_SEM_TRANSACTION_CONTROL_INVALID`) and leave no binary; the default
  routes name the owned code. PASS on `drv-f1`; FAIL on
  `/root/ts4-drv-int3` (default C prints "receipt is malformed" for the
  first program, and the unnamed MIR line in text mode).
- `tests/self_hosted/parity/public_route/public_semantic_json_receipt_registry_owner.sh`:
  eight corpus programs, one per repaired path (destructure, tuple,
  named-value boundary, lambda body parse, entrypoint cardinality,
  statement type, generic argument, function signature). Both default
  routes give one well-formed receipt with the owned code and cause; for the
  named-value boundary program native C gives the same first code. PASS on
  `drv-f1`; FAIL on `/root/ts4-drv-int3` (malformed for the destructure
  program).

## Checks

On `/root/cr-fin`: local main `6a570c9f6` plus both changes. Its tree
differs from `c0b91e0c1` (the pushed, folded revert the branch is rebased
onto) only in documents, so the compiler source is the branch tip's.

- Native build; codegen bootstrap gen2 == gen3 (127,054 lines); native
  oracle C emission of the driver source rc 0 (457 s).
- Component contract and owner caps, language registry (inventory
  regenerated for the new fixtures and for the fixtures main's revert
  removed), SoT edge (79 authorities, 145 carriers, CLOSED=65 BRIDGE=12
  ACTIVE=2) and adequacy, gate reachability: PASS.
- With `drv-f1` installed as `bin/pgy-self-driver`:
  `make self-host-driver-bootstrap-full-test-smoke` (the installed driver
  compiles the compiler: gen2 == gen3, 222,480 lines),
  `make self-host-domain-runtime-zone-sync-test-smoke`,
  `make self-host-preparation-contract-test-smoke` (rerun with the CI
  binary layout: `make pgy` also leaves a `bin/pgy.exe` copy, which made
  its installed-pair check look for `pgy-self-driver.exe`; and with
  `PGY_ALLOW_MISSING_COQ=1`, since this box has no Rocq),
  `make slot-contract-test-smoke`, `make runtime-panic-codegen-test-smoke`,
  `make self-host-mir-receiver-carriage-admission-test-smoke`: PASS.
- 49 gates that touch the parser, the semantic owners, receipts or the
  default routes (logs in `/root/cr-results/gates-cr-fin/`): 44 PASS. The
  five that fail, fail the same way with the baseline:
  `direct_mir_array_int_readonly_ref_owner.sh` (native rejects push and set
  for the wrong reason) and `future_condition_admission_owner.sh` (manual;
  native refuses `false-keep`), both also with native `996738224` and
  `/root/ts4-drv-int3`; and the LLVM legs of the wrapper, aggregate field and
  collection policy probes ("LLVM ERROR: Instruction Combining did not reach
  a fixpoint" in native LLVM; exhaustive workflow only), also on clean main.
  Their default C legs pass with `drv-f1`.
- Sweep of the 2,746 programs with `drv-f1` against
  `/root/sweep/int3_{c,l}.tsv` (`rowdiff_f1_{c,l}.txt`): C no row changed
  (1,428 equal); LLVM one row,
  `formal_string_store_landing_map_array_set_valid` equal to refused
  (`CODEGEN ERROR: owned local lent to a ref formal is released while an
  inout argument of the same call may hold its Strings`). `/root/ts4-drv-rv`
  refuses it too and `drv-a1` (these changes on `92738ca7d`) runs it equal:
  it is the reverted inout commit, not these changes. No equal or admitted
  row is lost to them.
- Both new gates FAIL with `/root/ts4-drv-rv` as with `/root/ts4-drv-int3`.

## Found, not changed

- The two gate programs of section 2 do not reach native's first code.
  Native refuses `slot_wrapper_destructure_own_invalid` and
  `slot_wrapper_tuple_own_invalid` with `PGY_SEM_BORROW_ESCAPE`; the
  self-host checker cannot type the tuple literal and stops there, before
  the borrowed handle escape owner (which needs the initializer types). Their
  receipts are now well-formed and carry the self-host's own code. The
  `_ref_valid` twins, which native admits, are refused for the same reason.
- `fail REASON` keeps no expression graph for the reason, so a reason with
  an undefined callee is refused as `ast_artifact_invalid` (native:
  `PGY_SEM_UNDEFINED_SYMBOL`). Unchanged from the baseline.
- Native admits a transaction with no reachable `fail`, one whose body
  returns, and a `fail` in a `defer` or `parallel` body; the default routes
  refuse them, now with `transaction_lowering_unavailable` instead of the
  unnamed MIR line. A handler that is not a call (`compensate x + 1;`) is
  refused at parse (`statement_kind_unsupported`), as the same expression
  statement is; native accepts any expression there.
- `ast_body_base_verdict_owner.pgy` refuses with five codes the registry
  does not hold (`call_target_unresolved`, `role_operator_target_unresolved`,
  `expression_place_unresolved`, `iteration_graph_root_unresolved`,
  `expression_identity_unresolved`) and a raw message. Five corpus programs
  reach two of them; their receipts now say `unregistered_diagnostic_code`
  (cause `semantic:diagnostic:unregistered`), as the text renderer's policy
  does. Registering them is open.
