# Fixed DRV-2 owned `inout` pop boundary

Local source revision `8e08e8c2f97dae54c9d3f93a8be7c557933138da`.
The installed release driver SHA-256 was
`b23a30ca9bdd3a1a94cea8f783652089f81a4a4a0e24bf97f0200c541dd34c65`.
Both targets processed the 363,248,436-byte fixed input, SHA-256
`ab7d3d61e1493616590a98420a181e35cd20f61bf50d04ef9d7a3ce677c4d991`,
under the existing 14 GiB address-space and 1,800-second limits.

| Target | Wall seconds | Peak RSS (KiB) | First refusal |
| --- | ---: | ---: | --- |
| C | 331.57 | 3,081,428 | 664, collection ownership transition |
| LLVM | 335.73 | 3,080,564 | 664, collection ownership transition |

Both passed 653 and refused before publishing an artifact. At 664,
`ParseProgramBuildContentWithImportPolicyObserved` passes its import stack
through `ParseDecls` and `ParseDeclsInto`. The latter carries both owned-push
and owned-pop receipts for the same `inout` formal. The recursive append
proof did not classify the pop.

A read-only walk of the fixed MIR reached 91 value-result Array String
formals through owned append receipts or exact formal forwarding. Three
also carried an owned set or pop. The two import-stack formals carry pop,
and `SemanticAstAnalysisResolveExpressionIdentities`' `leaf_type_names`
formal carries set. This was an inventory of explicit receipts and edges.
