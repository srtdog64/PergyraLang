# Self-host borrowed slot handle escape

Observed 2026-11-29 KST on `6ec590e20` plus this change (compiler source
equal to `95c002c21`), in WSL `Ubuntu-C-WSL` tree `/root/se`. Drivers (test
profile, `-O0`): `drv-e2` and `drv-f1` (the same compiler source; `drv-f1`
after a fresh bootstrap) for the change, `/root/ts4-drv-int2` (the
integrated `95c002c21` driver) as the baseline.

## Why

The [lost-refusal census](../../audits/lost_refusal_census_2026-11-28.md)
found default C admitting eight programs native refuses:
`tests/cases/function_param_flow_summary/slot_wrapper_{array,assignment,call_argument,direct,index_base,index_index,let,return}_own_invalid.pgy`.
Each hands a `ref` `Slot<Int>` formal to an `own` parameter, inside a let,
an assignment, a return, an argument, a statement, an array element, an
index base or an index. The other fourteen `slot_wrapper_*_own_invalid`
programs were refused on default C only for unrelated reasons: the C
compiler (binary operands, unary, cast), the MIR producer (match subject,
transaction compensation), the parser (map key and value, match guard, type
test), an earlier semantic rule (`destructure_initializer_not_array`,
`initializer_type_unresolved`, `local_name_rebound` for the runtime
pattern), or a collection owner's `borrow_boundary_escape`
(`aggregate_release_incomplete`, member). Only the last has native's public
code, and none says why.

## Native rule, measured with probes

About 70 probes on native C (`bin/pgy --native-pipeline`, `95c002c21`):

- `semantic_check_param_summary_escapes` refuses a `ref` formal of the
  anchored class (`Slot`, `SecureSlot`, `DeviceSlot`) whose flow summary has
  a call escape, with `PGY_SEM_BORROW_ESCAPE`, cause `semantic:borrow_escape`,
  fix `change-ref-to-own-or-stop-escape`, at the function. The call escape
  comes from `slot_analyzer_escape.c`: the formal named as an argument of an
  `own` parameter of a source callable, a method's `own` parameter included.
  A `ref` parameter adds only its callee's own summary, so a forwarding
  chain refuses the callee that hands it on.
- Every expression position counts: let, assignment, return, argument,
  statement, array element, index base and index, binary and unary
  operands, cast, if and while conditions, both operands of `&&` (also
  `false && ...`), loop bodies, a defer block, an else-if arm, a match arm,
  nested arguments, the second of two formals. `if 1 > 2` counts.
- Statements native publishes as not executed do not count: the arm of
  `if false`, the else of `if true`, the body of `while false` or of
  `for i in 0..0`, a match arm a literal subject skips, and a statement
  after a return (a warning). Those programs compile.
- Native does not count the call as a move of the formal: an escape in a
  loop or followed by a read reports only the escape, never a use after a
  move.
- Neighbours native admits and runs: a `ref` formal passed to `Read`,
  `Write` or another `ref` formal; an `own` formal moved on (also
  `DeviceSlot`); a local passed to `ref` and then `own`.
- Other rules native applies to the same formals, not this one: a `ref`
  formal passed to `inout` (`PGY_SEM_BORROW_ESCAPE` on both front ends
  already, `inout_argument_not_variable`), `Release` of a borrowed slot
  (`PGY_SEM_BUILTIN_ARGS_INVALID`, both front ends), a default-mode slot
  formal or a slot passed to a default-mode generic formal and an `own T`
  formal (`PGY_SEM_TYPE_MISMATCH`), `return slot` and a channel send of the
  formal (summary `PGY_SEM_BORROW_ESCAPE`).

## Owner

New `src/self_hosted/semantic/ast_borrowed_handle_escape_owner.pgy`, called
from the body bundle right before the slot release admission.

- Not the slot release admission. That owner keeps per-path release and
  move state of handles a binding owns. Whether a borrow may leave its call
  boundary is not a state of the handle; native decides it in the parameter
  summary, after the body, with no path state. The release owner also
  counts a `ref` formal's `own` call as a move, which native never does, so
  the escape runs first: an escape in a loop or before a read reports
  native's `PGY_SEM_BORROW_ESCAPE`, not `slot_move_from_released`. The
  release owner is unchanged, so every program it refused stays refused.
- Not the single-owner handle verdict. That owner refuses a second name for
  one handle (a copy into a let, an assignment, a return, an element or a
  payload; native `type_checker_ownership_let.c` and `..._assign.c`). An
  `own` call on a borrowed formal makes no second name.
- The rule reads facts other owners publish: `ref` formals of an anchored
  type from the signature rows, the binding identity of each argument
  leaf, the callee's parameter modes (with the receiver offset), and the
  flow calculus's reachable statements (the termination facts), which are
  native's published execution rows. Native also executes a defer body, which
  the termination facts leave out; the owner adds each reachable defer block
  with the same calculus (`SemanticAstBodyFlowOfBlockObserved`).
