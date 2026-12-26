# Collection field cleanup · 2026-12-26 KST

The [collection lane](../lanes/collection_field_cleanup.md) tested
`fd6f657e74d43f1ad637288ba23c8cda3c7ed871` in an isolated Linux tree.
The publication worktree was clean at that revision. This update adds
documentation only. Concurrent Windows changes to imports, Intent and
Zone handling stayed outside the run. [Measurements and commands](../evidence/2026-12-26_installed_driver_ownership.md).
[Integration](main.md) owns the remote CI verdict.

## What the gates now prove

- The installed driver uses the checked second generation. Direct DRV-2
  source requests and fixed MIR replay completed within the existing
  budget on C and LLVM. Neither source route retries with a saved file.
- The [Stage 1 check](../../../tests/backend/formal_element_copy_stage1_contract.py)
  now runs the written copy as well as the compiler copy. Both keep the
  captured value live across replacement and release the final elements.
- The [stress judge](../../../tests/cases/ownership_cleanup_stress/baseline.tsv)
  admits 19 positives per route. Eight are leak-free, including
  [s14](../../../tests/cases/ownership_cleanup_stress/programs/s14_shared_parts_clone.pgy)
  and [s18](../../../tests/cases/ownership_cleanup_stress/programs/s18_mixed_result_copies.pgy).
  All four required borrow errors still occur per route.
- Growth through an indexed holder stays refused even after an element
  write. The diagnostic uses the target's actual type. The
  [record array gate](../../../tests/self_hosted/parity/direct_mir/direct_mir_record_field_array_abi_owner.sh)
  checks the first growth with and without a preceding write.

## Next implementation after the scale check

1. Reproduce the [C receiver failure](../../../tests/cases/function_param_flow_summary/receiver_of_intent_action_waits_valid.pgy)
   and the [different C output](../../../tests/cases/backend_compare/party_role_bind/main.pgy)
   from the [corpus comparison](../evidence/2026-12-26_installed_driver_ownership.md#default-driver-comparison).
   Follow participant identity and writeback through the source claim
   and the last C consumer. Keep the complete admission comparison and
   require native exit and stdout on both backends. Unclaimed programs
   still use the MIR to AST route.
2. For the largest open stress case, [s05](../../../tests/cases/ownership_cleanup_stress/programs/s05_record_array.pgy),
   track each record's String and Array through creation, replacement,
   borrowing and exit. Verify every owner before extending the release
   recipe. Keep all existing refusal and leak bounds.

The [Rocq model](../evidence/2026-12-14_string_return_rocq.md) has a
bounded scope. These results leave V1 open.
