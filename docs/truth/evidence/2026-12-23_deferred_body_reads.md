# What a deferred body reads · 2026-12-23 KST

Both general routes run a `defer` whose body reads locals; they refused every
such program before. The source checks now refuse a deferred read of storage
that a later statement released. Tree: WSL `/root/d26`, `19f6e6ed7` on `1df7b6274`.
[Directive](../../agent_work_directives/deferred_body_reads_2026-12-23.md)

## Freed storage read on `main`

The source checks judged a read in a deferred body at the place it is
written. The default C route at `4be9fb6f0` therefore compiled these, and
AddressSanitizer reported a heap-use-after-free in each:

| Program | What ends the storage after the defer |
|---|---|
| `map_value`, `map_joined` | `MapSet` replaces the value the text came from |
| `map_remove` | `MapRemove` drops it |
| `map_callee` | an `inout` callee replaces it |
| `own_int_dropped` | an `own` parameter drops the `Array<Int>` |

Three programs over an `Array<String>` were refused there only because the
body could not read a local. With such reads and without the new checks,
`array_result_owned_element_defer_mutable_reassign_invalid` reads freed text,
and `array_result_owned_element_defer_after_drop_invalid` and
`array_result_owned_element_inner_defer_then_drop_invalid` index an emptied
Array and stop with status 134. The source checks now refuse all eight on
every route. The native compiler refuses the Array programs and still runs
the four map programs, which print freed bytes there.

## Gate

`direct_mir_deferred_read_owner.sh` runs 32 programs on general C and LLVM
under ASan and LSan, 23 of them without a leak, and refuses 21.
The leaks are text and Arrays a local is bound to again, literal elements,
and releases withheld without a proof, as in programs without a defer.

`direct_mir_general_route_defer_owner.sh` pinned two safe programs as
refused: one whose body reads locals and one whose body reads a String
parameter. Both now run under ASan with leak detection and print what native
prints. A body that assigns a local takes their place among the refusals.

## Two drivers over the sweep list

On general C and on LLVM, five programs that were refused run now, four of
them without a leak. Nothing else changed.

## Still open

- An assignment, `ArrayDropOwnedStrings`, a record member or a map read in the
  body, and an Array passed whole to a routine.
- A text loan that an earlier returning branch released is refused after that
  branch, with or without a defer (`early_return_safe`).
- The native compiler admits deferred reads of map and list values that a
  later statement replaces.

## Integration

One battery ran on the last commit of this landing. Its record and the fixed
DRV-2 replay are in [the release deletion run](2026-12-23_compiler_without_manual_releases.md#integration).
