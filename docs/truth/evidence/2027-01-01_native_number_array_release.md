# Native releases local number Arrays value by value (2027-01-01)

First landing of the
[native release plan](../../agent_work_directives/native_value_release_plan_2027-01-01.md).
It serves [V1's first condition](../decisions/2027-01-01_no_leaks_is_the_first_v1_condition.md)
on native C and LLVM, and it repairs the red CI of `98330e036`.

## Why CI was red

`self-host-fixed-point-join-linux` builds the driver with the native compiler
and runs it on the driver's own source under 14 GiB. The MIR lowering of
`let`, `for` and `match` kept its graph view in a `var` and assigned another
view to it. A `var` record owns its storage, so native copied the expression
graph of the whole program for each statement and never released the copy. The
`for` lowering held more than 4 GB of them when the limit ended the run.

Only the root changes between those views. The lowering keeps the root in an
Int and reads one stored graph. The same run now ends at 13,130,712 KB, in
101 seconds. The limit is 14,680,064 KB.

## What changed

- One plan per value decides who releases a local `Array` of numbers: what
  made it, who looks at it, where it is read last, and whether a join or a
  return takes it. The release goes on the edge after the last read. C and
  LLVM emit the same rows, and the MIR validator computes the plan again.
- A function whose result is made in it says so to its callers. They release
  what they receive.
- A deferred body is judged where the block ends, after the changes written
  below the `defer`. Before, it could read freed memory.
- A text read through a `Slice` and then kept is copied. Before, a later store
  to the element left the record with freed memory.

## Measurements

The 6,995 programs in the repository, compiled with the published native
compiler and with this one, and run under AddressSanitizer and LeakSanitizer.

| Backend | Programs whose output code changed | Leaked before | Leak after |
|---|---|---|---|
| C | 606 | 458 | 151 |
| LLVM | 606 | 540 | 151 |

No program has a new memory error. Two print something else from run to run,
with the published compiler as well
(`examples/dnd_tavern_campaign/player_main.pgy` and `parallel_join/no_nested`).
The others print what they printed before.

The [sample of 400](2027-01-01_leak_baseline.md#at-exit-over-the-corpus) with
the same native source on both sides:

| Backend | Clean before | Clean after |
|---|---|---|
| C | 205 | 240 |
| LLVM | 209 | 243 |

Peak memory of one step at 100,000 and 1,000,000 repetitions, C and LLVM alike:

| Step | Before | After |
|---|---|---|
| An `Array<Int>` local | 5, 33 MB | 2, 2 MB |
| An `Array<Int>` returned by a function | 5, 33 MB | 2, 2 MB |
| An Array local assigned again | 5, 33 MB | 2, 2 MB |

The game's `own`, `call` and `drop` cases stay at 2.3 MB from 50,000 to 750,000
rounds. `packet` puts the Array into a record and still grows, from 4.6 to
37.3 MB.

## Checks

- MIR unit tests: 836 passed. Native ownership gates: local Array release,
  deferred read copy (11 programs), unknown text store (14), refusals (34) and
  admissions (17), each on C and LLVM.
- Bootstrap: driver gen2 equals gen3 (649,865 lines), codegen gen1 equals gen2.
- The Linux battery (`make ci-push-linux`, prebuilt driver) ran its lanes side
  by side, and four steps exceeded their time limits. Run alone, all four
  pass. The closest one is the effect builtin gate: it gives one native compile
  240 seconds, and that compile takes 217 to 221 seconds here. With the
  published compiler it took 259.
- The last edit came after the battery: a view that outlives a join made the
  compiler refuse a valid program. The gates and unit tests above ran on the
  final tree.

## Found and left open

- Texts, records, `Array<String>`, Arrays of records, classes and maps keep
  the old plans. Records are where most of the remaining programs leak.
- Native emits no `Slice<Record>` as a parameter: C writes no type for it and
  LLVM refuses the slice of an Array of records.
- A `for` loop inside a deferred body fails native MIR lowering.
- The release rows are instructions in the MIR that native writes. The self-host
  driver refuses such a row in a block that returns, so it no longer compiles
  the native MIR of a program with a local number Array in straight-line code
  (`stage=return_shape`). No gate covers that pair. The next landing writes
  the plan beside the blocks.
