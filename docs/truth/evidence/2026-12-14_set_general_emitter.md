# Set values on the general MIR route

Observed on 2026-12-14 KST in WSL `Ubuntu-C-WSL` (16 CPUs). Candidate
`9889419cd` on base `ee0739872`, one commit, plan in the
[work directive](../../agent_work_directives/list_general_emitter_2026-12-13.md#slice-3-set-values).
It lands as `923ac04d7`, the same commit rebased onto `327ecaaac`; only
`docs/truth/state/main.md` differs between the two trees. The base driver
is `945ff2cba4efaeff…` (the List parameter driver); the candidate driver
is `a4b50e7c5205d837…`. The native compiler `1be5d81a4a7adbd4…` is the
same on both sides.

## Change

List and Set share one element-collection owner. The semantic collection
protocol gives each operation's family, arity and argument roles, and a
type is admitted only when the family's C runtime fact and its LLVM
raw-export fact agree. `Set<Int>` and `Set<String>` are admitted. Set
formals and results join the collection-handle family as List did. The
old `Set<String>` path is deleted: its builtin signature, readiness rules,
C and LLVM emitters, foreign declarations, type special cases and four
value-result owners. The record Clone admission marker (kind 170) is now
rejected by name rather than by the kind bound that the List kinds moved
past.

## Integration run

| Check | Result |
|---|---|
| `make ci-push-linux` all, prebuilt | 158 steps passed, 3,537 s |
| Codegen bootstrap | gen2 == gen3, 131,989 lines |
| `self-host-driver-bootstrap-full-test-smoke` | gen2 == gen3, 239,471 lines |
| Zone sync and preparation contract smokes | Passed |
| Sanitizer jobs (returned-cleanup lifetime, inout member restore) | Passed |
| Gate `direct_mir_general_route_collection_value_owner.sh` | Five List and four Set programs equal on their legs and under ASan; four `Double` neighbours refused by name. It fails on the base driver |

## 2,746-program sweep

Native oracle 848,018 lines. Columns cover the 2,028 programs the
2026-11-24 native rows admit. No program left the equal column.

| Target | Equal | Refused | Other output | Admitted though native refuses |
|---|---:|---:|---:|---:|
| Default C, base → candidate | 1,536 → 1,537 | 489 → 488 | 3 → 3 | 74 → 74 |
| Default LLVM, base → candidate | 1,127 → 1,136 | 901 → 892 | 0 → 0 | 42 → 42 |

Default C moved `array_result_owned_element_set_add_copy_valid` from
refused to equal. LLVM moved nine: that program,
`collections_closure_probe`, `dedup_array_first_seen`, `list_set_basics`,
`set_intersection_manual`, `set_member_pipeline`, `set_membership_ops`,
`set_ops` and `set_string_ops`.

DRV-2 for this commit is measured together with the Queue and literal
commits that land with it, against the same base driver, in the
[Queue and literal record](2026-12-14_queue_and_literal_general_emitter.md#drv-2).
