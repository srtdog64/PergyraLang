# Receivers that change, and arguments that share storage · 2027-01-01 KST

Two rules now hold on native and self-host, on C and on LLVM:

- a class method changes its receiver only through `inout self`
  ([decision](../decisions/2026-12-29_open_class_method_changes_a_field.md));
- each argument of a call is an independent value, so storage that one
  argument shares with another and the call changes is copied first
  ([decision](../decisions/2027-01-01_storage_a_call_changes_beside_another_argument_is_copied.md)).

## What `main` got wrong before

| Program | Before | Commit |
|---|---|---|
| `self.hp = self.hp - 1` in a plain method | Accepted everywhere, and the caller saw nothing | `319b652a3`, `56d375c7f` |
| `inout self` | Native C lost the write, the native LLVM build crashed, self-host refused it | `319b652a3`, `56d375c7f`, `a94b3e76b` |
| Two copies of a class that holds an Array | Native let them share it | `b45573437` |
| An interpolated text that reads a part before a later change | Native C and LLVM printed the later value | `5a0f5e17f` |
| Two arguments of one call that share an Array | Each read the other's change, on all four legs | `9a80e9a5e` |
| A method parameter named like a field | Default C read the field | `8812db4d7` |
| `let x = loopvar`, or a write to `rows[i].field` | The default routes refused it | `4ebed841d`, `141b6fd32` |
| `R(Ok(3), Ok("a"))` | Native C did not compile it | `1de7e5137` |

## Runs on the candidate

The battery, the sanitizer jobs and the backend comparison ran on
`9a80e9a5e`. They found what the second table lists. The full bootstrap ran
again on `16190b6b5`, and every failed step ran again on `7a2c9e548`, which
changes the native checker only.

| Check | Result |
|---|---|
| Full driver bootstrap | The native oracle, the seed, the join and the corpus passed; gen2 equals gen3 (649,859 lines) |
| `ci-push-linux`, all four shards | 243 steps, 8 failed: two on a defect of this change, four on an old expectation (next table), and two on their time limit beside the other shards. `main` needs as long for the same two compiles. All eight pass when run again. |
| Sanitizer jobs | leak, copy, bare, inout, emitted C and ASan groups passed |
| Backend comparison | 1,102 of 1,102 cases |
| Compile memory gate | 792,348 KiB of 819,200 (778,308 before) |
| Sweep of 2,742 programs against `084cdb4a9` | 34 results changed. Newly running programs give native's output; newly refused ones change `self` without `inout self`, or are refused by native too. |
| Fixtures outside the sweep | 3,678 programs on both default routes: 40 run now and 9 are refused now. The 9 are fixtures of the two rules that must be refused. |

| Found by the battery | Cause | Fix |
|---|---|---|
| `hp = Hp(99)` in a method was refused | The vessel copy was put on the place instead of the value. `self.hp = Hp(99)` had the same defect on `main`. | `9b1eed64f` |
| A `let` initializer without its declaration passed as a new collection | The rule for `MapNew()` in other places did not know that the call belongs to a binding. | `7a2c9e548` |
| Programs that change a copied map, a channel in a record field | The gates expected a refusal that is gone or has another name. The nine map programs give the right values on four legs. | `dd6c714c9`, `9381c6e7d`, `16190b6b5` |

Two of my own runs filled the memory of WSL on this day, at 04:10 and at
12:01. Each one ended the jobs beside it. The comparison scripts now cap the
memory of the compiler and of every program they start.

## Found and left open

- Native C reads freed memory when a method returns a record that holds an
  Array and the caller grows it.
- Native keeps the address of a container inside an array element while the
  same call grows that array.
- Native reads freed storage in
  `tests/self_hosted/parity/fixture/deferred_change/` (`later_swap`,
  `stored_in_out_after_exit`) and in
  `stale_storage_access/slice_text_call_then_set.pgy`. The default routes
  refuse all three.
- A value that a callee stores into an `inout` place still shares storage
  with its source when the source grows afterwards. All legs refuse it.
- Native C cannot compile a type named `Floor`, `Round`, `Exp`, `Log2`,
  `Measure`, `Random`, `H` or `FILE`, and the default routes refuse the first
  four and `Random`.
- Compiler copies handed to a callee or kept in a record are not released.
