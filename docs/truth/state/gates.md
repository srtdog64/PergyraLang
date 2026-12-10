# Gates

Owner: Claude lane (GPT root lane's work since 2026-11-19).
Checked 2026-12-10 KST. Exact published revision and workflow are in
[main](main.md).

| Gate | Observed result |
|---|---|
| Published baseline fixed point | `gen2 == gen3` on the [green baseline](main.md). The local driver fixed point at `101942109` is 232,916 lines ([run](../evidence/2026-12-09_general_route_record_walks_and_binding_local_refs.md)) |
| Local integration at `101942109` | Native build, codegen bootstrap (gen2 == gen3, 130,464 lines), installed driver build, the native oracle, the 2,746-program sweep and the full driver bootstrap passed; the local `ci-push-linux` suite, all three shards, passed 153 of 153 steps ([run](../evidence/2026-12-09_general_route_record_walks_and_binding_local_refs.md)) |
| Full driver self-compile | gen2 had stopped at five `alias_assignment_restoration` refusals in one routine, caused by a landed copy the round trip reads as a fresh value. The routine now reads the moved local ([run](../evidence/2026-12-08_destructure_route_and_platform_full_repairs.md)) |
| Diagnostic identity | CLI, LSP and the emitter take code, stage and position from the producer. The gate fails on the `a4aa10215` native compiler ([run](../evidence/2026-12-05_diagnostic_catalog_typed_identity.md)) |
| Published baseline installed driver and native oracle | The baseline executed the bootstrap, installed CLI and native oracle. [Published revision](main.md) |
| Published Rocq | [formal-proofs-rocq9](https://github.com/srtdog64/PergyraLang/actions/runs/46900320260/job/143528170780) checked the revised cost model and its audit in the 92-proof corpus, with 2 approved Slot abstractions |
| Focused exit retirement | Installed driver, C and LLVM under ASan/LSan. Same-result exits execute; bad retirement, missing drop receipt and unproved publication refuse ([run](../evidence/2026-12-02_array_string_exit_retirement.md)) |
| Native oracle correction | The by-value graph guard blocked native oracle emission on `bf3dece63`. The borrowed guard passes local whole-driver oracle emission and C compilation ([run](../evidence/2026-12-02_graph_verification_borrow.md)) |
| Focused record member rebind | Pergyra-built driver, C and LLVM under ASan/LSan, nested and branch copy-out, and same-type wrong-root/missing-path refusals ([run](../evidence/2026-12-02_record_member_binding_and_lifetime.md)) |
| Nested record Array mutation | Local C and LLVM parity on six cases, root and ABI refusals, installed CLI, and an ordered control under ASan/LSan. The native oracle compiled. [Run](../evidence/2026-12-03_nested_record_array_mutation.md) |
| Indexed Array assignment | Seven C and LLVM programs match native. Stale predecessor and missing RHS fail closed. Separate Int/String indexed assignment gates both pass. [Run](../evidence/2026-12-03_indexed_array_assignment.md) |
| Array assignment deployment candidate | Local seed fixed point at 224,695 lines. The native oracle job passed. The language-word inventory was regenerated after the Linux push job reported drift. [Run](../evidence/2026-12-03_array_assignment_replay.md) |
| Revised Rocq cost audit | Local 9.3.0 kernel gate passed the 92-proof corpus. The clone, unpack and flag cost statements introduce zero assumptions ([run](../evidence/2026-12-02_record_member_binding_and_lifetime.md)) |
| SoT registry | 80 authorities, 67 CLOSED, 11 BRIDGE, 2 ACTIVE. `diagnostic.catalog` closed on 2026-12-05. [Registry](../../semantics/sot_owner_spine_registry.md) |
| Scalar Array retirement and carried copies | Installed C and LLVM gates and ASan/LSan passed. A private call outside the registered module was refused. [Run](../evidence/2026-12-03_registered_scalar_array_retirement.md) |
| Assignment-time field retirement | Installed C and LLVM execute both equal-result branches and nested forwarding under ASan/LSan. Omitting the state update leaks. [Run](../evidence/2026-12-03_inout_field_retirement.md) |
| Bool Array pop and guarded field retirement | Candidate C and LLVM runtime parity, ASan/LSan on the focused controls, and refusal of malformed receiver evidence. [Run](../evidence/2026-12-03_scalar_array_pop_guarded_retirement.md) |
| Full fixed DRV-2 MIR | On the fixed input `c5cfa16b…` (regenerated 2026-12-10) both backends stop at collection ownership transition 7703 on the `a1608bfb3` release driver (C: 64 s user, 3.1 GiB). [Run](../evidence/2026-12-10_fixed_drv2_input_regenerated_at_a1608bfb3.md). The `34a326da5` driver stops there too, with the same stdout (C: 36 s, 2.84 GB; [run](../evidence/2026-12-10_scoped_reuse_slices_1_to_3.md)) |
| Owned String writeback | Re-entered array definitions ran on installed C and LLVM. Each target freed all 59 allocations under ASan/LSan and refused absent append and pop receipts. [Run](../evidence/2026-12-03_inout_loop_reentry_gates.md) |
| Gates outside push CI | Seven gates that no push job runs fail with the same message on a clean `535f7d1c8` and on `101942109`, among them `mir_json_parity.sh` (`missing_return`) and four match owners. [List](../evidence/2026-12-09_general_route_record_walks_and_binding_local_refs.md#gates-outside-push-ci) |
| Generality | Default C is equal on 1,531 and default LLVM on 1,091 of 2,028 natively admitted programs. [Measurements](measurements.md) |

Optional record-value-result fixture `ValidationSession` still fails
`immutable_field_write` on both baseline and rebind candidates before
codegen. Its branch-member neighbour runs independently in the focused
gate. [Run record](../evidence/2026-12-02_record_member_rebind_target.md)

The optional terminal-flow fixture produces the same ordinal 29 admission
refusal on the integration base and candidate.
[Run record](../evidence/2026-12-02_array_string_exit_retirement.md)

Earlier parity and fixed-point runs are linked from [main](main.md).
