# Gates

Owner: Claude lane (GPT root lane's work since 2026-11-19).
Checked 2026-12-02 KST. Exact published revision and workflow are in
[main](main.md).

| Gate | Observed result |
|---|---|
| Published driver fixed point | `gen2 == gen3`, 224,570 lines, in the required fixed-point join at the integration base |
| Published installed driver and native oracle | Actual bootstrap, installed CLI, and oracle jobs passed on the integration base |
| Published Rocq | [formal-proofs-rocq9](https://github.com/srtdog64/PergyraLang/actions/runs/46859220427/job/143383894761) checked the revised cost model and its audit in the 92-proof corpus; 2 approved Slot abstractions |
| Focused exit retirement | Installed driver, C and LLVM under ASan/LSan. Same-result exits execute; bad retirement, missing drop receipt and unproved publication refuse ([run](../evidence/2026-12-02_array_string_exit_retirement.md)) |
| Native oracle correction | The by-value graph guard blocked native oracle emission on `bf3dece63`. The borrowed guard passes local whole-driver oracle emission and C compilation ([run](../evidence/2026-12-02_graph_verification_borrow.md)) |
| Focused record member rebind | Pergyra-built driver, C and LLVM under ASan/LSan, nested and branch copy-out, and same-type wrong-root/missing-path refusals ([run](../evidence/2026-12-02_record_member_binding_and_lifetime.md)) |
| Revised Rocq cost audit | Local 9.3.0 kernel gate passed the 92-proof corpus. The clone, unpack and flag cost statements introduce zero assumptions ([run](../evidence/2026-12-02_record_member_binding_and_lifetime.md)) |
| SoT registry | Local gate on the 2026-12-02 exit-retirement candidate: 79 authorities, 65 CLOSED, 12 BRIDGE, 2 ACTIVE. [Registry](../../semantics/sot_owner_spine_registry.md) |
| Full fixed DRV-2 MIR | Both backends stopped before emission on 2026-12-02. [Blocker](blocker.md) |
| Generality | Default C and LLVM sweep from 2026-11-30 remains below complete parity. [Measurements](measurements.md) |

Optional record-value-result fixture `ValidationSession` still fails
`immutable_field_write` on both baseline and rebind candidates before
codegen. Its branch-member neighbour runs independently in the focused
gate. [Run record](../evidence/2026-12-02_record_member_rebind_target.md)

The optional terminal-flow fixture produces the same ordinal 29 admission
refusal on the integration base and candidate.
[Run record](../evidence/2026-12-02_array_string_exit_retirement.md)

Earlier parity and fixed-point runs are linked from [main](main.md).
