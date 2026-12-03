# Fixed DRV-2 replay after owned record Array append

Observed 2026-12-04 KST with the installed driver from
`72d311869bfa75db28470972c0b8434001d005c7`.

| Artifact | SHA-256 |
|---|---|
| Driver source graph | `75ebb20ca644e552e3e2dd6b18b21a953aaa3c760971277eedc7b3015e57a2b2` |
| Driver executable | `f6846454b11cad508a5e70a1069ca6b764c501f994af269fa1f65c5b138440c4` |
| Fixed MIR, 363,248,436 bytes | `ab7d3d61e1493616590a98420a181e35cd20f61bf50d04ef9d7a3ce677c4d991` |

Each projection retained its 14 GiB address-space and 1,800 s limits.

| Projection | Wall seconds | Peak RSS (KiB) | Outcome |
|---|---:|---:|---|
| C | 1383.43 | 9,108,964 | Exit 1 at 6150, collection ownership transition |
| LLVM | 1320.93 | 9,109,484 | Exit 1 at 6150, collection ownership transition |

Both traversed the previously refused statement at 6014. The focused
record-field Array gate compiled and ran repeated appends through an
`inout` forwarding call on C and LLVM. It exercised growth and a read of
an earlier record with both `Array<Int>` and `Array<Bool>` children under
address and leak checking. Borrowed inputs and uses after transfer were
refused before either backend wrote an artifact.

A diagnostic-only C replay reported the fourth ownership row of
`MirExpressionGraphSequenceAppendParserBridge`. It names
`call_return_type_names`, binding 179526, with unknown element ownership.
The existing [transition check](../../../src/self_hosted/compiler/direct_mir/scalar_program/direct_mir_scalar_program_owned_collection_block_owner.pgy#L291)
refuses its owned append. The [graph append](../../../src/self_hosted/mir_lower/expression_graph_sequence_owner.pgy#L277)
inserts borrowed empty strings and the [parser bridge](../../../src/self_hosted/mir_lower/expression_graph_parser_bridge_owner.pgy#L54)
inserts owned copies into the same carried column. Admission needs evidence
for the carried elements and their final release, across both append paths.

The corresponding [CI run](https://github.com/srtdog64/PergyraLang/actions/runs/47168455567)
passed the Linux push shard. The self-host contract shard reached the
ArrayDrop owner audit, which rejected the aggregate argument owner at
131 lines against its 130-line limit, with comments excluded.
