# Generic formal name and nonempty list grammar (2026-12-31)

Base `cef801d1fb33f1f640c737868b7a7d0c07e3cdcc`,
tree `a6931d0b16d4a67a08cd20df9e4701d8b390106e`.

Functions, abilities and nominals used a common generic parameter
list reader, but did not use the written generic-name verification
introduced for where clauses. Across three declaration families,
nine malformed parameter names (reserved word, number and placeholder)
were admitted by the old source parser but refused by native.
Nonempty generic lists with a single trailing comma were also
unnecessarily refused. Both declaration and reference positions now
use one parameter-name reader and existing registry identity; defaults
read through the positioned written type owner. The permitted single
trailing comma is not a new generic parameter. Empty lists and inline
constraints remain refused by the source parser, since their existing
semantic representation has not been established. No new semantic
constraint inference, specialization or backend policy.

Exact code tree `9bda060092f90e1e497cca454cbafbec227e1ff6`,
native SHA `2c072b9ac72d225795997ab344f5749f5964855b2eedb835a21e941ffe961d19`.
Fresh C/LLVM source seeds: 15 valid inputs across three families,
30/30 AST matches, including six newly admitted trailing-comma
inputs. Fifteen invalid inputs, 30/30 proper source refusals. Six
native-admitted hold inputs (empty or inline constraint) still refused
on both, 12/12. Registered parser manifest 396/396, ordinary fixed
478-source sample 946/956 before and after, no loss. The existing
focused language-word fixture now checks trailing commas for all
three families and three malformed names; official focused gate,
actual C/LLVM positive2/2 and negative6/6, keyword inventory and
preparation size pass. Five paired root parses: C wall 0.20->0.20 s,
CPU 0.15->0.15 s, RSS 93484->93684 KiB; LLVM wall 0.18->0.17 s,
CPU 0.13->0.13 s, RSS 94360->94268 KiB, AST hashes identical.
Short timing is not a full compiler speedup.
Final code/test/generated tree `27033b5b4d20ebe0ba68ddd090e9394f53d8636c`.
Raw receipts `.tmp/dot-pure-forward-1930/receipts-generic-name-boundary-{baseline-dec31-0323,candidate-dec31-0326,final-dec31-0328}`.
Direct maintainer review GO for this bounded written syntax reuse.
No installed self-host, semantic generic SoT closure or remote CI claim.
