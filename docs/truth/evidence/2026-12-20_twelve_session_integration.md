# Twelve-session integration · 2026-12-20 KST

Lane: Claude root lane.

Twelve parallel sessions each fixed one finding on `199a433cd`. Their
commits and the scalar member store fix were cherry-picked onto
`0baa5e15f` in the order of this table and validated together as one
tree. That tree was then moved onto `75a3777ed`, which carries
`5672c3b43` (a readiness-26 fixture and its record) and the String
record result provenance change, and validated again. Main then gained
`14f7674b6`, the inventory render for that fixture, and the published
commits sit on it.

| Finding | Commits | Record |
|---|---|---|
| Native flow summary failures and fresh local collection stores | `0097bb632`, `77fda5212` | [record](2026-12-19_private_map_store_refusal.md) |
| Unwired Intent cell transfer probe | `860ed0f89` | [record](2026-12-19_intent_cell_transfer_probe_retired.md) |
| Owned-collection execution gate | `108509599`, `2ca2d29c1` | [record](2026-12-19_owned_collection_execution_gate.md) |
| Nine semantic-owner-probe gates | `db61fbe53` to `8a9b26bd8` (six commits) | [record](2026-12-19_semantic_owner_probe_manual_gates.md) |
| Native LLVM inout Array PHI, default C for-each temporary | `bbf348351`, `da1eb8c63` | [LLVM](2026-12-19_native_llvm_inout_array_phi_registration.md), [C](2026-12-19_default_c_foreach_temp_scope.md) |
| General-route String Log flush | `4ba99f704`, `0f8393a1c` | [record](2026-12-19_general_route_log_flush.md) |
| Native owned String result payload | `b64b5c9e2`, `48131f393` | [record](2026-12-19_native_owned_string_result_payload.md) |
| Enum payload naming a later struct | `58848b494`, `fe1c2c877` | [record](2026-12-19_enum_payload_declaration_order.md) |
| Native empty-birth rebind | `8a082006d` | [record](2026-12-19_empty_collection_rebind.md) |
| Inout-grown member return release | `77466487f`, `a56e7883f` | [record](2026-12-19_inout_grown_member_return_release.md) |
| Scalar member store holder | `929348ba7` | [record](2026-12-19_scalar_member_store_holder.md) |
| Self-host fuzz generality gaps | `859d50a59`, `361654cd7`, `3ef8f2e2a` | [record](2026-12-19_selfhost_fuzz_generality_gaps.md) |
| Compiler input read failure reasons | `cb53efff6`, `fd696f13e`, `5badf82e1` | [record](2026-12-19_input_read_failure_reasons.md) |

The only textual conflict was the generated language-word inventory,
rendered again at each conflict. `5672c3b43` left it stale, so push CI
50502977996 and 50512384721 each failed only that check, and
`14f7674b6` renders it. On that base the `return` row edit of the
qualified kind probe commit was the same edit as the one in
`14f7674b6` and merged into it, which left the count one short;
`db61fbe53` now carries its own render, and every commit after
`14f7674b6` passes `render_language_keyword_registry.py --check`.

No line cap was raised; the scalar program caps table gained one row
for a new owner file.

## Runs

Local runs on WSL Ubuntu with the integration battery (native build,
codegen bootstrap, quick driver build, then `ci-push-linux`, both
sanitizer jobs, the seed-step targets, the record field Array ABI gate,
the full driver bootstrap, native oracle emission and the 2,746-program
sweep against the previous run).

On the tip before the line cap fix (local commit `20ecf3a59` on
`0baa5e15f`, not published):

| Check | Result |
|---|---|
| Codegen bootstrap, fuzz generator step included | `gen2 == gen3`, 133,756 lines |
| Full driver bootstrap | `gen2 == gen3`, 243,257 lines |
| `ci-push-linux` | 179 of 180 steps. The component contract smoke refused three owners over their caps: the formal use owner (531 of 512), the formal text containment owner (153 of 140) and the indexed assignment fact owner (221 of 220) |
| Sanitizer jobs, seed-step targets, record field Array ABI | pass |
| Native oracle emission | 862,965 lines, 0 errors |
| Sweep, natively admitted programs | no class change. Default C: 1,551 equal, 93 refused, 384 compile failures, 3 wrong, 2 missing. Default LLVM: 1,298 equal, 354 refused, 379 compile failures, 2 missing |

`33838fd2e` moves the `for` formal read decisions of the generality fix
into the iteration loan owner. On its quick driver the component
contract, the formal iteration and inout rebind gates and the fuzz
matrix (seeds 1, 42, 1001, baseline matches) passed before the battery
ran again.

On the line cap fix before the move (local commit `1f5d9146d` on
`0baa5e15f`, same content as `33838fd2e` without the three main commits):

| Check | Result |
|---|---|
| Codegen bootstrap | `gen2 == gen3`, 133,804 lines |
| Full driver bootstrap | `gen2 == gen3`, 243,305 lines |
| `ci-push-linux` | all 180 steps |
| Sanitizer jobs, seed-step targets, record field Array ABI | pass |
| Native oracle emission | 863,023 lines, 0 errors |
| Sweep | no change from the run above |

On local commit `74f90ab67`, the tree moved onto `75a3777ed` with its
own inventory render. Its tree is the tree of `33838fd2e`:

| Check | Result |
|---|---|
| Codegen bootstrap | `gen2 == gen3`, 134,254 lines |
| Full driver bootstrap | `gen2 == gen3`, 243,987 lines |
| `ci-push-linux` | all 180 steps |
| Sanitizer jobs, seed-step targets, record field Array ABI | pass |
| Native oracle emission | 865,436 lines, 0 errors |
| Zone sync | pass |
| Sweep | no change from the two runs above |

Two of the commits had been written with the WSL root identity. All
were written again with the repository's author and committer, and no
tree changed.

## Open after this landing

Each record names its own open items. The ones that need a decision or
a later change:

- A decision is open on reading compiler input files with a typed read
  result ([decision](../decisions/2026-12-19_open_typed_read_for_compiler_artifacts.md)).
- The owned-collection execution gate has its own make target but no
  CI step, and native MIR loop state rows would reopen the 2026-11-29
  decision ([record](2026-12-19_owned_collection_execution_gate.md)).
- `collection_borrowed_descriptor_read` exceeds its 120 s compile under
  load ([record](2026-12-19_semantic_owner_probe_manual_gates.md)).
- Default C now refuses 7 fuzz cases that native C admits, after a
  call-result rebind lost a liveness-skipping admission
  ([record](2026-12-19_selfhost_fuzz_generality_gaps.md)).
- Native C refuses a straight-line `n = Names(5); AddName(n, "x")`
  that it admitted before the empty-birth rebind fix. An owned-literal
  birth such as `[Concat("a", "b")]` keeps the birth-scoped premise
  that the fix removed for `[]`: rebound to `["q"]` and then mutated,
  it still compiles and crashes on native C
  ([record](2026-12-19_empty_collection_rebind.md)).
- A record-field payload of an Option String result that every
  constructor fills with a fresh String is no longer proved owned on
  native. The caller copies it and the original leaks
  ([record](2026-12-19_native_owned_string_result_payload.md)).

DRV-2 was not replayed for this landing.
