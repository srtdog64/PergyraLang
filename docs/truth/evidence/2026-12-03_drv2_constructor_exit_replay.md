# Fixed DRV-2 constructor exit replay

Source revision `2137e549a343a2a5a772de8355c41d0ee6a35dd6`.
The installed release driver had SHA-256
`fa888e8d935150f11f7fbbf24b3cca2a897fa7ca822948e8aa9864166073384a`.
Its emitted C and the focused tests are recorded in the
[constructor handoff exit verification](2026-12-03_constructor_handoff_exit_gates.md).

Both backends checked the same 363,248,436-byte input, SHA-256
`ab7d3d61e1493616590a98420a181e35cd20f61bf50d04ef9d7a3ce677c4d991`.
Each used the existing 14 GiB address-space cap and 1,800-second limit.

| Target | Wall seconds | Peak RSS (KiB) | First refusal |
| --- | ---: | ---: | --- |
| C | 941.37 | 6,804,388 | 3816, collection ownership transition |
| LLVM | 947.46 | 6,803,948 | 3816, collection ownership transition |

Both runs passed the constructor handoff routines at 2694 and 2723.
Both returned status 1 before artifact publication. They ran concurrently,
so wall time is not a comparative benchmark.
