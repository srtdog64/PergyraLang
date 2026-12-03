# Owned replacement and pop through `inout`

Verified on the patch based on `8e08e8c2f97dae54c9d3f93a8be7c557933138da`.
The Pergyra-built test driver SHA-256 was
`67502f74e730b8808eef20b01a2598ca982bbaa2901934b66c2e6d908feebc21`.
Its generated C source SHA-256 was
`6e310b88b9a38d0eaff7d3fd6814e37cdaff014f832da9db78bdac09e130fd92`.

The [focused gate](../../../tests/self_hosted/parity/ownership/collection_replacement_cleanup_owner.py)
now runs an indexed replacement and a pop in the recursively forwarded
writer. C and LLVM under ASan/UBSan and leak detection each freed all 59
allocations, 1,149 bytes, with zero allocations live at exit. Both installed
targets and both native targets printed `1, 4, -1, -1, false, 1`.

The previous release driver refused this fixture MIR on both targets.
The current gate rejects an absent owned-push receipt and an absent
owned-pop receipt before either target publishes an artifact. The writer
proof now records whether a call may append or only maintains its existing
owned element class. The caller flow checks that class at the call site.
The component and replacement cleanup gates passed.
