# Installed driver compiling the compiler: four parallel lanes

Observed on 2026-12-13 KST in WSL `Ubuntu-C-WSL` (16 CPUs). Four lanes
worked on disjoint file sets from one base, `909a490d9`, and were then
integrated on main `a2a5165df` together with round 12
([record](2026-12-13_selfhost_compile_routine_container_record.md)).

| Lane | Files | Commits |
|---|---|---:|
| L1 | `semantic/ast_collection/**` | 12 |
| L2 | the rest of `semantic/**` | 12 |
| L3 | lexer, parser, HIR, DIR and the W1 MIR writers in `mir/` | 9 |
| L4 | `codegen/**`, `compiler/abi_layout_row_owner.pgy`, `compiler/symbol_table_owner.pgy` | 8 |

A lane kept a commit only on deterministic evidence: the W1 MIR and W2 C
hashes equal to the base, the same DRV-2 refusal line, peak RSS no more than
2 MiB above the base, and a call-count or allocation-census delta that
matches the commit message. Time was not used to accept a commit, because
the lanes shared one machine.

W1 compiles the driver source of the `482f72075` tree to MIR; every driver
wrote MIR `52f42dc39543107d…`. W2 compiles the fixed MIR
`.tmp/opt/fixed.mir.json` to C; every driver wrote C `f6661027f2ee7798…`.
DRV-2 (`--mir-json-backend=c`) stops at every step with
`direct MIR scalar CFG verified plan identity is invalid: program_readiness=26`.

## Peak RSS

KiB, one run each on the lane's final tree. The base driver is `909a490d9`.

| Driver | W1 | W2 | DRV-2 |
|---|---:|---:|---:|
| Base | 3,911,368 | 4,589,248 | 3,450,808 |
| L1 | 3,903,368 | 4,580,724 | 3,450,220 |
| L2 | 3,889,840 | 4,569,776 | 3,449,468 |
| L3 | 3,716,156 | 4,542,164 | 3,450,064 |
| L4 | 3,911,428 | 4,500,228 | 3,450,940 |
| Lanes integrated (`64075e839`) | 3,688,368 | 4,428,776 | 3,451,640 |

The integrated driver uses 223 MiB (5.7%) less in W1 and 160 MiB (3.5%) less
in W2. DRV-2 stays within its run-to-run band (about 2.5 MiB).

## What each lane removed

L1, collection ownership verdicts:
- source path lookups per uniqueness pair: 176,894 → 6 (W1);
- terminal-alternative pair questions: 2,160,153 → 2;
- full release-plan shape checks: 271,901 → 861;
- place builds over all passes: 8,311,155 → 7,570,468;
- census: W1 live −5.6 MB, allocation −7.1 MB.

L2, semantic readers:
- 126 functions in 55 files take their read-only facts record by reference;
  in the base profile those calls copied 1,653.6 MB of records by value in W1;
- the call spine root follows the owner-sealed consumer rows: `LeftChild`
  calls 63,207,141 → 26,143,504 (W1);
- the call identity scan carries its previous root: `RootStartAt` calls
  39,350,962 → 364,130 (W1);
- argument rows are collected only by the readers that read them: −509,388
  blocks, −9.83 MB allocation (W1).

L3, front end and lowering:
- an indentation is one copy of a run of spaces: −2,934,316 live blocks,
  −32.2 MB (W1);
- the graph atom table is filled once: −995,129 live blocks;
- a call's named-argument record graph starts at its first named argument:
  −855,346 live blocks, −15.7 MB (W1);
- block bodies and numeric literals are read within the measured extent:
  `strlen` bytes 9.75 GB → 6.31 GB (W1);
- the program tree artifact and its digest are built once: digested bytes
  196.5 MB → 99.0 MB.

L4, C emission:
- the compiler ABI rows are admitted once per C unit:
  `CompilerAbiLayoutRowsReady` calls 109,103 → 1, −12.9 MB allocation;
