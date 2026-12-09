# Installed driver compiling the compiler: ordered collection lookups

Observed on 2026-12-09 KST in WSL `Ubuntu-C-WSL` (16 CPUs). This is round 7
of the self-host compile work. It is the first round after the
[stage split](2026-12-09_selfhost_compile_stage_split.md), which found the
collection ownership verdict to be the largest owner in both workloads. Its
base is main `0f3daa5b8`. It was timed as tree `476c11a48` and landed as
`00fef5ec3`. The two differ only in the reuse probe, so the driver's build
input under `src/` is the same.

- Base driver (main `ccbd03707`, the S3 driver): SHA-256
  `b7d31d2486cdc39323550142783d32d3b440eccf501d13db3cb9f90487c50928`.
- Round 7 driver: SHA-256
  `17be44e06efdab7df3fb5db4839234bb96e91ff3ca8ecb354a304e8b4e2adf8b`.

The workloads are those of S3. Every run kept the 1,800 s deadline and the
14 GiB address-space limit.

- W1: `--emit-mir-json-verified src/self_hosted/compiler/driver/driver_bootstrap_main.pgy --pressure-owned-full-fixpoint`
  on the `ccbd03707` tree.
- W2: `--mir-json IN --observe-mir-consumer-stages`, IN the fixed
  371,614,338-byte MIR `59a16573…`.

## Repeated operations

All five were scans inside the collection ownership verdict, repeated for
each query over facts that do not change during the verdict:

| Scan | Now |
|---|---|
| The release plan found the call row of a call edge node by scanning every call row | The plan inventory appends edge nodes in strictly ascending order, and a lower-bound binary search finds the row. The call row index is sealed only when the order holds. |
| The call target, function and syntax of a call node, and a constructor's field argument, were found by scanning every call row | They walk the node chain of round 6's call row index. |
| A named vacant constructor input walked every expression-surface lane from the first one up to its slot | It starts at the first lane after its source node, found by binary search. A surface order readiness is issued once per call-effect pass (`ast_collection_surface_order_readiness_owner.pgy`). |
| String-array reconstruction found the surface row of a syntax node by scanning every surface row | A binary search over the ordered rows finds it. |
| The named binding field disjointness check scanned the parameter rows once per demand pair | The uniqueness check scans once per input, on first use (`SemanticAstFunctionParamRowForNode`). |

The readiness admits a read only while the row and lane counts equal the
issuing ones. If the rows are not in order, the readiness says so, and every
read takes the old scan. In verification mode every binary search also runs
the scan and refuses a divergence. A named vacancy that starts late is also
compared with a walk from lane 0. Production issues with verification off.
The semantic query reuse gate adds mutations 31 to 38:

- edge rows that agree with the scan;
- a duplicate edge node;
- unsealed edge rows;
- surface rows that agree;
- a duplicated surface row;
- a grown table;
- swapped rows;
- a named vacancy replayed both ways on a fixture that has one.

The first build of this round issued a HashMap parameter index in the
uniqueness check. It made the same MIR and C and the same time, but peak RSS
rose by 4,258 KiB in W1 and 3,954 KiB in W2. A change may not raise either
number ([decision](../decisions/2026-12-09_compile_time_and_memory_together.md)),
so the per-input memo of row numbers, which allocates no map, replaced it.

## After

Two pairs in one session. Pair 1 ran round 7 first; pair 2 ran the base
first. The load average before each run was 1.5 to 2.1. Another lane had
announced a 90-minute full validation shortly before; the load average did
not show it. The two drivers ran alternately, so they share any load. Round 7 did not touch
`consumer:input`, but it took 13.6 CPU s in pair 1 against 9.7 to 10.7 s
in the other runs.

