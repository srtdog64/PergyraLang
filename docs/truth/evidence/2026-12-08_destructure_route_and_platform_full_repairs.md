# Destructure route, round-trip copy repair and Platform full repairs

Observed on 2026-12-07 and 2026-12-08 KST in Ubuntu-C-WSL, on branch
`g12-wrong-output` over `27d478f43`. The integration run (int19) used
`ff88a06e4`. Its tree is the tree of `f0dcea695`; only commit messages
changed between them. Three commits after it change two gate scripts and
the generated word inventory; their own checks are listed at the end.

## Round-trip refusal in the full driver self-compile

`13f7deb6e` writes compiler-landed copies into self-host MIR as explicit
`Clone(...)` calls. Default C's MIR to AST round trip reads such a call as
a fresh value. In `DirectMirScalarCfgProgramAppendTypedExpressionFieldWithOptionIntMatch`
the four match-condition builders read `facts.graph_counts[row]` after
`graph_counts` had been moved out of `facts`, so the compiler landed a copy
there. With the copy, the callee's field-pack summary split into one row
per field, and `SemanticAstCollectionAggregateResultPathRestoration`,
which admits one whole row or one projected row, refused the restoration
(`alias_assignment_restoration`). The gen2 step of the full bootstrap
stopped there.

A scratch driver that logs each refusal and continues found exactly five,
all in that routine: syntax 227073 (`expressions = admission.facts`) and
227083, 227092, 227102 and 227104 (`expressions = appended`). With them
let through, gen2 finished at 230,758 lines. The restoration rule was not
relaxed: a relaxed form cannot tell which sibling field is restored.
`f0dcea695` makes the four builders read the moved local instead.

## Integration run (int19)

| Check | Result |
|---|---|
| Codegen bootstrap | `gen2 == gen3`, 128,747 lines, 900 s |
| Installed driver build | rc 0, 179 s |
| Component contract, keyword registry, SoT edge, adequacy and registry, gate reachability | rc 0. SoT: 80 authorities, CLOSED 67, BRIDGE 11, ACTIVE 2 |
| Make targets | `build-source-inventory`, `language-keyword-registry`, `self-host-public-array-drop`, `test-transpile` (1,035 passed) and 18 more, rc 0 |
| Gate scripts | 39 parity, ownership, driver and runtime gates, rc 0 |
| Platform full Linux targets | function parameter flow (172 s), example contract, LLVM DnD campaign, slot runtime header text, fuzz campaign (seed 2026) and fuzz matrix (seed 1001), the size gates and `semantic-core-shape`, rc 0 |
| Statement type and place contracts | rc 0, 546 s |
| Zone sync and preparation contract | rc 0, 211 s and 279 s |
| Full driver bootstrap | `gen2 == gen3`, 230,758 lines, 2,248 s |
| Native oracle emission | 816,172 lines, 660 s |
| Driver rung2 C and LLVM | 285 MIR and 20 body fixtures each, rc 0 |
| Platform full harness-evidence shard | All 14 steps ok with the installed driver, 279 s, including the canonical identity epoch and String trim gates that failed on `b9e437ffd` |

## Corpus sweep

Columns are over the 2,028 programs the 2026-11-24 native rows admit.

| Sweep | Target | Equal | Refused | Other output | Admitted though native refuses |
|---|---|---:|---:|---:|---:|
| `b5725bdbf` (published) | Default C | 1,468 | 552 | 8 | 72 |
| int17 (branch before the fix) | Default C | 1,482 | 543 | 3 | 73 |
| int19 | Default C | 1,484 | 541 | 3 | 73 |
| `b5725bdbf` (published) | Default LLVM | 1,065 | 963 | 0 | 41 |
| int17 | Default LLVM | 1,069 | 959 | 0 | 41 |
| int19 | Default LLVM | 1,071 | 957 | 0 | 42 |

int18 and int19 have the same class for every program. The three default
C other outputs are `abi_pipeline/projection_chain_abi`,
`function_param_flow_summary/string_element_returned_from_dir_walk_rows_valid`
and `backend_compare/party_role_bind`.

The new LLVM row in the last column is
`src/self_hosted/mir_lower/fixture/array_destructure.pgy`. The 2026-11-24
native rows refuse it, but the current native compiler admits it with the
same output hash as both default routes (`9ec8e2eef2f0`). It is a stale
native row, not a fail-open.

`direct_mir_*` sources: 733 files and 67,590 lines (730 and 67,043 on
`27d478f43`). The added files are the destructure local and admission
owners and the `Array<Int>` combinator expression owners of the general
emitter.

## Known reds not changed here

- `tests/self_hosted/parity/mir/mir_json_parity.sh` fails on
  `enum_option_payload` on the base and on the branch: codegen rejects the
  reconstructed AST (`bundle_verdict:missing_return`). It is a round-trip
  case, and growing the round trip is out of scope.
- Round-trip leaks: `destructure_array_main` (120 B) and
  `lp_loop_string_local` (12 B), the same on the base driver.
- The Self-host parity workflow (manual and release tags only) stops at
  `self-host-intent-guard-post-compensation-execution-test-smoke`: its
  probe fixture `intent_declaration_rows_negative_probe.pgy` calls
  `CodegenIntentExecutionViewWithSourceFacts` and the three-argument
  `CodegenIntentExecutionViewReadyForSemantic`, which main no longer has.
  It has not passed since 2026-09.

## Platform full

The dispatched run on the branch's earlier head `b9e437ffd`
([47871121322](https://github.com/srtdog64/PergyraLang/actions/runs/47871121322))
passed the Linux core job and Windows steps 1 to 47, including the
parameter flow, example and include-size steps that failed on
`de91327b6`. It failed in three ways:
- the Linux and Windows driver shards and two harness-evidence steps
  stopped on refusals that moved to earlier owners; `092466715` updates
  those gates;
- the macOS job never got a runner;
- the Windows core job hit its 60-minute limit in step 48.

The Windows job had not completed since 2026-09-14. With every step
passing it needs about 65 minutes. Two steps repeated work:
- `build-source-inventory` ran one grep per file when rg is absent, which
  took 388 s on the runner. `f7f126819` passes the file list to grep
  through xargs. On WSL the gate went from 17 s to 1 s, and a probe script
  using `grep -P` and an `atoi` call under `src/lsp` are still reported.
- The parameter flow target ran its smoke a second time in verification
  mode and rebuilt and ran the 434 runtime cases again (about 8 minutes
  on the runner). `8e397ac7d` instead requires each case's MIR to be
  admitted and byte-equal with and without the verification modes. On
  WSL, C only, the verified run went from 149 s to 44 s, and a scratch
  copy whose plain run reads another case fails.

The time limits are unchanged.
