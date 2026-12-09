# DRV-2 memory: builtin signatures seeded once, dominance from immediate dominators

Observed on 2026-12-09 KST in WSL `Ubuntu-C-WSL` (16 CPUs). One change,
measured as `7e250161a` on main `0f3daa5b8` and landed as `c636db3c2`
on `ba1d847be`. This is the first round of the
[time and memory together](../decisions/2026-12-09_compile_time_and_memory_together.md)
plan.

- Base driver: the installed release driver of
  [the input regeneration](2026-12-09_fixed_drv2_input_regenerated.md),
  SHA-256 `b83b651ad5838dee7e3541103522b1d3b886b1f08e0e5fbb69179adff195e982`.
- New driver: the same `make` build of the change's tree, SHA-256
  `165cb03a26f13fe9d75278a3771a4b72a1f4be3894c833ad9cf3550c145de450`.

Every run kept the 14 GiB address-space limit (`prlimit --as=15032385536`)
and 1,800 s. The DRV-2 input is the fixed 375,653,097-byte MIR
`c235d085…`. W1 and W2 are those of the
[stage split](2026-12-09_selfhost_compile_stage_split.md).

## Where the memory went

A scratch sampling heap profiler (loaded with `LD_PRELOAD`, one sample per
256 KiB allocated) on the base driver's DRV-2 C run estimated 6,181 MiB
live at its last recorded peak, in 2,658 stacks. Gen2 C frees no local
arrays, so most of what a run allocates stays live until the process
exits. The largest allocating routines:

| Routine | MiB | Share |
|---|---:|---:|
| `SeedSemanticBuiltinSignatures` | 1,621 | 26.2% |
| `IntentObservabilityAbiSignatureRows` (all under the seeding) | 796 | 12.9% |
| `JsonReadStringBounded` | 553 | 8.9% |
| `MirRoutineGraphDistancesAvoidingUsingQueue` | 522 | 8.4% |
| `DirectMirScalarProgramPayloadEnumVariantRowForName` | 403 | 6.5% |
| `CompileMirJsonToDirectBackendVerifiedObserved` (the input text) | 358 | 5.8% |
| `DirectMirAbiRowIdentityText` | 345 | 5.6% |
| `CompilerRuntimeCallAbiRow` | 204 | 3.3% |

## Two repeated operations

| Operation | Before | Now |
|---|---|---|
| Builtin signature table | `DirectMirScalarProgramBuiltinSignatureFactFromName` seeded the whole table, intent observability rows included, for every builtin call it looked up. | `SemanticBuiltinSignatureTableSeeded()` runs once per program in the callable inventory. The inventory keeps the table outside its digest, and consumers read it by `ref`. An unseeded or empty table is refused. |
| Block dominance | Phi predecessor binding and backedge headers asked whether A dominates B with a breadth-first walk that avoids A, which allocates distance arrays for each query. | The routine fact index computes immediate dominators once per routine (Cooper, Harvey and Kennedy) as `block_immediate_dominators`. A query walks the dominator chain for at most the block count. An unreachable block gets -1 and every block dominates it, which matches the old walk. A cycle or an out-of-range parent answers false. `MirRoutineGraphDistancesAvoidingUsingQueue` and the dominance query proof are deleted. |

The first version kept phi binding on the old walk and computed the
dominators beside it. W2 peak RSS rose by 3,212 KiB (7,587,908 to
7,591,120). Moving phi binding and backedge headers onto the dominators
removed the walk, and W2 then fell by 137,716 KiB.

## Runs

DRV-2, alternating, in one session (load average 1.74 to 2.04):

| Run | Wall | User | System | Peak RSS (KiB) | Stop |
|---|---:|---:|---:|---:|---|
| base 1, C | 1:27.34 | 75.75 s | 11.27 s | 11,195,892 | collection ownership transition 7689 |
| new 1, C | 1:13.28 | 68.47 s | 4.94 s | 5,367,444 | same |
| base 2, C | 1:26.68 | 74.81 s | 11.49 s | 11,195,916 | same |
| new 2, C | 1:13.65 | 67.64 s | 6.27 s | 5,366,676 | same |
| new, LLVM | 1:13.59 | 68.82 s | not recorded | 5,367,316 | same |

W1 and W2, alternating:

