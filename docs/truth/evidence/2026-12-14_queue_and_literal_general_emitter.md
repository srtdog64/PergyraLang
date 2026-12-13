# Queue values and collection literals on the general MIR route

Observed on 2026-12-14 KST in WSL `Ubuntu-C-WSL` (16 CPUs). Two commits on
top of the [Set commit](2026-12-14_set_general_emitter.md) `923ac04d7`:
`5836e91ae` (Queue values) and `4717da2c0` (literals). The plans are in the
work directive's
[slice 4](../../agent_work_directives/list_general_emitter_2026-12-13.md#slice-4-queue-values)
and [slice 5](../../agent_work_directives/list_general_emitter_2026-12-13.md#slice-5-collection-literals)
sections. The integration ran on `4717da2c0` itself, the commit that lands.
The candidate driver is `375695dfb91db152…`; the sweep base is the Set
candidate driver `a4b50e7c5205d837…`, and the DRV-2 base is the List
parameter driver `945ff2cba4efaeff…`. The native compiler
`1be5d81a4a7adbd4…` is the same on every side.

## Change

Queue joins List and Set in the element-collection owner: `QueueNew`,
`QueuePush`, `QueuePop`, `QueueSize` and `QueueEmpty` on `Queue<Int>` and
`Queue<String>` locals, formals and results. A popped String gets its own
kind, `QueuePopString`, so it is treated as a fresh String. A pushed fresh
String is freed after the call, because the push copies it.

A `[...]` or `{...}` literal whose expected type is an admitted List, Set or
Queue becomes one expression of kind 184. Each element is evaluated once and
inserted in order. A fresh String element is freed after its insert, and
the expression records one retirement bit per element. Past index 59 a
possibly fresh String element is refused by name
(`collection-literal-element`), because the bits run out there. An empty
`{}` or `[]` takes the family's constructor.

## Integration run

| Check | Result |
|---|---|
| `make ci-push-linux` all, prebuilt | 158 steps passed, 3,544 s |
| Codegen bootstrap | gen2 == gen3, 131,989 lines |
| `self-host-driver-bootstrap-full-test-smoke` | gen2 == gen3, 240,284 lines, 1,300 s |
| Sanitizer jobs (returned-cleanup lifetime, inout member restore) | Passed |
| Gate `direct_mir_general_route_collection_value_owner.sh` | 5 List, 4 Set, 4 Queue and 5 literal programs equal on their legs and under ASan; 7 neighbours refused by name |

## 2,746-program sweep

Native oracle 851,227 lines. Columns cover the 2,028 programs the
2026-11-24 native rows admit. No program left the equal column.

| Target | Equal | Refused | Other output | Admitted though native refuses |
|---|---:|---:|---:|---:|
| Default C, Set → this | 1,537 → 1,538 | 488 → 487 | 3 → 3 | 74 → 74 |
| Default LLVM, Set → this | 1,136 → 1,147 | 892 → 881 | 0 → 0 | 42 → 42 |

Default C moved `array_result_owned_element_queue_push_copy_valid` from
refused to equal. LLVM moved eleven: that program,
`empty_literal_collection_result`, `list_literal_context`, `queue_ops`,
`queue_levelorder_sim`, `queue_pop_string`, `queue_state_ops`,
`queue_string_ops`, `queue_workload_sim`, `sequence_literal_list_queue`
and `set_literal_basic`.

## DRV-2

Active fixed input `3233381a…` with a 14 GiB address-space limit and 1,800 s
per process, on a quiet machine. The base is the List parameter driver
`945ff2cb…`; the candidate `375695df…` carries the Set, Queue and literal
commits. Both are test-profile builds. One C pair ran, then three LLVM pairs.
The second and third LLVM pairs ran the candidate first. Every run exits 1
at the known refusal, scalar CFG readiness 26.

| Run | Base wall / user | Candidate wall / user | Base / candidate peak RSS (KiB) |
|---|---:|---:|---:|
| C | 571.65 / 568.63 s | 566.92 / 564.81 s | 3,454,104 / 3,453,592 |
| LLVM 1 | 563.76 / 561.00 s | 568.24 / 564.93 s | 3,454,088 / 3,453,144 |
| LLVM 2 | 561.15 / 557.33 s | 569.20 / 565.36 s | 3,452,596 / 3,452,688 |
| LLVM 3 | 587.91 / 583.35 s | 556.71 / 552.81 s | 3,452,616 / 3,452,772 |
| LLVM mean | 570.94 / 567.23 s | 564.72 / 561.03 s | 3,453,100 / 3,452,868 |

The base driver's own LLVM runs span 561.15 to 587.91 s, and every
candidate run falls inside that span. Mean wall time, mean user time and the
largest peak RSS are lower for the candidate on both targets.
