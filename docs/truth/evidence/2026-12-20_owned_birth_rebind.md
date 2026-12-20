# Array<String> rebind after an owned birth · 2026-12-20 KST

The second open item of the
[empty-birth rebind record](2026-12-19_empty_collection_rebind.md), on top
of `bffe12ea7`. Native compiler only. gcc 13.3.0 and LLVM 18 in WSL
Ubuntu 24.04, tree `/root/ts4`.

## Cause

```
var names: Array<String> = [Concat("a", "b")];
names = ["q"];
ArraySet(names, 0, Concat("s", "4"));
```

- The semantic fact of a binding born from an owned literal, `Clone`,
  `MapKeys`, a call result or a moved binding described its birth value.
  `semantic_collection_ownership_rebind_binding` changed it only for an
  empty-literal birth, so after `names = ["q"]` the owned element premise
  still held.
- An owned `ArraySet`, `ArrayPop` or `ArrayDropOwnedStrings` on the
  rebound value then freed the literal `"q"`: `free(): invalid pointer`
  or a segfault in `pgy_array_set_owned_String` /
  `pgy_array_drop_owned_String`, on native C and LLVM.
- The MIR owned-local transition view had no operation for a plain `=`,
  so a forged owned operation after a rebind validated.

## Change

- `PgyCollectionOwnershipFact.rebound` (`collection_ownership_fact.h`):
  set on the current path by a plain `=` to a binding whose birth is not
  `[]`, cleared by a new birth. The resource-flow snapshots carry it:
  captured and restored with the other Array storage path state, joined
  with OR at a merge, compared at a loop head.
- While it is set, owned replacement, owned pop and deep drop are refused
  and name the rebind; so are a move out of the binding, an owned-element
  argument and a returned-elements premise. Reads, pushes, shallow
  mutations and inout calls compile.
- The flag looks at the assigned value in one case. A builtin `Clone`
  assigned over a value that is live on the current path (neither dropped
  nor moved there) clears it: Clone copies every element
  (`PGY_ARRAY_COPY_VALUE`), so the owned premise of the birth holds for
  the new value. Any other value sets it, so an owned set after
  `names = [Concat("c", "d")]` is refused.
- `collection_owned_local_transition_owner.c`: REBIND and CLONE_REBIND
  operations and a REBOUND state. REBOUND admits an owned push and a
  rebirth. A set, pop, drop or move from it fails. CLONE_REBIND leaves the
  binding OWNED when every path holds a live value (OWNED or REBOUND) and
  REBOUND otherwise. HIR and MIR publish one of the two for every tracked
  binding, in both statement forms (the straight-line ASSIGN and the DEF
  under a branch); `pgy_collection_rebind_value_is_fresh_clone` reads the
  value from the call's semantic annotations for both. A rebind whose
  instruction does not carry its statement's own target and value fails
  as `owned-rebind-shape`.
- `semantic_collection_admit_owned_string_drop` checks escaped storage
  before the rebind, so a rebind to a stored field followed by a deep drop
  still reports the field storage.
- The abandoned value is still not released (the same leak as the
  empty-birth rebind). The transition owner does not mark it as a prior
  live allocation, so a Clone over a rebound value can be dropped.

## Runs

These runs are of the first version, before the Clone exception and the
check order (both came from the integration run below). Thirty-one
scratch programs, each built with the base and the patched compiler on
native C and LLVM (`--native-pipeline`):

| Programs | Base | Patched |
|---|---|---|
| Owned-literal birth, rebind to `["q"]`, then owned `ArraySet` / `ArrayPop` / `ArrayDropOwnedStrings` (straight line, under a branch, in a loop) | crash on C and LLVM | refused, naming the rebind |
| `Clone` birth or a moved binding, rebind, deep drop | crash | refused |
| Rebind, then an inout callee that sets an element | crash | `z9` |
| Rebind to `["q"]`, then a move into another binding | exit 1 | refused |
| Rebind, then read, push, shallow push; an owned set or drop before the rebind; a birth in each loop pass; a struct holding the rebound value; `MapKeys` birth with its drop | run | same output |
| Rebind to an owned literal, then owned `ArraySet` | `s4` | refused (the value is not a Clone) |

| Gate | Result | Time |
|---|---|---|
| `bin/test_mir` | 760 passed, 0 failed (case 11 forges an owned set, set under a branch and drop after the rebind, and a rebind shape) | |
| `make native-owned-collection-rebind-test-smoke` (new) | pass; with the base compiler it fails at the inout program, which crashes | 140 s |
| `make native-empty-collection-rebind-test-smoke` | pass | 7 s |
| `make self-host-compiler` (codegen seed, then the Pergyra-built DRV-2 driver) | pass | 1239 s |
| `make fuzz-backend-parity-matrix-test-smoke` (seeds 1, 42, 1001) | baseline matches | 104 s |
| Fuzz seed 13, 60 cases, all legs | pass | 131 s |

