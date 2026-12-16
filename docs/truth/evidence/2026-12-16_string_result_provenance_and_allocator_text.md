# String result provenance, allocator text and mixed copies · 2026-12-16 KST

Six commits on `main` after `188abd140`, published together. They work on
the fixed DRV-2 refusal at program readiness 26 (String Array pushes of a
call result whose ownership is unproved) and on the leaks the ownership
cleanup stress gate counts.

| Commit | Change | Lines, all (src) |
|---|---|---|
| `24709bc39` | A borrowed String a callee pushes, sets or assigns into an `Array<String>` that a member path of an inout formal names gets a compiler Clone. The caller freed the borrowed literal (ASan crash in free on general C and LLVM) | +383 / -17 (+113 / -7) |
| `dea102758` | The fresh String result plan selects its static return Clones before the result domains, which count those returns as owned. Stress s15 leak 1,096 → 696 allocations | +133 / -48 (+82 / -48) |
| `7f841cd17` | The String result domain owner back under its line cap (104 → 100) | +4 / -8 (+4 / -8) |
| `d1701bbf3` | One String result provenance table per GraphPlan, derived at the seal by one post-order walk. The per-query depth-first walk of callee bodies is deleted | +527 / -220 (+434 / -182) |
| `34039f0df` | Text finished into a value Allocator formal goes back through `pgy_text_builder_release_text` (release recipe 13): a pool keeps it, any other allocator frees it | +194 / -33 (+97 / -26) |
| `557061cb2` | A mixed String result is copied where its push receipt names no source and refused where it names one | +137 / -53 (+72 / -50) |

Together: 53 files, +1,341 / -342 lines; under `src`, +771 / -290.
`direct_mir_*` sources: 784 files, 73,945 lines (`24b0ba751`: 782,
73,657). The two new files are the provenance table and its derivation.

## Provenance table

The seal classifies every String routine once. Owned: every return path
allocates. Lent: every path returns a String literal or a value String
formal. Mixed: every path does one or the other, not all the same way.
Unproved: a cycle or a path the owner does not know. Text finished into a
value Allocator formal is owned on condition that each caller passes a
local result lane there; those conditions are sparse requirement rows.

Readiness 26 reads the table per push of a direct call:

| Callee | Receipt names a source | Receipt names none |
|---|---|---|
| Owned, requirements met at the call | Stored as it is | Stored as it is |
| Lent | Copied | Copied |
| Mixed | Refused | Copied; the allocation leaks |
| Unproved | Refused | Refused |

`d1701bbf3` refused every mixed push. That kept the forged `borrowed-branch`
push of the composition gate from leaking, but it also refused
`mutual_recursion_declared_result_stored_valid` on default C and LLVM and
nine DRV-2 pushes. Those receipts name no source: the producer asked for
the copy. `557061cb2` carries each receipt's source in the sealed
collection transition fact and refuses only the contradiction.

## Gates

- `direct_mir_owned_string_result_composition.sh` and
  `direct_mir_owned_string_reachable_proof.sh` join push CI with
  `d1701bbf3`. The composition gate failed before it: `borrowed-branch` was
  admitted and leaked 16 B. The reachable-proof probe checks one table
  build, each terminal block inspected once, four scratch backings freed
  once, and `borrowed-branch` classified mixed.
- `collection_replacement_cleanup_owner.sh` had not compiled its fixture
  since `5c59cea50` added the fact's refusal field; no push job ran it. It
  passes on `557061cb2` and on the `34039f0df` driver and joins push CI.
- The SoT edge gate failed on `34039f0df`: its row for the String result
  fact owner named a deleted function, and the provenance fact owner had
  no row. Both rows are fixed in `557061cb2` (80 authorities, 148 derived).
