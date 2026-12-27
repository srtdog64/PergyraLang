# Single-authority caching and measured hot paths

Status: future design and verification plan, 2026-12-28. This is not a
release, benchmark, or SoT-closure claim. It extends
[one verified MIR plan, two emitters](v1_direct_mir_integration.md) and
[closure-blocking DRV-2 optimization](../truth/decisions/2026-12-08_drv2_optimization_alongside_v1.md).
The current V1 correctness and ownership gates remain authoritative.

## Objective and non-goals

Compile and execute with less repeated work while preserving one authority
for semantic identity, effect, ownership, lifecycle, and target projection.
A cache contains a previously issued fact with a proof of freshness; it is
never a second fact producer. A cache hit is not permission to infer a
missing fact, bypass admission, or select another lowering route. Do not
introduce a shadow semantic graph or fixture-specific fast path.

Native compilation and generated programs must be measured separately.
The developer reports that some native Pergyra workloads already outperform
Rust; that report is a hypothesis for controlled replication, not proof of
general superiority. Self-host compiler throughput and memory still require
work. Compare exact workloads and revisions before claiming improvement.

## Ownership of reusable facts

| Fact | Sole producer | Reuse boundary and consumer |
|---|---|---|
| Module syntax and declaration identity | parser/source identity owner | semantic module admission, exact source content and import resolution |
| Callee type, effect, escape, and ownership summary | semantic function-flow and ownership owner | caller analysis and MIR lowering, complete callee dependency closure |
| HIR control flow and DIR/RIR/AIR verification | corresponding checked fact owners | admission of the same source generation and canonical routine/edge identity |
| Canonical MIR and source receipts | MIR producer plus actual current-source owners | PGYM/JSON transport and machine-layer admission |
| GraphPlan and retirement/lifetime plan | common admitted plan and ownership owners | both C and LLVM target projection; target-specific layout facts remain explicit |
| Target emission artifact | target ABI/emitter owner | linker or artifact consumer with exact target/toolchain identity |

A module-level cache must not identify a callee by spelling alone. Stable
module/declaration identity, specialization arguments, callable signature,
semantic effect and ownership facts, and all reachable dependency summaries
must agree. Private current-source receipts cannot be recreated by loading
an arbitrary serialized MIR file or by replaying a cached source string.

A GraphPlan cache is admitted only after checking a semantic digest of the
canonical graph and all typed ownership/cleanup edges. The digest describes
the authoritative graph, not the raw order or incidental address of a
transient object. A digest match does not alone establish authenticity:
the producer-issued generation, key, shape, cardinality and dependencies
must match and the verifier must recognize the receipt. A target-independent
plan must carry target-independent facts only; any target layout/ABI-dependent
plan is target-keyed. The C and LLVM consumers cannot disagree on life or
ownership while sharing the same admitted plan.

## Key and invalidation contract

A cache key is a typed tuple, not a concatenated routine name:

- owner/schema version, compiler semantic/algorithm revision and normalized
  language feature/policy revision (including ownership and safety options);
- canonical source/module/declaration identity, content digest or verified
  canonical MIR semantic digest; source generation and current-source
  evidence identity where required;
- transitive import/callee summary keys and generic specialization arguments;
- runtime/ABI registry revision, target capability/layout and target triple,
  optimization/debug/runtime policy, toolchain/backend version where those
  can affect the fact or output;
- dependency graph and validity epoch, with explicit missing/stale states.

Dependencies must be recorded while the authoritative producer evaluates
the fact. On an input change invalidate the affected key and its reverse
dependency closure; preserve unrelated entries only if all dependency
receipts remain current. Use a topologically scheduled DAG for acyclic
dependencies. A recursive SCC has one jointly solved summary generation:
publish atomically only when its existing fixed-point criterion is met.
Cycles are not resolved by returning a provisional result as if verified.
Cancellation, failure, incomplete dependency discovery, schema mismatch,
unknown policy, wrong target, missing receipt, or failed verification means
a miss/recompute by the same owner where allowed, or the original refusal.
Never silently rescue a refused program with a cached legacy answer.

Start with process-local immutable entries scoped to the admitted generation.
Persistent caching is a later extension: validate content hashes, schemas,
dependency receipts and exact origin; publish atomically; treat corrupt,
partial, old or incompatible cache contents as unavailable. Eviction and
memory budgets are storage policy, not authority. Cache keys and retained
bytes must be measured: keeping every full graph alive can be slower and
larger than recomputation.

## Verification and falsifiers

A cold run and a cached run of the same source, options and dependencies
must admit/refuse the same program with the same structured diagnostic
identity and source location, produce the same canonical MIR/PGYM meaning,
make the same ownership and retirement decisions, and agree at runtime on
both C and LLVM. Where determinism is already a contract, require byte-equal
artifacts. Retain all existing negative gates and replay every reuse in
verification mode.

