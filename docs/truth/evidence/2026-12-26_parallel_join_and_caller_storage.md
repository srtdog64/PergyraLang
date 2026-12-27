# Parallel joins, and records that keep a caller's Array · 2026-12-27 KST

`parallel … join` runs on the self-host routes, on C and LLVM. A record
that keeps a `ref` or `inout` Array no longer writes into the caller's
Array.
Tree: WSL `/root/d26`, 8 commits, `8d748398d` to `47007573c`, on
`9b218b26d`.

## Parallel joins

A join becomes a function that runs for one index and a function that
starts the runs and folds the results in index order. The route proves
from the MIR that the runs stay apart.
[The gate](../../../tests/self_hosted/parity/direct_mir/direct_mir_parallel_join_owner.sh)
runs 86 programs under ASan and LSan on both routes, refuses 36, and
refuses 585 changed MIR rows on each route.

A join stays as written, and refused, when its body writes a place other
than an outer Array at its own index, holds another `parallel`, or gives
a value that is not a number or a Bool.

## A record write that reached the caller

```pergya
func Put(ref xs: Array<Int>) -> Int {
    var b: Box = Box(xs, 1);
    b.xs[0] = 9;
    return b.xs[0];
}
```

After `Put(xs)` the caller read 9 on default C and LLVM and 1 on native.
Native follows three decisions here: a place
[changed through a copy](../decisions/2026-10-22_inout_place_changed_through_a_copy.md),
storage [assigned into an output](../decisions/2026-10-22_formal_storage_assigned_into_output_is_copied.md)
and an [unwritten field copy](../decisions/2026-11-12_unwritten_field_copy_is_a_copy.md).

The front end picks a compiler `Clone` for a write when another holder of
the storage is read later in the routine. It did not count the caller's
read after the return. It also lost the storage at a move of the record,
a store into a member, an Array element or an output, a call that hands
its argument back, a copy made in an earlier loop pass, and a field given
to another field of the same record.

379 small programs compare the routes with native. Native refuses 86 of
them and reads freed memory in 4, so 289 count:

| Route | Equal before | Equal now | Wrong now | Wrong before, refused now |
|---|---:|---:|---:|---:|
| Default C | 127 | 249 | 3 | 2 |
| MIR to C | 112 | 235 | 3 | 2 |
| MIR to LLVM | 112 | 235 | 3 | 2 |

The base printed a wrong value for 106, 104 and 104 of them. The rest are
refused on both drivers.

No program that was equal before changed. The two refused ones keep the
Array in a record inside an `Option`, which `Clone` cannot copy on these
routes.

[The gate](../../../tests/self_hosted/parity/ownership/caller_storage_write_owner.sh)
holds 17 of these programs and 3 controls: two must change the caller's
Array, and one gives numbers to outputs, which takes no `Clone`. It runs
them on native, default C and default LLVM, and default C once more under
ASan. The driver without the change fails it.

Five programs the general routes refused now run on a copy and print what
native prints. In four of them a name reached an Array another name had
grown; in the fifth an Array stayed in use after a record took it. Taking
the copy out of the emitted MIR brings the refusal back. A `ref` Array of
texts stored into an `inout` record now leaves 50 bytes in 4 allocations
unreleased, against 36 in 2, because the two copied texts are not freed.

A local taken from a field and put back into the same field adds no
holder, so `var rows = facts.rows; ArrayPush(rows, 1); facts.rows = rows;`
still moves the Array.

On the compiler's own source the MIR holds 1,339 `Clone` calls, 8 more
than before. Each of the 8 sits where a value and a part taken from it
are both in use. The verified MIR takes 6.57 GB, against 6.47 GB. Side
by side on one machine the new driver used 84 s of CPU and the old one
104 s, so this change did not slow it down.

## Still wrong

- A default-mode Array stored into an `inout` output stays shared with the
  caller on the self-host routes. Native copies it.
- A default-mode Array handed to an `inout` callee waits for
  [its decision](../decisions/2026-10-23_open_by_value_array_element_write_through_inout.md).
- Native reads freed memory when a record keeps a `String` read from an
  Array element and the Array then replaces that element. It happens when
  the record is made by a function or the element is read through a
  `Slice`. The self-host C route prints the right text; ASan reports the
  native one:

  ```pergya
  let row = Wrap(names[0]);
  ArraySet(names, 0, ToString(99));
  Log(row.name);
  ```

- Native prints 9 9 for the program below; `q` is a copy, so its element
  must stay 1. The self-host routes print 9 1.

  ```pergya
  var p: Array<Int> = acc.xs;
  let q: Array<Int> = acc.xs;
  acc.xs = p;
  acc.xs[0] = 9;
  Log(acc.xs[0]);
  Log(q[0]);
  ```
- A write in a routine with a `defer` is still refused when a record
  shares the Array. Native runs it.
- The self-host routes free one backing twice when a record takes a
  local's Array and the Array grows afterwards. The nightly fuzz run on
  `9b218b26d` found it (seed 20261226, case 81), and drivers from
  2026-12-09 on have it. Native prints 8:

  ```pergya
  var rows: Array<Int> = [1, 2];
  var bag: Bag = Bag(3, rows);
  ArrayPush(rows, 5);
  Log(Total(rows));
  ```

## Integration

The full run used `41de78aa5`. The published fix, `f6bd3160f`, differs from
it by one expected refusal reason in one gate. `47007573c` moves the gates
that do not need the semantic owner probe to their own CI job, because the
job with the probe had reached its 30-minute limit.

| Check | Result |
|---|---|
| Codegen bootstrap | `gen2 == gen3` at 146,223 lines |
| Full driver bootstrap | `gen2 == gen3` at 599,234 lines |
| Zone sync, preparation contract, seed-step targets, policy corpus, record field Array ABI | passed |
| Core shard | all 147 steps passed |
| Self-host shard | one of 17 steps failed: `borrow_formal_assign_child_scope_negative.pgy` is still refused with `borrow_boundary_escape`, now as `unproved_inout_copy_entry`, the reason its sibling fixtures give. With that expectation all steps passed on `47007573c` |
| Preparation shard | all steps passed on `47007573c` |
| Gates shard | one of 69 steps ran out of time beside the other jobs and passed alone |
| Focused gates under GCC's C23 default | all 48 passed |

A sweep of 2,746 programs ran with the join commits alone and with the fix.
Three programs differ on default C and one on default LLVM; every other
program keeps its class, exit status and output.
`formal_field_copy_changed_at_exit_landed_valid.pgy` was refused and runs on
both. `loan_read_after_owner_changed_invalid.pgy` and
`loan_read_in_loop_that_changes_owner_invalid.pgy` ran on default C and are
refused, as native refuses them.

`panic_stencil_alias.pgy` prints 0 on the self-host routes and panics on
native. `let b = a;` lands a copy there, so the runs of the join read and
write different storage.

Two failures outside push CI are on `9b218b26d` as well: the Platform driver
shard reports a C text difference for `nested_if_in_loop`, and the line-size
check counts 600 lines, one over its cap, in
`ast_collection_ownership_verdict_owner.pgy`. The local Platform run also
lacks the OpenSSL headers `slot_security.c` needs.
