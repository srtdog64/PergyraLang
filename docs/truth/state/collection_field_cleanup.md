# Collection field cleanup · 2026-12-26 KST

The [collection lane](../lanes/collection_field_cleanup.md) verified
`fe1169f82` locally on the compiler from `9b3375d6a`.
[Run, commands and limits](../evidence/2026-12-26_ownership_review.md).
[Published CI](main.md) and [the integration blocker](blocker.md) are
tracked separately.

## What the gates now prove

The [Stage 1 gate](../../../tests/backend/algorithm_ownership_lsan_gate.py)
checks the handoff from `SemanticAstFormalElementCopyPlanPublish` through
MIR to the captured constructor argument and the next owned replacement.
An explicit `Clone` has its own control. The [stress judge](../../../tests/self_hosted/parity/ownership/ownership_cleanup_stress_verdict.py)
protects prior borrow refusals and per-route leak limits, including when
rewriting the baseline. A passing comparison still allows existing leaks.

## Next implementation after the scale check

1. **Preserve cleanup on source C.** Start with the [written copy](../../../tests/self_hosted/parity/fixture/formal_element_copy_stage1/explicit.pgy)
   in `CompileSourceToCVerified`. Trace the admitted ownership facts through
   `DriverRung2ScalarCSubstitutionIfClaimed` to general C emission.
   Cover declarations and unclaimed programs before removing their
   MIR to AST round trip. Inventory all refusals on the same native corpus
   before changing admission. Keep the distinction between zero and one
   compiler copy. Never add a route keyed on this source or shape.
2. **Check the full handoff.** The caller keeps the array after writeback.
   Retire the replaced element once, keep the captured text through its
   last read and release the final elements and storage at the owner exit.
   Require native output and zero leaks on all five self-host routes
   for the pair, then promote the written copy to the strict gate.
   Recheck the 13 differing C pairs and preserve every prior admission.
3. **Separate the remaining failures.** [s14](../../../tests/cases/ownership_cleanup_stress/programs/s14_shared_parts_clone.pgy)
   needs record-element layout and independent nested copies before its
   cleanup can be measured. For [s18](../../../tests/cases/ownership_cleanup_stress/programs/s18_mixed_result_copies.pgy)
   follow [String result ownership](../../agent_work_directives/drv2_string_result_ownership_2026-12-13.md)
   from the returned value to each insertion. Source binding 0 alone
   gives no permission to retire an element.

Keep the [Rocq model](../evidence/2026-12-14_string_return_rocq.md)
and the production binding separate. No compiler admission rule or
program annotation changed in this review.
