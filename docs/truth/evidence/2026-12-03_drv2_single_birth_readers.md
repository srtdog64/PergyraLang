# Fixed DRV-2 single-birth reader boundary

Local source revision `390a0ff3a0f342dc71db61d12b6d40f246f0b9c1`.
The installed release driver SHA-256 was
`d67610642646295874973d8d424afe62a0983f98ce1bf0be4733b962ba03ed90`.
Both targets processed the 363,248,436-byte fixed input, SHA-256
`ab7d3d61e1493616590a98420a181e35cd20f61bf50d04ef9d7a3ce677c4d991`,
under the existing 14 GiB address-space and 1,800-second limits.

| Target | Wall seconds | Peak RSS (KiB) | First refusal |
| --- | ---: | ---: | --- |
| C | 634.32 | 6,032,388 | 2817, collection ownership transition |
| LLVM | 649.63 | 6,030,792 | 2817, collection ownership transition |

Both passed 664 and refused before publishing an artifact. At 2817,
`SemanticAstBodyTypeBundleFromAdmittedAnalysisObservedWithIdentityPolicy`
defines `resolved_leaf_types` once, populates it through `inout`, and
passes it to the body-verdict stages by `ref`.

A read-only walk found character observations and local String bindings in
three reached readers. The fixed MIR has no parameter-flow summary rows for
the reached writer and readers. The first writeback implementation made
those reads part of its proposed deep retirement proof even for a single
birth. This evidence leaves retirement for that stable binding open.
