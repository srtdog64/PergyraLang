# Installed driver compiling the compiler: call identities indexed once per region escape collection

Observed on 2026-12-08 KST in WSL `Ubuntu-C-WSL` (16 CPUs). The change was
measured as `e736dbf48` on `626b0a451`: every run below used the tree of
`3b48d4a42`, which is the same tree. It was then rebased onto `adf3a0fa7` as
`cc703bbb3`. The seven commits in between change none of its files; the
rebased tree's checks are listed under Gates.

- Base driver: the new driver of
  [round 2](2026-12-08_selfhost_compile_repeated_work.md), SHA-256
  `440c1dfc699f03a51e19e4fcda28b6598bbe32dd1cb7b0f8cd10192445f4066c`.
- New driver: SHA-256
  `a72200a6c9435fdc53df4600d1220fb0c31afecafb660369f86d174f713610ab`.

Every run kept the 1,800 s deadline and the 14 GiB address-space limit. The
workloads are round 2's:

- W1, source to MIR:
  `--emit-mir-json-verified src/self_hosted/compiler/driver/driver_bootstrap_main.pgy --pressure-owned-full-fixpoint`
- W2, MIR to C: `--mir-json IN --observe-mir-consumer-stages`, where IN is
  round 2's fixed 371,614,338-byte MIR, SHA-256 `59a16573…`.

## Repeated operation

Round 2 found C with gdb stacks: 7 of 22 W1 samples and 7 of 34 W2 samples.
`SemanticRegionEscapeSitesCollect` asked
`SemanticAstBuiltinArgumentRetentionIdentityForReadyCallFacts` for each
borrowed argument. That ran `SemanticExpressionCallIdentityForNode`, which
walks every expression root slot from 0 for each call node over an
unchanged surface.

## Change

- `ast_call_identity_index_owner.pgy` builds
  `SemanticExpressionCallIdentityIndex` in one pass over the slots, with the
  scan's rules:
  - the first slot whose root range holds a node wins;
  - a slot with no start leaves every later node invalid;
  - a slot past the surface count places the node without an identity.
- The region escape collector issues the index once and reads it for every
  borrowed argument.
- A read is refused when the surface, root or arena counts differ from the
  issuing ones. In verification mode, every read replays the scan and is
  refused on a divergence. Production issues the index with verification off.

## After

Three pairs on the same inputs. Pair 3 ran in one session with the clang
runs below, with a load average of 1 to 2 before each run. Pairs 1 and 2
shared the machine with other lanes.

| Run | Base wall / user | New wall / user |
|---|---:|---:|
| W1, pair 1 | 2:10.72 / 124.4 s | 1:44.27 / 95.9 s |
| W1, pair 2 | 2:47.40 / 160.5 s | 2:13.44 / 124.5 s |
| W1, pair 3 | 2:05.03 / 118.0 s | 1:35.03 / 90.5 s |
| W2, pair 1 | 3:07.19 / 179.0 s | 2:42.89 / 152.2 s |
| W2, pair 2 | 3:18.50 / 191.5 s | 2:37.54 / 149.6 s |
| W2, pair 3 | 3:23.11 / 195.0 s | 2:41.74 / 152.4 s |

- W1 user time fell by 22 to 23% and W2 user time by 15 to 22%.
- Peak RSS in pair 3: W1 5,419,036 → 5,431,644 KiB (+0.2%), W2 7,244,212 →
  7,257,532 KiB (+0.2%).
- W1: every run wrote the same 371,928,172-byte MIR, SHA-256 `879f72dc…`.
- W2: every run wrote the same 27,953,283-byte C, SHA-256 `9a0b51cb…`,
  230,821 lines. It is round 2's file.

## Compile ratio

The V1 target is (W1 + W2 + clang -O2 on the emitted C) ≤ 1.1 × clang -O2.
Same session as pair 3, clang 18.1.3 on `r3new-3.mirc.c` with the driver's
C flags plus `-w`, compile and link:

| clang | Wall / user | (W1 + W2 + clang) / clang, by wall time |
|---|---:|---:|
| `-O0` | 0:18.15 / 16.2 s | 15.15 (base driver: 19.08) |
| `-O2` | 1:48.96 / 108.7 s | 3.36 (base driver: 4.01) |

W1 + W2 is 1:35.03 + 2:41.74 = 256.8 s for the new driver and 2:05.03 +
3:23.11 = 328.1 s for the base. At the target, W1 + W2 would be at most
10.9 s, a tenth of the clang -O2 time: 23.6 times less than now.

