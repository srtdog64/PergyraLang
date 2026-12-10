# Mixed Zone slot layout in general MIR

The compiler source is `947b3d11cdd338fe6570584e06484ac9b0a94029`,
which follows the layout change in `0d2ad3a90c31ea8910ccbfa9c3c2a0f4d623debc`.
The Linux release driver at `947b3d11c` has SHA-256
`95e82c6a1693f775d402b7df9ded558e58d32964e85e7dbf5546a45850725bdf`.
Its Pergyra-emitted C has SHA-256
`62bb389c5596d263e3d286016a7d6b8ce8dabbf9f52f4057a87db456b883d28f`.

## Layout and admission

The declaration owns the physical slot order. The existing constructor
policy selects which slots receive arguments at the source call. General
MIR keeps the object and tobject records in their declaration positions
and initializes their storage to zero in an empty topology.
Int and Bool projections have valid initial values. String projections
can reserve storage. Reading one requires initialized backing evidence.
Mixed-zone Clone still requires a projection snapshot contract.

The [constructor fixture](../../../tests/self_hosted/fixtures/domain_runtime_zone_projection_constructor.pgy)
puts an object before the subject slot and a tobject after it. Native C,
native LLVM, installed general C and LLVM, and the public routes all
printed the expected defaults and subject state. The
[zone gate](../../../tests/self_hosted/parity/domain/domain_runtime_zone_identity_direct_mir_owner.sh)
refuses an explicit projection argument, an inactive String projection
read on both MIR backends, and invalid identity parameter carriage. The
full zone sync gate, Clone cleanup gate, installed-driver CLI and
component contract passed. The [placement kernel gate](../../../tests/self_hosted/parity/intent/intent_cell_transfer.py)
passed 46 checks through the bootstrap seed. Its native probe emitter
exceeded the 60-second limit on this host.

Ordinary installed C produced the same writeback observations as the
native controls for simple and mixed-zone `RunOne`. Both action outcomes
update the participant and slot, and the later standalone action changes
the participant only.

## Topology scope

The [unused-topology fixture](../../../tests/self_hosted/fixtures/domain_runtime_zone_unused_topology.pgy)
was accepted by `99e84d553` and refused by `0d2ad3a90` on both targets.
The newly admitted `PassiveZone` caused a global executable-topology
check even though `Main` never used either zone. `947b3d11c` admits
mixed projection layouts only with a validated empty topology. The
topology owner supplies the same check to layout admission and graph
admission. The fixture prints `2` on installed general C and LLVM. Using
`PassiveZone` in that same document fails at `definition-projection`
before an artifact is published on either target.

## Integrated verification by revision

The `0d2ad3a90` source passed the native oracle, driver seed and join.
The two producers agreed on full-source MIR with SHA-256
`381e69b60b570153c25fb6e7a8a14d58340b96ba4dfebc7b8b9397aaabf64255`.
The ordinary MIR consumer reproduced 234,915 lines with `gen2 == gen3`.
Both C artifacts have SHA-256
`e49e886773952777018db5c9a30dba6ee53928fc7a10203749156edbc8a017ff`.
The local Linux `self-host-gates` shard passed all 50 steps. It measured
651,940 KiB for the semantic MIR consumer and 4,894,640 KiB for complete
MIR-lower source-to-C, within their respective limits.

On `947b3d11c` the release installer, installed CLI, component contract,
zone sync and topology regressions, Clone cleanup, and all 46
placement-kernel checks passed. The full fixed point and the 50-step
shard receipts above cover `0d2ad3a90`.

## Fixed input

The 376,606,235-byte MIR retained SHA-256
`c5cfa16b7bf9b8185b49bc464aaf4aa9b9c7ea37389ff9f3bf863ddd351f29a6`.
Each target used the existing 14 GiB address-space limit and 1,800 s
deadline. The ordinary fixed-point join was running concurrently.

| Target | Wall time (s) | User time (s) | Peak RSS (KiB) | Exit |
|---|---:|---:|---:|---:|
| C | 41.73 | 36.78 | 2,993,652 | 1 |
| LLVM | 33.95 | 31.36 | 2,992,728 | 1 |

Both targets refused `CompilePergyraCArtifact` at `stage=local_refs`,
routine ordinal 8890, before publishing an artifact. The mixed-zone
`RunOne` control now reaches the same LocalRef refusal as the
subject-only control. It previously refused at `definition-projection`.

## Intent execution still required

The fixed document declares 22 zones. Sixteen have a subject and at least
one projection slot. The 16 mixed layouts contain 17 object/tobject
slots. The domain topology has zero rows.

A scratch census ran the existing `MirIntentRoutinePlan` and placement
join on the fixed document. It admitted 15 plans and all 25 placements.
Every placed subject had at least one field outside plain Int/Bool state.
Two steps bind a Bool result. For the first, `expect` is persisted at
row 143466 and the executable `on` result at row 143468.

The general graph must take the execution order from the routine plan
and bind the result at `on` for the step's checks. Use that same graph
for both targets. The placement transfer must preserve both live cells,
the authority and sync boundary, and the cleanup obligations on every
exit. Treating the wire metadata as a second value definition, or using
the plain copy kernel on owned state, cannot discharge those obligations.

The logs and scratch census are under `/root/pgy-intent-core-20261211.DSvqMK`
in Ubuntu-C-WSL.
