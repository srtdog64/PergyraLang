# Slots, library builtins and operand order on the general routes · 2026-12-23 KST

The general C route runs a `Slot<T>` local. Both general routes run the short
String names, the window searches, file handles, `Now`, `Sleep`, `PI`, `E`,
`CharFromCode`, and `Abs`, `Min`, `Max` and `Clamp` over every numeric type.
General C runs the operands of every operation from left to right; before, it
left that to the C compiler. Tree: WSL `/root/d26`, `9b2ae207c`, `02563819d`, `c96742a95`, `7fbba77ea` on `1df7b6274`.
[Directive](../../agent_work_directives/builtin_calls_general_route_2026-12-23.md)

## Operand order

A program that makes each operand of one operation append to a list shows the
order. 57 such programs were written, one per operation. On the published
driver, general C built with `gcc -O0` ran 22 of them from right to left:
`+`, `==`, `!=`, `<` and `>=` on Strings, `Concat`, `StringReplace`,
`Substring`, `Split`, interpolated text, `WriteFile`, `ListSet`, an index into
a call result and others. LLVM and native ran all of them from left to right.
With the change every admitted program matches native on C, built with gcc
and with clang at `-O0`, and on LLVM.

The C of the compiler's own source grew from 30,217,044 to 30,433,612 bytes
(0.7 %).

## Native defect found on the way

Native C computed `Clamp` in 32-bit integers: `Clamp(-7.5, …)` gave -7 and
`Clamp(7000000000L, …)` gave 1589934592. Native LLVM was right. Both now
keep the type of the operands (`clamp_every_width`).

## Gates

| Gate | Programs | Without a leak | Refused |
|---|---:|---:|---:|
| `direct_mir_resource_slot_routes_owner.sh` | 5 | 5 | 3 |
| `direct_mir_library_call_owner.sh` | 12 | 7 | 1 |
| `direct_mir_numeric_operation_owner.sh` | 3 | 3 | 3 |
| `direct_mir_slice_element_write_owner.sh` | 2 | 0 | 0 |
| `direct_mir_operand_order_owner.sh` | 46 | 36 | 0 |

They run general C (`gcc -O0`) and LLVM under ASan with native's output. The
published driver fails the operand order gate.

## Two drivers over the sweep list

Every one of the 2,746 sweep programs went through both general routes before
and after.

| | C | LLVM |
|---|---:|---:|
| Slot locals: refused before, equal to native now | 48 | 0 |
| Library builtins: refused before, equal to native now | 12 | 12 |
| Slice element writes: did not link before | 4 | 0 |
| New memory error, other output or new refusal | 0 | 0 |

Of the programs native compiles and runs, general C refuses 289 and general
LLVM 287 (349 and 299 before).

## Still open

- `for i in a..b` in native code computes `b` again in every iteration.
  With an end that has an effect, the loop may not stop.
- The default C route takes the operands of `ArraySet` from right to left,
  and does not link a program that uses `Clamp`. It is the route to delete.
- A slice of `Array<Int>`, `Substring`, `StringTrim` and similar results used
  as an operand and not kept are not freed.
- The builtins over the types listed under "Not in this slice" of the
  directive.

## Integration

One battery ran on the last commit of this landing. Its record and the fixed
DRV-2 replay are in [the release deletion run](2026-12-23_compiler_without_manual_releases.md#integration).
