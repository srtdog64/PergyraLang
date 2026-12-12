# Opaque Zone direct-call carriage

Observed on 2026-12-12 KST in `Ubuntu-C-WSL`. The change is
`478791969`. It sits on the collection field cleanup commit `4b6f2adc8`,
which sits on `482f72075db54c3f2ffeb372896367a65dd0b7b3`. `4b6f2adc8` is
the collection lane's working tree as it stood at 11:04 KST; its records
are the two other 2026-12-12 collection files in this directory.

## Objective card

- Objective: the general C and LLVM consumers admit the two fixed DRV-2 calls
  that pass `TypeEnvZone` and `AbiLayoutZone`. `BackendPipeline` passes its
  participants to `EmitProgramArtifact` (`stage_intents.pgy` line 97), and
  `EmitProgramArtifact` lends them read-only to `ProgramEmitter.Emit`
  (`world.pgy` line 458). No carriage is widened.
- Priority: exact handle identity, one decision owner, fail-closed refusal,
  behavioral negative gate, patch size.
- Fact owners: `DirectMirScalarProgramOpaqueReadonlyZoneFact` (declaration
  identity; no type with an identity cell is in it) and the admitted routine
  signatures (`participant` only on an Intent routine; an opaque parameter is
  only `readonly-ref` or `participant`, indirect, with no ABI row).
- Decision owner:
  [`direct_mir_scalar_program_opaque_zone_call_carriage_owner.pgy`](../../../src/self_hosted/compiler/direct_mir/scalar_program/direct_mir_scalar_program_opaque_zone_call_carriage_owner.pgy).
  The argument must be the caller's own parameter of the same opaque Zone
  row. It admits `participant` to `participant`, `readonly-ref` to
  `readonly-ref`, and `participant` to `readonly-ref` (a synchronous
  read-only loan). Every other pair refuses, `readonly-ref` to `participant`
  included.
- Consumers: scalar CFG readiness (`DirectMirScalarCfgProgramDirectCallCarriageReady`,
  reached through the Intent operation check, readiness 30), C argument
  projection and LLVM argument projection, the last consumers. C passes a
  `pgy_opaque_zone_N *` where a `const pgy_opaque_zone_N *` is expected; LLVM
  passes the same `ptr`.
- Deleted: the C and LLVM copies of the equal-carriage forwarding check.
  Readiness had no opaque Zone row before and refused every such call.
- Forbidden: an identity or subject cell synthesized for an opaque Zone,
  missing identity evidence read as permission, opaque Zones routed through
  the generic read-only or value branches.
- Escape: no return type, record field or construction in the GraphPlan
  admits an opaque Zone, so a lent handle cannot outlive the call.

## Focused gate

[`direct_mir_opaque_zone_call_carriage_owner.sh`](../../../tests/self_hosted/parity/direct_mir/direct_mir_opaque_zone_call_carriage_owner.sh)
(push CI) compiles
[the fixture](../../../tests/self_hosted/fixtures/direct_mir_opaque_zone_intent_carriage.pgy)
natively and through the self-host producer. The fixture has both fixed
call shapes and a read-only to read-only forward to a function. General C
(AddressSanitizer, UBSan, leak detection, `-Werror=discarded-qualifiers` and
`-Werror=incompatible-pointer-types`) and general LLVM print the native
output.

Negative cases:

