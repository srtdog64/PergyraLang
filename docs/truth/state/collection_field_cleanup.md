# Collection field cleanup · 2026-12-15 KST

Owner is the [collection lane](../lanes/collection_field_cleanup.md).
The user is taking the implementation from the
[String return and insertion design](../../agent_work_directives/drv2_string_result_ownership_2026-12-13.md).
Main retains Intent and integration.

The Rocq model, audit, kernel and extraction gates, documentation, lane
proposal and two evidence records were written on `23ac5bfa9` and land on
top of `b1be49bae`. Beside them, the C and LLVM collection emitters ask
two named predicates for the left and right retirement bits instead of
comparing the bit mask to numbers. The installed tools are unchanged.

## Active check

The [field and opaque Zone integration](../evidence/2026-12-12_opaque_zone_call_carriage.md)
passes the former two call sites. Both general projections of the
[fixed MIR](../decisions/2026-12-12_fixed_drv2_intent_clause_mir.md)
now stop in the String call-result check at readiness 26.

- The [Rocq and driver replay](../evidence/2026-12-14_string_return_rocq.md)
  passed the full local kernel and extracted controls. The model connects
  the selected result to the core array drop. Production binding is OPEN.
- The existing driver ran `shared_callee` cleanly on C and LLVM. It still
  admitted the external mixed-return mutation and leaked on both targets.
- First falsifier is `borrowed-branch`. Require refusal with the previous
  output preserved. Then require `indexed_loop` to run cleanly on both
  targets. The [receipt census](../evidence/2026-12-13_string_push_receipts.md#instruction-receipt-census)
  identifies the callers to exercise across storage and handoff modes.
- Replay the same bytes before counting a change. Keep the earlier
  [downstream probes](../evidence/2026-12-12_collection_field_cleanup.md)
  separate until reached. The [full-source candidate](../evidence/2026-12-12_collection_phi_and_selector_replay.md)
  used an older driver. Full canonical admission remains unverified here.