- Ownership cleanup stress, general C and LLVM and default LLVM unless a
  row says otherwise (every route's row is in `baseline.tsv`):

| Program | Before | After |
|---|---|---|
| s15 static return text, default C too | 1,096 allocations leaked | 696 |
| s16 text lanes (new with `d1701bbf3`) | 3,400 B / 600 (previous driver) | Clean; default C 4,800 B / 400 through the AST round trip |
| s17 formal lane text uses (new) | 1,500 B / 200 | 600 B / 100; default C 5,100 B / 350 |
| s18 mixed result copies (new) | Refused on all four routes | 1,574 B / 251 on all four routes, equal to native |

s17's remaining leak is a local pushed into an `Array<String>` and a local
passed to a read-only by-value String formal (work list O5). No route
reports a memory error.

## Results

Battery on `34039f0df` (`ci-push-linux` all, sanitizer jobs, bootstraps,
sweep, Platform driver shard, zone sync, preparation contract, DRV-2 pair):

| Check | Result |
|---|---|
| Codegen bootstrap | `gen2 == gen3`, 132,691 lines |
| Full driver bootstrap | `gen2 == gen3`, 244,172 lines |
| `make ci-push-linux` all | 169 of 170 steps; the preparation contract step failed on the SoT edge gate |
| Sanitizer jobs, seed-step targets, record field Array ABI | Passed |
| Platform driver shard | Passed, 285 MIR fixtures on both lanes |
| Zone sync | Passed in 105 s |
| Preparation contract | Failed: SoT edge gate (above) |
| 2,746-program sweep against `dea102758` | Default C 1,540 equal, default LLVM 1,279: `mutual_recursion_declared_result_stored_valid` went from equal to refused on both |

Battery on `557061cb2`, the published head of the code:

| Check | Result |
|---|---|
| Codegen bootstrap | `gen2 == gen3`, 132,691 lines |
| Full driver bootstrap | `gen2 == gen3`, 244,196 lines |
| `make ci-push-linux` all | All 171 steps, the replacement cleanup gate among them |
| Sanitizer jobs, seed-step targets, record field Array ABI | Passed |
| Platform driver shard | Passed, 285 MIR fixtures on both lanes |
| Zone sync, preparation contract | Passed in 143 s and 391 s |
| 2,746-program sweep | Default C 1,541 equal / 484 refused / 3 other, default LLVM 1,280 / 748 / 0: the `dea102758` counts. `mutual_recursion_declared_result_stored_valid` is equal again |

Native oracle emission did not run on either head: the battery's scratch
script for it was missing. Push CI runs it.

## DRV-2

Fixed input `3233381a…`, release drivers. Every run exits 1 at scalar CFG
readiness 26 with the same stdout as its base.

| Pair | Target | Wall time | Peak RSS (KiB) |
|---|---|---:|---:|
| `d1701bbf3` candidate against `188abd140` | C | 67.86 s (base 70.50) | 3,471,192 (base 3,470,104) |
| | LLVM | 73.95 s (base 71.41) | 3,470,680 (base 3,469,336) |
| `34039f0df` against `188abd140` | C | 65.17 s (base 64.70) | 3,469,596 (base 3,470,280) |
| | LLVM | 65.47 s (base 66.50) | 3,469,404 (base 3,470,008) |
| `557061cb2` against `188abd140`, release drivers `bc9d9b7b…` and `808d0a74…` | C | 90.36 s (base 97.04), user 86.78 s (base 91.22) | 3,468,792 (base 3,469,384) |
| | LLVM | 86.25 s (base 85.70), user 82.42 s (base 81.76) | 3,469,604 (base 3,469,304) |

The last pair ran after the battery, on a machine slower than the earlier
pairs' sessions; base and candidate ran one after the other in that
session. LLVM is 0.6% slower in wall time and 300 KiB (0.009%) larger,
within the spread between the earlier pairs; C is 6.9% faster.

Failing pushes at readiness 26, from an instrumented release driver:

| Revision | Failing pushes |
|---|---:|
| Before `d1701bbf3` ([2026-12-12 replay](2026-12-12_opaque_zone_call_carriage.md)) | 38 |
| `d1701bbf3` | 37: ten `JsonStringLiteral` pushes admitted as owned, nine mixed pushes newly refused |
| `557061cb2` | 28: the nine mixed pushes are copied again |

All 28 call a callee whose result is unproved, and every receipt names no
source. `MirObjectStringFactAtBounds` takes 12, `SelfMirDeclarationRawReturnType`
3, and 13 other callees one each. Their leaves are accumulator locals with
more than one reaching definition (`var out = ""` then Concat), Option
payloads (`UnwrapOption`), a record member, an Array element, and
recursion. Program extension admission returns 26 before it
computes local lifetimes, so the release recipes above do not reach the
fixed input yet.

## Remaining

- A mixed result still leaks the allocation of its owned paths, as it did
  before `d1701bbf3` and as native does. The
  [String return directive](../../agent_work_directives/drv2_string_result_ownership_2026-12-13.md)
  asks the producer to clone only the lending paths, so that the result is
  owned at the return; then readiness 26 can refuse every mixed push again.
  Both front ends copy literal returns that way today, not value formals
  (work list O4).
- The 28 unproved pushes need multi-definition locals, Option payload and
  record member provenance, and recursive results. Where the fixed MIR
  lacks a copy that the contract needs, the directive keeps the old input
  refused and records the missing fact; a new input needs a user decision.
