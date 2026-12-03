# Scalar Array pop and guarded field retirement

Observed 2026-12-03 KST in Ubuntu-C-WSL. The source baseline is
`f8b1a55d5906d483429eb8f9d783528967be923d` plus the scalar pop and guarded
retirement changes. The installed build used the published codegen seed
from [CI 46985351404](https://github.com/srtdog64/PergyraLang/actions/runs/46985351404).

- Installed driver SHA-256
  `11101393718a18e519a6f24c5621bcc8d88a0803b84134c930819f4e22290f21`.
- Source graph build-key input SHA-256
  `767e518d0af124b0d98d5ee5329e39ce4685a1e642029fdcd968d9f21d293d5d`.

## Focused execution

- The fixed MIR has 66 discarded `ArrayPop` sites. The sole Bool Array
  receiver is `prefixes` at 2573. The prior installed driver refused a
  reduced Bool pop at statement admission.
- The array mutation gate executed on C and LLVM and refused all 39
  invalid inputs on each target without emitting artifacts. The positive
  covers a populated and empty Bool Array and two same-type inout formals.
  The pure Bool control prints `2, 0` under ASan and LSan on both targets.
- The retirement gate exercised nested field publication through a
  short-circuit guard on both targets under ASan and LSan. A skipped call
  kept the old field, a called preserving exit kept it, and two publishing
  exits installed and retired the successive backings. The prior
  installed driver refused the guarded case at the exclusive-field proof.
- The installed CLI, component contracts and language-word projection
  passed. The mixed Array test now checks the owned String set and pop
  calls emitted by the existing recipe.

## Boundaries observed

The published driver leaks 10 bytes in three String allocations on the old
mixed Array fixture on each target. A separate nested Bool record-field
pop still refuses the candidate at verified plan readiness on both targets.

The full C/LLVM examination uses the same 363,248,436-byte input, SHA-256
`ab7d3d61e1493616590a98420a181e35cd20f61bf50d04ef9d7a3ce677c4d991`,
and the same 14 GiB and 1,800 s per-target bounds. The combined driver
replaces the earlier pop-only replay. This record covers the focused gates.
Full input outcomes belong in a separate run record.
