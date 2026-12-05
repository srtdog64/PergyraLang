# V1 distance census on the default routes

Measured 2026-12-05 KST on `6d64455d56a83e0a278e784a0961d5d347a988bc`
(local main: `a4aa10215` plus the native diagnostic identity change). The
rows are equal to the `a4aa10215` rows on C and LLVM, except one LLVM row
whose output is unstable on both drivers (see "Other output").

## Inputs

- Driver: test-profile installed driver built from that revision in WSL
  `/root/ts4`, SHA-256 `d7b8c4ef236742e2bfeab49868ba873e9b8b051c779fe87e5ed2899bb9a44e1d`.
- Corpus: 2,746 programs (`examples/` 267, `tests/cases/` 2,328,
  `src/self_hosted/` fixtures 151), list SHA-256 `77bbb42f...`. The list and
  the native rows were made on 2026-11-24. Fixtures added after that date
  are not in the list, so the list and the native rows need a re-baseline on
  head before a final V1 measurement.
- Native oracle rows: 2,028 programs admitted, 718 refused.
- Each program is compiled by `bin/pgy PROGRAM --backend=c|llvm` (the
  default route) and run. A row is equal when the exit status and the
  SHA-1 of stdout match the native row.

## Result

| Target | Equal | Refused by self-host | Other output | Admitted though native refuses |
|---|---:|---:|---:|---:|
| Default C | 1,468 | 552 | 8 | 72 |
| Default LLVM | 1,065 | 962 | 1 | 43 |

The same 399 programs are refused by the self-host front end (parser or
semantic receipt) on both targets. The rest are back-end refusals: 153 on
default C and 563 on default LLVM.

## Front-end refusals (399 programs, both targets)

| Receipt code | Programs | Largest facts |
|---|---:|---|
| `borrow_boundary_escape` | 85 | `unproved_exclusive_member_mutation` 28, `unproved_formal_element_use_entry` 8, `owned_string_drop` 6, `aggregate_release_source_unproved` 6, `ArrayPush` 6, `unproved_exclusive_sink_entry` 5, `indexed_string_use_after_deep_drop` 4, 22 others in 14 boundaries |
| `statement_native_pipeline_only` | 75 | parallel block 33, pin block 19, channel send 18, match guard 5 |
| `ast_artifact_invalid` | 47 | `collection_value_type` 19, `SemanticAstInitializerTypeFacts` 10, `expression_graph_type` 4, `nominal_constructor_argument_type` 4, `match_pattern` 4, 6 others |
| `builtin_native_pipeline_only` | 33 | |
| `initializer_type_unresolved` | 30 | |
| `undefined_function` | 27 | |
| `let_type_mismatch` | 22 | |
| parse receipts | 27 | zone maintain 7, repeated intent step `on` clause 4, tuple type name 4, async expression statement 3, intent rollback current 2, intent step clause 2, six single surfaces |
| `undefined_symbol` | 12 | |
| `call_arity_mismatch` | 8 | |
| `task_lifecycle_invalid` | 6 | loop backedge 3, scope exit before await 3 |
| `function_signature_invalid` | 6 | |
| `call_arg_type_mismatch` | 6 | |
| `immutable_field_write` | 4 | |
| `destructure_initializer_not_array` | 4 | |
| seven other codes | 7 | |

## Back-end refusals on default C (153 programs, 53 classes)

| Class | Programs |
|---|---:|
| spawn needs a direct one- or two-argument call fact | 15 |
| `defer` statement in the scalar CFG routine admission | 11 |
| host C compile errors from the MIR to AST round trip (redefinition 8, undeclared function 7, link 3, not assignable 1) | 19 |
| nominal record array usage facts incomplete | 8 |
| `Array<String>` cleanup row missing 7, storage another holder has 3 | 10 |
| scalar CFG value type plan (`Result` 4, `DeviceSlot` 2, `List` 2, `Slot` 2, `Queue` 1, `Future` 1, nested `Array` 1) | 13 |
| `ArrayDrop` provenance, exclusivity or alias refusals | 10 |
| callable route envelope (parameter type or carriage 6, return type 2), generic routine instance 4 | 12 |
| `inout` argument must be a variable (member of a zone) | 6 |
| `ref` argument must be addressable | 6 |
| intent projection (DIR step target, transfer endpoint, participants) | 9 |
| collection ownership transition 4, verified plan identity 3, local inventory 2, ownership rows missing 2 | 11 |
| for-range over a collection 3, builtin call 2, statement result type 2 | 7 |
| 16 single-program classes | 16 |

## Back-end refusals on default LLVM (563 programs, 89 classes)

| Group | Classes | Programs |
|---|---|---:|
| Routine envelope | parameter type or carriage 85, return type 31, generic routine instance 14, role receiver or declaration 7 | 137 |
| Ownership plan | verified plan identity (`program_readiness`) 43, owned array result owner 13, `Array<String>` cleanup row 13, current storage formal 11, ownership transition 10, lent release 9, local inventory 8, cleanup holder 5, hand-off 4, parameter replacement 2 | 118 |
| Value type plan | `Future` 29, `List` 15, `Queue` 7, `Set` 6, zone and party nominals 14, nested `Array` 5, `Result` 4, `Slot` 3, `Box` 2, `Option` 1 | 86 |
| Expression kinds | builtin call 25, leaf operand 21, float and cast expression kind 12, enum match 9, for-range 6, graph root mapping 3, direct call 3, record constructor 2, admitted type 2 | 83 |
| Statement kinds | `defer` 24, intent instruction 14, definition 5, identity cell store target 4, call statement 3 | 50 |
| Identity cells and intents | declaration inventory 12, legacy or composite intent envelope 7, DIR intent 5 | 24 |
| Terminal return of `Option` or `Result`, branch topology | | 14 |
| Machine-layer projection | | 9 |
| `ArrayDrop` refusals | | 10 |
| Other | | 32 |

## Other output

Default C (8): `projection_chain_abi`, `branch_defer_skipped`,
`float_arith_chain`, `float_to_string_precision`, `float_unary_minus`,
`long_unary_minus`, `mixed_param_types`, `party_role_bind`.

Default LLVM (1):
`tests/cases/function_param_flow_summary/array_push_loan_past_owner_landed_valid.pgy`.
It reads released storage, so its output differs between runs.

## Admitted though native refuses

Default C 72 (67 under `tests/cases/function_param_flow_summary`), default
LLVM 43 (42 under the same directory). These are refusal rules the native
front end has and the self-host front end lacks.

## Structure

`git ls-files 'src/self_hosted/**/direct_mir_*.pgy'` lists 729 files and
67,043 lines (`scalar_program` 511 files, `scalar_cfg` 133). All self-host
Pergyra sources are 2,484 files and 296,921 lines.

The SoT registry census at this revision is `CLOSED=67 BRIDGE=11 ACTIVE=2`.

## Reproduce

Per-program logs are under WSL `/root/sweep/int10_c` and `/root/sweep/int10_l`
(key: first 16 hex of the SHA-1 of the program path). The clusters come from
the first front-end receipt (`Code:` and `Facts:`) or the first
`CODEGEN ERROR` line of each log.