| Run | Base wall / user / peak RSS | Round 7 wall / user / peak RSS |
|---|---:|---:|
| W1, pair 1 | 1:04.13 / 59.00 s / 5,546,108 KiB | 0:55.34 / 51.80 s / 5,545,856 KiB |
| W1, pair 2 | 1:07.33 / 63.42 s / 5,546,220 KiB | 1:02.39 / 58.48 s / 5,546,460 KiB |
| W2, pair 1 | 1:39.23 / 94.74 s / 7,352,976 KiB | 1:36.01 / 90.65 s / 7,352,672 KiB |
| W2, pair 2 | 1:39.78 / 95.00 s / 7,353,020 KiB | 1:31.85 / 86.87 s / 7,352,732 KiB |

- Means: W1 wall −10.4%, user −9.9%. W2 wall −5.6%, user −6.4%.
- Collection ownership verdict, CPU s, mean of the pairs: W1 28.88 → 23.54
  (−18.5%), W2 26.08 → 19.71 (−24.4%). Its RSS at done is unchanged
  (4,014 and 5,670 MiB).
- Peak RSS, means: W1 5,546,164 → 5,546,158 KiB (−6), W2 7,352,998 →
  7,352,702 KiB (−296). The base driver's four W1 runs in this session and
  in the first build's session spread over 204 KiB.
- Every run wrote MIR `ead8b658…` and C `765d3bcd…`, those of S3, so S3's
  clang times stand.

## Compile ratio

(W1 + W2 + clang) / clang, means of the pairs, with S3's clang times on C
`765d3bcd…`: `-O2` 92.24 s wall, 92.40 s CPU (user + system); `-O0` 12.51 s
wall, 12.78 s CPU.

| Driver | W1 + W2 wall | W1 + W2 CPU | Wall ratio, -O2 / -O0 | CPU ratio, -O2 / -O0 |
|---|---:|---:|---:|---:|
| Base | 165.23 s | 167.79 s | 2.79 / 14.21 | 2.82 / 14.13 |
| Round 7 | 152.80 s | 155.75 s | 2.66 / 13.21 | 2.69 / 13.19 |

At the 1.1 target W1 + W2 would be at most 9.2 s wall.

## Gates

On tree `476c11a48` with the round 7 driver installed. The three
probe-build gates were rerun on the landed probe. `bin/pgy.exe` was
removed before each self-compile target.

| Gate | Result |
|---|---|
| `self_hosted_component_contract_smoke.sh` | PASS |
| `self-host-semantic-query-reuse-test-smoke` | PASS, 154 runs |
| `self-host-collection-constructor-field-input-test-smoke` | PASS |
| `self-host-collection-aggregate-release-source-test-smoke` | PASS, 80 source cases per backend |
| `LLVM_ENABLED=1 self-host-codegen-bootstrap-test-smoke` | PASS, gen2 == gen3 (130,281 lines) |
| `self-host-driver-bootstrap-full-test-smoke` | PASS, MIR-consumer gen2 == gen3 (232,442 lines) |
| `self-host-domain-runtime-zone-sync-test-smoke` | PASS |
| `self-host-preparation-contract-test-smoke` | PASS. The Rocq model step was a declared skip (`PGY_ALLOW_MISSING_COQ=1`). |
| `enum_validation_receipt_owner.sh` | PASS |
| Ownership parity: element release loan refusal, collection copy landing execution, compiler clone carriage, borrow boundary class, shared storage copy landing, record storage sharing guard, own argument after returning branch, member alias write moves formal | PASS |
| `foreach-string-borrow-refusal`, `inout-call-string-loan-refusal`, `unknown-string-store-copy`, `inout-formal-element-store-copy`, `native-unsafe-negative-refusal`, `language-keyword-registry` smokes | PASS |
| Default-route sweep, 2,746 programs | C 1,531 / 494 / 3 / 74 and LLVM 1,087 / 941 / 0 / 42 for both drivers. Compile status, error flag, run status and output hash are equal row for row. |

On the timed tree the three probe-build gates failed to build. The new
surface order mutation passed a field of the analysis as an `inout`
argument, which the native compiler refuses. The landed probe passes the
whole analysis, as the statement type mutation does.