Required matrix: cold/warm, cache disabled, single-module edit, unrelated
module edit, callee signature/type/effect/ownership change, generic arguments,
ABI/layout/target/schema/ownership-policy change, missing or forged receipt,
stale source generation, hash/key collision controls, partial persistent entry,
recursive SCC, failed/canceled evaluation, and reordered declaration IDs.
For each case observe value, status, bounded diagnostics, source/serialized
route, C and LLVM, and strict ASan/LSan with live clean/leak calibration.
No UAF, double-free, unexpected retention, failed-cache artifact publication,
or evidence laundering. Replayed source-to-MIR and raw-MIR routes must not
gain current-source authority from a hit.

## Measured hot paths

Profile exact native and installed self-host builds before optimizing;
record phase wall/CPU time, peak RSS and allocations, cache hit/miss and
invalidations, retained/high-water bytes, reallocation count and emitted code
size. Separate build time, cold compile, warm compile and generated program
runtime. Current installed-source LLVM emission succeeded in CI on 81965
after earlier OOM, but the same job later failed another gate. This is not
a verified lower-peak or full correctness result.

Prefer removing repeated owner work, linearizing repeated full-graph scans,
bounded source windows, allocating once when a verified extent exists,
shared layout/ABI projection and exact lifetime release, and measured
hot-loop or bounds-check improvements. Use one existing canonical producer;
do not cache duplicated inference or hand-add program-shaped exceptions.
Cold/warm output and strict safety gates are release blockers.

Benchmark native Pergyra, installed self-host Pergyra, hand-written C
and Rust using identical deterministic input, workload and result; disclose
toolchain versions, target, build flags, optimization level, allocator/runtime,
hardware, warmup and repeat counts. Separate comparable ownership safety
and bounds/overflow policies. Compare equivalent algorithms and allocation
policies, not different workloads or unequal safety settings. Report median,
spread, peak RSS, allocation/reallocation counts, output/status and source SHA.
Any speed claim is bounded to this measured workload and revision.

## Delivery order

1. V1: recover exact CI and finish common typed MIR/PGYM admission,
   GraphPlan coverage, ownership cleanup and AIR/semantic authority joins.
   No downgrade of strict safety or substitution of historical proof.
2. In parallel only for closure-blocking measured repeated work, add
   generation-local reuse behind the current producer with cold/replay tests;
   keep the existing 1,800-second and 14-GiB DRV-2 limits and input unchanged.
3. After V1 verification on one published revision, build module/callee
   summary dependency keys and SCC invalidation in a small measured slice.
4. Then persistent cache and hot-path specialization/canonical ABI savings
   only if cold/warm equivalence and memory budgets are verified.
5. Expand benchmarks and tooling after representative workloads prove the
   change. A cache hit or shorter benchmark never closes an SoT bridge.

## Future executable cache benchmark gate

Keep this as a required test specification, not an invented current command.
No cache switch or benchmark harness implementing these exact cache modes
has been verified at this revision. Wire the test when the cache owner
exists, with real supported options and the existing CI evidence format.

- Freeze one compiler source SHA, exact installed/native binary and toolchain
  hashes, target, workload inputs, runtime/allocator, options and environment.
  Use the same implementation with the owner cache disabled and enabled;
  do not compare unrelated commits or infer an unsupported switch.
- Measure disabled cold, enabled cold (empty cache), enabled warm (validated
  reuse), one implementation-only module edit, one interface/dependency edit,
  and an unrelated module edit. For dependency changes assert affected
  entries are invalidated and only unaffected receipts may survive.
- Run paired alternating disabled/enabled trials in a predeclared order on
  the same idle machine, with warmup excluded, independent cold directories,
  and enough repetitions to estimate median, p95 and variance. Preserve raw
  samples and failed trials; record wall time, CPU time, peak RSS, cache
  bytes, hit/miss/invalidation counts, retained bytes and allocation counts.
- Require exact output/status/diagnostic identity, canonical MIR/PGYM
  equivalence, existing fixed-point byte equality where specified, both
  C and LLVM execution, and calibrated ASan/LSan with no new leak/UAF/double
  free. Any mismatch or missing/stale receipt is a test failure; performance
  never excuses a wrong answer or a fallback.
- Report the cost of building/validating/retaining the cache and paired time
  saved per valid hit. If enabled cold is slower by C and valid warm saves S
  per run, estimated break-even is ceil(C/S) warm runs only for S > 0; otherwise
  report no observed break-even. Include measured variance and the edit
  invalidation costs. Do not count unsafe hits as savings.
- Before the run declare the workload-specific acceptable time/RSS/cache
  budget and regression threshold using cold baseline variability. Fail
  the performance acceptance gate on a repeatable regression beyond that
  budget or if confidence is insufficient to establish the intended speedup;
  never quietly tune thresholds after seeing results. Separate correctness
  PASS from performance PASS. Publish no speed claim until this test executes.
