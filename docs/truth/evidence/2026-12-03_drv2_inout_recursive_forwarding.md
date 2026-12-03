# Fixed DRV-2 recursive `inout` forwarding boundary

Local source revision `29f16efaddba8855ff80bec5775809522378a4fb`.
The installed release driver SHA-256 was
`d158ebf0b49f53f0f9e67c95ce546b0460f01484342c997fe80ad5e5384bd91b`.
Both targets processed the 363,248,436-byte fixed input, SHA-256
`ab7d3d61e1493616590a98420a181e35cd20f61bf50d04ef9d7a3ce677c4d991`,
with the existing 14 GiB address-space and 1,800-second limits.

| Target | Wall seconds | Peak RSS (KiB) | First refusal |
| --- | ---: | ---: | --- |
| C | 323.13 | 3,063,924 | 653, collection ownership transition |
| LLVM | 323.27 | 3,063,956 | 653, collection ownership transition |

Both passed 620, exited with status 1 and emitted no artifact. At 653,
`ParseDecls` passes its loop output arrays to recursive `ParseDeclsInto`.
The recursive calls pass the same formals through copy-out. The caller reads
those elements through `TextBuilderAppend`, whose runtime copies the bytes.
The earlier proof rejected unclassified writeback edges and did not recognize
that copying read. The focused fixture with both operations refuses on
this release driver before either backend publishes an artifact.
