# Scoped reuse of repeated scans

Status: ACTIVE. Slices 1 to 3 are done at `34a326da5`
([run](../truth/evidence/2026-12-10_scoped_reuse_slices_1_to_3.md)) and
slice 4 at `f54450204`
([run](../truth/evidence/2026-12-10_scoped_reuse_slice_4.md)). One item
stays open: the logical record receipt keeps its own `verification_replay`
flag, because on `--verify-reuse` it replays the whole fact on every read
and the fixed DRV-2 run passes 1,800 s. Base revision `a1608bfb3` (main), fixed DRV-2 input
`c5cfa16b…` (`.tmp/drv2-regen-a1608bfb3/canonical.mir.json`, 376,606,235
bytes). One lane; no parallel implementation.

Decision: [2026-12-10_scoped_reuse_before_sot_closure.md](../truth/decisions/2026-12-10_scoped_reuse_before_sot_closure.md).

## Objective card

- Objective: the self-host compiler reads each piece of data once per scope
  and reuses the answer, so a closing cycle runs faster without more memory.
- Priority: same refusals, same output and fail-closed admission; then time
  and memory, neither rising; then patch size.
- Fact owners: `MirProgramRoutineIndex` (admitted MIR, program scope);
  `MirRoutineFactIndex` (one routine, routine scope); the owner of each
  name-keyed row family.
- Last consumers: DRV-2 route admission and graph append; the MIR to C
  consumers of W2; the semantic and typed-MIR owners of W1.
- Forbidden: a general cache or query engine, a fact read across
  generations, a silent rescan on a missing or stale fact, higher caps,
  smaller inputs.
- Gates: gen2 == gen3; `make ci-push-linux`; full driver and codegen
  bootstraps; the 2,746-program sweep; fixed DRV-2 on C and LLVM with the
  same stop and diagnostic; time and peak RSS on the fixed input against
  the base driver.

## Census on the base (fixed input, `a1608bfb3` driver C)

Shares are from gprof at `-O3`; byte counts from a two-frame census of
`strlen`, `strcmp` and `JsonValueEndWithin`.

| Run | User s | Peak RSS | Largest items |
|---|---|---|---|
| W1 source to MIR | 64.0 | 5.20 GiB | `strcmp` 24% |
| W2 MIR to C | 101.9 | 6.12 GiB | `strlen` 21%, `JsonValueEndWithin` 12%, `strcmp` 11% |
| DRV-2 (stops at 7703) | 76.1 | 3.13 GiB | `JsonValueEndWithin` 34%, `strcmp` 21%, `strlen` 6% |

Repeated work, grouped by the scope that owns the answer:

1. **Program scope, admitted MIR text.** Field lookups re-skip the same
   values character by character: DRV-2 skips 23.3 GB in 164.5 M skips, W2
   10.6 GB. `expr0_graph` is 275 MB of the 376 MB document and sits
   thirteenth of 26 instruction fields, so a lookup of a later field or a
   field count skips it each time. Routine-level counts skip the whole
   `blocks` array. Object ends that admission already proved are proved
   again (`JsonObjectFactTableFromBounds` 4.1 GB,
   `JsonArrayNextObjectBounds` 4.1 GB).
2. **Routine scope.** `BuildMirRoutineFactIndex` runs 34,434 times for
   8,905 routines: the Array<Int>, Array<Bool> and Array<String> ABI scans
   of route admission each build every routine's full index, and use only
   its validity and instruction bundle; graph input builds it once more.
   About 15% of DRV-2.
3. **Name-keyed rows found by linear `strcmp` scans.**
   `MirRoutineFactIndexUniqueResultDefinition` (1.42 G compares, DRV-2),
   `DirectMirScalarProgramLogicalRecordRow` (731 M),
   `SelfMirLoopAssignedLocal` (1.06 G, W1), `SelfMirNominalUniqueStructIndex`
   (433 M, W1), `CompilerAbiLayoutRowMatches` (433 M, W2).
4. **Seal checks replayed on every read.**
   `DirectMirRoutineInstanceInventoryReady` compares every pair of names on
   each of 7 calls; `DirectMirScalarProgramLogicalRecordFactReplayReady`
   (400 M compares); parameter digests rehash 112 M strings.

Whole-document `strlen` (W2 21%, DRV-2 6%) is fixed by `1ed1d09d8` on
`claude/selfhost-compile-stage-split`, not on main; this lane does not edit
that commit's six files.

## Slices, in order

1. **Routine scope, route admission.** One pass over the routines builds
   each routine's fact index once and hands it to the three ABI
   accumulators. Each accumulator keeps its own first refusal; after the
   pass they report in the old order (Int, Bool, String), so the refused
   stage is the same. No reuse across routines, so no verification mode.
2. **Program scope, sealed value bounds.** Readers of instruction and
   routine fields take the row and use bounds the routine index sealed at
   admission (expression graphs, `blocks`, object ends) instead of
   skipping. A verification switch carried in the admitted input makes
   every such read also scan and refuse a divergence; one gate runs with
   it on.
3. **Name-keyed indexes** sealed once per scope for the rows in group 3,
   under the same switch.
4. **Seal checks** compare the sealed generation; verification mode replays.
   The per-owner `verify_reuse` and `verification_replay` flags move onto
   the one switch.

Each slice lands only after the gates above; the next slice starts from
the landed commit.
