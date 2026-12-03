# Fixed DRV-2 returned clone replay

Source revision `1497dbefc6dd064e50aa87795da854ee8ddbab86`.
The installed release driver SHA-256 was
`c6f5e624d61c594bf8f246df4995be8a1688d1f3054e4ec9f55d91c1728da6c3`.
It used the C source recorded in the
[returned clone gate receipt](2026-12-03_returned_clone_ownership_gates.md).
The installed-driver CLI gate also passed.

Both backends checked the 363,248,436-byte fixed input, SHA-256
`ab7d3d61e1493616590a98420a181e35cd20f61bf50d04ef9d7a3ce677c4d991`.
Each ran with the existing 14 GiB address-space limit and 1,800-second cap.

| Target | Wall seconds | Peak RSS (KiB) | First refusal |
| --- | ---: | ---: | --- |
| C | 926.62 | 7,977,204 | 4439, collection ownership transition |
| LLVM | 912.88 | 7,977,044 | 4439, collection ownership transition |

Both passed `CodegenTypeEnvStateOwned` at 3817. They returned status 1
before artifact publication. The concurrent wall times record this run.

The first refusal is in `MirMachineContactCoverageError`. A reduced loop
also refuses an owned set when the CFG reaches it with an empty receiver.
Both backend implementations already guard the index before the store.
A diagnostic build retaining the empty state admitted the reduced routine,
and the observer counted 14 allocations, 10 frees and four live allocations
on both backends. The caller freed the `inout` array descriptor and left
String elements appended by the callee live.
