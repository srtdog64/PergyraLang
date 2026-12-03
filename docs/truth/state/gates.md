# Gates

Owner: Claude lane (GPT root lane's work since 2026-11-19).
Checked 2026-12-03 KST. Exact published revision and workflow are in
[main](main.md).

| Gate | Observed result |
|---|---|
| Published baseline fixed point | `gen2 == gen3`, 226,242 lines on the [green baseline](main.md) |
| Published baseline installed driver and native oracle | The baseline executed the bootstrap, installed CLI and native oracle. [Published revision](main.md) |
| Published Rocq | [formal-proofs-rocq9](https://github.com/srtdog64/PergyraLang/actions/runs/46900320260/job/143528170780) checked the revised cost model and its audit in the 92-proof corpus, with 2 approved Slot abstractions |
| Focused exit retirement | Installed driver, C and LLVM under ASan/LSan. Same-result exits execute; bad retirement, missing drop receipt and unproved publication refuse ([run](../evidence/2026-12-02_array_string_exit_retirement.md)) |
| Native oracle correction | The by-value graph guard blocked native oracle emission on `bf3dece63`. The borrowed guard passes local whole-driver oracle emission and C compilation ([run](../evidence/2026-12-02_graph_verification_borrow.md)) |
| Focused record member rebind | Pergyra-built driver, C and LLVM under ASan/LSan, nested and branch copy-out, and same-type wrong-root/missing-path refusals ([run](../evidence/2026-12-02_record_member_binding_and_lifetime.md)) |
| Nested record Array mutation | Local C and LLVM parity on six cases, root and ABI refusals, installed CLI, and an ordered control under ASan/LSan. The native oracle compiled. [Run](../evidence/2026-12-03_nested_record_array_mutation.md) |
| Indexed Array assignment | Seven C and LLVM programs match native. Stale predecessor and missing RHS fail closed. Separate Int/String indexed assignment gates both pass. [Run](../evidence/2026-12-03_indexed_array_assignment.md) |
| Array assignment deployment candidate | Local seed fixed point at 224,695 lines. The native oracle job passed. The language-word inventory was regenerated after the Linux push job reported drift. [Run](../evidence/2026-12-03_array_assignment_replay.md) |
| Revised Rocq cost audit | Local 9.3.0 kernel gate passed the 92-proof corpus. The clone, unpack and flag cost statements introduce zero assumptions ([run](../evidence/2026-12-02_record_member_binding_and_lifetime.md)) |
| SoT registry | 79 authorities, 65 CLOSED, 12 BRIDGE, 2 ACTIVE. The indexed-assignment RHS graph check now has one consumer. The wider graph row remains BRIDGE. [Registry](../../semantics/sot_owner_spine_registry.md) |
| Scalar Array retirement and carried copies | Installed C and LLVM gates and ASan/LSan passed. A private call outside the registered module was refused. [Run](../evidence/2026-12-03_registered_scalar_array_retirement.md) |
| Assignment-time field retirement | Installed C and LLVM execute both equal-result branches and nested forwarding under ASan/LSan. Omitting the state update leaks. [Run](../evidence/2026-12-03_inout_field_retirement.md) |
| Bool Array pop and guarded field retirement | Candidate C and LLVM runtime parity, ASan/LSan on the focused controls, and refusal of malformed receiver evidence. [Run](../evidence/2026-12-03_scalar_array_pop_guarded_retirement.md) |
| Full fixed DRV-2 MIR | Both backends passed 4439 and stopped at the private aggregate storage release in 4954. The installed CLI smoke passed. [Run](../evidence/2026-12-03_drv2_inout_loop_reentry_replay.md) |
| Owned String writeback | Re-entered array definitions ran on installed C and LLVM. Each target freed all 59 allocations under ASan/LSan and refused absent append and pop receipts. [Run](../evidence/2026-12-03_inout_loop_reentry_gates.md) |
| Generality | Default C and LLVM sweep from 2026-11-30 remains below complete parity. [Measurements](measurements.md) |

Optional record-value-result fixture `ValidationSession` still fails
`immutable_field_write` on both baseline and rebind candidates before
codegen. Its branch-member neighbour runs independently in the focused
gate. [Run record](../evidence/2026-12-02_record_member_rebind_target.md)

The optional terminal-flow fixture produces the same ordinal 29 admission
refusal on the integration base and candidate.
[Run record](../evidence/2026-12-02_array_string_exit_retirement.md)

Earlier parity and fixed-point runs are linked from [main](main.md).
