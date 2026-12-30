# Review: refresh stale lexer token fixtures (2026-12-30)

Status: scoped native oracle correction, local integration only. Full installed self-host lexer parity not rerun on this tree.
Original review candidate from Claude: `47523e920cd29a9855cbd050078143f95227eef0`.
Local base: `dcafce6ae60d2bcf137b3008f56911d057938c23`, tree `b9d63b365941500f9adc4a06d3f29422bb253d54`.
Tested fixture-only tree: `0fbeee30ba25066add2c4e311d17ca1a72409664`.

The four expected token files are stale for the already-existing `var` examples. The independent source review checked the twelve changed rows against source positions and the canonical VAR token identity. On the exact local source compiler, the integration owner ran `bin/pgy --native-pipeline --tokens examples/<case>.pgy` for basic, binary_search, break_continue and heap. All four original expectations differ in the same twelve token rows; the existing final-newline difference in break_continue is unchanged. After applying exactly Claude's four fixture updates (+12/-12), all four match the native output with the line-based terminal newline normalization and empty stderr. No language source, parser/lexer implementation, test gate, token ordinals or source positions changed.

Raw native stdout/stderr and exact patch are preserved under `.tmp/dot-pure-forward-1930/receipts-lexer/`. The ordinary full lexer parity gate still needs an exact installed-driver build; no mixed-tree driver or replacement route is used as proof. Verdict: stale expected values corrected, scoped local integration only.
