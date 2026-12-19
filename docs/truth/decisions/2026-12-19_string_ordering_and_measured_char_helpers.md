# 2026-12-19: String ordering, measured char helpers and one-position diagnostics

Decided by: the user, on 2026-12-19, from the usage review of everyday Pergyra
programs.

## Rules

- `String` supports `<`, `<=`, `>`, `>=` with unsigned-byte lexicographic
  order, shorter prefix first: the same order `ArraySort` already uses for
  `Array<String>`. `==` and `!=` remain content equality. Native C/LLVM use
  `pgy_string_compare`; the general MIR route uses its `string_compare` ABI
  row (`strcmp`). The self-host C and LLVM emitters use the same two owners.
- `stdlib/strview.pgy` exposes the measured convenience helpers
  `CharCodeAt(s, i)`, `CharAt(s, i)` and the view-relative
  `ViewCharCode(v, i)`, `ViewCharAt(v, i)`. The String helpers measure once
  per call; a `StrView` keeps its `sourceLength` for scanning loops. The
  explicit-extent builtins (`CharCode`, `CharAtN`) keep their contract.
- A type error inside a condition does not also emit the secondary
  "condition must be Bool" error. A `let` type mismatch points at the
  binding's name token when the initializer node carries no position.
- The 2026-12-18 refusal of String ordering comparison is withdrawn with
  this decision; its evidence record stays as history.
