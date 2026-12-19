# Readiness 28 release paths on the fixed DRV-2 input · 2026-12-19 KST

Slice 1 of the [readiness-28 directive](../../agent_work_directives/drv2_array_storage_release_2026-12-19.md)
on top of `08797a87c`. Readiness 28 is
`DirectMirArrayStorageReleaseLifetimeReady`: an `ArrayDrop`, or a call
whose callee retires a formal, may release the storage of a binding only
when nothing reads that storage afterwards and nothing that can reach the
release has aliased it or let it escape.

## Change

- `direct_mir_array_storage_release_lifetime_owner.pgy`: an alias, escape
  or return use of the released binding refuses only when its block can
  reach the release block in the routine CFG, or it comes earlier in the
  release block. A use after the release is still the after-drop walk's
  case. Before, any such use anywhere in the routine refused.
- In the releasing operation an escape still refuses. Its own Array result
  is admitted when the released binding is used exactly once in that
  operation.
- A call that is the whole return expression of a block has no operation
  row; it now releases at the end of that block when the block's return
  row is the call's graph and the call is the graph's root. An escape in
  that return expression refuses. A record formal there stays refused.
- New `direct_mir_array_storage_release_path_owner.pgy` (75 code lines)
  holds the CFG order: the after-drop walk, moved unchanged, and the
  blocks from which a path reaches the release. The lifetime owner is 333
  code lines under its cap of 360; no cap was raised.

## Fixed DRV-2 census

Input SHA-256 `9d809a103efffbf6c3227fe0a1671e5be73a0a02893a51b58c93a8c01c5cf183`.
A scratch census driver logs readiness 26 without stopping and logs every
readiness-28 site.

| Driver | Sites | Groups left |
|---|---:|---|
| `08797a87c` | 72 | A 7, B 4, C 4, D 36, E 21 |
| slice 1 | 33 | C 4; E 29 (21 before, plus the 8 record sites of D) |

The 33: four `inout` field moves before `SemanticAstIndexedStringBorrowStateRetire`
(group C), fourteen record arguments that are not single-use fresh locals,
eleven of them `SelfMirProgramFactsBeforeCanonicalIdsObserved` retire
calls, and fifteen `own` record formals passed on to a retiring formal,
eight as a whole return expression.

## Gates

- `public_array_drop.sh`, all stages, with the slice-1 test driver: a new
  inline program (`release-paths`) covers a release on one path with an
  escape on a disjoint one, a release whose result is the released Array,
  and whole-return releases. 7 issued MIR inputs run on C and LLVM with
  output `0 7 7 5 6 1 8 4 2` and no ASan error; the unpatched driver
  refuses `release-paths` at readiness 28.
- Three forged MIR inputs are refused at `program_readiness=28` on C and
  LLVM: an escape that reaches the drop (`mir-escape-reaches-drop`), an
  escape in the releasing return expression
  (`mir-escape-reaches-return-release`) and a second use of the released
  binding in the releasing call (`mir-release-result-alias`). 9 forged
  refusals in all.
- `public_array_drop_owner_smoke.sh` passes. The 4-argument caller of the
  mutation script (`inout_array_storage_mir_contract.sh`) still gets its
  five mutations; that gate fails on `08797a87c` as well, because its probe
  reassigns `let target`, and no Makefile or CI target runs it.

## Cost

Production release drivers stop at readiness 26 on this input, so slice 1
does not reach their run. Two alternating rounds, 14 GiB address space:

| Driver | C user / peak RSS (KiB) | LLVM user / peak RSS (KiB) |
|---|---|---|
| `08797a87c` `f282087b…` | 58.10, 59.43 s / 3,484,624, 3,485,656 | 57.21, 61.06 s / 3,484,952, 3,485,464 |
| slice 1 `4ba98fa5…` | 58.76, 57.90 s / 3,484,504, 3,484,628 | 59.73, 60.39 s / 3,485,000, 3,485,224 |

The readiness-28 phase of the census drivers, timed from markers: base
27.62 to 27.93 s, slice 1 30.75 to 33.36 s in a separate session, and
28.4 s against 27.4 s for slice 1 in one session with per-site markers.
The spread between sessions is larger than the difference. In both, the
386 drop sites and 74 call sites take under 2 s together; about 13 s go to
preparation before the first drop site and 13 s to requirement
propagation. Both repeat whole-program lookups per node (the n-ary operand
entry, the routine of a call node) and are not changed here.

## Integration

Battery on `a0d4be9a1`: `08797a87c` plus this slice's code and tests, in a
clean Linux tree.

- Codegen bootstrap at `gen2 == gen3` (133,696 lines) and full driver
  bootstrap at `gen2 == gen3` (242,765 lines).
- `ci-push-linux` all: 174 of 175 steps passed. Step 138,
  `direct_mir_aggregate_storage_retirement_owner.sh`, failed on its first
  program (next section).
- Both sanitizer jobs, the seed-step targets, the record field Array ABI
  gate, native oracle emission (861,291 lines, 0 errors) and the Platform
  driver shard (20 body and 285 MIR fixtures on both backends) passed.
- The 2,746-program sweep has no class change on C or LLVM against the
  `08797a87c` run: C equal on 1,551 and LLVM on 1,298 of 2,033 natively
  admitted programs.
- Zone sync (281 s) and preparation contract (539 s) passed with the
  slice-1 test driver.

### The aggregate retirement gate

`direct_mir_aggregate_storage_retirement_owner.sh` expected three programs
to be refused at readiness 28. Its first program only imports the
AST-arena owner module, and nothing in it calls the retiring routine. On
`08797a87c` that program's readiness-28 refusal came from seven drops on
early-return paths of `AstSourceLocationFactsFromParserRows` and
`AstSourceModuleFactsFromTopLevelPaths`, whose local reaches the returned
record only on another path. Slice 1 admits those drops. The program now
passes readiness 28 and the owned local lifetime refuses it:
`AstTreeArtifactPayloadContractReady` puts `no_owner_kinds` into two
records, so one Array has two owners. A scratch driver that logs that
refusal and continues names this routine and local. The refusal is
correct, and it is the next one this module meets after readiness 28.

The gate keeps its two caller programs, a produced aggregate and a fresh
aggregate the callee only partly retires. Both still refuse at readiness
28 on C and LLVM without replacing the artifact. It no longer runs the
import-only program, which has no caller for the rule to decide. The
updated gate passes with the battery's driver.
