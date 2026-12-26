# Current blocker

Main integration owner is the Claude lane. Checked 2026-12-26 KST.
[Published jobs](main.md) · [Local measurements](measurements.md) ·
[V1 work list](../../agent_work_directives/v1_remaining_work_2026-12-05.md)

## Keep the source requests inside the existing budget

On `fe1169f82`, both single-process C and LLVM requests for the current
DRV-2 source failed to allocate memory. The same entrypoint compiled
when each backend read its verified MIR file. The frozen input and the
installed bootstrap root have separate results in the [scale record](../evidence/2026-12-26_compiler_scale.md).
V1 remains open.

1. Start with the [source C projection](../../../src/self_hosted/compiler/driver/driver_source_c_projection_owner.pgy)
   and [LLVM source admission](../../../src/self_hosted/compiler/driver/driver_source_llvm_intent_execution_owner.pgy).
   Use the [two direct commands](../evidence/2026-12-26_compiler_scale.md#reproduction)
   on the same import closure. Capture current and peak resident memory
   and address-space use at projection, JSON production, machine-layer
   admission and emission. Identify which buffers are still live together.
2. Track the backing, returned formal and projection boundary through
   their last uses in C and [LLVM publication](../../../src/self_hosted/compiler/driver/driver_source_llvm_projection_publication_owner.pgy).
   Check the [payload producer](../../../src/self_hosted/compiler/driver/driver_source_mir_execution_owner.pgy)
   at `DriverSourceMirProducePayloadAdmittedWithBacking` and compare it
   with the C route's attachment of the same facts. Retire a buffer only
   after its last reader. Never silently retry via a file or drop evidence.
3. Require both commands to exit 0 within the same limits, validate the
   C and LLVM outputs, rerun the fixed input and preserve the [copy and
   refusal checks](collection_field_cleanup.md). Keep the bootstrap root's
   explicit pressure check, including its unobserved-request refusal.
4. Time default `llc` on the installed root's verified LLVM output as a
   separate step. The [object build](../evidence/2026-12-26_compiler_scale.md#executable-drivers)
   timed out. Keep the same limit and check the linked driver against
   the same cases that passed on the C and LLVM `-O0` builds.

## Ownership and generality

- The persistent arena, forwarded set and Robin Hood cases now have
  [compile-only refusal evidence](../evidence/2026-12-26_ownership_review.md#reproduction).
  Keep the automatic-retirement positive independent.
- [Source C cleanup](collection_field_cleanup.md#next-implementation-after-the-scale-check)
  still diverges from verified MIR on the written copy. Preserve the
  [O5 inventory](../evidence/2026-12-06_record_sharing_guard_and_review_repairs.md)
  and [O3 controls](../evidence/2026-12-24_static_text_and_loans.md#defects-open-in-this-change).
  The [lifetime plan](../../agent_work_directives/selfhost_owned_value_lifetime_execution_2026-11-18.md)
  covers return provenance, unproved storage, aggregate releases,
  owned Option results and container growth with outstanding loans.
- Retain `CompilerRetireArrayStorage`, its registry and the old `?`
  operation while the frozen input uses them.
- The [30-second probe](../evidence/2026-12-26_compiler_scale.md#node-projection)
  passed locally. Repeat it in the [native corpus comparison](measurements.md#default-route-parity)
  and refresh the seven [non-push gates](gates.md) before claiming generality.
- Both [V1 goals](../decisions/2026-11-22_v1_stays_two_goals.md) require
  one published revision with all required jobs actually executed.
  The SoT registry still owns fact status.
