# Private map store refusal in the native flow summary · 2026-12-19 KST

On branch sa-opt (`fc1e61071`), the native compiler refused
`src/self_hosted/codegen/main.pgy`:

```
[ERROR] 204:6 - Function parameter flow summary failed closed: required return backing relation is incomplete or stale
```

The message named no file and no cause. Line 204 is
`GenerateCUnitFromReadySemanticFacts` in `codegen/emission/program_emit.pgy`.
The native C sources of `fc1e61071` equal those of its parent; the refusal
appeared when `CodegenUsageCalleeTableBuild()` started to build a
`HashMap<String, Int>` with `MapNew` and `MapSet`. Base `199a433cd`
(`/root/ts4-pf4/bin/pgy`) reproduces it: rc 1 after 222 s, 1.34 GB RSS.

## Reduction

Fixed in `tests/cases/function_param_flow_summary/zeroarg_private_map_set_valid.pgy`.
The smallest failing shape: a parameterless `TableBuild()` that runs
`MapSet` on its own `MapNew()` map and returns it, a `Lookup(facts)` that
binds `TableBuild()`, and a `Render(facts) -> String` that calls `Lookup`.
Variants that passed on base: no `MapSet`; the map built in `Lookup`
itself; `Lookup` not reading `facts`; `TableBuild(seed: Int)` with one
unused parameter.

## Cause

1. The no-store graph (`function_param_flow_mutable_output_required`)
   counted `MapSet` on the builder's own fresh map as an output store.
   Private local stores existed only for Arrays.
2. `Lookup`'s frame binds the result of a zero-argument call. The
   destination rule needs the callee's declared result frame, which needs
   the callee's no-store graph. It was not closed, so the `Lookup` frame
   stayed incomplete. `Lookup` returns `Bool`, so nothing failed there.
3. `Render`'s String result requires its relation. Its caller-side read of
   the unfinished `Lookup` relation was classified pending, because only the
   fixed point shows whether two frames are recursive. Without recursion
   that pending is never settled, and `complete_return_relations` failed
   the demanded root, not `Lookup`. On sa-opt the incomplete frame was
   `CodegenExpressionSurfaceUsagePresenceFromSemantic` (parameter
   `facts`), and the root was `GenerateCUnitFromReadySemanticFacts`.
   A second failure, `SelfMirNameRowIndexFor` (`mir/name_row_index_owner.pgy:35`),
   appeared only after an earlier error had disabled private Array
   publication (`prior_error=1` in the debug log); it did not recur.

Zero formals alone were not taken as proof. The 2026-10-16 contract says
they are not a freshness proof, and `zeroarg_private_int_keep_before/after_invalid`
show why: a zero-formal builder can still hand its storage to foreign code.

## Change

- `function_param_flow_no_store_graph.c`: a HashMap, Set, List or Queue
  change counts as a private local store when its receiver is the
  routine's empty collection binding (annotated local initialized by
  `MapNew`, `ListNew`, `SetNew` or `QueueNew`) and no assignment in the
  routine rebinds it. Other actuals must be physical scalars or Strings the
  call only borrows. 50 lines added; the file counts 301 lines against the semantic TU cap of 599.
- `function_param_flow_summary.c`: the failure names the routine and its
  file: `failed closed in 'Render' (<path>): <reason>`.
- `function_param_flow_pending_relations.c`: a failed required return
  relation names the first closure frame left incomplete without a pending
  edge, with its parameter, routine and file position. Admission unchanged.

## Gates (Linux, `/root/sess-ppflow`)

| Gate | Result |
|---|---|
| `tests/ir/function_param_flow_summary_smoke.sh` | PASS, 679 s |
| hir/rir/mir/air `*_function_param_flow_summary_smoke.sh` | PASS, about 1 s each |
| `readonly-map-query-fact-phase-test` | PASS, 13691 checks |
| `flow-rows-check-memo-test`, `flow-closure-worklist-test` | PASS, 48 and 49 checks |
| `readonly-map-query-test-smoke` | PASS, 24 C/LLVM positives, 32 negatives |
| `tests/cases/**/*.pgy` (2382), `--mir-json` rc, base vs fixed | 1 changed: the new positive |
| MIR bytes of the 1841 cases both admit | 0 changed |
| sa-opt `codegen/main.pgy --native-pipeline --backend=c` | rc 0, 848 s under load, 1.48 GB RSS |
| `199a433cd` `codegen/main.pgy`, `--mir-json` base vs fixed | rc 0 both, same MIR bytes; `--backend=c` rc 0 |

The new positive runs on C and LLVM and prints `found Name2`. The keep
negative (builder hands the stored String to `extern KeepText`) and the
rebind negative (builder rebinds its map local before `MapSet`) still fail
closed at `Render` and name `parameter 'facts' of 'Lookup'`. A build with
the rebind premise removed admits the rebind negative, so removing the
premise breaks that refusal.

## Not done

- The codegen bootstrap (gen2 == gen3) was not run: this change is native C
  only, and the sa-opt tree is another lane's input.
- The commits sit in the Linux tree `/root/sess-ppflow`, branch `ppflow`;
  the Windows worktree for this task was removed while unchanged.
