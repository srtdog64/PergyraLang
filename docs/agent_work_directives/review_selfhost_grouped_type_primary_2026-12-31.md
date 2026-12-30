# Existing grouped type identities through one suffix reader (2026-12-31)

Base `38edbdc6360beb6dcb388d8ca6586e515768f119`,
tree `1dd1f445736e308e3338fbff181e5ffa6d4d2b74`.

Native empty parentheses denote Void, and one parenthesized type
(including a single trailing comma) denotes the inner type. The
source parser refused eight valid grouped forms, or returned early
at empty parentheses before consuming an existing suffix. The written
type owner now has a primary reader and one shared arrow/intersection
suffix reader, so grouping keeps the same existing type representation.
Multi-element tuple and nested multi-element tuple remain refused:
the typed carrier is not proven here. No borrow, existential, ownership
or backend policy changes.

Exact code tree `2114850950c635389551099c27a234c838397db9`.
Native SHA `2c072b9ac72d225795997ab344f5749f5964855b2eedb835a21e941ffe961d19`.
Fresh source C seed
`f050ba33e5cbb64ce36b40980111b76bc3c268c41c320e007ea4a3f4e9cb3895`,
LLVM `196012c6c87407d0b57619f1d1b171ca3373fb6ae294da55c7d2d02ee19aefa0`.
Eight valid grouped forms each matched native (16/16), three malformed
forms refused (6/6), both native-admitted unimplemented multi-element
tuple shapes still refuse on both seeds (4/4). Registered source parser
manifest 396/396 native AST comparisons; fixed 478-program ordinary
sample 946/956 before and after, no losses. Existing focused registry
fixture extended for grouping and two malformed negatives; actual
C/LLVM positive 2/2 and negative 4/4, official focused registry gate,
keyword and preparation size pass.
Five alternating matched parser-root pairs: C median wall 0.21->0.21 s,
CPU 0.15->0.14 s, RSS 93380->93560 KiB; LLVM wall 0.18->0.19 s,
CPU 0.13->0.13 s, RSS 94012->94212 KiB. Identical AST hashes,
short measurement, no whole compiler speedup claim.
Final code/test/generated tree `d3b4def0c6838c0b3093343391764cffabbeea9a`.
Raw receipts `.tmp/dot-pure-forward-1930/receipts-grouped-type-{baseline-dec31-0321,candidate-dec31-0322,final-dec31-0323}`.
Direct maintainer review GO for this bounded written grammar and shared
reader only. No installed driver, runtime, remote CI or SoT closure
claim.