Native C over the 480 generated cases of seeds 13 to 20 (60 each): the
base refuses 76, the patched compiler 79. The three new refusals (15/13,
15/30, 20/47) rebind a call-result binding to another call result and
pass it to an inout callee that pushes an owned String:
`var n7 = Names(2); n7 = Names(3); AddName(n7, "x1");`. The base ran them
correctly. Every other case has the same admission and, where admitted,
the same output.

## Integration

The first battery ran on `6d7a1e6ff`: this change as first written, the
[descriptor-read probes](2026-12-21_descriptor_read_probes_in_shared_build.md),
the CI step for the owned-collection execution gate and the
[compiler artifact decision](../decisions/2026-12-20_compiler_artifact_read_after_v1.md),
on `02799e5eb`. WSL `/root/ts4`.

| Step | Result | Time |
|---|---|---|
| Codegen bootstrap | `gen2 == gen3`, 134,265 lines | 1278 s |
| Full driver bootstrap | `gen2 == gen3`, 245,095 lines | 1798 s |
| `ci-push-linux` (all, prebuilt) | 180 of 181 steps; step 119 failed | 4862 s |
| Both sanitizer jobs, runtime clock, scalar widening | pass | |
| Seed-step targets | pass | 558 s |
| Record field Array ABI | pass | |
| Native oracle emission | 0 errors | 1005 s |
| 2,746-program sweep against the previous battery | no change on C or LLVM | 239 s |

Step 119 (`make self-host-collection-ownership-semantic-test-smoke`)
stopped in `collection_native_storage_escape_owner.sh`, twice:

1. `field_ctor_member_rebind_drop_negative` rebinds a Clone-born local to
   a stored field and deep drops it. It was refused for the rebind, and
   the gate expects the escaped-storage refusal. The drop admission now
   checks escaped storage first.
2. With that fixed, `field_ctor_branch_fresh_assign_negative`, a copied
   case the gate must admit, was refused:
   `if replace { values = Clone(seed); }` and then a deep drop. Main
   admits it. This is the Clone exception in the Change section.

After both fixes, on the same tree:

| Check | Result | Time |
|---|---|---|
| `make self-host-collection-ownership-semantic-test-smoke` | pass | 875 s |
| `make native-owned-collection-rebind-test-smoke` (12 programs run, 13 refused) | pass | 7 s |
| `make native-empty-collection-rebind-test-smoke` | pass | 4 s |
| `bin/test_mir` | 760 passed, 0 failed | 223 s |
| `make fuzz-backend-parity-matrix-test-smoke` | baseline matches | 83 s |

Scratch programs on native C and LLVM: a user function named `Clone`
assigned over an owned birth and then deep dropped is refused, and so is
a second deep drop after a Clone assigned to a dropped or moved binding.
A Clone assigned after a deep drop and then only read runs.

The second battery (`d9b4d0741`) ran these fixes on `8abd6e5f1` with a
change for rebound `Array<String>` locals on the default routes on top.
`ci-push-linux` failed 4 of 182 steps. Step 114 (`test-all`) is this
change: the Clone test read the AST inside the transition owner, and
`collection_owned_local_transition_unit` links that owner alone. The
test moved to the HIR adapter (`hir_collection_rebind_value_is_fresh_clone`),
and the unit gained seven rebind rows (36 checks, 0 failures).

The other three failures came from the rebound-local change, and so did
five sweep programs that went from refused to wrong output (C 2,
LLVM 3). It released the storage of a user call result without an
ownership row at exit (step 122 expects a refusal), which freed the
Strings another array still held in
`string_element_push_copy_landing_valid.pgy`; it dropped the refusal of
a replacement without an ownership row (step 47's forged MIR), and it
left a Clone reassignment untracked (step 120's pinned probe). That
change was left out of this landing.

The third battery ran the landed head `803a4d13c` on `8abd6e5f1`: the
second without the rebound-local change, with the moved test.

| Step | Result | Time |
|---|---|---|
| Codegen bootstrap | `gen2 == gen3`, 134,265 lines | 825 s |
| Full driver bootstrap | `gen2 == gen3`, 245,095 lines | 1371 s |
| `ci-push-linux` (all, prebuilt) | all 181 steps | 4224 s |
| Both sanitizer jobs, runtime clock, scalar widening | pass | |
| Seed-step targets | pass | 487 s |
| Record field Array ABI | pass | |
| Native oracle emission | 0 errors, 869,267 lines | 787 s |
| 2,746-program sweep against the first battery | no change on C or LLVM | 191 s |

## Open

- A rebind to a value whose elements are owned, other than a fresh
  Clone, still withdraws the premise after any birth:
  `n = Names(5); AddName(n, "x")` with an inout
  callee that pushes an owned String is refused, as it was for a `[]`
  birth. Admitting it needs the call-dependent premise named in the
  [empty-birth record](2026-12-19_empty_collection_rebind.md#open): the
  fact's returned-element source must follow the rebind's call and the
  MIR rebind must carry an owned state. V1 leaves this precision out.
- A Clone assigned after the binding was dropped or moved is read as a
  rebind, so a later deep drop is refused although the new value owns its
  elements. The transition owner keeps one disposition per binding, and a
  second retirement after a first one is a separate generation it does
  not model.
