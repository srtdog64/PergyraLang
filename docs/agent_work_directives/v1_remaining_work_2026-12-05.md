# V1 remaining work list

Status: `ACTIVE` (2026-12-05)
Base revision: `6d64455d56a83e0a278e784a0961d5d347a988bc` (local main; `a4aa10215` plus the diagnostic identity change)
Decision owner: repository owner
Integration owner: Claude lane (main session)
Outputs: implementation candidates. Each lands on main only through the
integration gate below.

This is the complete list of work between the base revision and the V1
finish line in
[`v1_scope_ownership_and_selfhost_generality_2026-10-14.md`](v1_scope_ownership_and_selfhost_generality_2026-10-14.md).
The sizes are from the
[2026-12-05 distance census](../truth/evidence/2026-12-05_v1_distance_census.md),
which owns the numbers. This file coordinates lanes. It does not own
status: the registry, the gates and `docs/truth/state/` do.

## Objective card

- **Objective.** Both V1 goals hold on one published commit: ownership
  automation on the fixed DRV-2 input and the canonical program, and the
  installed driver compiling every natively admitted program on C and LLVM
  with runtime-equal output.
- **Priority.** Semantic identity and one SoT, owner-directed facts,
  fallback removal, behavioral negative gate, then patch size.
- **Fact owners.** The front end (parser and semantic owners) owns
  admission and ownership facts. MIR carries them. The general C and LLVM
  MIR emitters are the last consumers.
- **Forbidden.**
  - a per-program-shape route, or an exemption keyed on a program, routine,
    file or fixture;
  - a raised cap, timeout or memory limit, a reduced input, a skipped
    backend or a weakened negative;
  - an admission no program can execute, counted as progress;
  - a second owner of a decision the front end already makes (for example
    return provenance re-derived by a backend walk);
  - growing the MIR to AST round trip;
  - closing a row or a gap by a scope document.
- **Integration gate.** One run per landing, on the candidate tip:
  1. native build, codegen bootstrap `gen2 == gen3`, installed driver build;
  2. static gates (component contract, language registry, SoT registry,
     edge and adequacy, gate reachability);
  3. the lane gates, each also failing on the baseline driver where it is a
     falsifier;
  4. `make self-host-driver-bootstrap-full-test-smoke` (it includes the
     native oracle emission and must be the only driver bootstrap in its
     tree while it runs), `make self-host-domain-runtime-zone-sync-test-smoke`,
     `make self-host-preparation-contract-test-smoke`;
  5. the corpus sweep on C and LLVM with no lost equal row and no new
     admission of a natively refused program;
  6. for ownership changes, the fixed DRV-2 input on both targets with the
     1,800 s deadline and the 14 GiB limit.

  Then push and check required CI once.

## Lanes and edit scopes

A lane edits only its scope. Shared files (`scripts/ci_push_linux_steps.sh`,
the language-word inventory, owner cap tables, `src/self_hosted/OWNERS.md`)
are merged by the integration owner.

| Lane | Scope | Items |
|---|---|---|
| Ownership | direct MIR ownership owners, `mir_lower` ownership rows, collection ownership in both front ends | M2, M3, O1 to O5 |
| Front-end typing | `src/self_hosted/semantic` type and artifact owners | G4 |
| Front-end surfaces | `src/self_hosted/lexer`, `parser`, statement and builtin admission in `semantic` | G1 to G3 |
| Front-end ownership parity | self-host borrow boundary and hand-off owners | G5, O6, O7 |
| Emitter kinds | scalar CFG statement and expression admission and their C and LLVM emission | G8, G9, G12 |
| Emitter types and routines | value type plan, routine envelope, ABI rows, identity cells, intents | G6, G7, G10, G11 |
| Routes | default C route selection, round trip, shape owners | M4, M7, G13, G14 |

## L. In hand

- **L1.** `diagnostic.catalog` is closed by code at the base revision.
  Push it with its integration record.
- **L2.** The DRV-2 lane repair: the record storage sharing guard, four
  line caps back to their earlier values, executed gates for the
  aggregate retirement admission and the 15 copy-landed fixtures, and leak
  checks on in two gates.
- **L3.** Refresh `docs/truth/state/` (stale since 2026-12-03), including
  the input re-baseline and red CI run 47334111533.

## M. Measurements the list depends on

