# Channels and parallel blocks · 2026-12-24 KST

Channel programs and `parallel` blocks compile on the self-host routes, on C
and LLVM. The channel runtime no longer loses a message that arrives while a
timed receive has the lock open.
Tree: WSL `/root/d26`, the 10 commits `73802bfc0` to `dd8683aeb` on `3744cc93f`.
[Directive](../../agent_work_directives/channels_and_parallel_2026-12-24.md)

## Defects in the shared runtime

`RecvTimeout` lets the task pool do one step before it waits, with the channel
unlocked. A send in that moment signalled nobody. The receive then waited for
its whole timeout and failed with the message in the buffer. A producer and a
consumer in two arms hit this in about one of ten runs. Native programs use the
same header. The receive now looks at the channel again after the step
(`1b893a50a`).

`SendTimeout` and `RecvTimeout` also failed when the deadline passed just as the
other side made room or sent. They take the place or the message now.
`tests/runtime/channel_timeout_wakeup_smoke.sh` replaces the two unlocked
moments with hooks: the old runtime fails after 10 s with "message between the
locks", the new one passes in 0.4 s, and it is clean under ASan and UBSan.

A `String` receive without a message returned a null pointer, which `Log` then
read. It returns an empty text now (`73802bfc0`).

## What changed

- **Channels.** `ch <- v`, `<- ch` and `select` become calls of the channel
  operations in the self-host front end. A channel is one immutable local; it is
  not copied, returned, stored or passed on. The general routes release it at
  each exit with the texts still in it. Native never releases it.
- **`parallel` blocks.** Each arm becomes a function behind the declaration that
  holds the block, and the block becomes one call that runs the arms on the
  worker pool. The names an arm uses become its parameters: numbers and texts by
  value or through the caller's storage, and records, channels, slots, subjects
  and zones by reference.
- **What two arms may share.** Two arms may not touch one place when one of them
  writes it, except a number, which the other arm reads as it was before the
  block. Two parameters of one subject or record type may name one object, so an
  arm that changes one keeps the other arms from the other. The route proves
  this again from the MIR.
- **Subjects lent by `ref`.** A `ref` parameter of a subject or vessel type is
  admitted on the general routes when the callee only reads it, through every
  method it calls.
- **The tree of a join.** `parallel (i in 0..3) join with all { … }` printed the
  same tree as a block with one arm, on native and on self-host. The header is
  in the tree now, and the join form keeps its refusal.

A block stays as written, and refused with `statement_native_pipeline_only`,
when it captures an Array or a collection, writes an enum, returns, holds a
nested block, or uses a `let` whose type is not known before lowering.

## Gates

Each runs its programs on general C and LLVM under ASan and LSan, compares the
output with native, and gives the route MIR with forged rows.

| Gate | Run | Without a leak | Refused | Forged runs refused |
|---|---:|---:|---:|---:|
| `direct_mir_channel_owner.sh` | 49 | 47 | 20 | 988 of 988 |
| `direct_mir_parallel_block_owner.sh` | 78 | 63 | 41 | 1,246 of 1,246 |

All 127 programs also print the same with one worker and with three.
ThreadSanitizer reports nothing on the C of all 127.

Of the 41 programs in the tree that use a channel and that native accepts, 21
are equal on both targets when `parallel` is left out, and 20 of the 30 that
hold a `parallel` block are. The rest need: disjoint Slice halves (3),
`with slot` (2), `DeviceSlot` (2), a captured `Future` (1), a lambda (1).

The parser surface gate and the diagnostic position gate had plain `parallel`
blocks as their refused statement. They use the join form, a block that writes
an enum and a block that captures a `let` of unknown type now.

## Where self-host and native differ

- `examples/channel_parallel.pgy` prints 77 on self-host. Native C never ends:
  a `parallel` with two statements and no braces loses the first one, so nothing
  sends. Native LLVM prints 77.
- `defer { Log(ChannelLength(ch)); }; ch <- 1;` prints 1 on self-host and on
  native LLVM, and 0 on native C.
- Native C fails to compile a nested `parallel` block, a `return` in an arm, a
  subject parameter used in an arm, and two channel locals of one name in two
  branches.
- Native refuses a push into an Array that the arm itself declares. Self-host
  admits it, because no other arm can name that Array.
- Native lets two arms change one subject through two parameters. Self-host
  refuses it.

## What still leaks

17 of the 127 programs leave memory, 3 to 1,325 bytes each, and none reads
freed memory. Three shapes cause it:

- a text an arm writes through the caller's storage: the caller cannot tell which
  text it holds after the block, so it frees none (13 programs);
- a text in a slot or in a subject field, as before this change;
- a received text pushed into an Array with `ArrayPush`, or held by an
  `Option<String>` local.

## Two drivers over the sweep list

2,746 programs on C and LLVM, against `3744cc93f`: of the 2,033 programs that
native admits, equal on C 1,616 before and 1,657 now, on LLVM 1,563 and 1,604.
On C 43 rows changed: 41 went from refused to equal, and two that the front end
refused are refused by the general route now. On LLVM the same 41 went from
refused to equal. No program was lost.

The candidate compiled its own source on general C. The driver built from that C
emits the same C again: gen2 == gen3 at 563,930 lines (555,549 at `3744cc93f`).

## Integration

- The battery ran on `dd8683aeb`. Passed: codegen bootstrap gen2 == gen3 (138,654
  lines), driver bootstrap gen2 == gen3 (563,930 lines), domain runtime zone
  sync, the preparation contract, the bootstrap policy corpus, the seed-step
  targets with the fixed-point driver, 143 core steps, 16 self-host steps, 67 of
  68 gates steps, the Platform driver shard, and the ownership, runtime and
  scalar gates run next to them, once more with gcc's C23 default.
- Gates step 7 (`effect_builtin_normalized_owner`) passed its limit of 240 s while
  other jobs shared the machine. Alone on the same commit it takes 177 s and
  passes.
- 98 of 99 steps of Platform `ci-linux` passed. Step 37 compiles
  `slot_security.c`, and this machine has no OpenSSL headers; CI has them.
- Before the battery: the installed-driver gate, the parallel runtime targets and
  the native LLVM smoke passed. 1,667 fixture programs of 40 gates leave the same
  memory as before.
- Native compile of the whole driver: `driver_rung2_main` 789 s of user time,
  `driver_bootstrap_main` 818 s, 2.7 GiB each, on a loaded machine.
- Lowest free memory during the battery: 11.9 GiB of 31 GiB.

## Fixed DRV-2

The release driver `876a24ad…` reads the fixed input and emits both programs, C
in 36.77 s and LLVM in 38.01 s of user time, side by side. The driver of
`3744cc93f` took 39.24 and 40.07 s in the same session. The two C texts are the
same file and so are the two LLVM texts, so the change adds nothing to what the
fixed input compiles to.
