# Fixed DRV-2 replay with loop re-entry writeback

Observed on 2026-12-03 KST in Ubuntu-C-WSL on compiler revision
`cd817b303bec71a1f7c6475a3a22539387fe1cc6`.
The Pergyra-built release driver SHA-256 was
`aa05f5c58761f7a054f660ca681eaed48de5fffee8aef19daf1549b679c24253`.
The receipt bound it to source graph
`082430379cc646adae8341563a2354b651aa7d2e5ec4d9860036306bd06b3944`
and generated C SHA-256
`538a21ddd66441b6e1f4e3c2432885b5271efc230ca5894da84b684dacc751d1`.

Both sequential targets used the unchanged 363,248,436-byte MIR with SHA-256
`ab7d3d61e1493616590a98420a181e35cd20f61bf50d04ef9d7a3ce677c4d991`,
the existing 14 GiB address-space limit and 1,800 s time limit.

| Target | Wall seconds | Peak RSS (KiB) | Exit |
|---|---:|---:|---:|
| C | 893.86 | 8,531,248 | 1 |
| LLVM | 908.75 | 8,530,932 | 1 |

The installed driver advanced beyond the single-birth reader control at 2817
and the [previous published stop at 4439](2026-12-03_drv2_returned_clone_replay.md).
Both targets refused at `builtin-call`, node 3, instruction row 86461.
The fixed instruction is `CompilerRetireArrayStorage(block_ids)` in ordinal
4954, `SelfMirRoutineBuildStorageRetireAfterLastConsumer`. The receiver comes
from `build.cfg.blocks.ids`. Neither target emitted a compiler artifact.

The existing registry identifies this private routine. The direct-MIR
admission currently carries that authority only for a scalar Array formal.
The fixed input has 218 retirement calls across the four registered aggregate
routines. Each is a named extraction of a distinct path from its owned
formal. A read-only inventory found 136 Int, 79 String and 3 Bool arrays.
The non-traversal AST retirement returns 11 sibling paths. Disjoint paths in
that callee leave the caller's storage alias and payload lifetime obligations
open. The fixed input lacks a caller-side aggregate handoff for this chain.

The [focused writeback gates](2026-12-03_inout_loop_reentry_gates.md) and the
installed-driver CLI smoke passed separately. The CLI exercised its public
MIR diagnostics, source-to-C, source-to-MIR, MIR-to-C and formatting routes.
These results cover writeback and the reached fixed-input boundary.

The separate native routine-build copy/retire probe stopped at its generated
C clone count before runtime. It reported 1,616 clone calls in
`SelfMirLowerForFromArtifact`. The same probe reported 1,616 after restoring
the published version of the one changed Pergyra source in its import
closure. The native compiler was the same in both runs. This probe belongs
to the manual self-host parity workflow.