- **M1.** Re-baseline the corpus list and the native oracle rows on head.
  Both are from 2026-11-24 and miss later fixtures.
- **M2.** Run the fixed DRV-2 input on the head driver, both targets.
- **M3.** Full refusal census of the fixed DRV-2 input: a scratch copy of
  the reached owners that records every ownership refusal and continues.
  O1 is sized from this, not from the first stop.
- **M4.** How many of the equal default C programs still go through the MIR
  to AST round trip: a scratch driver that refuses instead of
  round-tripping, swept over the corpus.
- **M5.** The natively refused programs the self-host admits (C 72,
  LLVM 43), classed by native code and by whether the emitted program has a
  memory error, a leak or neither under ASan and LSan.
- **M6.** Inventory of manual release calls in the canonical program
  (`ArrayDrop` and the `Compiler*Retire*` builtins) with the owner that
  would make each one unnecessary. The finish line says no manual drops.
- **M7.** Class every `direct_mir_*` file as general emitter (organised by
  instruction kind, expression kind or ABI row) or shape admission.

## O. Ownership automation

- **O1.** Close the fixed-input refusals by rule family from M3. Each
  change has one decided rule, a C and LLVM gate under ASan and LSan, and a
  refused unsafe neighbour. The `29089db8c` aggregate retirement admission
  needs callers that can meet it, or it is replaced.
- **O2.** Final verification: the fixed input emits C and LLVM, and the
  canonical program is admitted with only the explicit `Clone`s the
  2026-10-25 decision allows.
- **O3.** The hand-off rule for record formals in both front ends
  (2026-11-16 one hand-off rule). It replaces the direct MIR sharing guard
  as the owner of those refusals.
