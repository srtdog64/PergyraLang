# Self-host async statement grammar

2026-12-31: local main `9d62d0772d2372e21a9c7a3cb47a916bf0c5e199`, code tree `5eca089178bfeb57f415903c01222761d0a32971`, base `8c8ee26f436c4b31ef23a0ea2813c735a34e3ff7`.

The statement dispatcher recognizes the canonical async word followed by a brace. The existing concurrency statement branch owner delegates to the shared observed block parser and prints the direct children required by native AsyncBlock. Nonbrace input follows the previous path; no change to task admission, lifetime, authority, or execution semantics. The first draft violated the preparation line cap (603 > 600); extraction into the existing branch owner reduced the measured owners to 597 and 77 lines without changing the cap.

## Verification

- Exact archive SHA-256 `542f4bc1367e5a3f53581a1ebb2c635b70dba6a086ddd1cce3b7d497d927bc8a`. Built source C and LLVM parser tools using the preserved **older** native bootstrap binary from base `55b0b0d2`, SHA-256 `c9c57f8fceff46abef11765a3c5cf44f3b7ba346430531f3362285f7c4bc5e5a`. Not a fresh native build at this tree.
- Final parser SHA-256: C `e4656d4757b88136cc467047540cf12a17ad7203f4e28f055e6a73881a8fae1a`, LLVM `bd6eabe283580b4382a8c4fd5c2a103262a837d6163c366c11eb57008e9532a8`. Both builds completed with zero errors and ten warnings.
- Three existing async-block sources and a composed empty/nested/trailing-statement source produced byte-equal native/C/LLVM ASTs. Missing and unclosed braces rejected with exit 1 in all three legs, without a Program AST. The 198-row fixture manifest (197 unique) matched committed expected ASTs in both tools, 396/396. The focused registry positive and 18 rejection cases were replayed using the final tools, 19/19 across three legs. The preparation and keyword registry scripts passed.
- Independent static review: limited GO for parser grammar only. Existing AST kind and outer-before-child source-location observation preserved; no extra Block row. No independent execution by reviewer.
- Raw receipts in `.tmp/dot-async-parser-receipts-1500/`. This does not close any SoT row. Full 1,025-program ordinary parser sweep, fresh native/current installed driver, full parser parity script, semantic lifecycle, runtime, strict LSan, fixed point and remote CI remain unverified by this change.
