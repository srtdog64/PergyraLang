# Clone written in a child block on the default routes · 2026-12-21 KST

An `Array<String>` local written in a child block (a branch or a loop
body) after its birth is admitted by native. The installed driver's
default C and LLVM routes refused the next read with
`unproved_indexed_read_entry`: the self-host semantic pass gave such a
write no permission. Direct MIR also had no exit rule for a local whose
definitions meet at a join. This change admits the local when every
definition is a Clone or a fresh runtime result. Tree: WSL `/root/w12b`,
`803a4d13c` (the [rebind landing](2026-12-20_owned_birth_rebind.md)) plus
this change; native `pgy` and the driver built from it.

## Change

- Semantic definitions (`ast_collection/`): a child-block write records
  `join_previous` and leaves the binding untracked (origin, state and
  transition Unknown), as before. A Clone written there stays fresh: the
  write joins the generation it may replace (call effect owner), and on
  the path that skips it a retired binding stays retired (transition
  owner). A Clone reassignment in the birth's scope keeps its Clone row,
  as the [2026-12-07 decision](../decisions/2026-12-07_selfhost_mir_writes_compiler_copies_as_clone_calls.md)
  has it.
- Direct MIR (`direct_mir_scalar_program_array_string_cleanup_policy_owner.pgy`):
  for a local without an ownership row, a Clone counts as a fresh runtime
  result, and a join (`PhiValue`) of the local's definitions does not
  change its mode. Mode 6 then releases a value a later definition
  replaces and the one the local holds at exit, with the owned-String
  drop. A user call result, an alias or any element change still gives no
  mode, and the exit refuses without an ownership row.
- Gate `tests/self_hosted/parity/ownership/rebound_string_array_owner.sh`
  (`make self-host-rebound-string-array-test-smoke`, core push shard).

## Earlier version

A first version (`d9b4d0741`) also counted a user call result and any join
as a new descriptor whose storage the exit releases, dropped the refusal
of a replacement without an ownership row, and left a Clone reassignment
over a non-empty birth untracked. The second battery in the
[rebind record](2026-12-20_owned_birth_rebind.md#integration) found steps
47, 120 and 122 red and five sweep programs that ran with wrong output. In
`string_element_push_copy_landing_valid.pgy` the exit released `entries`
(`Names(n)`, no row) while `rows` still held its Strings; the default C
build printed freed memory. This version keeps those refusals.

## Matrix

Scratch programs with the gate's `Names`, `JoinAll` and `Take`, on native
C and both default routes. Default C and LLVM always agreed.

| Native | This change | Programs |
|---|---|---|
| admits | equal | a single definition; a Clone birth, then a Clone in a branch or a loop (read inside the loop or after it) |
| admits | refused | a user call assigned after the birth (straight, `if`, loop, read inside the loop, after an empty birth); a Clone written after a user call birth; a Clone reassignment in the birth's scope, then a read, an alias or a deep drop; a Split written in a branch; a move, `own` call or deep drop before a child-block Clone; a move or `own` call before a rebind; a Clone-push-return helper |
| refuses | refused | 15: an owned drop or set after a rebind; a move after a rebind (an alias, an `own` call, a call that returns its argument); a read after a drop, move or `own` call and a later rebind; a rebind through a helper that clones, pushes and returns; an alias in a loop; a push and a read after a call rebind |
| refuses | admitted | a push into a Clone written in a branch; the exit releases storage only |

The equal programs and the push built from the emitted C with ASan and
UBSan ran with no memory error. With leak detection on, ASan reports only
leaks.

## Runs

| Run | Result | Time |
|---|---|---|
| Driver build with the change | rc 0 | 64 s |
| The gate, this driver | pass: 3 equal, 6 refused, 14 equal or refused, 4 safe or refused | 10 s |
| The gate, base driver (main's self-host sources) | fails: default C refused `clone_in_loop_birth` | 1 s |
| `collection_replacement_cleanup_owner.sh` (step 47) | pass | 71 s |
| `direct_mir_array_string_cleanup_fact_owner.sh` (step 122) | pass | 57 s |
| `make self-host-collection-binding-move-prefix-test-smoke` (step 120) | pass | 340 s |
| The two programs with wrong output, default C and LLVM | refused | |
| Component contract and checker smokes | pass | 8 s |
| Language-word inventory render (`--check`) | no change | |

## Integration

The battery ran `57af4ae2a`, this change on `ad3f34029`. WSL
`/root/ts4`.

| Step | Result | Time |
|---|---|---|
| Codegen bootstrap | `gen2 == gen3`, 134,272 lines | 761 s |
| Full driver bootstrap | `gen2 == gen3`, 245,107 lines | 1350 s |
| `ci-push-linux` (all, prebuilt), with this gate | all 182 steps | 4189 s |
| Both sanitizer jobs, runtime clock, scalar widening | pass | |
| Seed-step targets | pass | 484 s |
| Record field Array ABI | pass | |
| Native oracle emission | 0 errors, 869,324 lines | 742 s |
| 2,746-program sweep against the previous battery | no change on C or LLVM | 191 s |

The sweep moved no program between classes: none of the 2,746 that was
refused before is admitted now. The gate's programs show what it admits.

## Left open

- A Clone reassignment in the birth's scope (`n = Clone(m)` after
  `var n = Names(1)`). The direct MIR owned flow admits one definition per
  tracked binding and refuses with `definition-count=2`
  (`direct_mir_scalar_program_owned_collection_flow_owner.pgy`). Native
  keeps such a binding owned. Falsifier: `clone_straight` in the gate.
- A user call result assigned after the birth. Its storage is fresh only
  when the callee hands over a new descriptor; the semantic pass proves
  that for a birth (`SemanticAstFreshOwnedStringArrayResultCallTarget`)
  but publishes no row for an assignment. Falsifier: `call_straight`.
- A binding moved and then rebound: MIR keeps one row per binding in its
  final state, and a Binding-origin destination requires its source row
  Retired. Falsifier: `moved_then_rebind`.
- `Grow(ns) { var out = Clone(ns); ArrayPush(out, ...); return out; }`:
  the read of its result is refused, on the base too.
- A push into a Clone written in a branch runs on the default routes and
  is refused on native (`push_after_branch_clone`).
