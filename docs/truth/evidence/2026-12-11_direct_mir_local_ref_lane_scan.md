# Single-pass direct MIR LocalRef decoding

Observed 2026-12-11 KST on Ubuntu-C-WSL. The fixed MIR is 376,606,235 bytes
with SHA-256 `c5cfa16b7bf9b8185b49bc464aaf4aa9b9c7ea37389ff9f3bf863ddd351f29a6`.
Each replay used a 14 GiB address-space limit and a 1,800 s deadline.

- Base source `947b3d11c`, release binary
  `95e82c6a1693f775d402b7df9ded558e58d32964e85e7dbf5546a45850725bdf`.
- Candidate source `2173001e5`, release binary
  `4a8ce686130d98a90822dcbc08785e254ccd54bd9df47cc21db9e80b3f7d9bc3`.
  The final source re-emitted the byte-identical C used to build that binary,
  SHA-256 `fe4db92c0661242b08fa11a0f7400135801cfc077c30c91cc2a5231c336ff1b6`.

The base profile attributed 36,768 indexed object lookups to LocalRef lane
decoding. Each lookup walked the preceding rows, and each loop condition
counted the array again. The lane owner now advances one cursor and keeps the
existing field and identity checks. The `expr1` presence check uses the number
of rows appended by that walk. Both emitters consume the same decoded rows.

| Target | Wall s, base / candidate | Graph stage s, base / candidate | Peak RSS KiB, base / candidate |
|---|---:|---:|---:|
| C | 28.67 / 27.02 | 14.70 / 13.29 | 2,992,772 / 2,991,268 |
| LLVM, candidate first | 26.83 / 27.43 | 13.63 / 13.48 | 2,992,516 / 2,990,532 |
| LLVM, base first | 28.19 / 27.32 | 13.97 / 14.00 | 2,992,532 / 2,990,724 |

All six runs used logical CPU 14 and exited at `stage=local_refs ordinal=8890`
in `CompilePergyraCArtifact`, with identical diagnostics and no artifacts.
Stage time runs from `graph-plan:start` to the diagnostic. The change saved
1.41 s in the C graph stage. The two LLVM pairs measured a mean wall time
of 27.51 / 27.38 s, with both directions of change observed. Ordinary
`--mir-json` produced the same C as the base, SHA-256
`fd7043209f23eb795aed18d4c2532127e76f16663d5c0b02accbead8c05b043c`.
The candidate's ordinary run took 76.14 s with peak RSS 6,428,516 KiB.

An earlier combined experiment also reused expression graph bounds in the
scalar capture. That build took 33.57 s against 32.50 s in the pinned LLVM
pair, and 91.69 s against 89.44 s in ordinary mode. The candidate contains
only the LocalRef change.

## Verification

- The release installer, installed CLI and component contract passed. The
  LocalRef owner has 238 lines against a cap of 240.
- Match binding LocalRefs passed 4 parity programs and 6 refusal cases.
  Collection iteration passed 19 parity programs and 11 refusal cases,
  with 6 controls also executed under ASan.
- `--verify-reuse` preserved all outcomes of six programs and five emitted
  C/LLVM artifacts. The sealed-read probe checked 22,022 reads across two
  producers and 33 changed fact seals.
- The optional scalar CFG control had the same `branch topology` refusal
  on the base and candidate at ordinal 0, block 1, row 3. The optional MIR
  routine index smoke stops at the existing 131/120 declaration-owner cap.

## Intent handoff

Using the real general-route declaration and type facts, the existing
`DirectMirScalarProgramLogicalRecordCloneReady` accepted the subject state
at **25 of 25** fixed-input placements. This checks copy admission. A
scratch String-state control gave the same values on native C, native LLVM
and ordinary installed C. After `expect` returned false, `on`'s update was
visible in both the caller and the slot. A subsequent caller-only action
changed the caller's value and preserved the slot's value.

The general MIR route still needs to bind the outcome from the executable
`on` row and connect the admitted copy to retirement of the previous state
and writeback on every reached path. The ordinary fixed-point bootstrap and
remote CI were not run for this candidate. Logs are under
`/root/pgy-intent-core-20261211.DSvqMK/topology-check/.tmp/topology/local-ref-only`
in Ubuntu-C-WSL, with the Intent probes under `sealed-step/intent` next to it.
