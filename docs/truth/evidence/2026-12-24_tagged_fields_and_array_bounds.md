# Tagged fields, array bounds and match patterns · 2026-12-24 KST

Records and cells hold tagged values, every array element access checks its
index, and `match` guards run on both general routes.
Tree: WSL `/root/d26`, the 26 commits `7aa693734` to `2d296c23c` on `21ed04f79`.
[Directive](../../agent_work_directives/tagged_fields_and_array_bounds_2026-12-24.md)

## Defects the last landing had

An index past the end of an `Array` of records was not checked when the
element was read, or one member of it, on all three self-host routes:

```
let rows: Array<Row> = [Row(1), Row(2)];
Log(rows[7].n);
```

The program printed whatever memory held there. The default C route did not
check an `Array` of `Float` or `Double` either, nor an `ArraySet` on an `Array`
of records. All of them stop with `class=out-of-bounds` now, as native does
(`560cca37b`). The gate has 16 programs, one for each element kind and access.

`Write(x, "a")` on a `Slot<Int>` passed the self-host front end. The default C
route printed the address of the text as a number, and `Write(x, 5)` on a
`Slot<String>` stopped with a memory error. Both are refused with
`call_arg_type_mismatch` now, as native refuses them (`4952709bd`).

A MIR in which a `case` row holds the text of a guard but no graph of it was
accepted, and the guard was dropped. Such a row is refused (`412266366`). No
producer writes one.

The native compiler refused some programs only because of the order of their
declarations. A method call reads the summary of its receiver, and when the
method waited for two functions that call each other, the caller's frame was
taken as incomplete for good:

```
func Outer(ref tag: Tag) -> String { return Inner(tag); }
func Inner(ref tag: Tag) -> String { return tag.Name(); }
class Tag { let label: String; func Name(self) -> String { return Even(label, 3); } }
```

`Even` and `Odd` call each other. With the callers declared last the program
compiled. The source of the driver has this shape between its compiler world
and the parser, and it stopped compiling with the native compiler after this
change only moved functions. The group closes on its own now and the callers
are evaluated again (`7aa693734`). Five programs that the old compiler refuses
run on native C and LLVM. `receiver_in_recursive_pair_invalid`, whose receiver
goes round the recursion itself, stays refused. The old and the new native
compiler give the same verdict and the same MIR for all 2,746 programs of the
sweep list. The new one compiles both entry files of the driver.

## What changed

- **Tagged values in records.** A record field holds an enum with payloads, an
  `Option` or a `Result`. An `Option` of a record or an enum works, for a
  `struct`, `class`, `object` or `tobject` alike. `Option`
  and `Result` values take the same representation and the same code as an
  enum, and 64 modules that handled them one shape at a time are
  deleted.
- **`IsNone`** runs on the default routes.
- **Bounds.** One rule checks the index of each element access.
- **Loops.** The variable of a loop takes its type from that loop's own
  iterable. A loop over an `Array<String>` literal is admitted.
- **Generic calls.** The result type follows from the arguments. The table of
  callable names carries the generic parameters, and
  `ast_expression_callable_table_owner.pgy` fills it.
- **`match`.** Guards run, and so do qualified and grouped patterns. The
  native compiler records what a guard reads.
- **Function values.** General C calls a function parameter.
- **One callee.** The checks that applied only to a program with one function
  besides `Main` are deleted, eight modules with them.
- **Cells.** A field of a cell holds a number, an enum or a record.
- **Slots.** `let x: Slot<Int> = 5`, `x = 7`, `Log(x)` and
  `pin x as v: ReadView<Int> { ... }` are written as `ClaimSlot`, `Write` and
  `Read` calls by one pass after parsing. A written value has the slot's type,
  and a slot call may stand in a `defer` body.
- **Enum variants at an `Int`.** A variant of an enum with no payloads at all is
  its ordinal as an argument, a field and a written slot value, as it was in a
  declaration. A bare variant of an enum that has a payload somewhere is
  refused with `let_type_mismatch` or `call_arg_type_mismatch`. A program that
  stores a slot in a value (`Option<Slot<Int>>`) stays as written.
- **`??`.** A right side that can print, stop or allocate runs only when the
  left side is empty.
