# Fixed DRV-2 replay reaches loop-local constructor handoff

Observed 2026-12-03 KST on the Ubuntu-C-WSL installed pair for
`9bb6a87588eee4519905206fe608fb76af4f2dde`. The compiler build and test
inputs match the published Git bytes. The driver is identified in
the [focused record](2026-12-03_scalar_array_pop_guarded_retirement.md).

Both projections used the unchanged 363,248,436-byte MIR, SHA-256
`ab7d3d61e1493616590a98420a181e35cd20f61bf50d04ef9d7a3ce677c4d991`,
14 GiB address-space limit, and 1,800 s deadline.

| Target | Wall time | Peak RSS (KiB) | Exit |
| --- | ---: | ---: | ---: |
| C | 11:39.31 | 5,884,068 | 1 |
| LLVM | 12:14.56 | 5,884,068 | 1 |

Both passed the Bool Array pop at 2573 and stopped at
`collection_ownership_transition` in
`SemanticAstFutureLifecycleAdmissionFromFacts` (ordinal 2694).
Neither emitted an artifact. The full input still has to reach the
whole-program field retirement proof at 1648.

## Local driver fixed point

The native oracle compiled, the seed and oracle emitted matching source
MIR, and the generated driver's bounded MIR preflight passed. The
combined local invocation ended during gen3. The already built gen2
driver emitted gen3 from the same verified MIR in a separate run.
`cmp` confirmed byte equality at 225,565 lines. The C artifact SHA-256
was `52d6f4f96f3ca7df20e3f15e36bc8bc5c489a18e8fb9c78f90082fcc8b894bc1`
for both generations.

The [published CI run](https://github.com/srtdog64/PergyraLang/actions/runs/47045486458)
passed all 34 jobs for the compiler revision. The fixed-point join
reported the same 225,565 lines and the bootstrap policy corpus ran on
both drivers. The installed driver build and native oracle also ran.

## Reached ownership obligation

The MIR marks `names` and `types` as handed off to fields 7 and 8 of
`SemanticFutureBindings`. They are born empty in block 42, receive
shallow pushes in blocks 44 and 53, and are passed to the constructor in
block 54. A replay of the currently modeled birth and shallow mutations
on those CFG edges leaves the borrowed element state at the next birth
for both bindings. The CFG flow has no constructor transfer step. A
terminal handed-off label gives no replacement authority.

A smaller program builds a record from two borrowed-element arrays.
Both installed targets ran the single-pass form, printing `0, 2`. Both refused the
loop form at `collection_ownership_transition`. The source and outputs are
under `.tmp/` in the measured
`/root/pgy-scalar-pop-20261203.VLzKKglY` WSL export, with full replay logs
in `.tmp/fixed-combined-replay/`.
