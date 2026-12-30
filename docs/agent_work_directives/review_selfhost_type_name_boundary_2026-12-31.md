# Written type-name identifier boundary (2026-12-31)

Base `423cdbe42cbceb3f59e0d9b5c553055615132f53`,
tree `48175a98cc0563d4b5962a1260d9768d1efc8fd4`.

The native parser takes an identifier token for a written type name,
apart from its explicit type productions. The source parser accepted
reserved words, numbers and the unimplemented placeholder as ordinary
or nested type names. Seven concrete failures: if, zone, own, _, 123,
Array<if>, Array<_>. Both old seeds admitted all seven while native
refused. The shared written type reader now uses the existing
registry-owned declaration-name verdict; it retains the existing
slot/function/impl type productions. No new semantic or ownership
authority, no new keyword list, and no backend-specific branch.

Exact code tree `93afa636dc69a0d7f837b2e8377e89c9076a4686`. Native SHA
`2c072b9ac72d225795997ab344f5749f5964855b2eedb835a21e941ffe961d19`.
Fresh C and LLVM parser seeds accepted seven native-equal controls
each and refused all seven invalid inputs each: 14/14 positives and
14/14 negatives. Full registered parser manifest: 396/396 native AST
comparisons, zero loss. Additional fixed sample of 478 ordinary
native-admitted backend-compare sources: 946/956 native-equal ASTs
before and after across both seeds; no loss. This is parsing only.
The existing focused language-word gate now includes a contextual
type name, function and slot types, and three new negative fixtures.
Both source seeds match the positive and refuse all three negatives;
official focused gate, registry and preparation size gate passed.
Five alternating root-parser pairs, same AST hash: median wall
C 0.19->0.19 s, LLVM 0.17->0.17 s; CPU C 0.14->0.16 s,
LLVM 0.13->0.13 s; peak RSS C 93152->93224 KiB, LLVM
93912->93892 KiB. Short measurement, not a whole-compiler speedup.
Final code/test/generated tree `7fc5e057e3b58c4dd7d4babc3bebac5447a804ab`.
Raw receipts `.tmp/dot-pure-forward-1930/receipts-type-name-boundary-{baseline-dec31-0311,candidate-dec31-0313,final-dec31-0314}`.
Direct maintainer review GO for this bounded lexical grammar correction.
Installed drivers, semantic reachability and SoT closure remain open.