- It runs on the source pass only, like the borrowed new binding verdict.
  A first build (`drv-e1`) also ran it on the MIR round trip and refused
  the admitted path program there, with no source span (so the JSON
  receipt was malformed). The source pass admits it, so the regenerated
  text must reach one of the dead `own` calls; which one was not traced.
- Code `slot_borrow_escape` maps to native's public code, cause and fix in
  `diagnostic_code_owner.pgy`, `diagnostic_owner.pgy` and
  `public_diagnostic_receipt_owner.pgy`. A program with no `ref` handle
  formal returns at once.

## Results

- New gate `tests/self_hosted/parity/semantic/slot_borrow_escape_owner.sh`
  (self-host gates shard): 22 programs (the eight census programs, five
  other `slot_wrapper_*_own_invalid` positions and nine probes in
  `tests/self_hosted/fixtures/slot_borrow_escape_*.pgy`: SecureSlot,
  DeviceSlot, else-if arm, loop then read, defer, method, `false && ...`,
  forwarded through a `ref` formal, nested match-arm arguments) are refused
  on native C and both default routes with `PGY_SEM_BORROW_ESCAPE`, and the
  default routes name `slot_borrow_escape`.
  `slot_borrow_escape_paths_ok.pgy` (reads, writes, `ref` forwarding, `own`
  moves of Slot and DeviceSlot, `own` calls in statements that never
  execute) prints `5 60 9 9 10 20 16 60 13 12` on native C, native LLVM and
  default C; default LLVM refuses it after semantic admission, as before
  (no Slot value plan). The gate PASSes on `drv-e2`/`drv-f1` and FAILs on
  the baseline driver (default C accepts `slot_wrapper_array_own_invalid`).
- 131 probe and fixture programs, default C and LLVM, new against
  baseline: 51 changed, each to `PGY_SEM_BORROW_ESCAPE`
  (`slot_borrow_escape`), and native refuses each. 47 of them have that
  first code on native too; the baseline admitted them, failed in C or code
  generation, or reported `slot_move_from_released` (an escape in a loop or
  before a read). Four have another first code on native: two that also
  `Release` an `own` formal in an earlier function
  (`PGY_SEM_BUILTIN_ARGS_INVALID`, which the baseline matched), a defer in
  a `while` (`PGY_SEM_DEFER_DYNAMIC_CONTROL`) and an `own T` generic formal
  (`PGY_SEM_TYPE_MISMATCH`). The admitted neighbours did not change.
- Sweep of the 2,746 programs, C and LLVM, `drv-e2` against
  `/root/sweep/int2_{c,l}.tsv`: on C only the eight census programs
  changed, admitted to refused; native refuses each. On LLVM twelve rows
  changed from a `CODEGEN ERROR` refusal to the semantic refusal (the eight
  and binary equal, binary rhs, cast, unary). No equal or admitted row was
  lost and no output changed.
- On the final tree (`drv-f1`, same compiler source as `drv-e2`): codegen
  bootstrap gen2 == gen3 (126,956 lines); native oracle C emission of the
  driver source rc 0 (531 s); component contract and owner size caps,
  language registry (inventory regenerated for the new fixtures), SoT edge
  (79 authorities, 145 carriers, CLOSED=65 BRIDGE=12 ACTIVE=2) and
  adequacy, gate reachability PASS. With the driver installed,
  `slot_release_flow_owner.sh`, `make slot-contract-test-smoke` and
  `make runtime-panic-codegen-test-smoke` PASS.
- Results are kept in WSL `/root/se-results/` (probe tables `run5_*.tsv`,
  sweep rows `sweep_e2_{c,l}.tsv`, row diffs `rowdiff_e2_{c,l}.txt`).

## Found, not changed

- Native also refuses a `ref` DeviceSlot passed to `DeviceRead`,
  `DeviceWrite` or `ReleaseDeviceSlot` ("cannot escape through
  helper/function call"): their arguments have no row in
  `builtin_argument_retention_registry.def`, so its summary counts a call
  escape. The default routes admit and run those programs; a callee that
  releases a borrowed device slot can release the caller's resource.
- Native refuses `return slot` and a channel send of a `ref` handle with
  `PGY_SEM_BORROW_ESCAPE`; the default routes refuse them with
  `anchored_handle_copy` and `statement_native_pipeline_only`.
- Native refuses a default-mode slot formal and a slot passed to a
  default-mode generic formal (`PGY_SEM_TYPE_MISMATCH`, "require 'own' or
  'ref'"); the default routes admit and run both.
- The self-host parser drops `compensate` handlers of a `transaction` block
  (`stmt_owner.pgy` parses and discards them), so no self-host owner checks
  them; `slot_wrapper_transaction_compensation_own_invalid` stops later on
  the MIR producer.
- The slot release admission counts a `ref` formal's `own` call in a match
  arm a literal subject skips as a move, so a later read of the slot is
  refused there (`slot_move_from_released`) while native admits it.
- `slot_wrapper_destructure_own_invalid` and `..._tuple_own_invalid` stop
  earlier (`destructure_initializer_not_array`, `initializer_type_unresolved`);
  with `--error-format=json` the driver prints "self-host JSON diagnostic
  receipt is malformed" for them.
