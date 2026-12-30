# Shared requires-list syntax and canonical intent AST (2026-12-31)

Base `8203fb55c374708ce511f9d555d7744014565bfa`, tree
`2ee088ab07c0fef63d72c301d235523902537ece`.

## Finding

The README logistics example root parsed with the native compiler on this
base. Both freshly built self-host source parser seeds refused it at
`intents/logistics_intents.pgy:12:27`, expecting a semicolon at the comma
in `requires: Routable, BatchReady<Int>;`. The native parser accepts a
nonempty ordered list of types, not a single expression. Native prints
`Requires: Routable, BatchReady<Int: Int>`.

## Correction

The existing written-type reader now owns parsing a nonempty comma-separated
type list. Action, zone authority and intent-step requires clauses consume
it. This preserves generic delimiters, item order, and existing duplicate
clause refusal; absent items are refused at source. No new accepted
semantic capability, authority, effect, execution, or ownership rule.

The native AST printer orders Pre before Guard and Post. The initial
list-only correction exposed that existing display-order difference in the
full logistics AST. The formatting owner now provides one optional-line
operation. The step emits those fields in native order and appends the
existing tagged expression graphs in the corresponding order; no facts are
invented or discarded. The generated keyword implementation inventory
was refreshed from its owner. No new language keyword.

## Exact local evidence

Candidate code tree `a311b777b41f5a5f30f2685e061123d21bfb1ca5`, native
SHA-256 `dfae2c079df094642b6baf9dd656f514f1868034f494515210e5f7ff8036b1f0`.
The scoped C and LLVM parser seed binaries were built from these sources.
Expanded existing registry fixture, original single generic requirement
example, and nested generic list scratch all match native AST on both seeds
(6/6). Eight invalid list/duplicate controls reject in native and both seeds
(24/24), with no emitted AST. The original README logistics root passes
the source parser root check on both seeds, and the entire native and both
self-host AST outputs are **byte-identical** (not merely the Requires rows).
Keyword registry gate and parser preparation size gate pass; intent owner
count 588, cap 600 (base count 600). Raw baseline and candidate evidence:
`.tmp/dot-pure-forward-1930/logistics-dec31-0214/`.

Direct maintainer review: GO for this bounded local parser correction.
This proves the source parser stage, not installed self-host driver
admission, RIR/AIR execution, C/LLVM runtime output, leak closure, full SoT
closure, or published CI. README default-driver qualification remains
until same-revision installed execution is verified. No known-red push.
