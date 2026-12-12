# Collection exit and expression identity replay · 2026-12-12 KST

## Release candidate

Dirty `sa-scan-reuse` at `482f72075db54c3f2ffeb372896367a65dd0b7b3`.
The [earlier field run](2026-12-12_collection_field_cleanup.md) gives
the Linux paths, launcher, seed, build script and invocation. This run
used `bin/driver-rel14` and the release profile. Its 2,538 source graph
entries matched the shared checkout by SHA-256. Compilation took 239.81 s
and 5,648,448 KiB peak RSS, with 231 discarded-qualifier warnings in C.

| Artifact | SHA-256 |
|---|---|
| Source graph input | `0f6182ed098cb26d5d6a907ba6696e465d4efb2d57cea9033c96c5527bb24395` |
| Driver C | `6f1d7895181025a32b8c32c4f43fb501ad6029ea979c5a32402a2c5f4e609233` |
| Installed release | `3e9022b284e0a3109a555a038cc6ccdc5b9c8ced1ab3bfc916d62e0baf26a0c5` |
| Candidate MIR from fixed source | `b71da8ace96d79bca378bae598a1fcc778f7d2fc530b3232a1a5e0b5058142f4` |
| Candidate MIR from current compiler | `60e1558dcb5175003ac642701cf85c2748898d3b74cfc1efe111555e640e9300` |

## Three separate inputs

Every process used the existing 14 GiB address-space and 1,800 s limits.
Both general consumers exited 1 without writing the requested output in
each row. The two middle columns give wall seconds and peak RSS in KiB.

| Input | C | LLVM | First refusal |
|---|---:|---:|---|
| [Fixed DRV-2 MIR](../decisions/2026-12-12_fixed_drv2_intent_clause_mir.md) | 85.75 / 3783768 | 95.55 / 3784024 | readiness 30 |
| Same fixed source through this release | 95.18 / 3783760 | 80.80 / 3784136 | readiness 30 |
| Current driver_bootstrap_main.pgy through this release | 40.83 / 3025304 | 36.93 / 3025176 | builtin-call, node 3, row 146370 |

The earlier `driver-rel12` produced the original fixed bytes from the
unchanged import closure. The final release produced 376,601,500 bytes
in 64.05 s, 5,449,612 KiB. A per-routine JSON comparison accounted for
the entire difference. Removing only LocalRefs on the right leaf of a
member access from the old JSON yielded equal objects across all 8,905
routines. The 120 removed parameter references span 62 routines, 118 on
expr0 and two on expr1. No selector had a LocalRef in either newly
produced MIR. The original 376,606,076 bytes retained their digest and
remain the fixed input. No new baseline was selected.

The current full source was passed to `--emit-mir-json-verified` with
`--pressure-owned-full-fixpoint`. Without this flag the full-source
request was refused before analysis. The observed invocation completed
semantic checks, ownership receipt validation and JSON publication in
62.52 s with 5,550,480 KiB peak RSS. It produced 382,243,521 bytes for
9,082 routines. The later general C and LLVM refusals both resolve to
`DebugSessionReadCommand` at `src/self_hosted/debug/session_owner.pgy`
line 130, `ReadStdin(4096)`. The [previous release](2026-12-12_intent_clause_fixed_drv2.md)
on the [integrated bootstrap MIR](2026-12-12_intent_integrated_bootstrap.md)
also refused this call at row 145706 on both general routes. The ordinary
bootstrap route and the general backend routes are different invocations.

## Falsifiers and remaining facts

- The loop mutation and ArrayDrop program previously reached readiness 28
  on both targets. The typed phi joins a single local. Its release now
  prints 5 on native C and both projections. A later read and a real
  rebind are refused. The non-emitting release scan on the fixed graph
  went from 41 failed roots to 7. Nodes 8068, 8070, 8110 and 8112 in
  routine 330, and 8320, 8340 and 8356 in routine 336, require proof that
  each explicit error drop is disjoint from a successful field return.
  Check the returned record recipe as well as local exit cleanup.
- The intermediate full driver failed at instruction 130886 in
  `DirectMirOwnedCollectionFieldRetirementsRequire`. The scope check
  counted the field in `write.binding` as a use of the loop binding.
  The earlier producer also attached the live iterator's LocalRef to
  the field in `binding + item.binding`. HIR now classifies the selector
  for SSA uses, both LocalRef lanes, range checking and the record marker.
  Both positive programs print 14. A reference forged on the selector
  and a missing iterator reference are rejected with preserved output.
- On the unchanged fixed input the non-emitting `loan15-c.log` scan
  completed terminal checks and again located the two operation failures
  in the [handoff](../state/collection_field_cleanup.md). Independent
  diagnostics saw the same four distinct Intent loan uses and the seven
  array roots above. The scan exited 1 after 125.80 s, 3,798,032 KiB.
  The 38 String transfers in the earlier run remain open. Their count
  was not remeasured on this release. These downstream probes cannot
  stand in for admission or be added to an operation failure count.

## Gates

All twelve scripts in `final14-*.time` returned zero. The component
contract, collection iteration and phi, record sharing guard, record
field ABI, subject Clone, aggregate retirement, collection replacement,
Int array readonly references, String array terminal flow, Zone sync and
record array literals ran. The field suite within the guard executed 24
programs on both projections under ASan, leak detection and UBSan.
Twenty-three matched native C. The earlier native `loop_generation`
exception remains. Nine source and 15 MIR refusal controls kept their
sentinel outputs. The iteration suite matched 19 programs over four
routes and refused eight altered inputs and three releasing walks.
Its ASan probes disable leak detection. The record literal suite retains
two listed leaks. The earlier guard leaks, wrapped-result exception and
two wider String controls are still open.

On Linux, the repository's Rocq 9.3.0 and Stdlib 9.2.0 checked
`SoTAuthority.v` with zero declared abstractions, no admits and no unsafe
kernel features. This is the existing model's scope. The Windows checkout
registry gate reported 80 authorities and 147 derived carriers, with 67
CLOSED, 11 BRIDGE and two ACTIVE. No status changed. Gate reachability
reported 864 reachable, 66 manual and zero undeclared or stale scripts.

The shared language-word inventory already differed from a render of
the previous integrated source. The new fixtures also affect the counts.
The owner generator produced identical inventory bytes from the checkout
and the Linux candidate. The generated projections and language gate
passed in the Linux tree. The [integration split](../../agent_work_directives/v1_remaining_work_2026-12-05.md)
reserves the tracked inventory merge for main. It remains stale in the
shared checkout. The generated candidate has SHA-256
`f38e1621c6407279792a4f0f2a91edf0860f527fc88e4f14bc093e66527e51dc`.
Its file, the selector comparison rows, build input and run logs are
available locally under `.tmp/collection-field-cleanup-rel14/`.
No integrated bootstrap, corpus sweep, publication or CI was run on
this dirty candidate.