- **Returned fields.** `return r.name` hands the text of a local record to the
  caller, and that exit releases the other fields of `r`. Other exits release
  all of `r`. A caller releases a `String` result right after it prints,
  discards or passes on that text when every return of the callee makes a new
  one.

## Gates

Each runs its programs on general C and LLVM under ASan and LSan and compares
the output with native. The last column counts altered MIRs, on two targets
each.

| Gate | Run | Without a leak | Refused | Altered MIRs refused |
|---|---:|---:|---:|---:|
| `direct_mir_cell_state_owner.sh` | 99 | 78 | 10 | 1,340 of 1,340 |
| `direct_mir_element_bounds_owner.sh` | 16 | 15 | 0 | none |
| `direct_mir_match_pattern_owner.sh` | 58 | 56 | 18 | 448 of 448 |
| `direct_mir_option_enum_owner.sh` | 44 | 10 | 1 | 400 of 400 |
| `direct_mir_option_record_owner.sh` | 42 | 9 | 1 | 740 of 740 |
| `direct_mir_moved_record_field_owner.sh` | 47 | 27 | 1 | none |
| `direct_mir_record_enum_field_owner.sh` | 18 | 13 | 1 | 140 of 140 |
| `direct_mir_rowed_wrapper_owner.sh` | 69 | 48 | 5 | 2,258 of 2,258 |
| `direct_mir_function_value_owner.sh` | 21 | 15 | 6 | none |
| `direct_mir_loop_binding_owner.sh` | 20 | 15 | 4 | none |
| `direct_mir_returning_loop_owner.sh` | 30 | 25 | 3 | 698 of 720 |
| `direct_mir_generic_instance_owner.sh` | 37 | 34 | 5 | 944 of 944 |
| `direct_mir_callable_signature_owner.sh` | 44 | 26 | 0 | 1,060 of 1,060 |
| `direct_mir_slot_shorthand_owner.sh` | 56 | 54 | 49 | none |

The 22 admitted loop MIRs give the artifact of the unaltered program.

Programs that a gate kept as a refusal and that run now, each with the output
of native:

- `match` on `Option<String>`, `Option<Bool>`, `Option<Long>`, `Option<Float>`,
  `Option<Double>`, `Result<Int, String>` and `Result<Bool, String>`, a `ref`
  wrapper parameter, a `ref String` beside it, an `Option<Long>` field.
- `storage_record_arms`. Its neighbour `binding_element_set` stays refused.
- `match_guard_enum_payload` and `match_guard_or_pattern`, which two gates kept
  as programs only native compiles.
- The altered MIR `bad-index-upper` is `past-end` now: it runs and stops with
  status 134, as native.
- 26 programs of the cell gate. `record_occupant` stays refused.
- `pin` blocks, `pin_block` and `pin_inside_for_loop` in two front-end gates.
- `coalesce_effect`: its right side `Pick()` is not called when the left side
  has a value. `fallback_record_fallback` and `fallback_defer_body` stay
  refused. So `none ?? Fallback()`, which the coalesce gate kept as a refusal
  under the name `direct_mir_option_coalesce_call_refused`, runs and prints
  native's output; its neighbour, an `Option<Int>` with a forged `Bool` right
  side, stays refused.

`payload_enum_as_int_refused` is still refused, now by the front end. A MIR
that claims a `for` over a range whose body always leaves may fall through is
still refused, now where the routine lacks a return.

Programs that native refuses and that run on the general routes:
`generic_unwrap_option_return_moves_fallback_invalid`,
`ref_view_beside_unit_variant_stored_invalid`, and the shapes `looped`,
`returned` and `stored` of the `Option<enum>` gate. The self-host front end
already admitted them. They run without a memory error. So do
`direct_ref_string_slot_invalid` and `physical_return_slot_invalid`, which
return or lend a `Slot<String>`.

## What still leaks

A text in a field of a cell, an element of an `Array` of records with a tagged
field, and a cloned record are not released. No program of the gates above
reads freed memory.

A returned field stays with its record when the field is a literal on one path
and new text on another. The rule for returned fields moves none of the 48
`return r.f` in the fixed DRV-2 input: its C and LLVM artifacts are the same
with the rule and without it. 29 of them read a record whose producer puts
borrowed or literal texts beside new ones, and such a record has no release
recipe. 17 have another use that may keep a text of the record. 2 return a
literal. In the sweep one program changes:
`string_compress_runlength` leaks 89 bytes instead of 112.

