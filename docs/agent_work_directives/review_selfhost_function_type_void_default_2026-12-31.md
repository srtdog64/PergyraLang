# Canonical function type default result (2026-12-31)

Base `8de3caed5e1186c5f60b3bdd7cfe96e4b4428298`,
tree `9db922f3227fe00514b9262421f52fa04b08a137`.

Native function types without a return arrow have result Void and
permit a single trailing comma before the closing parenthesis. The
source written type reader previously required a return arrow and
refused trailing commas. It now uses the existing function type AST
text production for those native-admitted forms. An explicit arrow
still requires a valid written type; malformed leading or doubled
commas still fail. No new syntax, ABI, semantic or backend authority,
and no change to tuple or borrow type boundaries.

Code tree `74dda70a0cb2f63f7f65f31c571d0753368bde3e`.
Native SHA `2c072b9ac72d225795997ab344f5749f5964855b2eedb835a21e941ffe961d19`.
Fresh parser source seeds C
`36a66cbead4c086b1be0fa120288d19efc9c890bbdcefd8d33ffe6190beab5b4`,
LLVM `754e591f8f9d1a3883e892d178ed8dd2567221e21c6670e4ed35569efbe3ca3f`.
Eight valid cases, including nested callback types and real default
and explicit Void callable inputs, match native on both seeds:
16/16; five previous refusal inputs newly parse. Four malformed
cases refuse on both, 8/8. Full registered parser manifest 396/396
native AST comparisons, 478-program ordinary sample 946/956 before
and after, no losses. Native callback default vs explicit Void ran
under C and LLVM, four outputs of 42. Extended existing focused
language-word positive fixture and two negative inputs; official
focused gate and actual C/LLVM positive 2/2, negative4/4 pass.
Official keyword inventory and preparation size pass.

Five alternating parser-root pairs, identical AST hashes: C wall
0.20->0.20 s, CPU 0.15->0.15 s, RSS 93236->93272 KiB;
LLVM wall 0.17->0.18 s, CPU 0.14->0.12 s, RSS 93888->93852 KiB.
Short measurement, no meaningful full compiler change claimed.
Final code/test/generated tree `64658511e349b47601aab6d41330224c23bdadb6`.
Raw receipts `.tmp/dot-pure-forward-1930/receipts-function-type-default-{baseline-dec31-0316,candidate-dec31-0317,final-dec31-0319}`.
Direct maintainer review GO for this bounded written type grammar.
No installed self-host runtime, full CI or SoT closure claim.
