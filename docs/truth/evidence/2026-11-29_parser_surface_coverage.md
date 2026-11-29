# Self-host parser coverage of native-admitted programs

Observed 2026-11-29 KST, on branch `worktree-agent-ababa9c498956c4ae` over
`c0b91e0c1`, in WSL `/root/pcov`, driver built with the test C profile
(`/root/pcov-results/drv-final`).

## The rows

In the baseline sweep (`/root/sweep/int3_{c,l}.tsv`), 139 native-admitted
corpus programs stopped in the self-host parser or at its AST artifact
contract, the same programs on C and LLVM.

The parser tool (`src/self_hosted/parser/main.pgy`) already printed native's
`--native-pipeline --ast` tree for 38 of the 46 `ast_artifact_invalid`
programs. Those stop in semantic type-fact owners (`collection_value_type`
18, `SemanticAstInitializerTypeFacts` 9, `expression_graph_type` 4,
`nominal_constructor_argument_type` 4, `match_pattern` 4, ...), not at a
parser defect, and are unchanged. The other 8 printed another tree: 6 left
`[export]` off declarations, 2 printed a tuple literal as `<node:26>` where
native prints `<node:27>`.

## Four codes among native-admitted programs (2,746-program sweep)

| code | C before | C after | LLVM before | LLVM after |
|---|---:|---:|---:|---:|
| `surface_not_covered` | 64 | 17 | 64 | 17 |
| `ast_artifact_invalid` | 46 | 47 | 46 | 47 |
| `expected_token` | 16 | 2 | 16 | 2 |
| `statement_head_unexpected_token` | 13 | 0 | 13 | 0 |
| total | 139 | 66 | 139 | 66 |

The `ast_artifact_invalid` row gains `examples/calendar_working`: `use
datetime;` now composes, and the program stops at `collection_value_type`
like the 18 List programs.

## What changed, by construct (programs; where they stop now on C / LLVM)

- Pin block (19): `Pin Block: S as V (ReadView)` with the desugared
  `Let: V : T = ViewRead(S)`; a new `PinBlock` HIR kind.
  `statement_native_pipeline_only` (pin block), both backends.
- Bare-block arm of a parallel body (12): `Block:` task.
  `statement_native_pipeline_only` (parallel block), both.
- Zone `bind ... by P` and projection maps (9): read by the
  refresh/publish rule; zone members print in native's category order.
  C: 2 equal, 4 `builtin_native_pipeline_only`, 2 route refusals
  (`inout argument must be a variable`), 1 next stops at a repeated intent
  `on:`. LLVM: 4 `builtin_native_pipeline_only`, 4 route refusals, 1 the
  same.
- `use NAME;` (5): `stdlib/NAME.pgy` resolved from the using file upward
  and composed like an import. C: 3 equal, `calendar_working`
  `ast_artifact_invalid` (collection_value_type), `shopping_mall` next
  stops at an intent clause (`expected_token`). LLVM: 1 equal, 2 route
  refusals, the same two.
- Select statement (5): `Select:` with `Block:` cases and a last
  `Default:`; new `Select` and `ChannelRecv` HIR kinds.
  `statement_native_pipeline_only` (select statement), both.
- Match guard (5): the guard on the case atom (`A if COND`).
  `statement_native_pipeline_only` (match guard), both.
- Slice range (6): `xs[a..b]` desugared to `xs.Slice(a, (b - a))`, open
  ends to `0` and `ArrayLength(xs)`. C: 3 equal, 3 route refusals after
  the parser (Array<String> cleanup, MIR expression coverage). LLVM: 1
  equal, 5 route refusals.
- Map literal (4) and `{:}`: `initializer_type_unresolved`, both.
- Named arguments (3): the record-literal graph `Type { NAME: value }`
  builds. 2 equal on both; `subject_param_constructor_store` a route
  refusal (`MIR call identity has no canonical target`).
- `expr is Type` (2) and a lambda result type (1):
  `initializer_type_unresolved`, both.
- Unsafe capability label (2): read and dropped as native does. Equal,
  both.
- UTF-8 byte order mark (1): skipped at the head of a file and of an
  import. Equal, both.
- Role `include` (1): `Include role R` before the impl blocks. C equal;
  LLVM route refusal (role receiver).
- Relation method (1) and effect field initializer (1): methods, `shared
  NAME: T = V` with an optional `;`, members in native's category order.
  The relation program stops at `builtin_native_pipeline_only`
  (`HasProjection`); `logistics_intent_probe` next stops at an intent
  clause (`expected_token`).
- `[export]` (6 of the artifact-contract rows): every named declaration of
  an imported file without `export`, and every exported root declaration,
  prints `[export]`; `public`/`private` before a function, enum, type or
  role is refused, as native refuses it. The tree is now native's; the
  programs still stop at their semantic owners.
- Tuple literal (2 of the artifact-contract rows): `<node:27>`. The tree
  is now native's; `ast_artifact_invalid`
  (SemanticAstInitializerTypeFacts) as before.

## Sweep rows that changed

Against `int3_{c,l}.tsv`, no equal or admitted row was lost on C.
C refused to equal (15): `compliance_obligation_probe`,
`finance_ledger_probe`, `iot_device_adapter_probe`, `zone_projection_abi`,
`probe_clone_zone`, `role_include_methods`, `slice_open`,
`slice_range_syntax`, `source_utf8_bom`, `unsafe_scoped`,
`named_string_field_lineage_named_mapping_landed_valid`,
`named_string_field_lineage_named_order_valid`, `branch_exit`,
`slice_element_field_then_set_copied_valid`,
`slice_element_named_retainer_then_set_copied_valid`.
LLVM refused to equal (8): `finance_ledger_probe`, `slice_open`,
`slice_range_syntax`, `source_utf8_bom`, `unsafe_scoped`, the two
`named_string_field_lineage` programs, `branch_exit`. LLVM equal to refused
(1): `formal_string_store_landing_map_array_set_valid`, which
`/root/ts4-drv-rv` also refuses; the baseline rows predate the revert.
No program runs with output other than native's.

## Gate

`tests/self_hosted/parity/frontend/parser_surface_coverage_owner.sh`, run
from `scripts/ci_push_linux_steps.sh`, over
`tests/self_hosted/fixtures/parser_surface/` (17 constructs, 18 malformed
variants): the installed driver's `pgy --ast` equals native's tree; on
default C and LLVM each program runs equal to native or stops after the
parser at the refusal its row names; each malformed variant is refused with
native's public code (`PGY_PARSE_SYNTAX`, or `PGY_LEX_INVALID_TOKEN` for a
stray byte order mark). PASS on `drv-final`; on `/root/ts4-drv-rv` it fails
at the first row (`surface_not_covered`, pin block).

## Not covered

- Zone `maintain STATE` (7): native's AST printer does not print
  `maintained_states`, so the compact tree cannot carry the state; a
  self-host tree without it would drop the maintenance. Needs a printer row
  and a downstream owner.
- Intent clauses (6, plus 2 that now stop there): `rollback: current`,
  `irreversible:`, a repeated `on:`, generic abilities in `requires:`. The
  default route has no owner for them; parsing them alone would erase their
  effect.
- `reflect X` (1): native prints `(?X)`, the compact spelling of postfix
  try. Zone `vessel` slot (1) and `apply STATE` (1): no HIR row.
