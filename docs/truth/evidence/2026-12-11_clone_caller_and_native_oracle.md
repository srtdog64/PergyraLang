# Clone caller ownership and the native oracle

Observed on 2026-12-11 KST in Ubuntu-C-WSL. Compiler source for the release
run was `99e84d55320795343e78e26b74316648be165adf`, with codegen seed
`d0f3f1af79a77e9843ee8fffdcc3d9a6425c338732f8dab25f12310d9454e942`.
The installed release driver's SHA-256 was
`c81e513f50b5a79caa3b390f121847beea412585bf5981e3efb8895dfe94df04`.
The logs are under `/root/pgy-final-ownership-20261211.i04U9w`.

## Clone and the native build

- At `fd4839899`, the admitted String formal follows a Clone-backed loan
  through observing calls. A String return that carries the loan gets an
  independent allocation. The caller's pre-existing String retains its own
  release recipe. The release build passed the installed CLI gate and both
  Clone targets under leak checking, including the caller retaining its
  input and a callee attempting to store a clone-backed field outside its
  frame. The latter refused before emission on C and LLVM.
- At `7a955eb9b`, codegen bootstrap passed with `gen2 == gen3` at 130,818
  lines. The driver seed part reached `gen2 == gen3` at 234,576 lines.
  The separate native oracle part refused the return backing relation in
  `DirectMirScalarProgramOptionEnumClonePlanFromOwners`. The combined
  local `ci-push-linux` run reached step 97 before its 30-minute deadline;
  that command ran all three shards in one local process.
- `PGY_DEBUG_FUNCTION_PARAM_FLOW=1` on the same native binary reproduced
  the oracle refusal in a source that imports the Clone plan. The native
  producer reported stale private backing for `leaves`, `parents`, and
  `ordinals`. Each list was passed `inout` to the recursive traversal and
  then returned in the plan.
- `99e84d553` visits declaration fields from a local stack in the same
  order and constructs its plan arrays in one routine. The same native
  import source emitted C with zero errors. The full native oracle part
  compiled 830,567 lines of emitted C, with 29 source warnings and zero
  errors. Its part receipt records `99e84d553` and C SHA-256
  `c7c43762f0ea41a06eab78ad58cfda1232a6f337e4cf1d3c09ff7d925a606aa2`.
  The release installation, installed CLI, component contract, and C/LLVM
  Clone gate passed. The gate exercised nested String leaves, active and
  empty payloads, an early exit, and refused both unproved return and
  capture before publishing output.
- The gate at `5e308c5b5` also instruments the generated LLVM function
  bodies. Both fixtures and the refusal cases passed with the same release
  driver, with 26 LLVM function definitions marked for AddressSanitizer.
  The generated binaries contain the instrumented access checks.

## Integrated driver fixed point

The native oracle, seed, and join parts all passed for `99e84d553`.
The native and seed drivers produced byte-identical full-source MIR, with
SHA-256 `f0834e993001ca68176b7b5e2f85abea93c30553f287afce018afc0b6db38ae7`.
The ordinary MIR consumer reached `gen2 == gen3` at 234,736 lines. Both C
files have SHA-256 `9b292b5086691e59e98cd68f252542d75ef87234a86f3d32956088cc5480fd78`.
The fixed-point and profiling receipts are in
`call-proof/.tmp/self_hosted/driver/bootstrap` below the log root.

The Linux `self-host-gates` shard passed all 50 steps with the installed
`99e84d553` compiler pair. Its memory gate measured 651,652 KiB for the
semantic MIR consumer and 4,894,276 KiB for MIR-lower source-to-C, within
the 800 MiB and 8 GiB limits respectively. Source and MIR C matched byte
for byte. The shard log and the focused run with the strengthened Clone
gate record their separate test revisions.

## Fixed DRV-2

The 376,606,235-byte input was identical before and after the run. Its
SHA-256 was `c5cfa16b7bf9b8185b49bc464aaf4aa9b9c7ea37389ff9f3bf863ddd351f29a6`.
Each target had the existing 14 GiB address-space limit and 1,800 s
deadline. The native oracle was running concurrently.

| Target | Wall time | User time | Peak RSS (KiB) | Exit |
| --- | ---: | ---: | ---: | ---: |
| C | 32.71 s | 30.42 s | 2,992,568 | 1 |
| LLVM | 34.49 s | 32.25 s | 2,992,744 | 1 |

Both refused `stage=local_refs ordinal=8890 source=CompilePergyraCArtifact`
before producing an artifact. The results are refusals within the budget.

## Intent placement and writeback

The native C and LLVM oracles and installed ordinary MIR-to-C route produced
the same observations on a subject with counter 0 and a zone slot initially
holding 10. Successful execution writes 1 to the slot. The second action
runs and its false outcome leaves both the slot and participant at 2.
A standalone action then increments the participant to 3 while the slot
stays at 2. A variant with an object slot in the zone has the same output.
This agrees with the `true 1 1` writeback control in
[`binary_evaluation_order.py`](../../../tests/concept_semantics/binary_evaluation_order.py).

The release general route refuses `RunOne` at `local_refs` on the simple
zone and refuses `scope: Scope` at `definition-projection` on the mixed
zone. Both targets give these results before publishing artifacts. The
source variants and receipts are in `integration/.tmp/fixed-intent-admission`
and `call-proof/.tmp/intent-writeback-replay` below the log root.

The routine plan already orders `on` and `expect` and admits the associated
outcome name/type. The wire metadata places a check before the action row.
The general CFG must use the plan's order, define the value at `on` and
resolve `expect` to it.
[Routine plan](../../../src/self_hosted/mir_lower/intent_routine_plan_owner.pgy)
and [CFG admission](../../../src/self_hosted/compiler/direct_mir/scalar_cfg/direct_mir_scalar_cfg_program_routine_admission_owner.pgy).

The identity-cell layout must represent the actual mixed-zone slots.
At the last C and LLVM consumers, a step needs the same sync, writeback
and cleanup order. Preserve both visible states when the participant
carries owned data and retire superseded storage on either exit.
[Identity-cell layout](../../../src/self_hosted/compiler/direct_mir/direct_mir_identity_cell_fact_owner.pgy)
and [current transfer guard](../../../src/self_hosted/compiler/direct_mir/direct_mir_intent_cell_transfer_projection_owner.pgy).

The [active blocker](../state/blocker.md) records the remaining integration.
