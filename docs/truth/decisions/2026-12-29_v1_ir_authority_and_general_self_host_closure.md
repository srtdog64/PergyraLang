# V1 IR authority and general self-host closure (2026-12-29)

Decided by the user on 2026-12-29 at 13:42 and 13:44 KST. V1 requires general RIR and AIR on the self-host path and removal of the C MIR-to-AST roundtrip; this is a correctness and authority requirement, not a post-V1 optimization.

## Present evidence and boundaries

The native driver produces HIR, then DIR and RIR as sibling projections from checked annotated AST/HIR. It checks DIR/RIR, constructs AIR evidence from HIR/DIR/RIR before MIR, and lowers HIR/RIR/semantic facts with DIR into MIR. The same AIR rebinds and validates the MIR, followed by region planning for C and LLVM. Native RIR is live but its intent producer still uses AST and lacks complete typed participant/resource identity and source anchors. An ordinary DriveCar case actually emitted RIR Read/Compensate/Abort/Commit, AIR boundary plus MIR cleanup evidence (one, drift zero), and MIR rollback blocks. This is scoped evidence, not whole-RIR closure. Registry RIR is BRIDGE and native AIR CLOSED only within its stated scope.

The actual self-host source path constructs a semantic artifact, a subset of DIR, and canonical MIR directly. There is no full RIR producer/consumer; AIR has bounded intent-source and canonical checks, machine publication is unimplemented, and neither RIR nor AIR has a full installed public fact owner. The legacy self-host C path reconstructs AST from MIR and runs semantic/C emission again (not a native fallback); LLVM is direct or refuses. The latest official registry gate receipt on `68caea7c` was 67/80 CLOSED; this decision does not change that count or assert fresh runtime evidence.

## Required V1 order

1. Establish checked semantic/HIR/DIR participant, resource, typed transition and stable identity/source-anchor facts under one authority.
2. Remove AST reconstruction from native RIR on supported scope; make RIR a first-class general self-host artifact with explicit producer, consumer and verification owners.
3. Build AIR from those facts and bind its evidence to exact canonical MIR graph, cleanup identity and source anchors. Carry versioned certificates/receipts in PGYM admission; refuse missing, duplicate, mismatched or stale evidence. A serialization or cache must not become another authority.
4. Both C and LLVM consume the same verified MIR/GraphPlan facts. Remove the C AST roundtrip, and retire shape-specific Direct MIR paths when general coverage is proved. Do not add dummy rows, per-shape adapters, arbitrary scope limits or weakened checks to turn gates green.

## Acceptance

- One exact published SHA establishes source and binary default C/LLVM general emission, with installed self-host execution and no fallback.
- Ordinary native-oracle domain and memory tests agree for admitted outputs and refused invalid variants on both routes. Deliberately wrong role, transition, type, identity, stale and missing evidence cases refuse for the correct reason.
- Actual ASan/UBSan/LSan evidence shows zero supported-scope memory errors/leaks, not just emitted artifacts. Fixed DRV-2 replay and gen2 == gen3 are verified on that SHA.
- Rocq and Lean claims remain scoped to actual checker results and explicit assumptions. All SoT rows must be closed by real owner/consumer evidence and required CI must actually pass.

This is a decision about required V1 work, not a claim that these stages or proofs have been completed.
