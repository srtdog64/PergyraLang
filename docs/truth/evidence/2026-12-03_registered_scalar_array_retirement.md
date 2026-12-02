# Registered scalar Array retirement and compiler copies

Observed on 2026-12-03 KST in Ubuntu-C-WSL. The source baseline was
`6e4f31cf576f6a01487aacb39488bcbd37ca51d7`. The installed driver was built
from the changed Pergyra source with the codegen seed from the
[green baseline](https://github.com/srtdog64/PergyraLang/actions/runs/46937947406).

- Installed driver SHA-256
  `7ac60dc4167d91bdfa56ddc7d12f9a2274f7d62fde0a9c6cf3c2199c6fb60790`.
- Source-graph build-key input SHA-256
  `6f0494003bb47c35d0de24c27ff6e29f187bf5c6fc640307815ddbc93de1224d`.

## Compiler-owned release

The compiler caller registry identifies the private builtin in an exact
routine signature. The MIR consumer admits a registered `own` scalar
Array through the existing backing release operation. Its receiver and
callers still need the verified storage lifetime. This scope covers the
Bool and Int leaf routines. Array<String> element ownership and
retirement through aggregate parameters have separate proof obligations.

The installed public ArrayDrop gate passed in all-stage mode. On each
MIR backend six issued programs ran and six refusals preserved the output
artifact. The two registered leaf routines ran together with output
`23` under ASan and LSan on C and LLVM. Changing the registered module
identity caused both targets to refuse at builtin admission. The baseline
driver refused the unmodified leaf program on both targets.

The compiler-copy carriage gate ran independent `HashMap<String, Int>`,
String-valued map and `Array<Bool>` copies on C and LLVM. Its owned-field
and invalid-copy cases also passed. The installed CLI, component, branch
member-rebind, exit-retirement and six-program collection parity gates passed.

## Fixed DRV-2 replay

Both targets used the same 363,248,436-byte MIR input with SHA-256
`ab7d3d61e1493616590a98420a181e35cd20f61bf50d04ef9d7a3ce677c4d991`,
a 14 GiB address-space limit and a 1,800 s time limit.

| Target | Wall seconds | Peak RSS (KiB) | Exit |
|---|---:|---:|---:|
| C | 977.01 | 5,699,988 | 1 |
| LLVM | 991.98 | 5,700,932 | 1 |

Both advanced past the HashMap Clone refusal at 2303 and the scalar
retirement at 2450 to `statement` at ordinal 2573, block 13, row 49986.
The wire row is `ArrayPop(prefixes)` in
`SemanticAstCollectionOwnershipScanIntoVerdict`. Both process groups
drained with no output artifact.

## Assignment-time retirement at 1648

The incoming field can hold a borrowed-element Array<String>. The candidate
is built with `ArrayPushOwnedString`. The preserving exit and the
publishing exit carry different cleanup obligations. The caller must be
able to retire the actual generation after either exit, even when both
return `false`. A single common release recipe is insufficient.

The combined assignment-retirement draft was refused by the Pergyra
codegen seed at `bundle_verdict:borrow_boundary_escape:node=154834`
(`unproved_formal_indexed_read_entry`). Diagnostic tracing identified
the draft's captured formal at syntax row 231636. A worklist literal
retained its readonly root. The registered-retirement driver builds and
passes the checks above. The 1648 proof and both emitter changes remain open.
