# Assignment-time retirement with mixed Array<String> recipes

Observed in Ubuntu-C-WSL on 2026-12-03 KST. The source baseline was
`26396797aba09b3f8335504b7ebf443e8cea5c61`. The installed driver came
from the modified Pergyra source using the published codegen seed.

- Driver SHA-256
  `572ab97dbf0781cf16b91cd396e5c8f2069139758b604e5c4e3cb15ce41efd74`.
- Source-graph build-key input SHA-256
  `88e3512667529646725f2ba422a5f6c529f10e3737b9c3ebb2a84491dcd8e95f`.
- The published seed reemitted the final compiler source byte-for-byte
  as the C used for that driver. Emitted C SHA-256
  `b4f07e6722d1307d3659a35dd3242bef2b42ba467c7cb7d7e3cfd3a7b2813f6e`.

## Execution and ownership

The [private inout state](../decisions/2026-12-03_private_inout_field_retirement_state.md)
connects the exact owning local, forwarding formals, the typed field
store, and the caller's leaf release. The initial borrowed-element array
retires its backing only. A published owned-element array retires its
Strings and backing. Both use the existing runtime release operations.

The installed C and LLVM targets ran the same-`false` branches,
including a nested field through a forwarding call. An early exit kept
the old field. After publication, another early exit kept the new field.
Repeated publication worked. ASan and LSan were clean on both targets.
Removing the state update from the emitted C control left an eight-byte
leak over two allocations that LSan reported.

The branch-member rebind, exit-specific retirement receipts, compiler
Clone carriage, private scalar Array retirement, source-C action and
installed-driver CLI gates passed. The reachable owned-String proof
gate passed after its fixture adopted the current graph constructors.
The component and language-word inventory gates passed.

## Bootstrap regression repair

[Run 46967561108](https://github.com/srtdog64/PergyraLang/actions/runs/46967561108)
produced equal seed-side `gen2` and `gen3` at 224,831 lines. The
[legacy Intent step](https://github.com/srtdog64/PergyraLang/actions/runs/46967561108/job/143794591730)
failed after that point. The native compiler reproduced two calls to the
old `DirectMirRoutineSignatureFact` constructor in the binder probe.
Both calls now carry the private-retirement field. The corrected legacy
gate passed locally, including its 49 refusals. Composite and nested
Intent gates passed with the same installed driver.

## Fixed DRV-2

Both backends used the unchanged 363,248,436-byte input
`ab7d3d61e1493616590a98420a181e35cd20f61bf50d04ef9d7a3ce677c4d991`,
with a 14 GiB address-space limit and a 1,800 s deadline.

| Target | Wall seconds | Peak RSS (KiB) | Exit |
|---|---:|---:|---:|
| C | 846.76 | 5,701,520 | 1 |
| LLVM | 851.96 | 5,701,836 | 1 |

Both refused `statement` at ordinal 2573, block 13, row 49986.
That row is the `ArrayPop(prefixes)` call in
`SemanticAstCollectionOwnershipScanIntoVerdict`. Both process groups
drained and neither published an artifact. The focused programs exercised
assignment-time retirement. The fixed program stopped during admission
before reaching whole-program ownership emission at 1648.
