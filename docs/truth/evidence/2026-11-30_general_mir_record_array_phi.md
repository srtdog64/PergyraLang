# General MIR record-array phi

Observed 2026-11-30 KST at `d9d6685fba4edbfdcc7f63a4d6476e45b6a9da6a`
with the local changes. The installed baseline driver published 363,248,436
bytes of verified MIR from the complete `driver_rung2_main.pgy` source.
The MIR SHA-256 is
`ab7d3d61e1493616590a98420a181e35cd20f61bf50d04ef9d7a3ce677c4d991`.
Both revisions consumed those bytes under the existing 14 GiB and 1,800 s
process boundary. The source snapshot and full artifact are in Ubuntu-C-WSL
under `/root/dv/.tmp/ownership-sot-resume.oWgD8T/`.

| Installed driver | C and LLVM, first refusal | Peak RSS, C / LLVM |
| --- | --- | ---: |
| Baseline `1571fadd` | `ParseSelectStmt`, ordinal 599, phi block 1 and instruction row 7672 | 2,674,920 / 2,675,480 KiB |
| Candidate `666bbf18` | `SemanticAstSignatureParameterTypesBind`, ordinal 1465, collection ownership transition | 3,970,264 / 3,969,240 KiB |

The fixed input has one phi of an array outside the three builtin array
types. Its declaration-backed type is `Array<ParserSourceLocationObservation>`.
The [common phi type owner](../../../src/self_hosted/compiler/direct_mir/scalar_cfg/direct_mir_scalar_cfg_program_phi_type_owner.pgy)
now reads the existing logical-record array query. Admission and graph
verification read that owner, and both emitters use the existing
`PhiValue` on the same memory local. The predecessor, incoming value, and
local identity checks still govern every incoming edge. The old type
classifier in the String expression owner is deleted.

## Focused execution

- The record-array gate now runs the loop with two backedges on C and
  LLVM. With ASan and LSan at `-O0` both print `6`. Replacing one
  incoming value by a duplicate entry is refused at `stage=phi` by both
  installed targets, with no artifact. The undeclared-record refusal
  and the earlier storage-free literal retirement checks also pass.
- Phi dominance replay, owned bare-return cleanup, installed CLI and
  source-C action pass. Component contracts, the language-word projection
  and the SoT registry pass. The older scalar CFG projection test
  stops at the same branch-topology refusal on both drivers.
- Allocating into one array binding on two branches, then reading it
  at the join, prints `7` and `9` on both targets. LSan finds 32 bytes
  retained by each executable. The same allocations in separate
  branch-local bindings with direct returns pass LSan on the baseline.
  Reclamation across multiple definitions of one record-array binding
  remains open in the owned-local lifetime owner.

## Next ownership boundary

In the first refused routine, binding `45711` is created in block 2.
Terminal block 1 is reached before the declaration. Terminal block 63
retires the array through its exact drop receipt. The collection flow
starts its summary with the empty-literal state at routine entry, so it
tries to join an empty owner with a retired owner. A smaller equivalent
program reproduces the refusal on both backends. The control with a
shared drop after both branches prints `0`, `0`, and `5` under ASan
and LSan on both backends.

The exact birth fact must distinguish an uncreated binding from an
initialized empty descriptor. A neighboring routine follows that same
pattern, while `SemanticAstAnalysisResolveCallReturnTypes` additionally
publishes a live descriptor through a field assignment on success and
retires it on failure. The shared flow must preserve both exit obligations.
Pooling terminal states by array type cannot justify either release.

The diagnostic-only scan reported 29 routine candidates and stopped after
ordinal 4956, before sealing or emitting. Its two runs reached at least
`[0,2000)` and `[1950,4750)`. The isolated refusal at ordinal 1229
passed in ordinary consumption. The first ordinary refusal is the
canonical verification boundary.

## CI reach

[Published CI run 46309085422](https://github.com/srtdog64/PergyraLang/actions/runs/46309085422)
failed because the diagnostic position gate still expected `role include`
to be refused at parse. The repaired gate checks the observed parse or
semantic positions in the remaining cases. Role include runs as native
on default C and is exercised by the parser coverage gate. Both local
gates pass. The local self-host shard completed 33 steps and timed out
in step 34, zone sync. The exact published fixpoint and required CI
remain open.

The local receipt bundle is `.tmp/ownership-sot-resume-oWgD8T/report.json`.