| Run | W1 wall | W1 user | W1 peak RSS (KiB) | W2 wall | W2 user | W2 peak RSS (KiB) |
|---|---:|---:|---:|---:|---:|---:|
| base 1 | 1:08.63 | 63.08 s | 5,545,116 | 1:42.73 | 95.42 s | 7,587,588 |
| new 1 | 1:07.56 | 62.46 s | 5,544,448 | 1:44.44 | 96.33 s | 7,449,872 |
| base 2 | 1:08.72 | 64.12 s | 5,545,220 | 1:42.54 | 96.11 s | 7,587,812 |
| new 2 | 1:06.80 | 61.75 s | 5,544,672 | 1:40.41 | 94.13 s | 7,449,908 |

The W1 MIR is equal between the drivers and the W2 C is equal to the
base's. DRV-2 peak RSS fell 52% (10.68 to 5.12 GiB), user time 10%
(75.3 to 68.1 s, the means of the pairs) and wall time 16%, and the stop
did not move. W2 peak RSS fell 1.8% and W1's did not change. The W1 and W2
times stayed within the noise of the pairs: one W2 pair rose 1.7% in wall
time and the other fell 2.1%.

## Gates

- `mir_cfg_graph_query_owner_smoke.sh`: backedge headers and dominance over
  six graphs agree with the old walk. Forged dominator arrays (`[0,2,1]`,
  a cycle, and `[0,7]`, out of range) answer false, and an array whose
  length differs from the block count makes the headers invalid. Two
  structural merge expectations were stale before this change (they also
  failed at base) and now follow the closed-arm rule of `e68881913`.
- `phi_dominance_owner.sh` (was `phi_dominance_reuse_owner.sh`): dominance
  over every block pair, -1 and the count included, agrees with the walk;
  phi bindings are ready; C and LLVM emit.
- `effect_builtin_normalized_owner.sh`: 32 controls, the unseeded and empty
  table refusals included.
- The three gates run in `ci-push-linux` with the installed-pair self-host
  gates.

## Validation

On `7e250161a`, in one tree, with the driver built by
`self_host_compiler_build.sh` (gcc, `test` profile, SHA-256 `3c537b8c…`):

- Codegen bootstrap: gen2 == gen3 (130,253 lines).
- `make ci-push-linux`, all shards, prebuilt pair: 150 of 152 steps
  passed. Both failures were in the change itself, and both are fixed in
  the landed commit:
  - `gate-script-reachability`: `effect_builtin_normalized_owner.sh` was
    still in the manual gate inventory after it became a CI step;
  - `language-keyword-registry`: the language word inventory had not been
    regenerated.
- The two sanitizer jobs, the runtime clock smoke and the scalar widening
  smoke passed.
- 2,746-program sweep: every program is in the same class as in the
  published sweep of `dc32f795d`. Default C: 1,531 runtime equal, 494 refused by
  self-host, 3 other output, 74 admitted though native refuses. Default
  LLVM: 1,087, 941, 0 and 42.
- DRV-2 C and LLVM stopped at collection ownership transition 7689 under
  the limits, at 5,370,140 and 5,370,420 KiB peak RSS. The `test` profile
  build took 14:05 and 13:31; the release timings are in the tables above.
  The first attempt passed the input by an absolute path, which the
  driver's path policy refuses, and was rerun with the relative path.

On `c636db3c2`, the landed commit, rebased on round 7 (`ba1d847be`) with
both fixes, same tree and build (driver SHA-256 `5b2a677d…`):

- The inventory regeneration changed no file.
- Codegen bootstrap: gen2 == gen3 (130,430 lines).
- `make ci-push-linux`, all shards, prebuilt pair: all 152 steps passed
  (4,808 s). The sanitizer jobs and the two smokes passed.
- `make self-host-driver-bootstrap-full-test-smoke`: the integrated
  MIR-consumer fixpoint holds, gen2 == gen3 (232,486 lines), over 822,483
  lines of native oracle C.
- Sweep: the same counts in every class as above.
- DRV-2 C and LLVM: the same stop, 5,369,500 and 5,369,620 KiB peak RSS
  (`test` profile, 14:26 and 13:44).

## Next

The next round takes the three repeated operations left in the table:

- the payload enum variant lookup builds a canonical name per row to
  compare it;
- the ABI row identity text grows one string by appending each value;
- the runtime call ABI index renders up to 280 row texts per lookup.

After that, DRV-2 has to get past the stop. Then the MIR JSON round trip
(W2's rebuild and second semantic pass, 41% of W1 + W2) is the largest
remaining cost.