- the local rows record carries its length: `strlen` bytes −2.61 GB;
- a member's field type reuses the receiver type: −661,425 blocks;
- W2 in total: `strcmp` calls 1,065,061,355 → 951,989,219 (−10.6%),
  `strlen` bytes 29.19 GB → 26.34 GB, allocation −83.6 MB.

## Not kept

- L1: an expiry memo for repeated element-escape pairs (+63 KB live for 78 of
  1,347 questions) and a reordered builtin-call read with no counted delta.
  A fixed-point bound for the sink aliases changed no count and was dropped at
  integration.
- L3: building `ParserExpressionBinary` in place raised W1 RSS by 54 MB
  because the seed's ownership checker landed deep Clones at five call sites;
  a TextBuilder for the program text saved 9.4 MB, under the lane threshold.

## Line caps

Nine owners were over their line caps on `909a490d9`. Each was brought under
by a split by responsibility or a smaller expression, never by a higher cap:
four MIR lowering owners on the base, `ast_generic_specialization_fact_owner`
and `ast_expression_graph_nominal_constructor_call_owner` in L2,
`expr_precedence_owner` in L3 and `ast_expression_usage_owner` in L4. The
integrated tree checks 2,719 caps with no overrun.

## Integration

The branch `sa-int` holds the lanes, round 12 and the fixes below on main
`a2a5165df`. Each validation ran in one WSL tree:

- native build, codegen bootstrap and a driver build;
- `make ci-push-linux` with shard `all` and the prebuilt toolchain;
- the two sanitizer jobs, the full driver bootstrap and native oracle
  emission;
- the 2,746-program sweep and the W1 and W2 hashes.

| Run | Tree | Push CI steps failed |
|---|---|---:|
| int2 | `42049d3bb` | 4 of 157 |
| int3 | `7a655d4f2` | 1 of 157 |

Four defects surfaced, none of them in a lane's own measurements.

1. The native LLVM backend registered struct layouts in inventory order.
   It refused a struct whose field names a struct declared below it:
   `LLVM type 'SemanticAstLocalBindingNameIndex' is not registered`.
   Round 11's `43d1e7518` put that shape into the self-host semantic owners.
   Three steps that build them with native LLVM failed. C accepted the same
   program because its declaration schedule waits for by-value dependencies.
   `70250e615` gives both backends one dependency owner,
   `src/codegen/codegen_type_decl_dependency.c`. Its gate,
   `native-nominal-layout-order-test-smoke`, runs later-declared layouts and
   `Array<Self>` on C and LLVM and refuses four by-value cycles on each.
2. Round 11's `eeda2bfa8` changed `MirExpressionGraphNodeCaptureWithin`'s
   last parameter. The raw-view node projection probe still passed the old
   argument, so the sweep moved it from equal to refused. `ed09183c7` fixes
   the call.
3. `ast_local_binding_identity_owner.pgy` grew to 195 lines against its
   160-line cap. Defect 1 hid this in the same step. `7a655d4f2` moves the
   scoped row lookup into its own owner; no line of it changed.
4. Two mutation probes rename a local row but leave the name index of
   `43d1e7518` on the old spelling. Constructor escape mutation 12 then
   resolved the constructor instead of the renamed callable local.
   `0162807e5` rebuilds the index in both probes.

`07ba83482` regenerates the word inventory for round 12's fixtures and the
new gate's fixture.

int3 results, driver `954c4700…`:

| Check | Result |
|---|---|
| Codegen bootstrap | gen2 == gen3, 132,013 lines |
| Full driver bootstrap | gen2 == gen3, 238,841 lines |
| Native oracle emission | 845,715 lines |
| Push CI | 156 of 157; the failing step is defect 4, and it passes on `0162807e5` |
| Sweep, default C | equal 1,532: 1,531 at int2 plus the probe of defect 2 |
| Sweep, default LLVM | equal 1,103 |
| W1 / W2 | MIR `52f42dc3…`, C `f6661027…`, both equal to the base |
| DRV-2, active fixed input `3233381a…` | the readiness-26 refusal of every lane step |
| Native builds of the parser, semantic, MIR lowering and codegen tools | all succeed |
