# Collection field cleanup · 2026-12-16 KST

Owner is the [collection lane](../lanes/collection_field_cleanup.md).
The user is taking the implementation from the
[String return and insertion design](../../agent_work_directives/drv2_string_result_ownership_2026-12-13.md).
Main retains Intent and integration.

## Stress judge

The local test changes on `99296fd03` passed the
[push gate](../../../tests/self_hosted/parity/ownership/ownership_cleanup_stress_owner.sh)
in Linux snapshots of that revision and `d5ed9448f`.
The [run record](../evidence/2026-12-16_ownership_stress_judge.md) identifies
both drivers and the limits. The judge, controls, baseline, s18 comment
and lane notes are uncommitted. Intent documentation is separate work.

- The native compiler owns the reference result and the negative diagnostic.
  The installed driver owns each refusal or emitted artifact. Its two
  runs supply output and sanitizer evidence to the
  [judge](../../../tests/self_hosted/parity/ownership/ownership_cleanup_stress_verdict.py).
  The last consumers are the push verdict and the optional baseline writer.
- `r04_loop_binding_after_set` is refused by the source semantic owner
  (`borrow_boundary_escape`, `indexed_string_use_after_element_release`); the
  [for binding loans record](../evidence/2026-12-16_returned_string_exits_and_for_binding_loans.md)
  owns the run. All four stress routes report `REFUSED_OK`.

## Active check

Follow the [main blocker](blocker.md) for the current result of the
[fixed MIR](../decisions/2026-12-12_fixed_drv2_intent_clause_mir.md).

- The [Rocq and driver replay](../evidence/2026-12-14_string_return_rocq.md)
  passed the full local kernel and extracted controls. The model connects
  the selected result to the core array drop. Production binding is OPEN.
- [String provenance](../evidence/2026-12-16_string_result_provenance_and_allocator_text.md)
  supersedes the earlier `borrowed-branch` result. For the next producer
  change, use the [s18 allocation breakdown](../evidence/2026-12-16_ownership_stress_judge.md#where-the-1574-bytes-in-s18-went)
  to separate stored results, replaced locals and output temporaries.
- Replay the same bytes before counting a change. Keep the earlier
  [downstream probes](../evidence/2026-12-12_collection_field_cleanup.md)
  separate until reached. The [full-source candidate](../evidence/2026-12-12_collection_phi_and_selector_replay.md)
  used an older driver. Full canonical admission remains unverified here.
