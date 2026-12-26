# Collection field cleanup · 2026-12-27 KST

The [collection lane](../lanes/collection_field_cleanup.md) tested a dirty
worktree at `365f8de759bbcf28a4f32de171601d4aabec7427` on
`codex/c-parity-record-cleanup-1226`. The [follow-up plan](../../agent_work_directives/driver_ownership_closure_2026-12-26.md#follow-up-on-365f8de75)
covers the unpublished changes. We compared the 39 compiler and test
files in that worktree with the separate Linux build tree. Main has
concurrent edits and was not the input.

## Last verified boundary

- The [receipt and source replay](../evidence/2026-12-27_driver_ownership_and_declarations.md#local-build-and-scale)
  cover the local fixed point and the two single-process source routes.
  The original seed build timed out. Its separate compilation and
  prebuilt-seed validation are recorded there.
- The [execution checks](../evidence/2026-12-27_driver_ownership_and_declarations.md#execution-and-refusal-checks)
  now require the party and Intent receiver to match native execution
  on both targets. They also check invalid slots and declarations.
- The [stress baseline](../../../tests/cases/ownership_cleanup_stress/baseline.tsv)
  requires no leaks on any admitted route. The [record checks](../../../tests/self_hosted/parity/direct_mir/direct_mir_record_field_array_abi_owner.sh)
  require exact-slot loan replacement and independent text returns
  to preserve the observed values and retire the remaining storage.

## Open boundaries

1. The [fixed comparison](../evidence/2026-12-27_driver_ownership_and_declarations.md#fixed-input-comparison)
   still has build failures and self-host-only admissions. Preserve
   native behavior while moving remaining default C reconstruction
   to the verified graph. Keep the full input and the refusal checks.
2. The [remaining controls](../evidence/2026-12-27_driver_ownership_and_declarations.md#limits)
   expose missing facts for mixed slot ownership and live aliases.
   The next falsifier writes index 0 while the caller's loan stays
   at index 1. A whole-array release would free caller storage.
   Keep the loan alive through its last read.
3. [Integration](main.md) owns the published bootstrap and installed
   driver jobs. Recheck overlapping changes to the expression writer
   and the local and result lifetime owners before integrating.
   V1 remains open.
