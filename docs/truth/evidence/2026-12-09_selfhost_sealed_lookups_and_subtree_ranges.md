# Installed driver compiling the compiler: sealed lookups and subtree ranges

Observed on 2026-12-09 KST in WSL `Ubuntu-C-WSL` (16 CPUs). Two changes on
main `6e67ed3ba`, measured as `5f4c76b7e` (round 4) and `1c41ca025` (round
5, on round 4). They landed as `179a14de5` and `8611badb4` with the same
trees.

- Base driver: main `6e67ed3ba`, SHA-256
  `427e4dc21a41c8458f96c0ec30c5b505b49ff2654a186bfc0737f0a15a6e9b91`.
- Round 4 driver: SHA-256
  `183f33246aa5c7ef41b1630748332dd7ae5f9f68f57ca3592aad03334d5e3b74`.
- Round 5 driver: SHA-256
  `c8fc40d80d1b4fe04b9df4b3e92651855439dc4e0736e6e8a3d241b0c88e34cf`.

Every run kept the 1,800 s deadline and the 14 GiB address-space limit. The
workloads are those of [round 3](2026-12-08_selfhost_call_identity_index.md):

- W1: `--emit-mir-json-verified src/self_hosted/compiler/driver/driver_bootstrap_main.pgy --pressure-owned-full-fixpoint`
- W2: `--mir-json IN --observe-mir-consumer-stages`, IN the fixed
  371,614,338-byte MIR `59a16573…`.

## Repeated operations

Round 3's gprof table named the largest per-node scans. Rounds 4 and 5 take
these:

| Scan | Round | Now |
|---|---|---|
| `SemanticAstStatementTypeIndexForNode` scanned every statement type row per node | 4 | The producer seals a node lookup (`ast_statement_type_row_index_owner.pgy`). Ascending ids are binary-searched; other ids are still scanned. |
| `SemanticAstCollectionOwnershipReceiptRowsReady` ran once per MIR routine over one unchanged verdict | 4 | Issued once per verdict (`collection_ownership_receipt_readiness_owner.pgy`). |
| `MirProgramRoutineSourceSyntaxIdentityUniqueExcept` scanned all rows per row | 4 | One map pass checks every row's source identity. |
| `SemanticExpressionCallIdentityForNode` and the surface borrow check, per call of the named-value verdict | 4 | Issued once per verdict and read at each call. |
| `CodegenValueWrapperUsageSurfaceHasFormal` re-read every signature's generic count per surface | 4 | The list of generic signatures is taken once. |
| `TypedAstArenaNodeDescendsFrom` walked parents per payload use in the enum payload provenance verdict | 5 | Pre-order subtree ranges issued once (`ast_arena_subtree_range_owner.pgy`); a non-pre-order arena walks. |

Every issued index or readiness refuses a read when its counts differ from
the issuing ones. In verification mode every read replays the scan and
refuses a divergence. Production issues with verification off.

## After

Two pairs in one session. Pair 1 ran the round 5, round 4 and base drivers
in that order; pair 2 ran them in reverse. Other lanes shared the machine:
the load average before the runs was 2.5 to 5.9.

| Run | Base wall / user | Round 4 wall / user | Round 5 wall / user |
|---|---:|---:|---:|
| W1, pair 1 | 1:40.54 / 93.9 s | 1:49.05 / 100.5 s | 1:44.53 / 97.1 s |
| W1, pair 2 | 2:06.27 / 117.3 s | 1:47.60 / 98.1 s | 1:39.74 / 93.4 s |
| W2, pair 1 | 3:08.69 / 172.2 s | 2:14.14 / 125.1 s | 2:06.62 / 118.5 s |
| W2, pair 2 | 2:59.19 / 171.6 s | 2:27.49 / 140.5 s | 2:24.04 / 135.5 s |

- W2 user time fell by 18 to 27% with round 4 and by 21 to 31% with
  rounds 4 and 5.
- W1 did not change beyond the spread between the pairs. Its largest owner,
  the collection ownership verdict, is untouched by these rounds.
