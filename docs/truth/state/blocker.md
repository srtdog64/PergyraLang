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

## Checkpoint (2026-12-28 16:00 KST)

The earlier source-OOM observation is historical, not the current installed
source failure. On previous head `9cc6d69f406d8fa85571ad893fba351fcfaf85ea`,
[installed-source job 161522803849](https://github.com/srtdog64/PergyraLang/actions/runs/52227333996/job/161522803849)
verified both source routes within the existing process boundary. A separate
source-C stdout manifest action failed at definition-projection for
`dev: DeviceSlot<Int>`; its diagnostic is not an LLVM OOM.

The same revision had these separately observed blockers:

- [Preparation 161522803852](https://github.com/srtdog64/PergyraLang/actions/runs/52227333996/job/161522803852):
  a compound-array negative unexpectedly emitted C (rc 0, 3,802-byte
  artifact, one free-matching line and zero retire-matching lines). This is
  a failed refusal oracle, not evidence of an executed invalid free.
  The enum provenance gate reached a Python StopIteration after the prior
  code-generation refusal disappeared; the full gate did not pass.
- [Gates 161522803862](https://github.com/srtdog64/PergyraLang/actions/runs/52227333996/job/161522803862):
  six of 69 steps failed. The first admitted growth metamorphic case
  exposed 19 bytes in two allocations under native-C LSan. Later
  backend legs were not reached. Source-C and MIR-C differ;
  the observed direct-substitution decline is
  `declared-current-formal-missing`. Other failures include builtin
  admission and malformed structured diagnostics.
- [Final Linux 161524143076](https://github.com/srtdog64/PergyraLang/actions/runs/52227333996/job/161524143076):
  18 of 149 steps failed. A newly reported readonly-map fact-phase unit
  failure had no specific assertion in its published log. The prior 17
  targets remained red, including list element admission, region
  cleanup verification, repeated storage growth, declaration/receiver
  identity, and general value/type/operation coverage.

The subsequent PR head and its ongoing jobs are recorded in
[main](main.md#current-integration-checkpoint-2026-12-28-1600-kst).
Source-only repair and diagnostic candidates must retain existing refusal
oracles and be tested by their actual compiler/runtime consumer before
changing the registry. Current formal, scheduler, ownership, C/LLVM
generality and frozen DRV-2 closure are separate obligations. A passed
installed source pair alone does not close V1.
