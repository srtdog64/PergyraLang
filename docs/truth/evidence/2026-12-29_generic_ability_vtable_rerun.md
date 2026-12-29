# Generic ability full test-transpile rerun (2026-12-29)

Follow-up to [fixture review](2026-12-29_generic_ability_vtable_fixture.md): the first isolated Linux full run reported three additional phi assertions on both baseline and repaired trees. Independent investigation traced these to two tracked fixtures not copied by the isolated preparation script, not a production or test assertion defect. Both fixtures were restored byte-exactly with original modes by the cloud worker; all three referenced .pgy fixtures were present. The corresponding release-tree bytes were independently pinned below.

Actual rerun with the same existing binaries, no rebuild, `make -j1 CC=gcc LLVM_ENABLED=1 test-transpile`: baseline `68caea7c` 1,033 pass/2 fail (the two generic ability canonical vtable predicates), rc 1; exact repair 1,039 pass/0 fail, rc 0; allocation prechecks 94/94. The prior three phi failures disappear on both. No phi production or test change. Receipt ZIP 27,672 bytes SHA256 `0879fa92a0734e5f7040485825524efab1b11baf51652899d076fd47c7df63f7`.

This is an independent Linux LLVM-enabled full test-transpile rerun, not actual repaired hosted Windows/Mac C-only CI. Full hosted CI and SoT closure remain pending.

Exact release fixture pins:
- `tests/concept_semantics/nominal/lexical_local_type_identity_valid.pgy`: 255 bytes SHA256 `e8b6a1e701452267c6fcd42841fcb6cb7e0f9ae7e3a0c9cd91c0740b228838f3`, Git mode 100644.
- `tests/self_hosted/fixtures/domain_runtime_world_zone_lifecycle.pgy`: 517 bytes SHA256 `1c42e34fc27c0f601fd8517b40c7b4b368fde4ff0284daef0afe9019f2df188a`, Git mode 100644.
