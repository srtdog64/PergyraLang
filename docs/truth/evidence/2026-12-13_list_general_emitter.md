# Routine-local List values on the general MIR route

Observed on 2026-12-13 KST in WSL `Ubuntu-C-WSL` (16 CPUs). Candidate
`0bb3d060e` on base `483566a27`, one commit, plan in the
[work directive](../../agent_work_directives/list_general_emitter_2026-12-13.md).
The base driver is `954c47001838870d…`, built from `7a655d4f2`; no `src/`
file changed between that revision and `483566a27`. The candidate driver is
`16d40f2b269efffb…`. The native compiler `1be5d81a4a7adbd4…` is the same on
both sides.

## Change

The general route (scalar program and scalar CFG, C and LLVM) now emits
routine-local `List<Int>` and `List<String>` values: `ListNew`,
`ListPush`, `ListGet`, `ListSet`, `ListRemove`, `ListSize` and `for x in
list`. The semantic collection call protocol gives each operation's arity
and argument roles. A List type is admitted only when the C runtime fact and
the new LLVM raw-export fact (`list_llvm_runtime_owner.pgy`) agree on it.
A fresh String operand of `ListPush` or `ListSet` is freed after the call,
as for `MapSet`. List parameters, results, record fields, list literals and
other element types are still refused, each with a named reason.

## Integration run

| Check | Result |
|---|---|
| `make ci-push-linux` all, prebuilt | 158 steps passed, 3,520 s |
| Codegen bootstrap | gen2 == gen3, 132,013 lines |
| `self-host-driver-bootstrap-full-test-smoke` | gen2 == gen3, 239,448 lines |
| Zone sync and preparation contract smokes | Passed |
| Sanitizer jobs (returned-cleanup lifetime, inout member restore) | Passed |
| New gate `direct_mir_general_route_list_value_owner.sh` | Two List programs equal on five legs and under ASan; a `List<Double>` local and a `List<Int>` parameter refused by name |

## 2,746-program sweep

Native oracle `847,962` lines. Columns cover the 2,028 programs the
2026-11-24 native rows admit. No program left the equal column.

| Target | Equal | Refused | Other output | Admitted though native refuses |
|---|---:|---:|---:|---:|
| Default C, base → candidate | 1,532 → 1,536 | 493 → 489 | 3 → 3 | 74 → 74 |
| Default LLVM, base → candidate | 1,103 → 1,122 | 925 → 906 | 0 → 0 | 42 → 42 |

C moved four programs from refused to equal:
`function_param_flow_summary/array_result_owned_element_list_{push,set}_copy_valid`
and `unknown_string_store/list_{get,let}_pushed_then_set_copied_valid`.
LLVM moved those four and 15 more: seven `backend_compare` List programs
(`for_in_list_int`, `list_get_string`, `list_int_loop`, `list_mutation_ops`,
`list_ops`, `list_push_get_loop`, `list_shadow_scope_metadata`), seven
`foreach_string_borrow/list_*` programs and
`unknown_string_store/list_let_field_then_remove_copied_valid`.

Of the 39 List programs native admits, the general LLVM route still refuses
20: seven stop at a List parameter or result, seven at another element or
collection type (`List<Double>`, `List<HashMap>`, `List<Event>`, `Set<Int>`,
`Queue<Int>`, `HashMap<Int, Array<Int>>`), one at a list literal, one at
`Clone(ListGet(...))` inside a record constructor, and four in the
self-host semantic phase.

## Peak memory on DRV-2

The first candidate, `45800994a`, raised DRV-2 peak RSS by 57 MiB. In a
quiet alternating run on the earlier input (`.tmp/drv2-regen-a1608bfb3`,
376,606,235 bytes) the base driver peaked at 2,661,028 KiB (C) and
2,660,984 KiB (LLVM), the first candidate at 2,717,872 and 2,718,296 KiB,
with equal wall time. Sampling RSS every 0.5 s showed both drivers equal
through `scalar-route:done` (1,071 MiB), and the gap growing steadily
through `graph-plan` to 57 MiB. The cause was
`DirectMirScalarProgramListTypeReady`: the readiness and local-type checks
call it for every local type, and for each name it built both the LLVM and
the C List fact, canonicalizing the name twice. The driver C does not free
those local strings. The DRV-2 MIR has no List value; its 99 `List<Int>`
occurrences are string literals in the compiler.

`0bb3d060e` returns `false` before any allocation for a name that does not
contain both `<` and `List`, since a constructed type's nominal base is the
trimmed text before its `<`, and builds the C fact only when the LLVM fact
holds. The sampled peak returned to 2,659,580 KiB.

On the active fixed input (`3233381a…`, 376,606,076 bytes), quiet and
alternating, 14 GiB address-space limit, 1,800 s deadline. Both drivers
are test-profile builds, so the times are not comparable with the
release-driver rows in [measurements](../state/measurements.md):

| Driver | Target | Wall time | User time | Peak RSS (KiB) |
|---|---|---:|---:|---:|
| Base `954c4700…` | C | 9:46.63 | 583.66 s | 3,454,600 |
| Candidate `16d40f2b…` | C | 9:25.25 | 562.51 s | 3,453,904 |
| Base `954c4700…` | LLVM | 9:40.44 | 577.36 s | 3,454,952 |
| Candidate `16d40f2b…` | LLVM | 9:23.26 | 560.06 s | 3,453,560 |

All four exit 1 with `program_readiness=26`, the refusal recorded for this
input before the change.
