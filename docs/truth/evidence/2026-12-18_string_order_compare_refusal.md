# String ordering comparison refusal · 2026-12-18 KST

Follow-up review on top of `d3442084f` while checking improvement points.

## Finding

`"b" < "a"` compiled and printed `true` on native C and native LLVM. The native
type checker admitted any same-type comparison, while the C and LLVM backends
implement String `==`/`!=` as content equality (`pgy_string_equals`) but lower
`<`, `<=`, `>`, `>=` to pointer comparison (C: `const char *` `<`, with
`-Wstring-compare` warnings for literals; LLVM: `icmp` on `i8*`). The
self-host text and graph semantics admitted the same operands, the self-host C
emitter emitted the pointer operator, and the general LLVM route refused the
program only later with a `CODEGEN ERROR` expression-kind refusal.

String ordering has no defined semantics and no declared overload, so the rule
is now refused at semantic admission in both front ends:

- native `type_checker_expr_ops.c` refuses String `<`, `<=`, `>`, `>=` with
  `PGY_SEM_BINOP_TYPE_MISMATCH`;
- the self-host text (`expr_validation_owner.pgy`) and graph
  (`ast_expression_graph_scalar_verdict_owner.pgy`) owners return the new
  self-host code `string_order_compare_unsupported`, registered in
  `diagnostic_code_owner.pgy`, `diagnostic_owner.pgy` and
  `public_diagnostic_receipt_owner.pgy`, and mapped to
  `PGY_SEM_BINOP_TYPE_MISMATCH`;
- one semantic fixture (`bad_string_order_compare.pgy` + expected `.diag`)
  added; the payload fixture frontier count moves 122 to 123.

String `==`/`!=` stay content comparisons.

## Run

Rebuilt native compiler and self-host driver from the working tree
(`.tmp/native-pgy/pgy`, `.tmp/verify-driver3/pgy-self-driver`).

- native C and native LLVM: `"b" < "a"` refuses at semantic with the new
  message; `"a" == "a"` still prints `true` and `!=` `false`.
- self-host default C and default LLVM: `"b" < "a"` refuses with
  `Code: string_order_compare_unsupported`, Stage: semantic.
- `tests/self_hosted/parity/semantic/semantic_parity.sh`: PASS, 123 fixtures,
  backends c and llvm.
- `string_array_sort_c_owner.sh`, `string_sort_runtime_smoke.sh` and the
  example contract gate still pass; the String sort example output is
  unchanged.
