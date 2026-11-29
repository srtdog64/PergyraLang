# Inout field copy and S2 reverted after CI went red

Observed 2026-11-29 KST.

## The failure

[CI 46204115792](https://github.com/srtdog64/PergyraLang/actions/runs/46204115792)
on `92738ca7d` failed three jobs with one error. Each time the installed
self-host driver was compiling the compiler's own source:

    MIR collection ownership rows are missing or inconsistent: routine=SemanticAstIterationSyntheticGraphRootsAttach syntax_id=68276

- `self-host-bootstrap-linux`: `make self-host-driver-bootstrap-full-test-smoke`
  (the driver's full MIR seed of itself);
- `build-linux-self-host-gates`: `make self-host-domain-runtime-zone-sync-test-smoke`
  (the driver's `--emit-c-artifact-verified src/self_hosted/codegen/main.pgy`);
- `build-linux-self-host-contracts`: `make self-host-preparation-contract-test-smoke`
  (`statement_type_place_contract_parity.sh` compiles a probe that imports
  semantic owners on the default route). The fixed-point join was skipped.

The refusal is `SelfMirCollectionOwnershipFactRowsAppendRoutine` in
`src/self_hosted/mir/artifact_lower_owner.pgy`. The routine
(`src/self_hosted/semantic/ast_iteration_graph_root_owner.pgy`) takes fields
out of an `inout` formal through a local alias and writes the grown graph
back. `5729cb96f` plans a compiler `Clone` for such a take, and the MIR
collection ownership rows did not carry it.

On the same codegen program in WSL `/root/ts4`, the driver of `6d465ba7a`
got past compilation, and the driver of `996738224` stopped at this refusal.

## Why the validation missed it

The lane's checks and the [integrated validation](2026-11-29_three_lanes_integrated.md)
ran the codegen bootstrap (gen2 == gen3), the lane gates and the
2,746-program sweep. None of these makes the installed driver compile the
compiler. The three targets above are now part of every local validation.

## The revert

`5729cb96f` (copy an inout field the callee still holds in a local at its
exit) and `8e08acfee` (stop reading a member rebind's ordinal as a local
row, S2) are reverted together, because the S2 commit renames the first
commit's fixtures. Their gates (`inout_field_copy_owner.sh`,
`selfhost_cleanup_release_owner.sh rebind-member-ordinal`) leave push CI.
Their [evidence](2026-11-29_inout_field_copy_and_rebind_ordinal.md)
stays, as the record of what was tried. The borrowed slot escape refusal
(`996738224`) stays.

On the reverted tree, in `/root/ts4`, with a test-profile driver built from
it (`/root/ts4-drv-rv`):

- the driver builds the codegen program's C artifact (rc 0);
- `make self-host-domain-runtime-zone-sync-test-smoke` PASS;
- `make self-host-driver-bootstrap-full-test-smoke` PASS: integrated
  MIR-consumer fixpoint gen2 == gen3 (222,255 lines);
- `make self-host-preparation-contract-test-smoke`: the statement-type-place
  contract PASS. The target then stops in
  `semantic_enum_variant_builtin_collision_installed_owner.sh`, which
  requires the driver path to equal `bin/pgy-self-driver` next to the
  launcher. The local layout does not meet that check; it passed on CI at
  `cdcc4dbbb`.
- the language-word inventory is regenerated (nine words lose the removed
  fixtures' uses).

## What the review found in the reverted design

The lane fixed the use-after-free by copying instead of refusing. That
needed an exception for the compiler's grow-and-rebuild locals, raised the
default C round trip's leak on `member_formal_restore_positive` from 32 to
73 bytes, and S2 added a withheld release for a caller-held local. Re-landing
must be one ownership contract that covers the use-after-free, the
take-grow-write-back routine and S2 without exemptions, or an OPEN decision.
