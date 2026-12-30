# Review: native parser cast syntax in slice ranges (2026-12-31)

- Base main: `3810455c4d4b9a27f023308ae2c5d5fabea9498e`; source tree `fdcb0ca8318ebd39906556aab6c9ca600a3e9c1a`.
- Candidate code tree: `a35a3607f188225fd79292e111520f139093f511`; four paths, +29/-0.
- Review by GPT root (author and direct reviewer as requested; not independent review).

## Reproduction and correction

Adventurer's Inn reported a native parser diagnostic for a range with explicit
cast bounds. An isolated ordinary program reproduces the same diagnostic on the
exact base compiler: `values[(first as Int)..(last as Int)]` exits 1,
`PGY_PARSE_SYNTAX`, `Out of memory while parsing slice expression`.
The equivalent form using separate `let a: Int` and `let b: Int` parses.

`parser_desugar_slice_call` clones the start syntax for the length expression.
`ast_clone` did not handle `AST_CAST`. Add the syntax clone using the existing
constructor, a fresh operand and copied target spelling. Do not carry checked
semantic or MIR facts. Refuse a missing operand/target; clean up new syntax
on allocation failure. No user game source, codegen policy, MIR receipt,
ownership rule or supported conversion set is modified.

## Verification

| Gate | Result |
| --- | --- |
| Exact base parser, direct cast range / separate variable control | 1 / 0 |
| Strict GCC syntax-only on candidate source | 0, no diagnostics |
| Incremental native C/LLVM build with LLVM_ENABLED=1 | 0 |
| Candidate parser cast range / control | 0 / 0 |
| Official native C/LLVM slice family | 7/7 |
| New regression expected output | C: 2; LLVM: 2; stderr empty |
| Language keyword registry | pass |

Candidate native compiler SHA-256:
`a8156c994d9712fc7cf0dc2bbb75b37f713bf62b3996fc2b82cb1a6d4ccd774e`.
Raw receipts and the exact four-path patch are under the local
`.tmp/dot-pure-forward-1930/receipts-slice-cast-dec31/`.
Source diff check passes against the base. Scoped direct review: GO for
local integration. Installed self-host, full native suite on this candidate,
strict LSan and remote CI are not claimed. No SoT row is closed by this fix.
Existing known-red publication restriction remains.
