# General MIR Intent execution

Work directive for V1 G11. The fixed DRV-2 receipt and limits remain in
[measurements](../truth/state/measurements.md).

## Objective card

- Preserve Intent step order, binding identity, caller-visible updates and
  cleanup. Check these before compile speed or source size.
- `MirIntentRoutinePlan` owns the call occurrence, ordered phases, outcome
  and authority. The placement join owns the slot and participant identities.
  Lower those facts to blocks, expressions and operations in the general
  GraphPlan. C and LLVM consume that same graph.
- The typed step clause in DIR owns whether the enclosing step requires the
  child verdict. Carry that distinction on `IntentEval` through both producers,
  wire admission, tree reconstruction, and the normal C and LLVM consumers.
  Refuse the ambiguous legacy phase. Check the verdict after writeback and
  before the separate `expect` predicate.
- The executable `on` row defines the outcome. `IntentOutcomeBinding` only
  declares it. A false `expect` exits after slot synchronization and caller
  writeback. The failure edge records the step's verdict before leaving the
  runtime intent. The previous state keeps its admitted retirement owner.
- Admit a slot argument only inside the step that owns its materialization
  and writeback. Missing placement, mismatched call/binding identity, or
  missing retirement evidence refuses the affected routine. Avoid AST
  reconstruction, unchecked shallow copies and shape-specific program routes.

## Integration order

1. Normalize the admitted step call and predicate to ordinary typed
   expressions and attach both to the routine's CFG. Model runtime entry,
   verdicts and exit cleanup as explicit operations and edges.
2. Use the placement to materialize, invoke and write back plain state in a
   single admitted step. Only that step authorizes a call with its slot alias.
3. Use the declaration's field layout and active-variant copy plan. The
   managed fields each own their snapshot region. A store prepares the new
   snapshot before it retires the old region. Observe a snapshot in reader
   storage so a later store cannot invalidate it. Release the remaining
   regions with the frame that owns the cells. A participant already in the
   target cell needs no materialization or writeback.
4. Execute the same placed child with `on:` and `intent:` and compare the
   Boolean verdict and caller state on both targets. Refuse the old phase.
   Regenerate MIR from the original fixed source revision `a1608bfb3`.
   Run the C and LLVM replays under 14 GiB and 1,800 s per target, then the
   bootstrap and installed-driver gates before publication.

The [state-writeback fixture](../../tests/self_hosted/fixtures/direct_mir_intent_state_writeback.pgy)
covers both outcomes, a fresh String source, an active enum payload with a
borrowed source, the reported failure, an older observation, and independent
changes after writeback. The subject/zone gate compares native output and
checks both general MIR targets under sanitizers.

`IntentEval` carries phase `on` for a source `on:` and `child-intent` for a
source `intent:`. A placed child call always writes back its participant
before the enclosing step branches. The explicit child verdict is checked
before `expect` and has its own recorded failure. Wire admission rejects the
old ambiguous `intent` phase. The user authorized the
[fixed input regeneration](../truth/decisions/2026-12-12_fixed_drv2_intent_clause_mir.md).

Returning a payload from the reader frame needs a result-ownership recipe
with caller-side retirement. The existing loan-closure check still refuses
that escape. See [current blocker](../truth/state/blocker.md) for the fixed
input's next refusal.
