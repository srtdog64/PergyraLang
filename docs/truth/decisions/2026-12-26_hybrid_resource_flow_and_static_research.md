# 2026-12-26: one resource-flow authority, hybrid by default

Decided by: the user, on 2026-12-26. The default ownership implementation
is hybrid; a separate static-only build option is wanted. Option spelling
(e.g. `--ownership=hybrid|static`) is provisional, not a released CLI.
The static precision and performance research is OPEN; neither O4 nor V1
is closed by this decision.

## Rule

- The front end publishes typed, verified resource provenance in canonical
  MIR. Both C/LLVM and source/raw routes consume those same facts. A missing
  or inconsistent proof refuses; no address-based ownership inference,
  silent leak, or unsafe mode. Literal pooling remains physical layout.
- A statically discharged value keeps its direct representation. Only a
  genuinely mixed boundary carries exact edge-issued ownership provenance
  in hybrid mode; the frontend still proves borrow origin and lifetime.
  Moves preserve a unique resource token; release is conditional on the
  executed edge, not guessed from a pointer. A tag cannot cure a dangling loan.
- Static-only requires a discharged static proof or an already authorized
  semantics-preserving normalization; otherwise it refuses explicitly.
  Programs accepted by both modes have the same semantics. External ABI
  must not change without an explicit contract.
- Use one sparse resource-flow analysis: typed resource SSA and def-use,
  cached per-call summaries and SCC fixed points, bounded demand refinement
  of unsettled edges, preserving phi/branch correlation. Prove the finite
  fragment and transfer invariants; do not assume IFDS distributivity or
  universal precision.

## Research, not a promised speedup

Measure compiler phase time/RSS, fact and graph sizes, cache reuse, emitted
ABI/code size, and runtime hot-loop vs mixed-boundary costs on fixed DRV-2
and controlled repeated C/LLVM workloads. Require native-oracle parity,
strict sanitizer and malformed-proof gates before releasing the options.

Region/DPS and bounded path splitting are optional optimizations of this
same authority, not alternatives. Regions/DPS need proved nonescape,
layout/destruction and caller lifetime, including loop, parallel and FFI
boundaries. Splitting uses existing proven discriminants where possible
and a code-size budget; otherwise hybrid retains the exact tag. This does
not move the existing [V2 region deployment](2026-11-30_v2_tiered_region_and_boundary_reclamation.md)
into V1.

Research inputs: [alias undecidability](https://research.ibm.com/publications/the-undecidability-of-aliasing),
[IFDS](https://research.cs.wisc.edu/wpis/abstracts/popl95.abs.html),
[Sparse IDE](https://bodden.de/pubs/kb24symbol.pdf),
[sparse value-flow](https://yuleisui.github.io/publications/issta12.pdf),
[path-sensitive demand refinement](https://arxiv.org/abs/2109.07923),
[Polonius](https://rust-lang.github.io/polonius/rules/loans.html),
[MemorySSA](https://llvm.org/docs/MemorySSA.html),
[region inference](https://doi.org/10.1006/inco.1996.2613),
[DPS](https://simon.peytonjones.org/assets/pdfs/destination-passing-style.pdf),
[region space leaks](https://www.mlton.org/Regions.html),
[parallel regions](https://pldi23.sigplan.org/details/pldi-2023-pldi/37/Parallelism-in-a-Region-Inference-Context).

Replaces: nothing; extends the ownership implementation direction and
preserves the existing semantic ownership rules.