- **O4.** The front end publishes return provenance in MIR. The backend
  walk in `owned_return_parameter_origin_owner.pgy` and
  `owned_member_replacement_owner.pgy` is deleted.
  - The self-host MIR producer writes `function_param_flow_summaries`; the
    general route refuses a by-value payload-enum formal without them.
  - Both front ends clone the lending return paths of a mixed String result
    (value formals; literal returns are cloned already), so that it is
    owned at the return. Readiness 26 then refuses every mixed push, which
    `557061cb2` still copies where the receipt names no source
    ([record](../truth/evidence/2026-12-16_string_result_provenance_and_allocator_text.md#remaining)).
- **O5.** The open leaks the gates list by size (record Array literal,
  shared phi source, member Clone on round-trip C, landed positives), and a
  fresh String passed to a by-value formal that only reads it, on native and
  general LLVM alike
  ([defer record](../truth/evidence/2026-12-14_floating_collection_release_copy_landing_integration.md#defer)).
- **O6.** Programs native admits by landing a copy and the self-host front
  end refuses: 85 `borrow_boundary_escape` and 6 `task_lifecycle_invalid`.
- **O7.** Programs native refuses and the self-host admits (M5).

## G. Self-host generality

Front end, 399 programs refused on both targets:

- **G1.** Parser surfaces: 27.
- **G2.** Statements the semantic owner sends to the native pipeline: 75
  (parallel block 33, pin block 19, channel send 18, match guard 5). Each
  needs the statement in semantic, MIR and both emitters.
  - Match guard slice 1 (2026-12-16): native MIR carries the guard, the
    general route runs it, and the round trip refuses a guarded case instead
    of dropping it ([record](../truth/evidence/2026-12-16_match_guard_general_route.md)).
    The five programs stay refused until the self-host front end admits
    guards (slice 2).
- **G3.** Builtins the semantic owner sends to the native pipeline: 33.
- **G4.** Typing: 126 across ten codes, and 47 `ast_artifact_invalid`.
- **G5.** Ownership parity: O6.

General emitter. Default LLVM is the measure (563 refused), because default
C hides gaps behind the round trip (153 refused):

- **G6.** Routine envelope: 137.
- **G7.** Value type plan: 86.
- **G8.** Expression kinds: 83.
- **G9.** Statement kinds: 50.
  - Destructure closure plan (2026-12-08). The MIR row (`expr0` and its
    graph, `destructure_bindings`, `destructure_element_type`) is the fact
    owner. `destructure_temporary_owner.pgy` decides the temporary and its
    name, and `MirExpressionGraphSequenceAppendDestructureOccurrence` gives
    each occurrence's graph. The general emitter appends the temporary and
    the bindings as Value locals at the row and gives each one an expression
    definition from its occurrence graph. Later reads find a binding by its
    unique name only when the row's block dominates the read; in the row's
    own block, the row refuses a read admitted before it. The temporary is
    released by the unrowed `Array<String>` policy, at the routine exit and
    at a definition that can overwrite an earlier run (a loop pass), and
    a `String` local passed to `Split` stays owned by its local, because a
    fresh runtime result copies what it reads. Both producers publish
    the temporary's `Array<T>` ABI on the row (native only in the MIR JSON,
    because native codegen reads a destructure's ABI type as a claim slot).
  - Claim scope: the route claims a destructure row only when no temporary
    is needed, or when the row carries an `Array<String>` ABI and the
    initializer is a runtime call that returns fresh `Array<String>` storage
    (the unrowed policy's own set). Any other temporary needs the producer
    to carry the temporary's ownership row, which stays open. With a
    required LocalRef wire, the route refuses. Default C substitutes the
    general route for raw MIR with a destructure temporary when every
    routine is claimed, as canonical MIR does through the temporary's
    ownership fact.
  - Known limit: the three Array literal operand owners resolve a leaf
    through the shared leaf owner without the scope check, as they already
    do for iteration and match-binding locals.
  - Gates: the rung2 `array_destructure` C parity on raw self MIR, the same
    program on the general C and LLVM routes, an LSan run (the round trip
    leaked the temporary), and a refusal when a binding is read outside its
    row's scope.
- **G10.** Ownership plan refusals: 118. These move with O1 to O4.
- **G11.** Identity cells and intents 24, terminal returns 14, machine-layer
  projection 9, `ArrayDrop` 10, other 32.
- **G12.** Wrong output: default C 8, default LLVM 1.
- **G13.** Default C uses the general emitter for every program, then the
  MIR to AST round trip and its AST codegen consumers are deleted.
  - Slice 1 (2026-12-15): a claimed default C program goes through the
    `--mir-json-backend` dispatch. Claiming programs with declarations
    waits for the 41 general emitter refusals in the
    [census](../truth/evidence/2026-12-15_default_c_declaring_program_claim_census.md).
  - Slice 2 (2026-12-15): the ownership transition records why it refuses,
    and member restores into by-value formals and nested paths are admitted.
    39 of the 41 remain ([record](../truth/evidence/2026-12-15_value_formal_member_restore.md)).
- **G14.** Shape owners are deleted family by family (729 `direct_mir_*`
  files at base, classed by M7).

## S. SoT rows still open (13)

| Row | Status | Closes with |
|---|---|---|
| `semantic.hashmap_collection_ownership` | ACTIVE | O1, O2 |
| `selfhost.semantic_artifact_admission` | ACTIVE | G4 |
| `projection.direct_mir_scalar_cfg_program_extension` | BRIDGE | G14 (retires with the route) |
| `mir.execution_graph`, `abi.layout_rows`, `mir.generic_specialization`, `semantic.nominal_field_kind`, `semantic.domain_runtime_assignment`, `dir.domain_graph` | BRIDGE | G6 to G11, as the general emitters become their only consumers |
| `parser.syntax_provenance`, `semantic.symbol_type_graph`, `hir.typed_control_flow`, `rir.resource_transition_graph` | BRIDGE | native IR spine migrations, after the [native freeze](../truth/decisions/2026-11-24_native_pipeline_becomes_frozen_oracle_after_v1.md) |

## C. One commit

- **C1.** On one published commit: bootstrap and `gen2 == gen3`, the three
  driver self-compile targets, zero ownership refusals on the fixed input,
  the re-baselined corpus equal on C and LLVM with no `CODEGEN ERROR`, and
  required CI green with the bootstrap and installed-driver jobs executed.

## Order

1. L1 to L3, and M1 to M7 in parallel.
2. G12 first among the fixes: a wrong output is worse than a refusal.
3. Ownership (M2, M3, then O1) and the two emitter lanes run in parallel.
   The front-end lanes run beside them, because a front-end fix moves a
   program on both targets.
4. G13 after M4 shows no equal row depends on the round trip. G14 follows
   each family's coverage.
5. C1.

## Validation budgets

The edit loop budgets in `AGENTS.md` apply. The box has 16 threads and
31 GB. A fixed-input run takes about 10 GB per target, so run its targets
one after the other while another lane builds.
