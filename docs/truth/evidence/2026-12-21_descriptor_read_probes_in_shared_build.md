# Descriptor-read value probes moved into the shared probe build · 2026-12-21 KST

`tests/self_hosted/parity/ownership/collection_borrowed_descriptor_read.sh`
compiled seven probes that import self-host MIR and semantic owners, one
native compile per probe and backend, each under `timeout 120`. On a loaded
machine the first of them already passed its limit
([earlier record](2026-12-19_semantic_owner_probe_manual_gates.md)). The
2026-11-11 decision puts such probes in the one shared semantic owner probe
build. Tree: WSL `/root/ts4`, branch `w1220` on `bffe12ea7`, native `pgy`
from that tree.

## Change

- The seven probes (`collection_definition_type_scalar`,
  `mir_collection_binding_type_scalar`, `mir_instruction_use_snapshot`,
  `mir_local_ref_snapshot`, `mir_match_fact_snapshot`,
  `mir_runtime_abi_local_type_scalar`, `mir_unique_use_snapshot`) are modes
  of `tests/self_hosted/fixtures/semantic_owner_probe.pgy`. The gate installs
  a launcher from the receipted build instead of compiling. The two fixture
  programs that import nothing still compile in the gate.
- Two probes no longer compiled. The LocalRef probe called
  `SelfMirInstructionLocalRefRowsAttachExpr0`, which `1213d96b0` replaced
  with `AttachLane` over a `SelfMirRoutineBuild`; the unique-use probe
  reassigned a `let`.
- The first LocalRef port lent one set of rows to a builder that copied
  them. Native refused the later calls and the deep drops ("requires
  preserved array storage; a prior call may retain or rebind the
  descriptor"). Each build now gets its own literal rows; the checks are
  the same.
- The gate's analysis part runs the self-host source observer on the match
  and runtime ABI probes. Without their `Main` the observer stopped at
  `entrypoint_cardinality`, so two root programs under
  `tests/self_hosted/parity/fixture/` call each probe's mode.

## Runs

| Run | Result | Time |
|---|---|---|
| Shared probe build, before the two ports | 6 errors (the removed API, the `let`) | 494 s |
| Shared probe build, lent rows | 5 errors (the refusals above) | 701 s |
| The two ported probes alone (native C) | `MIR LOCAL REF SNAPSHOT PASS`, `MIR UNIQUE USE SNAPSHOT PASS` | 152 s compile |
| Shared probe build, final | 4 binaries, limit 1200 s | 749 s |
| The gate, with `PGY_SEMANTIC_OWNER_PROBE_DIR` set to that build | pass: 32 positives and 40 refusals per backend in the analysis part, then nine native C and LLVM value checks | 80 s |

The language-word inventory was rendered again for the changed fixtures.
The landing's integration run is in the
[rebind record](2026-12-20_owned_birth_rebind.md#integration).
