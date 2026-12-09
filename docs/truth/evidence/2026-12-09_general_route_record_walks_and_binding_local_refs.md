# General route: record walks and binding LocalRefs

Observed on 2026-12-09 and 2026-12-10 KST in WSL `Ubuntu-C-WSL` (16 CPUs).
Six commits on main `535f7d1c8`:

- `9dce4b38d`: the general route's `for` walks `Array<record>` and keeps
  same-named locals apart from a later range binding.
- `1213d96b0`: a MIR row whose expr1 graph reads a loop, foreach or match
  binding carries `expr1_local_refs`, and the general route reads it.
- `299533af6`: one function checks both LocalRef lanes. `1213d96b0` had put
  `local_ref_validation_owner.pgy` one counted line over its cap of 70.
- `009c874b3`: each match payload binding carries the LocalRef
  `match:<case InstructionId>:<payload ordinal>`. The canonical
  InstructionId pass rebinds it, and the general route derives the same
  identity from the case instruction.
- `f2fbd4d75`: the general route allocates the expr1 lane only in routines
  that carry it, and range scope admission allocates its per-name counts
  once per routine.
- `101942109`: each match payload binding gets its type as a fresh String.
  `009c874b3` had lent elements of an `Array<String>` defined inside the
  match arm loop to the routine build, which the general route refuses
  (see [Regenerated input](#regenerated-input)).

## Integration at `1213d96b0`

Other lanes loaded the machine (load average 3.5 to 7) during this run.

| Step | Result |
|---|---|
| Native build, `make pgy` | `bin/pgy` SHA-256 `838c13fd…` |
| Codegen bootstrap | gen2 == gen3, 130,471 lines (831 s) |
| Installed driver (test profile) | SHA-256 `8bb55910…` |
| Driver bootstrap, oracle part | 823,379 lines of native oracle C |
| `make ci-push-linux` (all, prebuilt) | 151 of 152 steps. Step 105, `self-host-preparation-contract-test-smoke`, failed: `local_ref_validation_owner.pgy` has 71 counted lines, cap 70. `299533af6` fixes it |
| Full driver bootstrap | gen2 == gen3, 232,715 lines (1,425 s) |

## Integration at `f2fbd4d75`

| Step | Result |
|---|---|
| Native build | `bin/pgy` SHA-256 `838c13fd…` |
| Codegen bootstrap | gen2 == gen3, 130,464 lines |
| Installed driver (test profile) | SHA-256 `c8ae02ba…` |
| Driver bootstrap, oracle part | 824,162 lines of native oracle C |
| `make ci-push-linux` (all, prebuilt) | WSL restarted at 23:43 while the suite ran (`make: *** [ci-push-linux] Hangup`). Rerun on the same tree and binaries: 153 of 153 steps (4,941 s) |
| Full driver bootstrap | gen2 == gen3, 232,920 lines (1,642 s) |

## Integration at `101942109`

| Step | Result |
|---|---|
| Native build | `bin/pgy` SHA-256 `838c13fd…`, unchanged |
| Codegen bootstrap | gen2 == gen3, 130,464 lines (1,005 s) |
| Installed driver (test profile) | SHA-256 `0bdab9b1…` |
| Driver bootstrap, oracle part | 824,173 lines of native oracle C |
| `make ci-push-linux` (all, prebuilt) | 153 of 153 steps (5,820 s) |
| Full driver bootstrap | gen2 == gen3, 232,916 lines (1,903 s) |
| Fixed DRV-2, test profile, beside the suites above | C and LLVM stop at 7689: 17:22.03 / 17:20.13, 3,264,588 / 3,264,480 KiB |
| Canonical program republished, test profile | The same bytes as the release driver's (`c5cfa16b…`), 4:18.69, 5,450,184 KiB; C and LLVM stop at 7703 |

## Default-route sweep

The 2,746 programs. Columns cover the 2,028 programs native admits.

| Revision | Default C equal | Refused | Other | Default LLVM equal | Refused |
|---|---:|---:|---:|---:|---:|
| `e5aebda2a` (earlier sweep) | 1,531 | 494 | 3 | 1,087 | 941 |
| `1213d96b0` | 1,531 | 494 | 3 | 1,090 | 938 |
| `f2fbd4d75` | 1,531 | 494 | 3 | 1,091 | 937 |
| `101942109` | 1,531 | 494 | 3 | 1,091 | 937 |

The three LLVM programs that moved from refused to equal at `1213d96b0`:
`backend_compare/array_elem_class_literal`,
`backend_compare/array_elem_class_method` and
`function_param_flow_summary/default_aggregate_move_loop_element_read_valid`.
At `f2fbd4d75`, `backend_compare/enum_match_complex_body` moved from
refused to equal on default LLVM. No program moved the other way. No
program changed between `f2fbd4d75` and `101942109`.

## Gates outside push CI

No push CI job runs these seven gates (`mir_json_parity.sh` runs only in
the tag and manual `Self-host parity` workflow). Each fails with the same
message on a clean `535f7d1c8`, on `f2fbd4d75` and on `101942109`, each
with its release driver:

| Gate | Message |
|---|---|
| `direct_mir_scalar_payload_enum_match_binding_owner.sh` | c projection failed |
| `mixed_arity_enum_match_owner.sh` | mixed direct/c projection |
| `match_scrutinee_single_evaluation_owner.sh` | match owner no longer materializes a typed temporary |
| `codegen_qualified_kind_match_owner.sh` | c values failed |
| `collection_borrowed_descriptor_read.sh` | `ast_collection_descriptor_retention_entry_owner.pgy` has 47 lines; cap is 45 |
| `inout_array_storage_admission.sh` | c observer compilation failed |
| `mir_json_parity.sh` | `missing_return` at node 17 |

A program that reads `ref outer: Outer`, where `Outer` has the payload
`Wrap(Inner, Int)` and `Inner` is another enum, through a nested match
prints `10`, `15`, `0` natively. Both drivers refuse it on C and LLVM with
`owned array result has no fresh or transferred storage owner`; the cause
is not pinned.

## Fixed DRV-2: time and memory

Release drivers (`make` profile of `self_host_compiler_build.sh`), C target,
fixed input `c235d085…`, runs alternating with base `535f7d1c8` in each
session. Every run stops at collection ownership transition 7689.

| Session | Driver | Wall | User | Peak RSS (KiB) |
|---|---|---:|---:|---:|
| 1 (load 3.7 to 4) | `535f7d1c8` | 1:02.69 / 1:02.30 | 60.33 / 59.92 s | 3,261,968 / 3,261,540 |
| 1 | `1213d96b0` | 1:01.96 / 1:02.58 | 59.62 / 60.29 s | 3,264,404 / 3,263,892 |
| 2 (load 1) | `535f7d1c8` | 0:59.10 / 0:58.08 | 55.84 / 54.98 s | 3,260,328 / 3,260,384 |
| 2 | `009c874b3` | 0:57.09 / 0:58.26 | 55.26 / 54.76 s | 3,263,156 / 3,263,104 |
| 3 (load 1) | `535f7d1c8` | 0:58.80 / 0:57.74 | 54.73 / 54.33 s | 3,260,396 / 3,260,084 |
| 3 | `f2fbd4d75` | 0:56.75 / 0:56.73 | 55.14 / 54.66 s | 3,261,556 / 3,260,916 |
| 4 (load 1) | `535f7d1c8` | 1:04.30 / 1:07.60 / 1:07.04 / 1:06.68 | 61.74 / 62.95 / 62.99 / 62.60 s | 3,260,124 / 3,260,376 / 3,260,356 / 3,260,532 |
| 4 | `101942109` | 1:08.17 / 1:06.75 / 1:06.17 / 1:05.99 | 64.17 / 62.74 / 61.82 / 62.06 s | 3,261,472 / 3,261,152 / 3,261,340 / 3,261,136 |

Session 4 ran the two drivers in turn, base first for two rounds and then
the new driver first for two; its mean user time is 62.57 s on the base
and 62.70 s on `101942109`. User time stays within the spread of the
pairs.

Peak RSS rose about 2.7 MB at `1213d96b0` and `009c874b3`. Within a session
two runs of one driver differ by at most 650 KiB and every pair shows the
rise, so it is not noise. Sampling the driver's VmRSS every 0.2 s per
consumer stage put all of it in graph planning (peak
3,260,236 to 3,260,372 KiB on the base, 3,262,688 to 3,262,856 KiB at
`009c874b3`); the input and scalar-route stages were equal. The driver's
emitted C (27.8 MB) holds about 230 Array release calls and the wire
builder releases none of its arrays, so a routine's planning allocations
outlive it: graph planning grows the process from 1.75 to 3.11 GiB.
`1213d96b0` added two arrays with one entry per instruction for the expr1
lane in every routine;
`f2fbd4d75` allocates them only in a routine that carries the lane. About
1 MB (0.03%) of the rise remains and its holder is not identified.

## Regenerated input

The driver of each integration run (test profile unless marked) published
the canonical program's MIR, then consumed it under the same limits.

| Driver | Producer | Bytes, SHA-256 | Rows with `expr1_local_refs` | Match refs | C stop | LLVM stop |
|---|---|---|---:|---:|---|---|
| `1213d96b0` | 4:21.51, 5,446,392 KiB | 376,354,093, `6e0009dc…` | 82 | none | 7695, 14:23.93, 3,274,064 KiB | 7695, 14:16.82, 3,274,052 KiB |
| `f2fbd4d75` | 3:43.41, 5,451,200 KiB | 376,607,794, `35125f75…` | 82 | 6 | 5076, 12:30.93, 2,934,328 KiB | 5076, 12:37.09, 2,934,060 KiB |
| `101942109` (release) | 0:57.23, 5,446,808 KiB | 376,606,235, `c5cfa16b…` | 82 | 6 | 7703, 1:06.47, 3,273,640 KiB | 7703, 1:07.02, 3,273,476 KiB |

A stop ordinal counts the entry point as 0, so it is one above the MIR
routine index of a routine listed before `Main`. Transition 7689 on the
fixed input, 7695 at `1213d96b0` and 7703 at `101942109` all name
`DirectMirScalarProgramAppendExpression`; the landing adds routines before
it.

The input published by `f2fbd4d75` stopped earlier, at
`SelfMirLowerMatchFromArtifact`. The input decides that stop: the
`1213d96b0`, `009c874b3` and `f2fbd4d75` release drivers all stop at 5076
on it, and the `f2fbd4d75` release driver stops at 7695 on the input of
`1213d96b0`. A driver logging each refusal of the transition owner named
the check for a re-entered empty-literal `Array<String>` whose element
leaves the routine: the `binding_types` Array that `009c874b3` filled in
the match arm loop and passed element by element to
`SelfMirRoutinePushLocal`. `101942109` removes that Array from the loop.

The fixed input stays `c235d085…`; regenerating it is an
[open decision](../decisions/2026-12-09_open_fixed_drv2_input_for_new_local_refs.md).
