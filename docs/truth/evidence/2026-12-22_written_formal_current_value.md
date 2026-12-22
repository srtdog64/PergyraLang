# Written by-value formals read their current value · 2026-12-22 KST

The general C and LLVM routes read a by-value formal the routine had
written as if it had not been. `pair.left = pair.left + by; pair.right =
pair.left;` stored the caller's `left` in `right`, and `while pair.left <
by { pair.left = pair.left + 4; }` never ended. No diagnostic was given.
Both targets agreed, so comparing them did not show it. Tree: WSL
`/root/d26`, `4ff49282f` on `21e1ce4a3`.
[Directive](../../agent_work_directives/written_formal_current_value_2026-12-22.md)

## How it was found

A draft that lets the fixed DRV-2 input through the general route emitted a
compiler. Its tokens, AST and DIR matched the reference build of the same
program. Its MIR did not: the routine that appends an instruction pushes to
a by-value record formal and then reads the length of the array it grew.

## Change

- The leaf of any formal selects the local that holds the formal's current
  value, when the routine has one. Before, only an `inout` formal's did.
- A field write has that local as its base. The branch that accepted the
  formal itself is deleted.
- The owners that ask which formal a node names find it by the local's
  identity: collection member moves and restores, and the record sharing
  guard.
- A formal the routine binds again is no read-only formal. Its reads name
  the local now, so the proof would have missed that the local was stored
  elsewhere, and the caller would have freed it as well.
- A subject receiver is the exception. Its local is a copy of the pointer to
  the cell, and the value stays in the cell, so its leaf keeps naming the
  formal.

## Gate

`direct_mir_formal_current_value_owner.sh` (new, in `ci-push-linux`) runs ten
programs on general C and LLVM under ASan, nine of them with leak
detection. Two more rebind an Array formal and may be refused, but may not
print the old value. A write whose MIR names another formal's local is
refused. The `21e1ce4a3` driver fails the first program.

## Shapes against native

Two scratch generators write one routine that writes a formal and then uses
it: ten ways to write it, six ways to use it, over `Array<Int>`,
`Array<String>` and two records that hold one. Native output is the oracle;
the general C runs under ASan.

| Programs native admits | Driver | Native's output | Other output | Memory error | Refused |
|---|---|---:|---:|---:|---:|
| 354 whose callee copies | `21e1ce4a3` | 123 | 38 | 2 | 191 |
| 354 whose callee copies | this change | 161 | 0 | 0 | 193 |
| 232 whose callee grows its argument | both | 0 | 0 | 0 | 232 |

The two more refused programs return an Array formal rebound in a branch.
They printed the caller's Array before; the result has no release proof yet.
The LLVM counts of the first row are the same with this change.

Of 300 random programs (seed 4) the two drivers run and refuse the same
ones. One reads an Array after another name grew it, on both, which is the
[open defect](2026-12-22_held_storage_release.md#still-open) of the last
record. The 62 gates that run emitted programs under a sanitizer pass.

## Fixed DRV-2

14 GiB address-space limit, 1,800 s per process, one run each, C and LLVM
side by side, nothing else running.

| Driver | Target | Wall time | User time | Peak RSS (KiB) | Outcome |
|---|---|---:|---:|---:|---|
| `61a93fed…` (`4ff49282f`) | C | 1:59.45 | 114.78 s | 4,209,948 | Owned-local lifetime, cell Clone loan |
| `61a93fed…` (`4ff49282f`) | LLVM | 1:59.54 | 114.94 s | 4,210,884 | Owned-local lifetime, cell Clone loan |

The input stops at the refusal it stopped at
[before](2026-12-22_held_storage_release.md#fixed-drv-2). Times come from
separate sessions of the same machine, so they are not a comparison.

## Integration

Battery on `4ff49282f`, the CI shards side by side, each in its own tree. This
machine has no Rocq (`PGY_ALLOW_MISSING_COQ=1`) and no OpenSSL headers.
An earlier candidate failed the core target: `role_override_mir_replacement.sh`
read a subject receiver from its local. Only the MIR the native compiler
writes gives that store a result, so the public-route sweeps had not shown
it. The receiver rule above came from that run.

- Passed: codegen bootstrap gen2 == gen3 (134,272 lines), driver bootstrap
  gen2 == gen3 (248,900 lines), domain runtime zone sync, the preparation
  contract, the bootstrap policy corpus, the seed step targets, the core
  shard (119 steps, with the new gate), the self-host shard (16), the gates
  shard (54), the Platform driver shard on C and LLVM, and eleven
  ownership, runtime and scalar gates run next to them. No step needed a
  second run.
- Platform `ci-linux` passed 98 of 99 steps. The other one compiles
  `slot_security.c`, which needs the OpenSSL headers.
- Sweep of 2,746 programs against the `21e1ce4a3` rows: C 2,033
  native-admitted, 1,551 equal, 3 wrong, 93 refused on both; LLVM 1,298
  equal, 354 refused on both. No program changed.
- The first battery also stopped two gates at their own time limits while
  another build ran beside it. Both passed alone (94 s and 248 s) and in the
  second battery.
