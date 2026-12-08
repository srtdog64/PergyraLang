# Installed driver compiling the compiler: two repeated semantic queries removed

Observed on 2026-12-08 KST in WSL `Ubuntu-C-WSL` (16 CPUs). The change is
`e70595142` on `3c5480c5d`. Its tree is the same as `b897899a2`, the tree
every run below used. The driver code is the same as `0ddc78053`; the later
commits change only the probe fixture, the gate script and the generated
inventory.

- Base driver: `bin/pgy-self-driver` built from `54788850c`, SHA-256
  `6c028431c5843b8c8f2ba7408577e19f2477a981f5395f99f25987c0464682bf`.
- New driver: SHA-256
  `440c1dfc699f03a51e19e4fcda28b6598bbe32dd1cb7b0f8cd10192445f4066c`.

Every run kept the 1,800 s deadline and the 14 GiB address-space limit.

## Workload

The self-host phases of `self-host-driver-bootstrap-full-test-smoke`. On
`68e92f5b2` its profile receipt gives 2,234.7 s in total, and five phases
run the self-host driver: 1,208.0 s. Two of them are reproduced alone:

- W1, source to MIR:
  `--emit-mir-json-verified src/self_hosted/compiler/driver/driver_bootstrap_main.pgy --pressure-owned-full-fixpoint`
  This is the receipt's `full_mir_seed`.
- W2, MIR to C:
  `--mir-json IN --observe-mir-consumer-stages`
  This is the receipt's `gen2_emit` and `gen3_emit`. IN is the 371,614,338-byte
  MIR of `54788850c`'s compiler source, SHA-256 `59a16573…`.

W2 re-runs the full semantic verification: the MIR to AST round trip.

The largest receipt phase, `driver_oracle_emit`, is the native compiler and
was not changed. `--mir-json-backend=c`, the fixed DRV-2 route, is not part
of the bootstrap and was not changed.

## Repeated operations

Base driver, gdb stacks every 5 s. The run times include the gdb overhead.

| | W1 (45 samples) | W2 (55 samples) |
|---|---:|---:|
| A. `SemanticAstOwnedStringStoreLandingPlanSelect` asks `SemanticAstExpressionGraphOwnerAstNode` once per call node. That is a reverse scan over every surface row and lane of an unchanged surface. | 15 | 12 |
| B. `SemanticAstNamedValueBoundaryVerdictFromResolvedFacts` runs `SemanticAstExpressionSurfaceBorrowReady`, a whole-surface and whole-arena check, for every direct call with an inout formal. | 10 | 13 |

## Change

- `diagnostic_span_owner.pgy` builds `SemanticAstExpressionGraphOwnerIndex`
  once per landing-plan selection.
  - Row and lane order are kept, and the first holder wins.
  - The index is exact only when no lane walk reaches a node twice and no
    walk goes past the scan's budget. Otherwise every read uses the scan.
- `ast_inout_argument_alias_verdict_owner.pgy` issues
  `SemanticAstInoutSurfaceReadiness` once per named-value verdict.
- Both refuse a read when the surface, arena or artifact counts differ from
  the ones they were issued for.
- In verification mode, both replay the original query on every read and
  refuse on any divergence. Production issues both with verification off.

## After

Two clean pairs (no gdb) on the same inputs. The second pair ran new first,
with a load average of 1 to 2 before each run. The first pair ran base first
under more load; the bootstrap and the sweep shared the machine with
another lane.

| Run | Driver | Wall time | User time | Peak RSS (KiB) |
|---|---|---:|---:|---:|
| W1, pair 2 | base | 2:46.58 | 162.5 s | 5,416,376 |
| W1, pair 2 | new | 1:44.03 | 91.5 s | 5,415,356 |
| W2, pair 2 | base | 3:49.73 | 224.4 s | 7,244,464 |
| W2, pair 2 | new | 2:23.12 | 135.4 s | 7,245,220 |
| W1, pair 1 | base | 4:06.03 | 236.0 s | 5,415,920 |
| W1, pair 1 | new | 2:40.06 | 149.6 s | 5,415,424 |
| W2, pair 1 | base | 7:25.72 | 433.7 s | 7,244,036 |
| W2, pair 1 | new | 3:14.66 | 185.8 s | 7,244,972 |

