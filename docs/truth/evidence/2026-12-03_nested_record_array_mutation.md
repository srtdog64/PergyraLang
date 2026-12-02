# Nested record Array mutation and DRV-2 admission

Observed 2026-12-03 KST in Ubuntu-C-WSL from
`585213e7a3014b3424b5efba2228a9df2f326a19` with the uncommitted
record Array mutation and C evaluation-order changes.

- Installed driver SHA-256
  `69d0a236bcd0aa1672e67c24d0981b01366ad3e60c625ee67125f7550e3f8564`.
- Installed source-graph build-key input SHA-256
  `cc1570d1502167f72a40261ba7bdf7495084440efa6152af74e65b402c09817e`.
- Pergyra-built codegen seed SHA-256
  `4e5629ca975f3808cab32798669966bedadc766e9e69683a517e3d9466faecf3`.

## Executed boundaries

The record-field Array ABI gate ran six programs on C and LLVM against native
execution. The new control covers growth, set and discarded pop, including
pop on empty, with distinct local and value-result roots. A receiver root
from a different formal with the same type refused on both backends without
an artifact. The existing malformed ABI cases also refused.

The set control observes index evaluation before value evaluation. Before
the change, GCC evaluated the value first. The new program printed
`index, value, 5, 99, 3, 2, 33, 0`, one entry per line, on native C,
native LLVM and both installed-driver targets. The installed targets also
passed ASan and LSan for this control.

The exact pair passed exit retirement, member restoration, installed CLI
and binary-output refusal. Component caps and the SoT registry passed.
The native oracle step emitted 793,402 lines of C and compiled an executable
with SHA-256
`a7497bd0bf769cbbef1a0f75a9d1f17f1b4ff425ae4c79133688835c9c9c01ad`.

Two adjacent release scripts stop at generated C spelling assertions that
also fail against baseline artifacts. The executable comparison of the two
original positive programs matched on both backends. All 100 negative
comparisons matched the baseline disposition. The graph-row by-value
variant was already accepted on both targets, and that existing gap remains.

## Fixed DRV-2 replay

The 363,248,436-byte input has SHA-256
`ab7d3d61e1493616590a98420a181e35cd20f61bf50d04ef9d7a3ce677c4d991`.
The process owner kept the 14 GiB address-space cap and 1,800 s deadline.

| Target | Wall seconds | Peak RSS (KiB) | Exit |
|---|---:|---:|---:|
| C | 757.23 | 4,488,948 | 1 |
| LLVM | 764.85 | 4,488,116 | 1 |

Both process groups drained without emitting an artifact. Both advanced
beyond ordinal 1697 and reached `graph-use-completeness` at instruction
row 32439, routine ordinal 1805. The statement is `blocked[row] = true`
in `SemanticAstCollectionFormalEffectFacetsResolve`. The indexed-assignment
owner lacks a formal Array<Bool> row. The fixed input contains eight
assignments of this form. A focused loop control emitted verified MIR and
reached the same refusal on both targets. Its native output was
`false, true, true`, one value per line.

## Field ownership

The two-path control forwards an inout field through an intermediate
routine. Native execution preserves the previous value in one run and
publishes the new one in the other, while both calls return `false`.
The observed output is `false, kept, false, new`. The installed driver
emits no artifact on either target and refuses retirement while another
holder still has the storage. It needs a publication receipt joining the
exact destination and source with the owning caller's displaced-value recipe.

Ordinal 6014 pushes a record containing an Array<Int> member. It needs
proof of that element's transfer and retirement.

Scratch receipts and logs are under
`.tmp/self_hosted/driver-place-mutation-v6-20261203/` in the WSL
`record-field-validation-20261203` validation directory.
