# Fixed DRV-2 independent routine census

The published source was `65d7f8d3418f29eccedea267c9f51236338cb49d`.
Its driver source matched the preceding compiler revision `9bb6a8758`.
The input was the full 363,248,436-byte fixed MIR with SHA-256
`ab7d3d61e1493616590a98420a181e35cd20f61bf50d04ef9d7a3ce677c4d991`.

The diagnostic build used the existing routine admission with fresh typed
storage per routine and the original callable inventory. It stopped each
routine at its first refusal. It exited with status 42 before a whole-program
graph could be sealed. No C or LLVM output was published.

| First diagnostic | Routines |
| --- | ---: |
| Collection ownership transition | 23 |
| Match binding LocalRef | 15 |
| Instruction kind | 13 |
| Builtin call | 6 |
| Direct call | 5 |
| Value type plan | 3 |
| Statement, literal use, leaf operand, local inventory | 4 |
| Total | 69 |

All 8,663 routine entries were inspected. The run took 23m 14s and peaked at
13,399,388 KiB under the existing 14 GiB address-space cap and 30-minute
limit.

This inventory groups candidate work. Independent routine admission can
disagree with the cumulative plan. For example, the census reported 624
and 628, which the published C and LLVM replays passed before reaching 2694.
Later checks within refused routines, final ownership validation and
emission still require cumulative replay.

An independent scan of the raw receipts found 769 `handed-off` rows. Four
have re-entered empty literal births, two each in
`SemanticAstFutureLifecycleAdmissionFromFacts` and
`SemanticAstSlotReleaseAdmissionFromFacts`. They feed the same two
`SemanticFutureBindings` fields. The
[production replay](2026-12-03_drv2_loop_constructor_handoff.md) established
the first of those routine stops. The same replay and the focused check are
required to establish that a replacement driver closes the group.
