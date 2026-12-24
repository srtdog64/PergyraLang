# Static text, map loans and deferred changes · 2026-12-24 KST

A text a map lent keeps the map, a routine with a `defer` may change its
arrays, and the fixed DRV-2 input takes a quarter of the time.
Tree: WSL `/root/d26`, the 11 commits `b1d5bc9c9` to `57598a885` on `9642b25b1`.
[Directive](../../agent_work_directives/static_text_and_loans_2026-12-24.md)

## Defects the last landing had

On both general routes a routine that made a `HashMap<String, String>` and
returned one of its texts released the map first, and its caller read freed
memory:

```
func Find() -> String {
    var m: HashMap<String, String> = MapNew();
    MapSet(m, "k", Concat("v", "1"));
    return MapGet(m, "k");
}
```

11 of 27 ways to let such a text leave the routine did this: through a local,
a callee that returns its argument, a record field, an `inout` text, or a local
declared outside the loop that made the map. A text that a `ref` function reads
from a record or a List did the same when the caller bound it to a local and
returned it. The storage graph now follows the result of `MapGet` to the map
(`8da241e4e`). The first loan case of the new gate reads freed memory with the
published driver.

On the default C route `defer { Add(rows); }; return rows;` returned storage
that `Add` had moved. The same happened when the array left in a record, through
a callee that returns it, or through a push into an `inout` Array, and with an
Array field or a map. The front end refuses these programs now (`25eaadd51`).

The published driver needs about 9% more time for the fixed input than the one
before it, and the last record left the cause open. A sampling profile of its
C run put about 75% of the time in three functions: the operand lookup of calls
with more than two arguments, which read its table from the first row for every
node, and the array ABI facts, which compared each row with all earlier ones.
Both tables are written in order, so the lookup is a bisection and each row is
compared with the row before it (`757e774dd`). Both outputs of the fixed input
are the ones the parent commit writes.

## What changed

- **Text literals.** The literals of a general-route artifact are parts of one
  static object. Every text release skips an address inside it, so any owner
  may release a literal. A record or a routine that gives a literal on one path
  and new text on another has a release recipe now.
- **Rebound texts.** A `String` local with several definitions releases the text
  it held before each definition, and the last one at the exit.
- **`Clone(x)` reads `x`.** `return Clone(x);` of a `ref` record or collection is
  admitted when every part of the type is copied. A nested subject, a vessel or
  an enum in the type keeps the refusal.
- **`defer`.** A push, a pop or an element write on a local array was refused in
  every routine with a `defer`, even `defer { Log("bye"); }`. It is admitted when
  no other name shares the array and nothing changes it after a return.
- **Arrays of new texts.** `Append(State(Names([Concat("a", "")])))` is admitted:
  each element of the literal is a new text, so the callee may own them.

## Gates

Each runs its programs on general C and LLVM under ASan and LSan and compares
the output with native.

| Gate | Run | Without a leak | Refused |
|---|---:|---:|---:|
| `direct_mir_static_text_owner.sh` | 50 | 32 | 2 |
| `direct_mir_rebound_text_owner.sh` | 53 | 31 | 1 |
| `direct_mir_map_text_loan_owner.sh` | 59 | 19 | 2 |
| `direct_mir_clone_of_ref_owner.sh` | 29 | 7 | 5 |
| `direct_mir_deferred_change_owner.sh` | 31 | 24 | 50 |
| `direct_mir_constructor_array_input_owner.sh` | 35 | 13 | 25 |

`subject_part` and `vessel_part` of the Clone gate keep the two types whose
Clone shares storage refused.

Programs that a gate kept as a refusal and that run now:

- `text_returned` and `text_returned_named` of the store gate return a literal
  through an `inout` place. `lent_*` and `new_twice_returned` stay refused.
- The owned-text composition gate, its reachability probe and the scalar String
  argument gate had a branch that returns a literal as their refused case. The
  composition gate runs it under ASan on C and on LLVM. The refused case is now
  a branch that returns an array element without its Clone, refused with
  readiness 26, or a branch that returns a `String` formal.
- `member_capture_nominal_clone_negative` of the member gate writes
  `Clone(input)` itself. It prints `true` on native, default C and general C
  with no ASan report. The three programs beside it that store a borrowed member
  without a copy stay refused.

Nine programs of `tests/cases/function_param_flow_summary` pass the front end
now: `aggregate_inout_member_local_chain_owned_push_valid`,
`aggregate_member_constructor_transfer_valid`,
`aggregate_member_local_chain_owned_push_valid`,
`aggregate_member_mutable_local_chain_owned_push_valid`,
`inout_owned_string_loop_member_carrier_preserves_elements_valid`,
`defer_own_handoff_cleanup_reads_valid`, and `struct_clone_ref_returned_valid`
with its `map_field` and `option_field` forms. Six of them run on both general
routes without a memory error; the constructor transfer, the `own` handoff and
the `Option` field are refused later. `struct_clone_subject_field_ref_returned_invalid`
and `struct_clone_shared_field_ref_returned_invalid` stay refused with
`borrow_boundary_escape`.

