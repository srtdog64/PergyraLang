# String results through Option payload and record field paths · 2026-12-17 KST

Lane: Claude. Work list O4, the readiness-26 String pushes of the fixed
DRV-2 input. Commits on top of `8e23100d7`; the commit messages state the
rules, the [directive](../../agent_work_directives/drv2_string_result_ownership_2026-12-17_paths.md)
the plan.

| Commit | Change |
|---|---|
| `a68e7127f` | The verifier follows a String result into the String field of an `Option<record>` result, one provenance row per (routine, field) path. The producer plans the same paths and copies the literal leaves of the paths it proves owned |
| `d3442084f` | The sole argument of `Some` takes the Option's payload type on the general route, so `Some(Clone("x"))` passes builtin call admission |

## Focused gates

`direct_mir_string_result_field_path_owner.sh` (new, push CI after the
lending gate) runs seven programs on general C and LLVM under ASan:

| Program | Expected |
|---|---|
| `payload_chain`, `field_token` | Owned payload and field paths move into an owning Array with no leak |
| `lent_payload`, `lent_field`, `rebound_option`, `field_read_twice` | Stay unowned, run without a memory error, leak only |
| `field_of_local` | Refused at readiness 26 |

- The gate passed on the test drivers of both commits, and so did
  `direct_mir_string_result_lending_owner.sh`.
- The `a68e7127f` driver refuses to emit `payload_chain`, which since
  `d3442084f` returns a literal payload.
- With the single-read rule for path locals turned off, `field_read_twice`
  promoted its field and was a heap-use-after-free on both backends.

The first verifier draft lost the lending gate's `ref_formal_paths`: a
member of a `ref` record formal became unproved. A member is now a field
step only through `UnwrapOption`; any other member stays its own leaf.

## Native is no oracle here

Native frees the static `""` of the record field in `payload_chain` as
owned and crashes at exit (SEGV in `pgy_array_drop_owned_String`). It frees
the lent payload of `lent_payload` twice. The gate checks fixed expected
output instead. A separate task was offered for the native fix.

## Native compile of the compiler

The first integration run of this work, before `a68e7127f`, failed the
codegen bootstrap. Native MIR validation refused an owned push after a shallow push
into one local Array in `SemanticAstFreshStringPathCopiesSelect`
(`invalid-state-transition`, state 10, effect 2). The routine now builds
each path key in the loop without an Array. Native then compiled
`src/self_hosted/codegen/main.pgy` (180 s) and
`driver_bootstrap_main.pgy` (650 s).

## Fixed DRV-2, input `3233381a…`

Release drivers of `8e23100d7` (base) and `a68e7127f`, two alternating
rounds in one heavy slot, load about 3. Both targets exit 1 at readiness
26; the candidate refuses 1 String push, the base 14.

| Target | Candidate user / wall (mean) | Base user / wall (mean) | Candidate / base peak RSS (KiB, mean) |
|---|---:|---:|---:|
| C | 89.81 / 93.95 s | 92.66 / 95.54 s | 3,469,344 / 3,468,552 |
| LLVM | 87.35 / 92.01 s | 86.57 / 89.94 s | 3,469,624 / 3,468,506 |

## Regenerated input

The release driver of `a68e7127f` (SHA-256 `84c72ad9…`) published
377,264,796 bytes, SHA-256 `9d809a10…`, in 36.72 s wall, 30.90 s user,
3,692,072 KiB peak RSS. The driver of the `d3442084f` tree (`601bbf92…`) published
byte-identical MIR in 25.11 s. The [decision](../decisions/2026-12-17_fixed_drv2_input_owned_string_paths.md)
makes it the fixed input.

Against MIR the 12-17 `it7r` producer wrote from the same source:

- 31 more compiler `Clone`s, in 16 routines. They are the literal leaves of
  owned paths, among them `JsonReadStringBounded`, `JsonScalarToken`,
  `MirObjectStringFactAtBounds` and
  `CollectionRuntimeBuiltinKindFromTypeName` (`Some(Clone("ArrayInt"))`).
- `EmitCanonicalNominalDecl` lost its argument copy
  `Clone(nominal_kind)`. The local holds the now owned result of
  `MirObjectStringFactAtBounds`, and `EmitDeclFields` only reads that
  parameter.

The `a68e7127f` driver stops this MIR at expression admission
(`stage=builtin-call`, the `Some(Clone(..))` payloads). The `d3442084f`
driver reaches readiness 26 on C (66.28 s user, 68.89 s wall,
3,485,492 KiB) and LLVM (65.04 s, 67.11 s, 3,484,984 KiB).

## What remains

- One push on both inputs:
  - `SemanticExpressionGraphScalarTypeName` pushes its own recursive result
    into the local `builtin_argument_types`.
  - That result mixes owned leaves (`Concat`, `EnvValueLookup`), 28
    literals, an element of its `ref graph` formal and the payloads of ten
    `Option<String>` callees, which are unproved.
  - The callees lead to mixed routines such as `SemanticCanonicalTypeName`,
    which returns its trimmed input or a new `Concat`. Closing this needs the
    producer to normalize mixed results at their return boundary.
- In a scratch driver that logs this push instead of refusing it, both
  inputs pass readiness 23, 24, 22 and 25 and stop at 28 (Array storage
  release lifetime).
- A second scratch driver logs every readiness-28 failure site and goes on.
  On the regenerated input it logs 72:

| Site | Count | Where |
|---|---:|---|
| Call argument not exclusive | 36 | Seven arguments of `SemanticAstCollectionMemberMoveUsePublish` at four calls, and eight in the driver's entry chain (`CompileArtifactToMirJsonVerified` and its callees) |
| Aggregate argument handoff | 21 | Calls of the `SelfMir…StorageRetire…` routines and the projection chain above them |
| Released binding of an `ArrayDropStorage` | 7 | `AstSourceLocationFactsFromParserRows`, `AstSourceModuleFactsFromTopLevelPaths` |
| Released binding passed to a call | 8 | `SemanticAstSignatureParameterTypesBind`, `SemanticAstIndexedStringBorrow…StorageRetire` |
