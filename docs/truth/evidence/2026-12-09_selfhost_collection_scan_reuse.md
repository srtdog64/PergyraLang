# Installed driver compiling the compiler: collection scan reuse

Observed on 2026-12-09 KST in WSL `Ubuntu-C-WSL` (16 CPUs). Round 6 on main
`13b2d5a18` was timed as tree `d5a00769c`. It landed as `58bcc68b9`, which
also moves the three branch functions below into their own file for the
exit-flow owner's line cap.

- Round 5 driver (main `8611badb4`): SHA-256
  `c8fc40d80d1b4fe04b9df4b3e92651855439dc4e0736e6e8a3d241b0c88e34cf`.
- Round 6 driver as timed: SHA-256
  `775f3a3e0f296b4f1ab87061bced99c0aad0dad9853cd29d3d7d46f4bc75bc82`.
- Round 6 driver as landed: SHA-256
  `59011f6f53b1ab8d885f6eb0342071045009c09457817b8340a7d59c4549e996`.

Every run kept the 1,800 s deadline and the 14 GiB address-space limit. The
workloads are those of [round 3](2026-12-08_selfhost_call_identity_index.md),
both run on the round 5 tree so that both drivers read the same input:

- W1: `--emit-mir-json-verified src/self_hosted/compiler/driver/driver_bootstrap_main.pgy --pressure-owned-full-fixpoint`
- W2: `--mir-json IN --observe-mir-consumer-stages`, IN the fixed
  371,614,338-byte MIR `59a16573…`.

## Repeated operations

[Rounds 4 and 5](2026-12-09_selfhost_sealed_lookups_and_subtree_ranges.md)
left W1's largest owner, the collection ownership verdict, untouched. Round 6
takes five of its per-query scans:

| Scan | Now |
|---|---|
| `SemanticAstCollectionConstructorFieldInputsShapeReady` checked every row of the constructor field inputs at every source-use event of one ownership scan | Issued once per scan (`SemanticAstCollectionConstructorFieldInputsReadiness`); a read compares the 16 column lengths with the issuing row count. |
| Release-plan call rows were found by syntax id, call node or call target by scanning every call row, in the element borrow dependency and value lineage trace owners | The plan build seals a first/next chain per key after its call inventory (`ast_collection_aggregate_release_call_row_index_owner.pgy`). An unsealed plan with call rows is not ready. |
| `SemanticAstCollectionExclusiveOtherBranch` ran an enclosure walk for each ancestor of one node | Both nodes are lifted to one depth and walk up together to their lowest common ancestor (`ast_collection_exclusive_branch_separation_owner.pgy`). A parent chain that does not end within the node count takes the old walk. |
| `SemanticAstFunctionParamTypeForNode` scanned every parameter row per call node while call return types were resolved | A parameter row index is issued once per pass (`SemanticAstFunctionParamNodeIndex`). |
| The named binding field disjointness check scanned every local binding row | It reads the binding owner's lower-bound lookup, and the next row tells a multi-binding destructure apart. |

Every issued index or readiness refuses a read when its counts differ from
the issuing ones. In verification mode every read replays the scan and
refuses a divergence. Production issues with verification off. The semantic
query reuse gate adds mutations 21 to 30 for these reads.

The call row index keeps its three maps as fields of its own record. A first
version held one record per key inside the index, which put a HashMap two
records deep in the release plan; the native compiler then refused the plan
build with "required return backing relation is incomplete or stale",
positioned at the enclosing function's name and with no file name. One
record deep compiles.

## After

Two pairs in one session. Pair 1 ran round 6 first; pair 2 ran round 5
first. The load average before the runs was 0.8 to 2.0.

| Run | Round 5 wall / user | Round 6 wall / user |
|---|---:|---:|
| W1, pair 1 | 1:26.30 / 79.0 s | 1:24.38 / 74.3 s |
| W1, pair 2 | 1:31.46 / 83.5 s | 1:22.26 / 74.8 s |
| W2, pair 1 | 1:55.48 / 106.5 s | 1:52.35 / 102.5 s |
| W2, pair 2 | 2:07.83 / 118.6 s | 1:54.91 / 105.9 s |

- W1 user time fell by 6 to 10%. W2 user time fell by 4 to 11%; the spread
  between its pairs is as large as the change.
- Peak RSS, pair 1: W1 5,475,836 → 5,526,496 KiB (+0.9%), W2 7,306,320 →
  7,357,328 KiB (+0.7%).
- Every run wrote the MIR of rounds 4 and 5, SHA-256 `61a3fcd0…`, and the C
  of round 3, SHA-256 `9a0b51cb…`, so round 3's clang times stand.
- The landed driver wrote the same two files in one unpaired run each
  (W1 1:19.19, W2 1:58.34).

## Compile ratio

(W1 + W2 + clang) / clang by wall time, pair 1, with round 3's clang times
(-O2 108.96 s, -O0 18.15 s):

| Driver | W1 + W2 | -O2 | -O0 |
|---|---:|---:|---:|
| Round 5 | 201.8 s | 2.85 | 12.12 |
| Round 6 | 196.7 s | 2.81 | 11.84 |

Round 5's ratio in its own session was 3.12. This session was quieter, and
the load moves the ratio more than round 6 does. At the 1.1 target W1 + W2
would be at most 10.9 s.

## Gates

On the landed tree with the landed driver installed. `bin/pgy.exe` was
removed before each self-compile target.

| Gate | Result |
|---|---|
| `self_hosted_component_contract_smoke.sh` | PASS. On the timed tree it failed: the exit-flow owner counted 292 lines against its 260 cap. The landed tree moves the branch functions out; the owner counts 231. |
| `self-host-semantic-query-reuse-test-smoke` | PASS, 124 runs |
| `LLVM_ENABLED=1 self-host-codegen-bootstrap-test-smoke` | PASS, gen2 == gen3 (129,711 lines) |
| `self-host-driver-bootstrap-full-test-smoke` | PASS, MIR-consumer gen2 == gen3 (231,849 lines) |
| `self-host-domain-runtime-zone-sync-test-smoke` | PASS |
| `self-host-preparation-contract-test-smoke` | PASS. The Rocq model step was a declared skip (`PGY_ALLOW_MISSING_COQ=1`). On the timed tree it stopped at the component contract. |
| `enum_validation_receipt_owner.sh` | PASS |
| Ownership parity: element release loan refusal, collection copy landing execution, compiler clone carriage, borrow boundary class, shared storage copy landing, record storage sharing guard | PASS |
| `foreach-string-borrow-refusal`, `inout-call-string-loan-refusal`, `unknown-string-store-copy`, `inout-formal-element-store-copy`, `native-unsafe-negative-refusal` smokes | PASS |
| Default-route sweep, 2,746 programs | C 1,501 / 524 / 3 / 73 and LLVM 1,071 / 957 / 0 / 42 for the timed and the landed driver, the same as the round 5 driver row for row |

## Bootstrap-full receipt

| Phase | Kind | Rounds 4 and 5 (s) | This run (s) |
|---|---|---:|---:|
| `driver_seed_emit` | self-host source emit | 101.2 | 58.2 |
| `full_mir_seed` | self-host driver | 80.3 | 74.0 |
| `full_mir_oracle` | native-built driver | 120.8 | 98.9 |
| `gen2_emit` | self-host driver | 116.7 | 103.1 |
| `gen3_emit` | self-host driver | 121.6 | 103.3 |
| `driver_oracle_emit` | native compiler | 671.7 | 580.8 |

The unchanged native phase moved by 91 s (14%) between the two runs, so this
receipt cannot separate the change from load.
