# Self-host List String loans and struct literal loans

Observed on 2026-12-08 KST in Ubuntu-C-WSL, on branch `sa-list-loans`
over `54788850c`. The driver under test (`sa8`) was built from the tree of
`631356e19`; the base driver (`int19`) from `f0dcea695`. Native means
`bin/pgy --native-pipeline` from the same tree.
[Decision](../decisions/2026-12-08_selfhost_list_string_loans_and_struct_literal_loans.md).

## Why the rules were needed

Typing List, Queue and Set arguments through the general argument loop
(G4 slice 1) let the self-host front end admit `ListGet` results. It had
no List release, so a `ListSet` or `ListRemove` after a `ListGet` left the
String in use. Probing the carriers next to it showed a second gap on the
base driver: a struct literal carried no element loan. On LLVM, where an
owned `ArraySet` and `ArrayPop` free the String, the base driver printed
freed memory:

| Probe (base `int19`) | Native | C | LLVM |
|---|---|---|---|
| `f4` struct literal field, then `ArraySet` | `5` | `5` | `Q????` |
| `f9` nested struct literal, then `ArraySet` | `5 77` | `5 77` | `77 77` |
| `g4` struct literal pushed in a `for`, then `ArraySet` | `5 77` | `5 77` | `77 77` |
| `e1` / `e2` owned elements, struct literal, then `ArraySet` / `ArrayPop` | `5 77` | `5 77` | `77 77` |
| `d1` element `let`, struct literal, then `ArraySet` | `first 77` | `first 77` | `77 77` |

C printed the native text only because its `ArraySet` does not free.

## Probe results

40 probe programs on both routes (`allprobes.sh` over `carrierprobe4`,
`carrierprobe5` and `sa-probes4` to `sa-probes7`):

| Route | Equal to native | Wrong output | Refused, native admits | Refused, native refuses too |
|---|---|---|---|---|
| Default C | 24 | 0 | 12 | 4 |
| Default LLVM | 2 | 0 | 34 (22 at `CODEGEN ERROR`) | 4 |

The 12 C refusals: `f4`, `f5`, `f9`, `g4`, `e1`, `e2`, `d1` are the struct
literal carriage (rule 6) and `l6` is rule 1 ending an unrelated loan;
`e3`, `d2` (constructor calls), `l9` and `c3` were refused by the base too.
The LLVM `CODEGEN ERROR`s are List programs the general LLVM emitter does
not lower yet.

## Corpus targets

19 programs the base refused at the front end. With `sa8` on default C:

- 14 compile and print the native output: `list_get_push`,
  `list_get_read_before_remove`, `list_get_remove_copied`,
  `list_get_set_copied`, `list_kept_after_remove_copied`,
  `list_next_iteration_outer_read_copied`, `list_read_before_set`
  (`foreach_string_borrow`); `list_forwarded_set_copied`,
  `list_loop_read_before_call_copied`, `list_reader`,
  `list_remove_in_callee_copied`, `list_set_in_callee_copied`
  (`inout_call_string_loan`); `list_get_field_then_set_copied`,
  `list_let_field_then_remove_copied` (`unknown_string_store`).
- 4 pass the front end and stop in C codegen: `calendar_working`
  (`List<T> runtime ABI fact is missing`),
  `collection_value_store_grown_landed` (`Set<T>`), and
  `list_get_pushed_then_set_copied` / `list_let_pushed_then_set_copied`
  (the scalar CFG value plan has no `List<String>` row).
- `list_let_pushed_into_owning_array` is still refused at `ArrayPush` into
  an owning `Array<String>` (`borrow_boundary_escape`), as on the base.

On LLVM all 19 stop at `CODEGEN ERROR` or the front end.

## Gate

`element_release_loan_refusal_owner.sh`: the `sa8` driver passes (22
refused, 10 neighbours equal and clean under ASan, 6 copied where taken).
The `int19` driver fails it: its MIR producer admits `struct_literal_field_set`.

## Native finding and fix

`sa-probes5/c3_array_formal_struct.pgy`: a struct literal field taken from
an `inout Array<String>` formal's element, then `ArraySet` on the formal,
then a read of the field. Native admitted it and printed `77 77` on C and
LLVM; the field read the freed String. The self-host front end refuses it
(`unproved_formal_element_use_entry`) on both drivers.

The same held for a constructor argument, `ArrayPop`, a returned struct, a
struct built from a String local, and a push into a local Array. A String
local read after the release was already refused, and an `own` formal and
an `Option` payload printed the native text. With the
[copy decision](../decisions/2026-12-08_inout_formal_element_crossing_is_copied.md)
the edited native prints `first 77` for all six on C and LLVM, and the
no-release neighbour still prints `first 2`
(`tests/ownership/inout_formal_element_store_copy_smoke.sh`). Their native
C built with `-fsanitize=address` reports heap-use-after-free for all six
on the base native and runs clean on the edited one. The other 47
probe programs give the same result on both natives. `--native-pipeline
--mir-json` over the 2,746-program sweep list gave the same MIR on both
natives for the 2,167 programs it compiles; 579 module files fail alone on
both. The native C of the canonical driver (817,633 lines) and of the
codegen seed (479,973 lines) is identical from both natives. On the edited
tree `test-transpile` (1,035), `test-semantic` (3,404), the native String
store and loan gates, `native-unsafe-negative-refusal`, gate reachability
and the production C size parity passed.

The production C size parity had pinned 1,069 C files in its clean golden
while the tree has 1,246 in its scope, on the base tree too; it is not in
CI. It now normalises the file count as it already normalised the maximum
line count.
