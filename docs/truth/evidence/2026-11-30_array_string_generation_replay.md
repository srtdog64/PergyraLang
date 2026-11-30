# Array<String> generation replay

Observed 2026-11-30 KST on `02398ca707781cdfceb827561d235eebd96873d7`
and the generation replay changes. The Pergyra seed built and installed
driver `02f5cba05ed9d988cb41c8f6d23bd7f733983762d99405d4da6ed2784616c41e`
in 323.0 s. The installed CLI and source artifact smoke passed.

The collection CFG replays the typed empty definition of its exact local.
A branch can carry an uncreated alternative until the next definition or
use. Missing birth on a path to a use causes refusal. At a routine exit,
the transition owner compares the dispositions of the generations that
were actually created. On a loop backedge, the same replay carries the
incoming generation to the existing replacement-mode owner. The mode
must cover that generation before either backend can consume the plan.

The pre-birth, branch-only shadow, and repeated-definition controls all
run on C and LLVM. The loop case prints `0` and `5` under ASan and LSan
with borrowed and with owned elements. The live-exit control is refused
on both targets. Array cleanup and hand-off, member restoration, record
array replacement, default-route diagnostics and the component gates pass.

## Fixed complete DRV-2

Both direct backends consumed the same 363,248,436-byte MIR as the
[previous run](2026-11-30_general_mir_record_array_phi.md), SHA-256
`ab7d3d61e1493616590a98420a181e35cd20f61bf50d04ef9d7a3ce677c4d991`.
Both used the existing 14 GiB and 1,800 s per-process bounds.

| Target | First refusal | Wall time | Peak RSS |
| --- | --- | ---: | ---: |
| C | Routine 1648, collection ownership transition | 9:38.36 | 4,278,084 KiB |
| LLVM | Routine 1648, collection ownership transition | 9:48.51 | 4,278,900 KiB |

The prior refusal at `SemanticAstSignatureParameterTypesBind` (1465)
is passed. The first refusal is now
`SemanticAstAnalysisResolveCallReturnTypes`. It creates `call_return_types`
at block 4, retires it on failure in block 25, and sends it to
`analysis.expression_surfaces.expression_graph.arena.call_return_type_names`
on success in block 26. The field rebind carries its typed destination.
The local's transfer and the prior field's retirement have no issued
receipt. The two backends refuse before publishing an artifact.

The small `Update(inout holder, ...)` witness reproduces this divergence.
Both front ends produce MIR and leave the candidate's disposition `live`,
with no field transfer receipt. The native C program prints the expected
three outcomes and the new value, then LeakSanitizer reports 40 bytes in
two allocations. The next ownership obligation is to join the prior
field retirement, exact source transfer and caller's copy-out receipt.

Raw run records are under
`/root/dv/.tmp/ownership-sot-close.HBNQCq/fixed-cycle/` in Ubuntu-C-WSL.
The full canonical acceptance and the collection SoT row remain open.
