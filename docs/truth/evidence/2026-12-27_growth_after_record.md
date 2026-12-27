# Arrays that grow after a record took them · 2026-12-28 KST

The self-host routes no longer free one backing twice when a record takes a
local's Array and the Array grows afterwards. A record that takes an outer
Array on each pass of a loop now runs.
Tree: WSL `/root/d26`, commits `02d8034ef` to `7cb4c9d7f` on `1680b0b98`.

## The defect

The nightly fuzz run on `9b218b26d` failed on LLVM with seed 20261226, case
81. C and LLVM both free the old backing twice for this program, and native
prints 8:

```pergya
var rows: Array<Int> = [1, 2];
var bag: Bag = Bag(3, rows);
ArrayPush(rows, 5);
Log(Total(rows));
```

A record that takes a local's Array becomes its release owner. The push
moved the backing and freed the old one, and the record freed it again at
the exit. With a `HashMap` in place of the Array the program read freed
memory.

The growth analysis did not look at order. It took `bag` for a place that
names the new backing, because `bag` takes `rows` somewhere in the routine.

## The rule

Each edge of the holder graph keeps the positions that make it
([order](../../../src/self_hosted/compiler/owned_storage_order_owner.pgy)).
A place that takes the grown value names the new backing in two cases:

- every path from the growth to the exit takes the value again;
- no take can run before the growth, unless the grown local got a value of
  its own in between.

Any other place is stale and releases nothing. The local it took from keeps
its own release when that local names the new backing. When it does not, a
call result that names the new backing takes the release over, as in
`let fuller = Put(bag, 5);` with a `Put` that pushes and returns its record.
An edge without a position keeps the earlier rule.

A record that takes the same outer local on each pass of a loop was
refused. It now releases nothing either, like a record that shares its part
with another owner, and the local is released once at the exit.

## What ran

- [The gate](../../../tests/self_hosted/parity/direct_mir/direct_mir_stale_storage_access_owner.sh)
  has 15 new programs. All 63 admitted programs run under ASan on C and
  LLVM.
- 400 random programs that capture, grow, renew and loop over one Array ran
  on C under ASan and LSan. The driver of `1680b0b98` frees twice in 62 of
  them and refuses 6, the new driver neither. No program
  leaks more than before and 13 leak less.
  Another 1,400 programs show no memory error and no refusal by the route.
- 320 programs mix how a record is built, how a call grows its Array and what
  the caller does next, for `Int` and `String` elements. All print what native
  prints without a memory error. The driver of `1680b0b98` refuses 44 of them
  and leaks in 159. The new driver refuses none and leaks in 164. The 5 more
  are among the 44, and no other program leaks more than before.
- Fuzz seeds 20261226 to 20261229 pass with 120 cases each.
- With `02d8034ef`, general C of `src/self_hosted/codegen/main.pgy` takes
  20.3 s of CPU time and 3.2 GiB, against 21.0 s and 3.2 GiB before. The
  output loses one release, of a `found` Array in `ParallelSurfaceCallablesOf`.

## The weekly platform gates

Three gates that only the weekly platform run reaches failed on `1680b0b98`.

- The driver shard compared the C of the source path with the C the round
  trip writes for the same MIR. The source path now gives a program of Int
  and Bool values to the general C emitter, so `nested_if_in_loop` differed.
  The gate now accepts the text of the emitter that ran, compiles the source
  C and compares its output with native. The driver the LLVM leg builds takes
  no backend request, so there the installed driver writes the text to compare.
- `ast_collection_ownership_verdict_owner.pgy` had 600 lines against a cap of
  599. An unused import is gone.
- `hashmap_runtime_owner.sh` builds a program from one owner alone. Since
  `532d83915` that owner called a function of a module it did not import, and
  so did the C slice owner. Both imports are there now.

The C of the driver is the same with and without the two import changes.

## Still open

- A record that is stale also stops releasing its other parts.
  `Named(Concat("x", ToString(4)), rows)` followed by a push leaks the 3
  bytes of its text.

- Native refuses this valid routine with "A String borrowed from an aggregate
  field has no current read-order proof", though `marks` holds only Int
  values. It runs with a `while` loop, or with the element read into a local
  first. The growth owner uses `while` for this reason.

```pergya
func Walk(inout rows: Rows, row: Int) -> Int {
    var starts: Array<Int> = [];
    ArrayPush(starts, rows.marks[row]);
    var total: Int = 0;
    for start in starts { total = total + start; }
    Grow(rows, 9);
    return total;
}
```

## Integration

Up to `acf012fd0`, before the two native commits:

- The codegen bootstrap reached `gen2 == gen3` at 146,223 lines.
- The sweep of 2,746 programs gave the same result as `41de78aa5` for every
  program on C and on LLVM.
- 66 of the 69 gates steps passed. The other three ran out of time beside
  other jobs and passed on `7cb4c9d7f`.

`31cfffb9a` and `7cb4c9d7f` remove two memory errors of the native compiler
([both](../../audits/random_program_weak_points_2026-12-28.md)). On
`7cb4c9d7f`:

- The full driver bootstrap reached `gen2 == gen3` at 599,897 lines. Zone
  sync, the preparation contract, the seed-step targets and the record field
  ABI gate passed.
- The self-host shard (7 steps), the preparation shard (12 steps) and the
  Platform driver shard on C and LLVM passed.
- 145 of the 147 core steps passed. The collection replacement gate (60 s)
  and the owned String reachability gate (300 s) ran out of time beside the
  other checks. Both passed alone with the same limits.
