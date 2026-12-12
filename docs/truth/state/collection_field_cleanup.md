# Collection field cleanup · 2026-12-12

Owner is the [collection lane](../lanes/collection_field_cleanup.md).
The checkout is dirty on `sa-scan-reuse` at
`482f72075db54c3f2ffeb372896367a65dd0b7b3`. The candidate is local.
The existing unrelated untracked directory is outside the source graph.
The [latest release evidence](../evidence/2026-12-12_collection_phi_and_selector_replay.md)
records the exact inputs, tests and the generated inventory for integration.

## Fixed DRV-2 input

The [immutable MIR](../decisions/2026-12-12_fixed_drv2_intent_clause_mir.md)
reaches the direct-call carriage check in the scalar CFG extension.
The release C and LLVM routes both refuse at readiness 30 before emission.
The operation scan no longer reports a collection receiver refusal.
The scan measures each operation's first failing predicate.

## Main lane handoff

Both calls in the installed-driver replay need the same two arguments.

| Caller and target | Operation | Graph | Node | Parameters 1 and 2 |
|---|---:|---:|---:|---|
| BackendPipeline → EmitProgramArtifact | 82000 | 125147 | 623870 | participant |
| EmitProgramArtifact → ProgramEmitter_Emit | 82035 | 125182 | 623924 | readonly-ref |

The fixed source sites are `stage_intents.pgy` line 97 and `world.pgy`
line 458. TypeEnvZone and AbiLayoutZone have object slots, opaque rows
0 and 1, and no identity cell. Other arguments at both calls pass.
The opaque zone signature admits indirect participants and readonly refs.
Direct-call carriage requires identity cells. The C and LLVM argument
projections also require equal source and target carriages, so the second
call needs a proved participant to readonly reborrow. Keep exact identity.
Refuse an unrelated zone, unproved mutation or a write through readonly.
Do not synthesize a subject cell or treat absent evidence as permission.

Check the two outcome readiness calls and both returns against the source
frame's release. A borrowed outcome cannot outlive it. The [first run](../evidence/2026-12-12_collection_field_cleanup.md)
identifies the call and return graphs and the String result producers.
Replay the identical input on both routes once main admits the calls.
The next ownership checks are all-exit String results and explicit drops
on paths disjoint from record returns. Production has not reached them.

## Current compiler source

Full observed source to verified MIR passed. The general consumers reach
the existing ReadStdin refusal. Main owns integration of the generated
language inventory. Full admission, zero ownership refusals, bootstrap
parity on this candidate and published CI remain open.