## Defects found later, open in this change

Three shapes read freed memory. `21ed04f79` has all of them, and this change
does not touch them.

- **Text of a map.** On the general routes a function that builds a
  `HashMap<String, String>`, reads a text with `MapGet` and returns it, or
  stores it in a record that leaves, releases the map first. The next change
  keeps the map.
- **`defer` and `inout`.** On the default C route
  `defer { Add(rows); }; return rows;` returns storage that `Add` may have
  moved. The next change refuses it.
- **A kept `ref` value.** On the default C route a `ref` map that a callee
  returns or stores, or an Array stored through `ArrayPush(out, Box(rows, 1))`,
  shares its buffer with the original. Growing the original frees it. The
  general routes refuse these programs, and native refuses them or copies the
  value there. The self-host producer has to land the same copy, which changes the MIR of
  admitted programs. This one stays open.

## Two drivers over the sweep list

2,746 programs on C and LLVM, against `21ed04f79`: of the 2,033 programs that
native admits, equal on C 1,572 before and 1,608 now, on LLVM 1,502 and 1,557.
On C 37 rows changed: 36 went from refused to equal. On LLVM 59 changed: 55 went
from refused to equal. The other rows, one on C and four on LLVM, were refused
by the front end and are refused by the general route now. No program was lost.

The candidate compiled its own source on general C. The driver built from that C
emits the same C again: gen2 == gen3 at 488,635 lines.

## Integration

- The first battery ran on this change without `7aa693734`. One step failed:
  the full driver bootstrap, because the native compiler refused the source of
  `driver_bootstrap_main`. The cause was the order in which it settles
  parameter flows, described above, and `7aa693734` fixes it.
- The second battery ran on `2d296c23c`. Passed: codegen bootstrap gen2 == gen3
  (136,102 lines), driver bootstrap gen2 == gen3 (488,635 lines), domain
  runtime zone sync, the preparation contract, the bootstrap policy corpus, the
  seed-step targets with the fixed-point driver, all 135 core steps, 16
  self-host steps and 68 gates steps, the Platform driver shard on C and LLVM,
  and the ownership, runtime and scalar gates run next to them, once more with
  gcc's C23 default.
- Platform `ci-linux` passed 98 of 99 steps. Step 37 compiles
  `slot_security.c`, and this machine has no OpenSSL headers; CI has them.
- Native compile of the whole driver: `driver_rung2_main` 543 s of user time,
  `driver_bootstrap_main` 583 s, 2.6 GiB each.
- Lowest free memory during the second battery: 14.2 GiB of 31 GiB.

## Fixed DRV-2

14 GiB address-space limit, 1,800 s per process, C and LLVM side by side,
nothing else running. One session, in the order of the table.

| Driver | Target | Wall time | User time | Peak RSS (KiB) | Outcome |
|---|---|---:|---:|---:|---|
| `d36b5b46…` (`2d296c23c`) | C | 2:13.65 | 129.16 s | 5,332,544 | Emits the program |
| `d36b5b46…` (`2d296c23c`) | LLVM | 2:15.69 | 127.97 s | 7,657,968 | Emits the program |
| `dea115a8…` (`1c7d88cfc`) | C | 2:01.58 | 117.44 s | 5,398,180 | Emits the program |
| `dea115a8…` (`1c7d88cfc`) | LLVM | 2:03.02 | 117.18 s | 7,505,356 | Emits the program |
| `d36b5b46…` (`2d296c23c`), again | C | 2:14.21 | 128.15 s | 5,332,308 | Emits the program |
| `d36b5b46…` (`2d296c23c`), again | LLVM | 2:14.87 | 126.99 s | 7,658,108 | Emits the program |

The new driver needs about 9% more user time on both targets, and the second
run shows the same. The cause is not measured yet: this change adds a bounds
check to every read of a record array element, and other owners changed too.
The peak is 1.2% lower on C and 2.0% higher on LLVM. The C shrank from
28,240,232 to 27,675,047 bytes (sha `f2a343b984ad64f0`) and the LLVM text from
90,482,607 to 90,002,411 bytes (sha `51b65326cbbb56f8`).
