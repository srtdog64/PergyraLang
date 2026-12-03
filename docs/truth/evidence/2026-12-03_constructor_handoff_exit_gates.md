# Constructor handoff exit verification

The fixed input can return from `SemanticAstFutureLifecycleAdmissionFromFacts`
at block 50, after the String arrays are born and before the constructor at
block 54. The binder range check in
`SemanticAstSlotReleaseAdmissionFromFacts` has the same order. The published
`084405074` rejected routine 2694 in the full C replay. The diagnostic-only
run located the refusal in the constructor handoff CFG result.

The revised CFG publishes an exit state for the source and an element state
for the transferred fields. An early exit releases the current source
storage. A completed transfer leaves the source absent, and the record
holds its own field recipe. A new birth reached with a prior live allocation
is refused.

The Pergyra-built test driver emitted C source with SHA-256
`7f7251a08348dd0744aa7c654f636ac02611152c984b6e4dee398f128a7bb855`.
The component contract, installed driver CLI, and collection replacement
gates passed. The collection gate exercised both C and LLVM with ASan and
LSan. Its ordinary run returned `0, 9, 30, 7`. Its early-exit run returned
`0, 0, 19, 7`. It refused a missing handoff, a handoff naming a different
field, and a new birth reached when a branch skipped its handoff.

The fixed-input release replays must independently establish the next
cumulative admission stop. This record covers the focused exit contract.
