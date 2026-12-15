# Gates

Owner: Claude lane (GPT root lane's work since 2026-11-19).
Checked 2026-12-15 KST. Exact published revision and workflow are in
[main](main.md).

| Gate | Observed result |
|---|---|
| Published baseline fixed point | `gen2 == gen3` on the [green baseline](main.md). The [local run](../evidence/2026-12-10_wrapped_array_returns_and_declared_option_locals.md) recorded the codegen fixed point at 130,864 lines for `c8f70406d` |
| Local integration at `226db0006` | `make ci-push-linux` all 163 steps, both sanitizer jobs, codegen bootstrap (132,582 lines) and full driver bootstrap (243,057 lines) at gen2 == gen3, the five seed-step targets of `self-host-bootstrap-linux`, the record field Array ABI gate, the bootstrap policy corpus, native oracle emission and the 2,746-program sweep passed. The Platform driver shard found two stale emitted C checks, fixed by `5480fb1ba`; on that head the shard passed all 285 MIR fixtures on both lanes. Local `ci-linux` with the Platform settings found the probe and `nm` pipe faults, fixed by `ae409e6d3` and `35e84b4e1`; its other failures were local setup. [Record](../evidence/2026-12-15_main_ci_repair_and_rocq_string_return_landing.md). The previous landing's runs are in its [record](../evidence/2026-12-14_floating_collection_release_copy_landing_integration.md) |
| Local integration at `44561d82a` | Codegen bootstrap (132,582 lines) and full driver bootstrap (243,044 lines) at `gen2 == gen3`, zone sync, preparation contract (Rocq declared skipped on this machine), `ci-push-linux` all (step 152 passed alone after a timeout under load), both sanitizer jobs, the seed-step targets, native oracle emission, the Platform driver shard and the 2,746-program sweep with no class change passed. [Record](../evidence/2026-12-15_observed_record_and_clone_release.md) |
| Ownership cleanup stress | Fourteen looping programs and four must-refuse programs on the general and default C/LLVM routes under ASan, UBSan and LSan. No admitted route has a memory error or a wrong output, and every route refuses the four. The general route admits 8 and frees everything in 1; default C leaks in all 11 it admits. The push gate fails on a refusal or a larger leak than `tests/cases/ownership_cleanup_stress/baseline.tsv`. [Checklist](../../audits/ownership_cleanup_checklist_2026-12-15.md) |
| Cell Clone and fixed replay at `7a955eb9b` | Release installer and C/LLVM Clone parity under ASan/LSan passed. Both fixed backends reached the same Intent LocalRef refusal. [Run](../evidence/2026-12-11_cell_clone_ownership_and_intent_boundary.md) |
| Cell Clone and fixed replay at `99e84d553` | Release installation and CLI, C/LLVM Clone parity and leak checks, native oracle, and component contract passed. Both fixed backends remain at Intent LocalRefs. [Run](../evidence/2026-12-11_clone_caller_and_native_oracle.md) |
| Mixed-zone layout and Intent transfer | On `947b3d11c`, C/LLVM zone execution, the topology regression, constructor argument and inactive read refusal, Clone cleanup and the CLI passed. The seed-built transfer probe passed 46 checks across both MIR producers and backends. General Intent execution is open. [Run](../evidence/2026-12-11_mixed_zone_slot_layout.md) |
| Single-pass LocalRef lane decoding | On `2173001e5`, installed CLI, component contract, reuse verification, match binding and collection iteration gates passed. The fixed replays retain the same refusal. [Run](../evidence/2026-12-11_direct_mir_local_ref_lane_scan.md) |
| General MIR Intent writeback | `aeb467054` passes C/LLVM native parity under ASan/LSan and installed CLI on Linux. Both fixed targets passed routine 8891 admission and refuse at expression readiness. [Run](../evidence/2026-12-12_intent_clause_fixed_drv2.md) |
| Intent candidate bootstrap | `aeb467054` passes the codegen seed and integrated native/seed bootstrap at 236,396 lines. The phase and SoT gates pass at `7553f4ac7`. [Run](../evidence/2026-12-12_intent_integrated_bootstrap.md) |
| Collection field cleanup and opaque Zone carriage | The landed code tree passes the codegen bootstrap (130,864 lines), the full driver bootstrap with native oracle (237,505 lines), `ci-push-linux` all after the Clone carriage gate expectation update, and both sanitizer jobs. The new opaque Zone gate equals native on C (ASan) and LLVM and refuses four carriages. [Run](../evidence/2026-12-12_opaque_zone_call_carriage.md) |
| Integrated driver self-compile and local Linux gates at `0d2ad3a90` | The native oracle and seed emitted byte-identical full-source MIR. The ordinary consumer reached `gen2 == gen3` at 234,915 lines, and the local Linux self-host shard passed 50 steps. [Run](../evidence/2026-12-11_mixed_zone_slot_layout.md#integrated-verification-by-revision) |
| Full driver self-compile at `99e84d553` | The native oracle, seed and join passed. The full source MIR matched across the two producers and the ordinary MIR consumer reached `gen2 == gen3` at 234,736 lines. [Run](../evidence/2026-12-11_clone_caller_and_native_oracle.md#integrated-driver-fixed-point) |
| Local Linux self-host gates | All 50 steps passed on `99e84d553`. The memory gate observed 651,652 KiB and 4,894,276 KiB inside its two limits. The strengthened LLVM Clone gate passed separately with the same release driver. [Run](../evidence/2026-12-11_clone_caller_and_native_oracle.md) |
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
| SoT registry | The 2026-12-12 edge gate passes with the MIR LocalRef projection classified. 80 authorities, 147 derived carriers, 67 CLOSED, 11 BRIDGE, 2 ACTIVE. [Registry](../../semantics/sot_owner_spine_registry.md) |
| Scalar Array retirement and carried copies | Installed C and LLVM gates and ASan/LSan passed. A private call outside the registered module was refused. [Run](../evidence/2026-12-03_registered_scalar_array_retirement.md) |
| Assignment-time field retirement | Installed C and LLVM execute both equal-result branches and nested forwarding under ASan/LSan. Omitting the state update leaks. [Run](../evidence/2026-12-03_inout_field_retirement.md) |
| Bool Array pop and guarded field retirement | Candidate C and LLVM runtime parity, ASan/LSan on the focused controls, and refusal of malformed receiver evidence. [Run](../evidence/2026-12-03_scalar_array_pop_guarded_retirement.md) |
| Full fixed DRV-2 MIR | `3233381a…` regenerated from the unchanged `a1608bfb3` source. Both general targets exit 1 inside the limit at scalar CFG readiness 26, String Array pushes of unproved call results. [Current replay](../evidence/2026-12-12_opaque_zone_call_carriage.md) and [measurements](measurements.md) |
| Owned String writeback | Re-entered array definitions ran on installed C and LLVM. Each target freed all 59 allocations under ASan/LSan and refused absent append and pop receipts. [Run](../evidence/2026-12-03_inout_loop_reentry_gates.md) |
| Gates outside push CI | Seven gates that no push job runs fail with the same message on a clean `535f7d1c8` and on `101942109`, among them `mir_json_parity.sh` (`missing_return`) and four match owners. [List](../evidence/2026-12-09_general_route_record_walks_and_binding_local_refs.md#gates-outside-push-ci) |
| Generality | Default C is equal on 1,541 and default LLVM on 1,278 of 2,028 natively admitted programs. [Measurements](measurements.md) |

Optional record-value-result fixture `ValidationSession` still fails
`immutable_field_write` on both baseline and rebind candidates before
codegen. Its branch-member neighbour runs independently in the focused
gate. [Run record](../evidence/2026-12-02_record_member_rebind_target.md)

The optional terminal-flow fixture produces the same ordinal 29 admission
refusal on the integration base and candidate.
[Run record](../evidence/2026-12-02_array_string_exit_retirement.md)

Earlier parity and fixed-point runs are linked from [main](main.md).
