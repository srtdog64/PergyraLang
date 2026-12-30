# Canonical immutable record shorthand fields (2026-12-31)

Base `4b58a6a0f12500152dbae1edc43eec1017791d06`, tree
`39a78d558b8da254ab5bc4974d6ad87cfa6ddfa5`.

## Finding and scope

The original `examples/parallel.pgy` is accepted by the native parser and
both self-host source parser seeds. Its native compact AST marks the
fields of `type Matrix = { ... }` as `let`; the seed AST omitted that
marker. A small record reproduced the discrepancy. A reserved field name
(`if`) also passed both seed parsers but the native identifier-token
grammar refused it. Explicit `var row` is outside this shorthand and
was refused by all.

Native `parse_record_type_alias_struct` constructs non-mutable
`ClassField` rows from identifier tokens. Self-host record shorthand now
emits the corresponding immutable field marker, and uses the existing
registry-owned declaration-name predicate for that identifier position.
No new syntax, field classification inference, permission, ownership
algorithm, concurrency behavior, or backend changes.

## Exact local evidence

Candidate tree `d75d2e27a626e42f56fd9de270b35c344c633544`, native SHA-256
`dfae2c079df094642b6baf9dd656f514f1868034f494515210e5f7ff8036b1f0`.
Parser seed C SHA-256
`0fc24035a1414d255c7ca1b2f459edad55c32f2e82c8672337597ede2287cb74`,
LLVM `b1f78fd7bf96d917ead941cd58a1ed0fd20d1a5837961e05c0c49904a0545279`.
Both built from current sources. The existing 198-row / 197-unique
parser fixture differential retained all native-equal outputs on both
seeds. The 13 ordinary/async examples, including `parallel.pgy`, now
have byte-identical native/C-seed/LLVM-seed ASTs (26/26 comparisons).
The valid scratch record matches both; reserved name and explicit
var mode refuse both (4/4), no emitted AST. Extended the existing
focused parser fixture and its refusal loop, keeping the systemic-slot
negative. Official language-word focused gate, keyword implementation
inventory and parser preparation size gate pass. Raw receipts under
`.tmp/dot-pure-forward-1930/receipts-record-alias-{baseline-dec31-0243,candidate-dec31-0245,candidate-dec31-0246}`.

Direct maintainer review: GO for this bounded parser correction.
This checks the written field representation only, not full
`semantic.nominal_field_kind` closure, runtime parallelism, installed
self-host, or remote CI. No known-red push.
