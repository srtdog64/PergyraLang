# Installed MIR local-array exit retirement

Observed 2026-12-04 KST on the local exit-plan patch based on
`dd85dd342f04f80a3990f30f9b7b6872803b7083`. The release driver was built by
`self_host_compiler_build.sh` with the Pergyra codegen seed from run 47179763450.

| Artifact | SHA-256 |
|---|---|
| Installed driver | `3a0c59160b28a9d3e8a51183a6a3d88651dc22699a8259cdc95944566e6be550` |
| Generated C | `9e486d7ba901e536206ace4feeff64fc66003145eabfe10e5ee52938da5fdc13` |
| Source graph manifest | `87831c94bf8b6a81997cf8cd817d1ad2670ce7e64beab3c17748d8e52c4a278f` |

The previous driver leaked 64 bytes in two allocations on C and LLVM when a
failed return abandoned two String arrays. After migrating String retirement,
a mixed control still leaked 16 bytes in one allocation per target from the
unreturned Int array. The final candidate includes plain Int and Bool arrays
with an exclusive empty birth in the same exit schedule.

The [record field and Array ABI gate](../../../tests/self_hosted/parity/direct_mir/direct_mir_record_field_array_abi_owner.sh)
ran both targets with address and leak checks. The fixture exercised an exit
before allocation, an exit after growing String, Int and Bool arrays, and a
direct transfer to the returned record. Both targets
printed `kind`, `kept`, `0`, `1`, `0`, `0` and had empty sanitizer logs.

The same gate withheld one String array handoff while leaving its returned
operand in place. The previous driver emitted C and LLVM for this input. The
new driver refused both before writing output with `direct MIR Array<String>
returned storage is missing its handoff`.

The collection phi, populated Bool literal, installed CLI and component
contract gates passed. Receipts are in
`/root/pgy-drv2-closure-65d7f8d34/.tmp/drv2-6150-6617/exit-owner-mixed-release/`.

The registered exit schedule covers the installed MIR consumer. A separate
returned-record control with an owned Int field reset to empty still reached
`direct MIR copied String array member has no complete return retirement proof`
in the first String-only candidate. The fixed canonical input has a separate
end-to-end replay.