- W1: every run wrote the same 371,775,137-byte MIR, SHA-256 `0f62471c…`.
  That differs from `59a16573…` because the compiled source now holds this
  change.
- W2: every run wrote the same 27,953,283-byte C, SHA-256 `9a0b51cb…`.
  It is the same file as the bootstrap's `driver_gen2.c` on `68e92f5b2`.

The bootstrap-full receipt on `b897899a2`:

| Phase | Kind | `68e92f5b2` (s) | `b897899a2` (s) | Peak RSS after (KiB) |
|---|---|---:|---:|---:|
| `driver_seed_emit` | self-host source emit | 168.9 | 118.1 | 5,405,240 |
| `full_mir_seed` | self-host driver | 176.7 | 105.3 | 5,415,432 |
| `full_mir_oracle` | native-built driver | 278.1 | 178.8 | 8,874,976 |
| `gen2_emit` | self-host driver | 295.1 | 145.5 | 7,246,592 |
| `gen3_emit` | self-host driver | 289.2 | 155.9 | 7,263,360 |
| `driver_oracle_emit` | native compiler | 545.3 | 652.6 | 2,487,916 |
| Total | | 2,234.7 | 1,851.7 | |

- The five self-host phases fell from 1,208.0 s to 703.6 s.
- The unchanged native phase rose by 107 s, so the second run was under
  more load.
- `mir_seed` and `mir_oracle` are the same file, `0f62471c…`. `gen2_c` and
  `gen3_c` are the same file, `be42f73e…`, with 230,940 lines.
- Peak RSS per phase is within 0.1% of the base.

## Gates

On the `b897899a2` tree with the new driver installed. `bin/pgy.exe` was
removed before each self-compile target.

| Gate | Result |
|---|---|
| `self-host-semantic-query-reuse-test-smoke` | PASS, 24 runs on C and LLVM |
| `LLVM_ENABLED=1 self-host-codegen-bootstrap-test-smoke` | PASS, gen2 == gen3 (128,860 lines), 1,422 s |
| `self-host-driver-bootstrap-full-test-smoke` | PASS, MIR-consumer gen2 == gen3 (230,940 lines), 2,141 s |
| `self-host-domain-runtime-zone-sync-test-smoke` | PASS, 155 s |
| `self-host-preparation-contract-test-smoke` | PASS, 340 s. The Rocq model step was a declared skip (`PGY_ALLOW_MISSING_COQ=1`). |
| `enum_validation_receipt_owner.sh` | PASS, 98 s |
| `self_hosted_component_contract_smoke.sh` | PASS, 5 s |
| Default-route sweep, 2,746 programs | C 1,484 / 541 / 3 / 73 and LLVM 1,071 / 957 / 0 / 42, the same as `54788850c` row for row (compile rc, error flag, run rc, output hash) |

The reuse gate's first try failed and did not count. Its second input,
`examples/world_roster_city.pgy`, is refused by the self-host parser at
52:13. The gate now uses `inout_owned_string_writeback.pgy`.

## Next repeated operation

New driver, gdb stacks every 4 s.

| | W1 (22 samples) | W2 (34 samples) |
|---|---:|---:|
| C. `SemanticRegionEscapeSitesCollect` → `SemanticAstBuiltinArgumentRetentionIdentityForReadyCallFacts` → `SemanticExpressionCallIdentityForNode`, which walks every expression root slot from 0 for each call node | 7 | 7 |

C is repeated work over an unchanged surface: the slot walk does not depend
on the call node. Its owner, `ast_expression/ast_expression_call_identity_owner.pgy`,
is in the other lane's file set, so it was not changed here.

The other large groups are not yet known to be repeated work:

- The collection ownership verdict stage holds 10 of the W1 samples and 7
  of the W2 samples. They spread over more than ten functions, with at
  most 4 in one (`SemanticAstCollectionAggregateReleasePlanFromRequirements`).
- In W2, `MirProgramRoutineIndexStructureReady` →
  `MirProgramRoutineReceiverIdentityRowReady` holds 5 samples. This was not
  examined.
