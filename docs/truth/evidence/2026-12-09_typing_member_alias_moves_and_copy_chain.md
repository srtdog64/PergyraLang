# Typing, member alias moves, copy-chain Clones and the slice copy gate

Observed on 2026-12-09 KST in Ubuntu-C-WSL, on branch `sa-g4-typing`. int22
and int23 ran on earlier heads of the branch over `6e67ed3ba`. The branch was
then rebased onto `72e59b7a1` (round 6 of the DRV-2 consumer lane) without
conflicts; commits below are named by their rebased hashes. int24 ran on
the head before that rebase and before `dc32f795d`; int25 ran on `dc32f795d`,
the rebased head. `ab8afff8c` and `3cd3cb141` change only the inout effect
gate and its fixtures. On `3cd3cb141`, with the int25 compiler pair,
`make self-host-collection-ownership-semantic-test-smoke` passed in 643 s and
`make ci-push-linux` with `PGY_CI_PUSH_LINUX_SHARD=all` and
`PGY_CI_SELF_HOST_MODE=prebuilt` passed all 150 steps in 2,327 s. The
sanitizer job's two direct MIR owner scripts, `runtime_now_compiler_smoke.sh`
and `call_scalar_widening_smoke.sh` also passed.

## Main CI

[CI 48089183471](https://github.com/srtdog64/PergyraLang/actions/runs/48089183471)
on `6e67ed3ba`,
[CI 48123818604](https://github.com/srtdog64/PergyraLang/actions/runs/48123818604)
on `13b2d5a18` and
[CI 48156982544](https://github.com/srtdog64/PergyraLang/actions/runs/48156982544)
on `72e59b7a1` failed one job, `build-linux-self-host-contracts`, at
`make self-host-slice-copy-semantic-bridge-test-smoke` ("public-c rejection
escaped the self-host semantic owner"). Since `0bc751cd1` the expression
verdict types `SliceCopy` from its arguments, so an Array argument leaves the
initializer untyped and the semantic stage refuses it
(`initializer_type_unresolved`) before the C route is chosen. The gate still
expected the public route's text. `a7c7ae9f1` checks the stage, the code and
the refused initializer. `build-macos-c-only` on `adf3a0fa7` was cancelled:
GitHub never assigned it a runner.

## Commits

| Commit | Change |
|---|---|
| `dfe41cc60` … `8b77b42d7` | Typing: explicit type arguments of contextual constructors, Clone of an array literal, Double arithmetic results, Some payloads, one assignability rule for call arguments and constructor fields; `fc3ac38e2` gives the absolute bin directory its own make rule |
| `2e49f2f57` | An own argument whose first release is in a returning block is admitted |
| `8e80be148` | A write through a member alias of a by-value formal moves the formal |
| `a7c7ae9f1` | The slice copy gate expects the semantic-stage refusal |
| `87c1fbbe5` | Three owners over their line caps are split; no cap raised |
| `a72f31853` | A local handed to a keeping callee keeps its entry ownership |
| `dedf195f7` | A write follows the copy chain when it selects its Clone |
| `f51e97781` | The call argument verdict owner is back under its line cap |
| `47f9e0ac1` | A local defined as a copy is copied before it grows through a member path |
| `99313bced` | The self-host C codegen sorts an `Array<String>` by `strcmp` |
| `e8d6c5c7a` | A write through a local the copy owners copy does not move the formal |
| `dc32f795d` | The old alias growth fixture moves to the inout effect positives |
| `ab8afff8c` | Five stale growth fixtures move to the inout effect positives |
| `3cd3cb141` | Four ref formal alias rows expect the first refusal the copy chain leaves |

## int22 line caps

int22's preparation contract stopped at the line-count batch:
`ast_generic_specialization_fact_owner.pgy` (643 of 615),
`builtin_signature_owner.pgy` (613 of 600) and
`expr_semantic_composite_literal_emit_owner.pgy` (391 of 374). `87c1fbbe5`
splits the three; no cap is raised.

## int23 refused the branch

int23 ran on the head before `f51e97781`. The codegen bootstrap reached
gen2 == gen3 (129,503 lines), but the Pergyra-built codegen refused the DRV-2
source graph, so no driver was built:

    bundle_verdict:borrow_boundary_escape:node=263398
    boundary: unproved_exclusive_sink_entry, type: nominal aggregate, argument: facts

The quick drivers of this lane are built by an older codegen seed, so the new
semantic rules never checked the compiler's own source there. Only the
bootstrap codegen does. The component contract also failed:
`ast_collection_call_argument_verdict_owner.pgy` had 130 counted lines against
its cap of 125 after `a72f31853` (`f51e97781`).

The refused argument is `facts` in `canonical_mir_execution_owner.pgy:23`,
handed to `CanonicalMirIdentityEpochRebindProgramFacts`. That routine hands
`facts.declarations` to `CanonicalMirIdentityEpochBindDeclarationFields`,
which writes an alias in place and then reads the whole formal:

    var field_ids: Array<Int> = declarations.field_source_syntax_ids;
    ArraySet(field_ids, field_index, canonical_id);
    var bound: SelfMirDeclarationRows = declarations;

The local is a copy (decision 2026-11-12), and the copy owners select a Clone
at its definition, so native does not move `declarations`. The
mutating-formal summary runs once, before any plan selects that Clone. Since
`8e80be148` it counted every in-place write through a local holding the
formal's storage as a move. The move reached `facts`, a member copy of a
record Clone cannot copy whole, which could not be made exclusive.

`SemanticAstCollectionExclusiveLocalWriteCopied` now asks whether the local
is such a copy: an Array local Clone copies whole, defined by a copy site the
copy owners recorded, never rebound or assigned back to its path, whose root
is used at or after the write. Then the write moves nothing, and the summary
records the node the Clone lands at. The copy owners select Clones as before.
After the plan ran, a recorded local without a selected Clone refuses at its
definition (`SemanticAstCollectionExclusivePlanMutationCopies`). An earlier
attempt in which the summary selected the Clones itself refused the compiler
with `aggregate_release_incomplete` (`alias_assignment_restoration`); it was
dropped.

On the quick driver with this change the self-compile of
`driver_bootstrap_main.pgy` to C passed in 28:18 at 12,872,472 KiB peak RSS.
`member_alias_write_moves_formal_owner.sh` adds `alias_copy_keeps_formal`, the
same shape at small scale; the driver before the change refuses it on default
C (`unproved_exclusive_sink_entry`).

## int25 on the combined tree

int25 ran on `dc32f795d` with the native compiler unchanged from `72e59b7a1`
(the branch changes only `.pgy` sources under `src/`). Total 6,234 s.

| Check | Result |
|---|---|
| Language word inventory regenerated | no change |
| Codegen bootstrap | gen2 == gen3, 130,104 lines, 838 s |
| Driver build (`self_host_compiler_build.sh`, test profile) | 85 s |
| Component contract, language registry, SoT edge/adequacy/registry | pass; CLOSED=67 BRIDGE=11 ACTIVE=2 |
| Gate reachability | 926 scripts, 0 undeclared, 0 stale |
| Gate scripts run directly | 65 of 65 pass |
| Make targets | 30 of 31 pass; `self-host-collection-inout-effect-test-smoke` failed (below) |
| Zone sync / preparation contract | pass, 151 s / 310 s |
| `self-host-driver-bootstrap-full-test-smoke` | gen2 == gen3, 232,258 lines, 1,821 s |
| Native oracle emit | 821,357 lines, 790 s |
| Driver rung 2, C / LLVM | pass, 20 body and 285 MIR fixtures each, 714 s / 2,690 s |

The 2,746-program sweep against the round 6 sweep on `72e59b7a1`:

| Route | Equal | Refused | Other output | Admitted where native refuses |
|---|---|---|---|---|
| Default C | 1,531 (+30) | 494 | 3 | 74 (+1) |
| Default LLVM | 1,087 (+16) | 941 | 0 | 42 |

No program changed from equal to refused or to other output. Among the
programs native refuses, default C now also refuses
`loan_kept_outside_its_loop_invalid.pgy` and admits two more (see Known
gaps).

## int25 inout effect: five more fixtures and four rows

The inout effect gate stops at its first mismatch, so int24 showed only
the first of six fixtures `dedf195f7` changed. A copy of the gate that
records every failed check instead of stopping found the rest on the
probe built at `dc32f795d`, on C and LLVM:

- Five more `_negative` fixtures are admitted:
  `exclusive_stale_failure_value`, `exclusive_stale_failure_consumed`,
  `exclusive_destination_field_stale`, `exclusive_nested_path_reads_grown`
  and `exclusive_copy_landing_propagated`. Each grows a local defined from a
  member path while an older value names the same buffer, and the copy
  owners now land a Clone at that local (`types`, `left`, `kinds`,
  `grown`). Native C and LLVM admit all five. Native C/LLVM and default
  C/LLVM print the same output and exit with the same code (1, 1, 5, 5, 0);
  default C has the one Clone and runs clean under ASan and UBSan.
  `ab8afff8c` renames them `_landed_positive` and removes their four
  refusal rows.
- Four `borrow_formal` refusal rows change their first refusal. The three
  whose copy is a `var` definition now refuse first at
  `let first = values` (`new_binding`), the refusal native C and LLVM give
  (4:9). `borrow_formal_assign_shared_read` copies by assignment
  (`dst = values`), which the copy owners do not prove, and refuses at
  `Opaque(dst)` with `unproved_inout_copy_entry`. All four stay refused.
  `3cd3cb141` updates the rows.

The gate then passed on the same probe in 72 s.

## int24 and the inout effect fixture

int24 ran on the head before the round 6 rebase, without `dc32f795d`. The
codegen bootstrap reached gen2 == gen3 (129,862 lines, 1,199 s), the
driver built in 93 s, and the component contract, the SoT gates, 65 gate
scripts and 30 of 31 make targets passed. `self-host-collection-inout-effect-test-smoke`
failed: the self-host semantic owner now admits
`field_ctor_old_alias_mutation_negative.pgy`.

    var values: Array<String> = ["original"];
    let record: Carrier = Carrier(values);
    var old: Array<String> = values;
    values = ["fresh"];
    ArrayPush(old, "next");
    Log(ArrayLength(record.values));

`old` and `record.values` share the storage `values` had, and the record is
read after the push. Since `dedf195f7` the copy family reaches `old`, so the
owner selects a Clone at its definition (decision 2026-10-21, rule 3)
instead of refusing the push (`unproved_exclusive_member_mutation`). Native
C admits the program and prints 1; on default C the head driver lands the
Clone, prints 1 and runs clean under ASan. The probe built at `a72f31853`,
the commit before `dedf195f7`, still refuses it; int23 stopped before this
target, so it was not seen there. `dc32f795d` renames the fixture `_positive`
and removes its refusal row. int24 was stopped when round 6 landed; int25
ran the whole list on the combined tree.

## Copy chain miscompile

Before `dedf195f7`, default C and LLVM changed a local through an alias of a
record field that shared it:

    let held: Holder = Wrap(rows);
    var inner: Array<String> = held.rows;
    ArraySet(inner, 0, "x");
    Log(rows[0]);   // native: a; default C and LLVM: x

The Clone selection followed one copy edge (`held.rows` to `inner`) and saw
no later read of `held`. `ast_collection_exclusive_copy_family_owner.pgy`
follows the family along earlier copy sites by field.
`copy_family_write_owner.sh` runs five such writes and two controls on four
legs and under ASan; it fails on the driver before the change.

## String sort

The self-host C codegen emitted every `ArraySort` as the `Array<Int>` sort,
and the C compiler refused an `Array<String>` record member sort.
`99313bced` picks the C function from the argument's collection kind.
`string_array_sort_c_owner.sh` fails on the driver before the change
(`member_names_sorted`: `pgy_as` passed to a `pgy_ai` parameter).

## Known gaps

Probe programs on the head driver:

| Shape | Native | Default C | Default LLVM |
|---|---|---|---|
| Local handed to a keeping callee, then written or passed (`ArraySet`, `Count(rows)`, `ArrayLength(rows)`) | admits | refused (`descriptor_retention_reuse`) | refused |
| Alias of a record field sorted, then the source read | admits | refused | refused |
| Clone, hand to a keeping callee, write the record member | admits | refused | refused |
| Write, push or grow through a nested record member | admits | equal | CODEGEN ERROR (direct MIR scalar CFG plan identity) |
| `ArraySort` of an `Array<String>` | admits | equal | no direct MIR row |
| Record field of type `Array<Array<Int>>` | admits | CODEGEN ERROR (nominal record array usage facts are incomplete) | not run |
| Callee returns its formal, caller writes the result and reads the source | refuses | `x a` | `x a` |

Since `e8d6c5c7a`, default C admits two programs native refuses:
`default_aggregate_move_array_element_alias_store_invalid.pgy` and
`default_aggregate_move_nested_field_store_invalid.pgy` in
`tests/cases/function_param_flow_summary/`. The callee writes
`var first: Block = blocks[0]` and pushes onto `first.ids`; the caller reads
`blocks` afterwards. Native refuses the caller's read (`'blocks' was moved
into 'Grow'`). Default C lands a Clone of the whole Block at `first`, prints
3 and runs clean under ASan. That is the copy the 2026-11-12 decision asks
for, so native over-refuses here. Default LLVM refuses at codegen
(`record-clone-source`). `function_param_flow_summary_smoke.sh` checks these
two on native only.

The hand-off rule gives `CLONE_ARGUMENT` for a local used again; the
self-host does not read the later use (divergence `SELF_LATER_USE_NOT_READ`).
No corpus program reaches the first row.

`initializer_projection_probe` (a manual tool) still expects mode `local`
for `let seed`; the owner reports `immutable_local`. Native refuses the
probe's own source.
