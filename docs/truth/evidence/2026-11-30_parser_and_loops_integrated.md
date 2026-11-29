# Parser coverage and never-fall-through loops integrated

Observed 2026-11-30 KST in WSL `Ubuntu-C-WSL` tree `/root/ts4`, detached at
local main `53864a10a`. It carries two commits on top of `77c84e91d` (CI
green, run 46299884253):

- `1038e5855`: the self-host parser reads native's parser surface
  ([evidence](2026-11-29_parser_surface_coverage.md));
- `53864a10a`: loops that never fall through run on the general MIR route
  ([evidence](2026-11-29_never_fallthrough_loops.md)).

Both lanes added AST kinds. The compensation lane had taken 106, so
`TypedAstKindPinBlockTag`, `TypedAstKindSelectStmtTag` and
`TypedAstKindChannelRecvStmtTag` are 107, 108 and 109 on main. The parser
lane's evidence names them 106 to 108.

Test-profile driver `/root/ts4-drv-int7`. Baseline rows `int6_*`.

## Integration fix

`public_semantic_json_receipt_registry_owner.sh` checked the receipt of a
lambda body that does not parse with
`slot_wrapper_capture_slot_map_invalid.pgy`, whose lambda body was a map
literal. The parser now reads map literals, so that program stops in
semantics (`PGY_SEM_INFER_REQUIRED`) and no longer reaches the path. The
row now uses `tests/self_hosted/fixtures/json_receipt_lambda_body_parse_invalid.pgy`,
whose lambda body is `(x + )`. It gives `PGY_PARSE_SYNTAX parse:unexpected_token`
with the body's position on both default routes, as native's first code
does. The gate passes on the new driver and fails on `/root/ts4-drv-int3`.

## Language-word inventory

The parser lane's scanner change counts `MatchLanguageWordWithin` selectors
as parser uses. Before, the inventory listed words the self-host parser
matches through that call as `native-only`, `return`, `while`, `inout`,
`own` and `ref` among them. Their rows now read `native+selfhost-typed`: 146
words, `native-only` 0. This corrects the count; no parser site was added
for it.

## Results

- Native build; codegen bootstrap gen2 == gen3 (127,907 lines); driver build;
  native oracle C emission of the driver source rc 0.
- Static gates PASS: component contract and caps, language registry, SoT
  edge (`CLOSED=65 BRIDGE=12 ACTIVE=2`) and adequacy, gate reachability (903
  scripts, undeclared 0).
- PASS: `parser_surface_coverage_owner.sh` (17 constructs),
  `mir_never_fallthrough_loop_owner.sh`, the receipt gate with the new row,
  and every gate of the [previous integration](2026-11-30_compensation_slot_loan_integrated.md).
- The installed driver compiling the compiler, in parallel: zone sync PASS
  (1,567 s), preparation contract PASS (949 s), full driver fixpoint PASS
  (2,834 s, gen2 == gen3, 224,241 lines). The whole run took 5,643 s.
- Sweep of 2,746 programs against `int6`:
  - default C: equal 1,428 to 1,443, refused 592 to 577, other output 8;
    15 rows refused to equal and 6 refused with another first refusal;
  - default LLVM: equal 1,025 to 1,033, refused 1,003 to 995; 8 rows refused
    to equal and 13 refused with another first refusal;
  - no equal or admitted row was lost, and no output changed.
