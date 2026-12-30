# Native checked clock return type: direct review (2026-12-31)

Scope: the existing `Now() -> Long` clock contract (R11), not a new clock
API or a widening rule. Base `939f3d345e997594394987c92d6bb359a626eae7`,
tree `3c7270906b9c44fd9e0da991f4ad61a202931762`.

## Finding and correction

The Adventurer's Inn original `clock.pgy` and a deterministic inferred
clock example both passed semantic diagnostics but failed native C emission
with "cannot determine C type for MIR local 't.1'" and LLVM emission with
"missing source-local type metadata for 't.1'". The explicitly typed
`clock_control.pgy` emitted both backends successfully on the same base.

The existing semantic branch already checks arity, records the effect and
clock capability, and returns `TYPE_LONG`. Publish that checked type with
the existing AST call result receipt setter; refuse if recording it fails.
The existing MIR consumer checks this receipt before fallback by name.
No independent builtin spelling-to-type row, backend special case, new
language feature, or change in clock capability/ABI/ownership rules.
The existing registered clock fixture now covers both typed and inferred
locals, an explicit Long consumer, and monotonic nondecreasing comparison.

## Exact local evidence

Candidate code tree `7edfe319d1570caa5fe251c134f7fd739b1acce7`, Ubuntu-C-WSL,
native SHA-256 `dfae2c079df094642b6baf9dd656f514f1868034f494515210e5f7ff8036b1f0`.
Original clock, typed control and deterministic inferred program:
6/6 native C/LLVM compile + execute success; both deterministic outputs
`true`, `timer-ok`. Wrong arity and implicit Long-to-Int narrowing both
reject for both backends (4/4), no emitted artifact. Registered clock case
1/1. Semantic unit 3,437/3,437 and operator-overload unit 9,360 checks
passed. MIR native unit 819/819 passed. The encompassing `make test-mir`
then returned 2 because the subsequent match-binding smoke requires an
installed self-host driver absent in this isolated checkout; this is not
a full gate pass. No installed self-host, bootstrap, strict leak, or
remote CI claim. Raw receipts and exact patch are under ignored
`.tmp/dot-pure-forward-1930/now-dec31-0141/`.

Direct maintainer review: GO for the bounded local correction only.
This is one checked fact flow, not full closure of the SoT registry
or permission to push known-red main. Publication still needs full CI.
