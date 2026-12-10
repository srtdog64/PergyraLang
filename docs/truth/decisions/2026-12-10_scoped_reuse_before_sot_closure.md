# Bind repeated scans to scoped reuse first, then close SoT rows

Status: ACCEPTED on 2026-12-10.

Decided by the user: "1번부터 하고 바로 해야할듯 … 결국 최적화 진행하고 빠른
상태에서 SoT 닫는게 맞다 생각해". Step 1 is the census of repeated scans
below.

## What changes

The self-host compiler stops answering the same question by rescanning the
same data in many places. Reuse is bound to a scope:

- **Two scopes.** A program scope starts when one compile's inputs are
  sealed: the typed AST and semantic facts in source to MIR (W1), the MIR
  text in MIR to C (W2) and in DRV-2. A routine scope covers the lowering
  or admission of one routine. Nothing crosses the MIR JSON boundary.
- **A scope is one value** made when its inputs are sealed. It carries a
  generation and the verification switch. An index records the generation
  it was built from, and a read compares generations. A read from another
  generation is refused; it is not answered by a silent rescan.
- **An index stays with the owner of its fact.** There is no general
  cache, registry or query engine.
- **One verification switch for the driver.** In verification mode every
  reuse also runs the scan it replaces and refuses a divergence. One gate
  runs in that mode. The per-owner flags (`verify_reuse`,
  `verification_replay` and similar, in 17 owners on `a1608bfb3`) move
  onto it and are deleted.
- **Routine buffers** are allocated once per program scope and reset for
  each routine, so a routine's working storage does not outlive it.
- **Targets come from measurement.** A census on the fixed DRV-2 input
  ranks data by repeated full scans and their cost; work starts at the top.

The [time and memory decision](2026-12-09_compile_time_and_memory_together.md)
still holds: no change may raise time or memory. The rules of the
[2026-12-08 decision](2026-12-08_drv2_optimization_alongside_v1.md) hold
too: same limits, input, safety rules and gates, and the refusal stop moves
only for a correctness reason.

## Why

Closing a SoT row lands code, and every landing runs the full local
validation before it is pushed. On `101942109` that took 8,884 s:
`ci-push-linux` 5,820 s, the full driver bootstrap 1,903 s and the codegen
bootstrap 1,005 s, most of it the self-host compiler compiling itself
([run](../evidence/2026-12-09_general_route_record_walks_and_binding_local_refs.md)).
Speed does not unblock a row: the DRV-2 run stops on a refusal, not on its
limits. It shortens every closing cycle.

The reuse that exists grew one round at a time: 18 index owners and 20
seal functions on `a1608bfb3`, each with its own lifetime and switch.
`AGENTS.md` keeps cache architecture closed while an executable rung is
open unless the user reopens it; this decision reopens it only for the
scope rule above.

The MIR JSON handoff stays as it is. Replacing its format alone saves
about 10 to 20%; deleting the AST round trip behind it (about 41% of W1
plus W2 on `0f3daa5b8`) comes after DRV-2 passes, as agreed earlier.

Replaces: nothing.
