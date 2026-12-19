# Array<String> rebind after an empty-literal birth · 2026-12-19 KST

Finding 1 of the [composed ownership fuzz record](2026-12-19_composed_ownership_fuzz.md),
on top of `199a433cd`. The native compiler was at that commit plus this
change; the self-host driver was `/root/sweep/driver_g4` with its machine
manifest. gcc 13.3.0 and LLVM 18 in WSL Ubuntu 24.04.

## Cause

```
var names: Array<String> = [];
if StringLength("x1") % 2 == 0 { ArrayPush(names, Concat("p", "2")); }
names = ["q"];
```

- Under a branch or loop, `names = ["q"]` lowers to an SSA DEF of
  `names`. `mir_validate_collection_ownership_transitions` took every DEF
  of an empty-literal binding for its birth, so the rebind failed with
  `stage=invalid-empty-birth` on native C and LLVM.
- In straight-line code the rebind is a `MIR_INST_ASSIGN` with no binding
  identity, so the validator never saw it. The semantic fact was
  birth-scoped: after `names = ["q"]` the owned element premise of the `[]`
  birth still held, and `ArraySet` or `ArrayPop` on the rebound value
  freed the literal `"q"` (`free(): invalid pointer` on the base compiler).

## Change

- `semantic_collection_ownership_rebind_binding`
  (`collection_ownership_fact.c`, called from `type_check_assignment`):
  a plain `=` to an empty-literal binding re-derives its premise. `[]`
  restores it with no dependency; any other value revokes it.
- `mir_collection_rebind_source` / `mir_collection_rebind_apply`
  (`mir_branch_collection_transitions.c`): the transition check reads the
  same statement, as a DEF or an ASSIGN, as a rebind. `[]` goes to EMPTY,
  any other value to a new REBOUND state that admits pushes and shallow
  mutations only. A rebind instruction that does not carry its statement's
  own target and value, a source id that differs, a compound operator, a
  declaration flag or a collection receipt fails with
  `stage=invalid-rebind`. Any other DEF still has to be an exact birth.
- The abandoned value is not released. A binding with a second definition
  gets no synthesized deep drop, so these programs leak the first
  generation and never free a value twice.

## Runs

| Program | Base | Patched |
|---|---|---|
| Finding 1 (branch push, `names = ["q"]`) | MIR `invalid-empty-birth` | `1` on native C and LLVM, ASan+UBSan clean, leak 43 B |
| Same with `names = Names()` / `ArrayPush(names, "p")` | MIR `invalid-empty-birth` | `1`, clean |
| Straight-line rebind to `["q"]`, then `ArraySet` | `free(): invalid pointer` | `s4`, clean |
| Straight-line rebind to `["q"]`, then `ArrayPop` | `free(): invalid pointer` | `0`, clean |
| Rebind to `["q"]` in one branch, push in the other, then `ArraySet` | MIR `invalid-empty-birth` | `s4`, clean |
| Branch push, rebind to `[]`, owned push, `ArraySet`, deep drop | MIR `invalid-empty-birth` | `s4`, clean, leak 35 B (first generation) |
| Rebind to `["q"]`, then `ArrayDropOwnedStrings` | refused at 0:0 (`not an owned String allocation`) | refused at the call: `a shallow mutation or a rebind withdrew its owned String-element premise` |
| Branch push, rebind to `Names()`, then `ArrayDropOwnedStrings` | MIR `invalid-empty-birth` | same semantic refusal |

Gates (WSL, `/root/sess-rebind`):

| Gate | Result | Time |
|---|---|---|
| `make CC=gcc -j4 pgy` | pass | |
| `make CC=gcc -j4 test-semantic` | 3404 passed, 0 failed | 64 s |
| `make test-mir` (driver set) | 759 passed, 0 failed; all smokes pass, including the new rebind smoke | 817 s |
| Fuzz seeds 1, 42, 1001 (count 12, baseline) | pass, baseline matches | 69 to 109 s |
| Fuzz seed 16 (count 60) | pass; refused native C 4, LLVM 4, default C 8, default LLVM 18 | 264 s |
| Fuzz seed 17 (count 60) | pass; refused 9 / 9 / 6 / 17 | 187 s |
| Fuzz seed 19 (count 60) | pass; refused 11 / 11 / 16 / 26 | 217 s |

Over the 216 generated cases of those six seeds, native C admission
differs from the base in two cases: seed 16 case 17 and seed 19 case 39,
which failed MIR validation and now compile and match the oracle. Seed 17
case 38 failed MIR validation on the base and is now refused by the front
end (`AddName(n6, "x2"); n6 = Names(5);` in a loop: the inout call in the
second round needs owned elements). No case the base admitted is refused.

The unit test forges the rebind DEF (declaration flag, source id, swapped
operands, kind) and gets `stage=invalid-rebind`; a forged second birth at
the rebind site gets `stage=invalid-empty-birth`; an owned pop published
after a rebind, with its MIR receipt, gets `stage=invalid-state-transition`.

## Open

- A rebind to a call result, then an inout call that needs owned
  elements, is now refused where the base admitted it through the stale
  premise: `n = Names(5); AddName(n, "x");` in straight-line code. Keeping
  a premise that depends on the call needs every consumer of an
  empty-literal fact to read a dependency (about ten in `src/semantic`)
  and a MIR rebind state that carries it.
- An owned-literal birth has the same birth-scoped premise and is not
  changed here. `var names = [Concat("a", "b")]`, a rebind to `["q"]`
  under a branch, then `ArraySet`; or a straight-line rebind, then
  `ArrayDropOwnedStrings`: both compile and crash on the base and patched
  compilers. A `Clone`, `MapKeys` or binding origin is likely the same.
- An empty-literal birth inside a loop body that is rebound in the same
  body still fails with `stage=invalid-empty-birth` (state 33).
- The self-host driver still refuses finding 1 on C and LLVM (`receipt
  identity did not attach exactly once`); this change is native only.
