# DRV-2 memory: four per-lookup allocations removed

Observed on 2026-12-09 KST in WSL `Ubuntu-C-WSL` (16 CPUs). One change,
`e5aebda2a` on main `2ea719b44`. This is the second round of the
[time and memory together](../decisions/2026-12-09_compile_time_and_memory_together.md)
plan; the [first round](2026-12-09_drv2_builtin_table_and_immediate_dominators.md)
is the base.

- Base driver: `make` release build of `2ea719b44`, SHA-256
  `5075e62588aca8a26be3dc7c76405d1e6a589b5649d5631aa69c2ee3192c7938`.
- New driver: the same build of `e5aebda2a`, SHA-256
  `88f7acee6466d02c2a22edbd3592427c2678eb1c07ee14747b5a0bf44bae1433`.

Every run kept the 14 GiB address-space limit and 1,800 s. The inputs and
workloads are those of the first round. Nothing else ran on the machine
(load average 0.98 at the start, 1.00 at the end).

## Where the memory went

The scratch heap sampler (one sample per 256 KiB allocated) on the base
driver's DRV-2 C run estimated 3,087 MiB live at its last recorded peak,
in 2,270 stacks:

| Routine | MiB | Share |
|---|---:|---:|
| `JsonReadStringBounded` | 556 | 18.0% |
| `DirectMirScalarProgramPayloadEnumVariantRowForName` | 384 | 12.4% |
| `CompileMirJsonToDirectBackendVerifiedObserved` (the input text) | 358 | 11.6% |
| `DirectMirAbiRowIdentityText` | 349 | 11.3% |
| `CompilerRuntimeCallAbiRow` and the row builders under it | 306 | 9.9% |
| `MirExpressionGraphSequenceAppend` | 178 | 5.8% |

## Four per-lookup allocations

| Site | Before | Now |
|---|---|---|
| `JsonReadStringBounded` | A literal with an escape was decoded one character at a time: one string per character, then the join. The fixed input has 132,751 such literals, 14,431,720 characters in all (253,369,992 in the 22.9 million literals without one). | Each run of plain characters between escapes is one substring. The output bytes are the same. |
| `DirectMirScalarProgramPayloadEnumVariantRowForName` | Built the canonical `owner_variant` name of every row to compare it with the target. | Compares through `SemanticCallableCanonicalDeclaredNameEquals`, which allocates nothing. |
| `DirectMirAbiRowIdentityText` | Appended each length-prefixed value to one growing string, which copies the string once per value. | Joins the pieces once. |
| `CompilerRuntimeCallAbiRowIndex` | Rendered the row text of up to 280 rows per lookup and matched a `domain|operation|` prefix. | The row builders return `CompilerRuntimeCallAbiRowInput`; the index compares the domain and operation fields and only the matching row is rendered. A query containing `|` no longer matches by prefix. |

## Runs

DRV-2, alternating:

| Run | Wall | User | System | Peak RSS (KiB) | Stop |
|---|---:|---:|---:|---:|---|
| base 1, C | 1:00.63 | 55.95 s | 4.76 s | 5,368,272 | collection ownership transition 7689 |
| new 1, C | 0:57.08 | 54.07 s | 2.85 s | 3,260,692 | same |
| base 2, C | 1:00.52 | 55.96 s | 4.58 s | 5,367,780 | same |
| new 2, C | 0:57.77 | 53.94 s | 2.91 s | 3,261,396 | same |
| base, LLVM | 0:59.86 | 56.13 s | 4.53 s | 5,367,780 | same |
| new, LLVM | 0:57.83 | 54.05 s | 2.89 s | 3,260,756 | same |

W1 and W2, alternating:

| Run | W1 wall | W1 user | W1 peak RSS (KiB) | W2 wall | W2 user | W2 peak RSS (KiB) |
|---|---:|---:|---:|---:|---:|---:|
| base 1 | 0:48.95 | 44.44 s | 5,547,064 | 1:15.86 | 69.99 s | 7,451,368 |
| new 1 | 0:49.85 | 44.08 s | 5,434,700 | 1:13.69 | 68.21 s | 6,398,596 |
| base 2 | 0:49.35 | 44.64 s | 5,546,952 | 1:14.84 | 69.55 s | 7,450,692 |
| new 2 | 0:50.41 | 44.73 s | 5,434,848 | 1:14.02 | 68.43 s | 6,398,508 |

The W1 MIR is equal between the drivers and the W2 C is equal to the
base's. DRV-2 peak RSS fell 39% (5.12 to 3.11 GiB) and user time 3.5%;
the stop did not move. W2 peak RSS fell 14% and user time 2.1%. W1 peak
RSS fell 2.0%. W1 used the same CPU time, user plus system (49.20 to
49.02 s and 49.53 to 49.51 s), but its wall time rose 1.8% and 2.1%. Two
pairs cannot tell that rise from noise; the next round's W1 pairs will
show whether it stays.

The sampler on the new driver's DRV-2 C run estimated 1,948 MiB live at
the peak. The input text (358 MiB) is now the largest allocating routine.

## Gates

- `json_bounded_string_owner_smoke.sh`: the fixture adds a literal with
  escapes at both ends and back to back; C and LLVM decode it exactly.
- `runtime_call_abi_row_manifest_parity.sh`: the rows equal the native
  manifest.
- The component contract caps.

## Validation of `e5aebda2a`

In one tree, with the driver built by `self_host_compiler_build.sh` (gcc,
`test` profile, SHA-256 `051279cf…`):

- The inventory regeneration changed no file.
- Codegen bootstrap: gen2 == gen3 (130,441 lines).
- `make ci-push-linux`, all shards, prebuilt pair: all 152 steps passed
  (4,772 s). The two sanitizer jobs, the runtime clock smoke and the
  scalar widening smoke passed.
- `make self-host-driver-bootstrap-full-test-smoke`: the integrated
  MIR-consumer fixpoint holds, gen2 == gen3 (232,498 lines), over 822,531
  lines of native oracle C.
- 2,746-program sweep: every program is in the same class as on the round 1
  commit. Default C: 1,531 runtime equal, 494 refused by self-host, 3 other
  output, 74 admitted though native refuses. Default LLVM: 1,087, 941, 0
  and 42.
- DRV-2 C and LLVM stopped at collection ownership transition 7689 under
  the limits, at 3,263,076 and 3,264,084 KiB peak RSS (`test` profile,
  14:11 and 13:38).

## Next

At the stop the consumer now holds 3.1 GiB of the 14 GiB address space and
runs for 57 s, so memory no longer stops DRV-2: the stop at 7689 is a
collection ownership transition refusal. Further memory work waits until a
run past that refusal shows a stage that needs it.

The largest repeated operation left is recorded for that case. Each fact
family that needs a routine fact index builds its own: the array Int,
array String and array Bool facts in route admission, then the scalar CFG
graph input. `BuildMirRoutineFactIndex` holds 544 MiB (27.9%) inclusive on
the new driver. Built once per routine in route admission and carried by
the route fact, the four builds become one, about 400 MiB less by this
profile.