- Peak RSS: W1 5,461,024 → 5,475,516 KiB (+0.3%), W2 7,276,956 →
  7,305,660 KiB (+0.4%), pair 1.
- W1: every run wrote the same MIR, SHA-256 `61a3fcd0…`. It differs from
  round 3's `879f72dc…` because main changed the compiler source since.
- W2: every run wrote round 3's C, SHA-256 `9a0b51cb…`, so round 3's clang
  times stand.

## Compile ratio

(W1 + W2 + clang) / clang by wall time, pair 1, with round 3's clang times
(-O2 108.96 s, -O0 18.15 s):

| Driver | W1 + W2 | -O2 | -O0 |
|---|---:|---:|---:|
| Base | 289.2 s | 3.65 | 16.94 |
| Round 4 | 243.2 s | 3.23 | 14.40 |
| Round 5 | 231.2 s | 3.12 | 13.74 |

The base row is above round 3's 3.36 for the same driver: that session was
quiet. At the 1.1 target W1 + W2 would be at most 10.9 s.

## Gates

On the round 5 tree (it holds round 4) with the round 5 driver installed.
`bin/pgy.exe` was removed before each self-compile target.

| Gate | Result |
|---|---|
| `self-host-semantic-query-reuse-test-smoke` | PASS: 68 runs on the round 4 tree, 84 on the round 5 tree |
| `LLVM_ENABLED=1 self-host-codegen-bootstrap-test-smoke` | PASS, gen2 == gen3 (129,469 lines) |
| `self-host-driver-bootstrap-full-test-smoke` | PASS, MIR-consumer gen2 == gen3 (231,600 lines) |
| `self-host-domain-runtime-zone-sync-test-smoke` | PASS |
| `self-host-preparation-contract-test-smoke` | PASS. The Rocq model step was a declared skip (`PGY_ALLOW_MISSING_COQ=1`). |
| `self_hosted_component_contract_smoke.sh` | PASS |
| `enum_validation_receipt_owner.sh` | PASS on the second run. The first run stopped at the C compile with an empty log while a driver build ran beside it; the gate gives that compile 90 s. |
| Ownership parity: element release loan refusal, collection copy landing execution, compiler clone carriage, borrow boundary class, shared storage copy landing, record storage sharing guard | PASS |
| `foreach-string-borrow-refusal`, `inout-call-string-loan-refusal`, `unknown-string-store-copy`, `inout-formal-element-store-copy`, `native-unsafe-negative-refusal` smokes | PASS |
| Default-route sweep, 2,746 programs | C 1,501 / 524 / 3 / 73 and LLVM 1,071 / 957 / 0 / 42 for both drivers, the same as the base driver row for row |

The first C sweep gave the renamed drivers no machine-layer manifest: the C
route reads `<driver>.machine-layer-manifest.json` beside the driver, so
every row stopped at the manifest check, the base driver's too. The rows
above are from the rerun with the build's manifest copied beside each
driver.

## Bootstrap-full receipt

| Phase | Kind | Round 3 (s) | This run (s) |
|---|---|---:|---:|
| `driver_seed_emit` | self-host source emit | 93.1 | 101.2 |
| `full_mir_seed` | self-host driver | 135.1 | 80.3 |
| `full_mir_oracle` | native-built driver | 234.0 | 120.8 |
| `gen2_emit` | self-host driver | 173.7 | 116.7 |
| `gen3_emit` | self-host driver | 155.8 | 121.6 |
| `driver_oracle_emit` | native compiler | 821.8 | 671.7 |

The unchanged native phase moved by 150 s between the two runs, so the
receipt shows load, not the change.

## Not run

The routine index gate `self-host-mir-program-routine-index-owner-test-smoke`
fails on main `6e67ed3ba` before it compiles anything:
`program_declaration_index_owner.pgy` has 138 lines against its 120-line cap
(from `9049e547e`, 2026-11-17). Round 4 does not change that file.