- A function that forwards its `ref` Zone into an Intent participant. Native
  refuses it ("Borrowed ref boundary value ... cannot escape through
  helper/function call"). The self-host producer emits MIR for it; both
  general backends refuse that MIR with `CODEGEN ERROR` and no artifact. The
  producer gap is a front-end parity defect and is not closed here.
- Three forged MIR files: the `Pipeline` call passes `layouts` where
  `bindings` belongs (digest resealed), and `Emitter_Emit` takes its
  `BindingZone` as `participant` or as `mutable-identity`. Both backends
  refuse all three with no artifact.

All four refusals happen before the new owner is asked: at expression
admission, routine admission (`intent_step`), routine-instance sealing and
the callable-route envelope. Its refusal branches are therefore defense in
depth; no producible or forged input reached them. A local alias of the Zone
(`let b = bindings`) is refused by native and by the self-host producer
(`zone_value_copy_requires_transfer`).

The base driver (the collection lane's release driver `3e9022b2…`) refuses
the fixture at `program_readiness=30` on both backends, so the gate fails
without the change.

## Candidate on the collection lane's tree

The collection lane's working tree (not yet committed then) with this
change built a release driver in 4:17.88 (246.01 s user, 5,648,740 KiB
peak).

| Build input or artifact | SHA-256 |
|---|---|
| Native producer | `4af7f56148972d958d39cabcc649622024f9be7388e24a901c689ea617c9e99e` |
| Codegen seed | `d0f3f1af79a77e9843ee8fffdcc3d9a6425c338732f8dab25f12310d9454e942` |
| Base driver (collection lane, without the change) | `3e9022b284e0a3109a555a038cc6ccdc5b9c8ced1ab3bfc916d62e0baf26a0c5` |
| Candidate driver | `220f742b589e357f2c83b4b1ebfc3e6e72fbde617422360cbda62b620b1c6705` |

With the candidate driver the focused gate (2.92 s), the component contract
(2,716 line-cap requests), and the nested, composite and legacy Intent and
subject Clone gates passed.

The fixed DRV-2 input of the
[2026-12-12 decision](../decisions/2026-12-12_fixed_drv2_intent_clause_mir.md)
(`3233381a…`) ran under the 14 GiB address-space limit and the 1,800 s
deadline:

| Target | Wall time | User time | Peak RSS (KiB) | Exit |
|---|---:|---:|---:|---:|
| General C | 1:48.88 | 103.85 s | 3,783,900 | 1 |
| General LLVM | 1:51.20 | 108.36 s | 3,784,156 | 1 |

Both passed readiness 30 and refused at `program_readiness=26`, the
collection ownership transition check, with no artifact. The runs shared
the machine with the gates and a second build.

## Readiness 26 failure set

A scratch copy of `DirectMirScalarProgramCollectionOwnershipTransitionReadyForPlan`
that records every failure instead of the first (never committed) found 38
failures on the C route, all in one predicate: a String Array push whose
pushed value is a direct call, where the callee's String result is proved
neither owned nor copyable. No local-row or effect-kind row failed.
36 are `LocalArrayStringPush` and two `ArrayStringValueResultPush`. The
collection lane's downstream probes (`post9`, `post10` in its
[first record](2026-12-12_collection_field_cleanup.md)) counted the same 38
transfers in 24 callers of 16 callees; here they are the production
route's first refusal.

| Callee | Sites |
|---|---:|
| `MirObjectStringFactAtBounds` | 12 |
| `JsonStringLiteral` | 10 |
| `SelfMirDeclarationRawReturnType` | 3 |
| `JsonScalarToken`, `SemanticStripOuterParens`, `SemanticExpressionGraphScalarTypeName`, `SemanticAstCollectionExclusiveMemberPathAbove`, `RewriteSemanticCallArgumentWithReadonlyStringTemporary`, `RewriteSemanticCallArgument`, `CompilerSymbolCGenericSpecializationName`, `MirDeclarationMethodContractRequiredType`, `EmitDeclZoneAuthorities`, `EmitDeclRoleSlots`, `EmitClassMethods`, `EmitMirIntentTreeAtRowWithExecutionPlan`, `DirectMirCompositeIntentZoneField` | 1 each |

The result fact is `DirectMirScalarProgramFunctionStringResultReady`
(`direct_mir_scalar_program_owned_string_result_fact_owner.pgy`), which
belongs to the collection lane. The handoff's check of the two outcome
readiness calls and returns against the source frame's release (routines
8846 and 8847) is not reached yet; it is still open.

## Validation of the landed code

The two code commits (the collection field cleanup and this change, with
the regenerated word inventory) were validated as one tree,
`c64b2c1c3729c64362c7b6f6cd89a06b2528e6f6`, in a Linux clone; the gate
expectation commit `320f84bb7` gives tree `828aa198…`. The
collection lane's tree was copied byte for byte from the shared checkout.

- Word inventory and TextMate grammar render `--check`: no drift. The
  inventory had drifted at `482f72075`; the regenerated file is
  `9d688eea…`.
- Codegen bootstrap gen2 == gen3 (130,864 lines, 957 s).
- Release driver build: 3:39.31, 211.38 s user, 5,648,656 KiB peak.
  Native `6ac5498f…`, driver `ee623f63…`.
- Full driver bootstrap, including the native oracle emission: integrated
  MIR-consumer fixpoint gen2 == gen3 (237,505 lines, 2,052 s).
- Both sanitizer-job scripts, the runtime clock smoke and the scalar
  widening smoke passed.
- `ci-push-linux` all (prebuilt pair, 2,988 s): 156 of 157 steps passed,
  the new opaque Zone gate among them. Step 28,
  `selfhost_compiler_clone_carriage_owner.sh`, expected the expression-set
  refusal for `local_copy_map_held_at_field_changed_landed_valid`. With the
  field receivers that program reaches the collection field lifetime owner
  and is refused there ("unproved competing use") on both routes, still
  with no artifact. `320f84bb7` changes the expectation; the gate then
  passed on the same driver (13.47 s).
- Fixed DRV-2 with this driver: C 1:46.90 (101.65 s user, 3,784,092 KiB)
  and LLVM 1:46.62 (102.57 s user, 3,783,436 KiB), both exit 1 at
  `program_readiness=26` with no artifact.
- The Markdown contract checks (documentation quality, validation
  manifest, SoT authority edge, progress metric, truth size) passed with
  this record and the state changes applied.

The 2,746-program sweep was not run for this landing.