`inout_owned_string_loop_member_carrier_borrowed_invalid`, which native refuses,
passes the front end too. Both general routes refuse it with
`collection_ownership_transition`. Default C runs it and prints 3 without an
ASan report, and so do two variants that pop an element or push a second owned
text; a variant that drops the elements is refused with `owned_string_drop`.

Programs that native refuses and that run under ASan on the general routes:
`returned`, `returned_read_deferred`, `text_set`, `deferred_read_returned`,
`deferred_inout_clone_returned` and `before_assign` of the deferred-change gate.

## What still leaks

The driver source at `a1608bfb3`, compiled by general C, leaks this much on one
small program:

| Mode | `9642b25b1` | `57598a885` |
|---|---:|---:|
| `--tokens` | 164,809 bytes | 147,328 bytes |
| `--ast` | 412,357 | 378,022 |
| `--emit-mir-json-verified` | 1,030,878 | 953,926 |
| `--emit-c-verified` | 438,361 | 470,068 |

The last mode grew. A function such as `SemanticTrimSourceReuse` returns its
argument on one path and new text on another, and its callers keep the result.
A map whose text leaves the routine is never released.

## Defects open in this change

- **A kept `ref` value.** On the default C route a `ref` map that a callee returns
  or stores, or an Array stored through `ArrayPush(out, Box(rows, 1))`, shares its
  buffer with the original, and growing the original frees it. The general routes
  refuse these programs. The self-host producer has to land the copy that native
  lands, which changes the MIR of admitted programs.
- **Native and `defer`.** Native C reads a freed element in
  `let t = rows[1]; defer { Log(t); }; ArrayPop(rows);`. Five programs whose
  deferred body reads one name of an array while another name grows it read freed
  memory as well. The self-host front end refuses all of them.

## Two drivers over the sweep list

2,746 programs on C and LLVM, against `9642b25b1`: of the 2,033 programs that
native admits, equal on C 1,608 before and 1,616 now, on LLVM 1,557 and 1,563.
On C 9 rows changed: 8 went from refused to equal. On LLVM 9 changed: 6 went
from refused to equal. The other rows, one on C and three on LLVM, were refused
by the front end and are refused by the general route now. No program was lost.

The candidate compiled its own source on general C. The driver built from that C
emits the same C again: gen2 == gen3 at 555,549 lines (488,635 at `9642b25b1`).

## Integration

- The battery ran on `c3cd564a3`. Passed: codegen bootstrap gen2 == gen3 (136,567
  lines), driver bootstrap gen2 == gen3 (555,549 lines), domain runtime zone
  sync, the preparation contract, the bootstrap policy corpus, the seed-step
  targets with the fixed-point driver, 16 self-host steps and 68 gates steps, and
  the ownership, runtime and scalar gates run next to them, once more with gcc's
  C23 default.
- Three places failed, for one reason: core step 5, Platform `ci-linux` step 5
  and the Platform driver shard. Three gates look for one statement of the
  emitted C with a text literal in it, and that literal now names a field of
  the static text object. The programs print what they printed before.
  `57598a885` updates the three statements. On that commit the make target of
  the two failed steps and the driver shard on C and LLVM pass.
- The other 134 core steps passed, and 97 of 99 steps of `ci-linux`. Step 37
  compiles `slot_security.c`, and this machine has no OpenSSL headers; CI has
  them.
- Native compile of the whole driver: `driver_rung2_main` 734 s of user time,
  `driver_bootstrap_main` 691 s, 2.7 GiB each, on a loaded machine.
- Lowest free memory during the battery: 15.9 GiB of 31 GiB.

## Fixed DRV-2

14 GiB address-space limit, 1,800 s per process, C and LLVM side by side,
nothing else running. One session, in the order of the table. The driver is
built from `7a9429bf2`; the two commits after it change gates only.

| Driver | Target | Wall time | User time | Peak RSS (KiB) | Outcome |
|---|---|---:|---:|---:|---|
| `d36b5b46…` (`2d296c23c`) | C | 2:12.43 | 129.14 s | 5,332,136 | Emits the program |
| `d36b5b46…` (`2d296c23c`) | LLVM | 2:15.31 | 128.18 s | 7,658,080 | Emits the program |
| `9deaf50f…` (`7a9429bf2`) | C | 0:36.23 | 34.25 s | 5,328,452 | Emits the program |
| `9deaf50f…` (`7a9429bf2`) | LLVM | 0:38.67 | 35.04 s | 7,868,800 | Emits the program |

An earlier session gave 34.19 and 35.10 s of user time for the new driver.
A driver built from the commit before the lookup change took 121.65 and
122.26 s and wrote the same two artifacts. The peak is unchanged on C and 2.8%
higher on LLVM. The C grew from 27,675,047 to 30,168,936 bytes (sha
`0861f18b2e6d0173`) and the LLVM text from 90,002,411 to 92,605,030 bytes (sha
`926be1c9bb73df3c`); both hold the object of
the text literals and more releases now.