## Bootstrap-full receipt

On the `3b48d4a42` tree. It is not comparable with round 2's receipt: the
unchanged native phase `driver_oracle_emit` took 821.8 s against 652.6 s,
so this run had more load.

| Phase | Kind | Round 2 (s) | This run (s) |
|---|---|---:|---:|
| `driver_seed_emit` | self-host source emit | 118.1 | 93.1 |
| `full_mir_seed` | self-host driver | 105.3 | 135.1 |
| `full_mir_oracle` | native-built driver | 178.8 | 234.0 |
| `gen2_emit` | self-host driver | 145.5 | 173.7 |
| `gen3_emit` | self-host driver | 155.9 | 155.8 |
| `driver_oracle_emit` | native compiler | 652.6 | 821.8 |

`mir_seed` and `mir_oracle` are the same file, `879f72dc…`. `gen2_c` and
`gen3_c` are the same file, `f41fb335…`, with 231,041 lines.

## Gates

On the `3b48d4a42` tree with the new driver installed. `bin/pgy.exe` was
removed before each self-compile target.

| Gate | Result |
|---|---|
| `self-host-semantic-query-reuse-test-smoke` | PASS, 44 runs on C and LLVM |
| `LLVM_ENABLED=1 self-host-codegen-bootstrap-test-smoke` | PASS, gen2 == gen3 (128,958 lines) |
| `self-host-driver-bootstrap-full-test-smoke` | PASS, MIR-consumer gen2 == gen3 (231,041 lines) |
| `self-host-domain-runtime-zone-sync-test-smoke` | PASS |
| `self-host-preparation-contract-test-smoke` | PASS. The Rocq model step was a declared skip (`PGY_ALLOW_MISSING_COQ=1`). |
| `enum_validation_receipt_owner.sh` | PASS |
| `self_hosted_component_contract_smoke.sh` | PASS |
| Default-route sweep, 2,746 programs | C 1,484 / 541 / 3 / 73 and LLVM 1,071 / 957 / 0 / 42, the same as the base driver row for row |

## Scan work per owner

A gprof build of the new driver's C (`-O2 -fno-inline -pg`, gcc) ran W1 and
W2 and wrote the same MIR and C as the new driver. gprof gives the callee
of the inner-loop array element reads the name
`pgy_runtime_context_default_init`: 82.65e9 calls in W1 and 90.29e9 in W2.
The time split is distorted, but the call counts are exact, so the count per
caller is the element reads each owner function made. Largest callers:

| Caller | W1 reads (share) | W2 reads (share) | Calls W1 / W2 | Owner files |
|---|---:|---:|---:|---|
| `SemanticAstCollectionOwnershipReceiptRowsReady` | 8.63e9 (10.4%) | — | 8,857 / — | MIR receipt projection |
| `SemanticAstFunctionParamTypeForNode` | 6.65e9 (8.0%) | 6.65e9 (7.4%) | 217,961 / 219,525 | `ast_signature_fact_owner.pgy`, at its line cap |
| `SemanticAstStatementTypeIndexForNode` | 6.33e9 (7.7%) | 4.33e9 (4.8%) | 81,447 / 50,724 | statement type query |
| `MirProgramRoutineSourceSyntaxIdentityUniqueExcept` | — | 4.95e9 (5.5%) | — / 283,616 | MIR routine index |
| `MirExpressionIdentityEpochAppend` | — | 3.28e9 (3.6%) | — / 65,460 | MIR expression identity |
| `SelfMirLoopAssignedLocal` | 2.08e9 (2.5%) | — | 57,182 / — | MIR loop flow |
| `SemanticExpressionCallIdentityForNode` | 1.53e9 (1.8%) | 1.62e9 (1.8%) | 2,703 / 2,735 | inout alias verdict |
| `SemanticAstLocalBindingOrdinalAt`, `…RangeForNode` | 2.15e9 (2.6%) | — | 32,781 each | local binding facts |
| `CodegenValueWrapperUsageSurfaceHasFormal`, with the 623.8 million `SemanticAstFunctionGenericCountAt` calls it makes | — | 1.87e9 (2.1%) | — / 70,380 | value wrapper usage |
| The other `SemanticAstCollection*` callers, about 380 functions, mostly `ast_collection/*` | 41.18e9 (49.8%) | 49.09e9 (54.4%) | | other lane's files |

Each of these walks a whole fact (rows, surface, signature table) once per
node over facts that do not change during the stage. The next change indexes
the first, third, fourth, seventh and ninth rows at seal or issue time.
