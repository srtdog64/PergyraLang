# Current V1 / SoT and Direct MIR retirement audit — 2026-12-28

Status: dated integration observation, not an authority registry, released completion claim, or proof of the untested local/source candidates. CI observations below are as of 00:52 KST; refresh against the exact revision before using them as a current gate verdict.

## Published revision and CI

| Revision | Exact observation |
| --- | --- |
| Main [1680b0b98](https://github.com/srtdog64/PergyraLang/commit/1680b0b9894de986e7c636822232603fe5e2c0a2) | Last verified green [run 52032750826](https://github.com/srtdog64/PergyraLang/actions/runs/52032750826), 36/36 jobs |
| PR #26 predecessor [51de327f](https://github.com/srtdog64/PergyraLang/commit/51de327f97d40824d4be19f92a6b662598aaf235) | Terminal [run 52111309318](https://github.com/srtdog64/PergyraLang/actions/runs/52111309318), 31 success, 4 failed, 1 canceled (macOS runner allocation), 1 skipped fixed-point join |
| PR #26 head [7edb2f19](https://github.com/srtdog64/PergyraLang/commit/7edb2f1922583396c6bb2c9005db58e4d86342a0), tree `9cc19f7602beaefe2a95ff94dd043d7b00060d45`, synthetic merge `e31f8d5667e9247fe4d28adbbbbee42c0a771c4c` | [Run 52124225053](https://github.com/srtdog64/PergyraLang/actions/runs/52124225053) terminal at 00:50 KST (root logs authenticated by 00:52): 32 success, 4 failed, 1 skipped. All 20 backend comparison jobs and the scoped sanitizer and algorithm LSan jobs succeeded; Windows, macOS, codegen bootstrap, toolchain, Rocq, native-oracle and self-host-gates succeeded. Installed bootstrap, contracts-a and build-linux failed independently; contracts aggregate failed dependently. Fixed-point join skipped. Not eligible for V1 completion. |

The predecessor had three independent code/test failure roots, not four independent compiler defects:

- Installed-source LLVM generation ran out of memory (exit 134, peak RSS 13,411,260 KiB under the unchanged 14 GiB address-space / 1,800-second gate); the corresponding C run succeeded with 11,834,092 KiB. The allocation owner/stage is not established.
- DIR receipt contract failed before retaining its inner diagnostic evidence. The current head adds bounded evidence capture; the actual failing predicate was not established by the old log.
- Direct C refused the placed child `RequireChild` case at graph row 92. The current head changes the shared placed-child authority/call schedule, preserving the separate unplaced route; current executed C/LLVM results must be checked.

Current 7edb2f19 [installed-source job 161191624259](https://github.com/srtdog64/PergyraLang/actions/runs/52124225053/job/161191624259) reproduces the allocation-failure class under the same 14 GiB address-space limit and 1,800-second gate. In the authenticated 572,663-byte log (SHA-256 `1da95fdcfc065c58ee3d000c87102bde2929d5b07d0326a87b98ac10efd9ecd5`), C completed in 71.19 s with peak RSS 11,834,988 KiB; LLVM exited 134 after 76.94 s with peak RSS 13,411,780 KiB, reporting `allocator_inline.h:250`, class=oom, allocation failed. No allocation-request size or stage sampling was captured. The allocation owner and causal stage remain unknown; these are observed process measurements, not proof of a particular memory optimization or an increased limit.

Two further independent current failure roots have exact receipts:

- [Contracts-a job 161191624226](https://github.com/srtdog64/PergyraLang/actions/runs/52124225053/job/161191624226), log SHA-256 `e154e22d29a1f8c3a1329393d40e2e7f61e295bba9cb28b09a123d7d7943add9`: new collector retained the DIR evidence (artifact 17985016444, ZIP SHA-256 `30f95c66d29b75c788d55879ec1598bd7c8a8a597ae3728224e8b7d0f43fd9d1`). Typed C probe failed at projection with `mir_domain_graph_invalid`: `self-host DIR intent step requires an exact subject action, zone method or intent call`. Ordinary and domain cases passed on both targets; typed LLVM was not reached. The proof/identity producer gap is being investigated, not repaired by loosening the gate.
- [Build-linux job 161192980063](https://github.com/srtdog64/PergyraLang/actions/runs/52124225053/job/161192980063), log SHA-256 `93e06389a64d3b3157afcbc4335d02ceaf26baf1cf9fcf441eba08eb3a4f7936`: sole failure was step 137/149, `lsp-air-canonical-authority-test-smoke`. The probe object compiled, but the linker got bare `-Wl` because a literal comma-bearing option was split into GNU Make call arguments. A bounded GNU Make 4.4.1 dry-run reproduced that expansion and emitted all three required wrapper flags from a variable; the actual corrected project link and runtime proof remain pending. Contracts aggregate is dependent on contracts-a, not another independent root.

The current self-host-gates job 161191624228 whole shard actually passed, including the earlier placed-child gate. This closes that reached failure on this revision, not full Intent support.

Those fixes and diagnostic changes are not equivalent to the full installed-driver, fixed-point and strict ownership gates passing. The predecessor's successful codegen/toolchain, all 20 comparison shards and scoped algorithm/sanitizer results remain useful evidence at that revision only.

## Real SoT retirement, not code relocation

The [current authority registry](../semantics/sot_owner_spine_registry.md) has 80 official rows: 67 CLOSED, 11 BRIDGE, 2 ACTIVE. The 13 open rows are not a percentage of V1 language support. A declaration, hash, helper move or passing isolated model does not close an executable row.

Same-scope tracked `src/self_hosted/compiler/direct_mir/` census (official lexical line counter, not raw source line counts):

| Tree | Files | Counted lines |
| --- | ---: | ---: |
| Main 1680b0b98 | 782 | 69,253 |
| PR head 7edb2f19 | 795 | 70,890 |

The published candidate is therefore larger by 13 files and 1,637 counted lines. This aggregate includes common plan code and shape-specific code; it is not a semantic shape-owner count. The endpoint is deletion of obsolete `direct_mir_*` shape routes when canonical validated MIR feeds the common execution/ownership plan and both general C/LLVM emitters. Canonical MIR itself is not to be deleted.

An isolated, unpublished source candidate against 7edb2f19 removes nine Direct MIR files and 392 counted lines: eight unused modules (360 lines) plus one live Intent identity-owner replacement (32 lines). These are distinct dead-code and consumer-migration changes, not nine certified semantic closures. Actual compiler/negative/runtime verification is still pending. A separate duplicate exact unique-string row query removal is only a utility simplification and is not counted in that nine-file result.

Priority retirement dependency: native and self-host LocalRef producers omit canonical identity rows on some valid V1 inputs. Before deleting the live no-wire lexical lookup, publish complete typed instruction target and per-occurrence operand/SSA identity via a negotiated representation, validate exact graph/role/owner/coverage, and refuse missing/stale/foreign/duplicate facts. Do not infer required ownership from spelling or manufacture missing facts in the consumer. Preserve legacy compatibility as an explicit bounded bridge until its replacement is verified.

## Evidence boundaries and next gates

- The existing Rocq corpus and current run's completed Rocq job establish the admitted model/kernel-check scope, not compiler/runtime refinement of every new path. The separate finite Lean mixed-provenance/region model was reported locally checked (30 theorems and 10 executable cases); this audit does not independently verify its exact source or establish production C/LLVM lifetime safety.
- Local checkpoint `7bebd881fd5fab06309e5f3f34149fe68f63f94c` preserves the user’s topic-separated working changes and roadmap. Local source and expectation changes are not part of the published head; tests and integration remain pending. Do not label revised leak expectations as measured zero retention.
- Keep the public V1 acceptance requirements: [V1 scope](../truth/decisions/2026-10-14_v1_scope.md), [one verified MIR plan, two emitters](../compiler_architectures/v1_direct_mir_integration.md). Freeze actual native-admitted positive/negative corpus and DRV-2 input, preserve failure diagnostics, strict calibrated ASan/LSan/UAF/double-free, external aliases/nested owning values and peak memory, actual installed C and LLVM and reproduced `gen2 == gen3`, required non-skipped CI on one revision.
- A retirement is accepted only when the canonical producer and both consumers are joined by checked identities, the displaced authority/fallback is actually absent, and positive plus stale/missing/foreign/duplicate/invalid controls are executed. No timeout, OOM, unavailable runner, source-only patch or skipped gate becomes a pass.

## Historical audit cleanup

The superseded August 29 BRIDGE=33 status-only summary has been selected for retirement from the current tree. Its bounded foreach failure and the reached rung remain recorded in [the historical directive](../agent_work_directives/archive/foreach_receipt_bridge_closure_2026-08-29.md); its old row-readiness inventory is replaced by the authoritative registry and current snapshot above. Exact earlier content remains in Git history. Other dated results, falsifiers, measurement receipts and issue-linked evidence are preserved, including unreferenced files that still contain unique observations. Age or absence of an inbound Markdown link is not a deletion criterion.
