# Indexed Array assignment and RHS graph ownership

Observed 2026-12-03 KST in Ubuntu-C-WSL from
`585213e7a3014b3424b5efba2228a9df2f326a19` and the indexed-assignment changes.

## Installed driver

- Driver SHA-256
  `339497c13987bd7c37c40d9f295861db6980e219fda9db72941cb5807bd11576`.
- Source-graph build-key input SHA-256
  `7b004776d095af60ad62ff891fc7d097efe248c49f8f96e74da44ebe941c6785`.
- The C and LLVM Array ABI gate ran seven programs against native output.
  The Bool fixture wrote through a loop-carried inout Array and then
  a local Array. Its output was `false, true, true, false`.
  A stale predecessor reached `indexed_assignment_target`; a missing RHS
  graph reached `graph-sequence` at typed expression admission. Both targets
  refused both inputs and left no artifact. The prior driver's local-only
  precheck reported `indexed_assignment_value_use` for the missing graph.
- The Int and String indexed assignment gates compiled and ran the emitted C
  and LLVM. All 40 target-specific negative attempts refused. Both gates
  checked the producer artifact's digest before and after projection.

## Fixed DRV-2 replay

The first installed driver with the formal indexed-assignment fix had
SHA-256 `0ac2df75c2a09151a4d33ef29c9ec8f12a5cbd04b59c04961cf1aaf23239fdb6`.
The RHS precheck was still present in this executable.

| Target | Wall seconds | Peak RSS (KiB) | Exit |
|---|---:|---:|---:|
| C | 778.47 | 5,215,012 | 1 |
| LLVM | 779.88 | 5,215,804 | 1 |

Both used the unchanged 363,248,436-byte MIR input with SHA-256
`ab7d3d61e1493616590a98420a181e35cd20f61bf50d04ef9d7a3ce677c4d991`,
14 GiB address-space and 1,800 s time limits. Both groups drained without an
artifact. Both advanced from ordinal 1805 to `clone-site-type` at
instruction row 42671, routine ordinal 2303
(`SemanticAstCollectionExclusiveValueFactsFrom`). The `starts` and `ends`
fields take independent copies of `HashMap<String, Int>`. The fixed MIR
carries Clone sites 18 and 20 in the constructor expression.

The wire inventory has 141 Clone sites across leaf, index, and member
expressions. This is a census of carried sites. Typed admission and
retirement still decide each site's validity.

## Owned elements in record arrays

In the ordinal 6014 control, `InsertProof` puts a record containing a fresh
`Array<Int>` into its inout table. Native C and LLVM print `10, 20`. The
installed driver produces verified MIR and both direct projections refuse
at `statement` in the insertion routine. The fixed program's query state
is created by the phi-predecessor routine, passed to the query as inout,
and retires in the phi-predecessor frame. A push must transfer the fresh
field recipe into the exact element and the frame must retire each element.

Logs remain under `.tmp/self_hosted/formal-array-release/` and
`.tmp/self_hosted/indexed-use-release/` in their WSL validation directories.
