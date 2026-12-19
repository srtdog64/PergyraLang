# 2026-12-19: String ordering, diagnostics and measured char helpers

Working tree based on `1e5a4b52f`; Linux/WSL, gcc, LLVM 18.

## Checks that ran

- `tests/self_hosted/parity/codegen/string_array_sort_c_owner.sh`: PASS.
  `string_order_compare` prints the expected 14 Bool lines on native C,
  native LLVM, default C and default LLVM. `member_names_sorted`,
  `member_names_sorted_then_read` and `member_items_sorted` now also pass
  default LLVM. Default C is clean under ASan+UBSan. `let x: Int = "text"`
  gives exactly one error at 7:9 and `if 1 + "x"` exactly one at 7:10.
- `tests/self_hosted/parity/semantic/semantic_parity.sh`: PASS, 122 fixtures
  on C and LLVM (the removed `bad_string_order_compare` fixture returns the
  frontier count to 122).
- `tests/ownership/string_window_builtins_smoke.sh`: PASS (native C; its LLVM
  leg skips itself when the probe cannot compile without the self-host driver).
  It now also checks `CharCodeAt`, `CharAt`, `ViewCharCode`, `ViewCharAt`.
- `tests/self_hosted/gates/self_hosted_component_contract_smoke.sh`: PASS,
  2736 line-cap requests; owner line caps and generator drift ok.
- `tests/registry/language_keyword_registry_smoke.sh`: PASS after regenerating
  `docs/semantics/language_word_implementation_inventory.generated.md`.
- General MIR JSON route, hand run of the gate's produce/project steps:
  `record_sort` and `string_order_test` MIR JSON projected to C with
  `--mir-json-backend=c`, compiled and printed the native output.
- Default LLVM and default C for `string_order_test`, `record_sort` and the
  `char_helpers` probe (imports `stdlib/strview.pgy`) printed the same output
  as native C.

## Not claimed

- No full GitHub CI run for this working tree; only the focused gates above.
- `string_window_builtins_smoke.sh` still skips its own LLVM leg in this
  environment; the native LLVM path was covered by `char_helpers` separately.
