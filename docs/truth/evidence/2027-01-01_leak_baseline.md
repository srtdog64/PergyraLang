# Leak baseline of the published compiler (2027-01-01)

First measurement for
[V1's first condition](../decisions/2027-01-01_no_leaks_is_the_first_v1_condition.md).
The self-host driver is the one of `98330e036`. The native compiler is the one
of `7a2c9e548`, the last source commit before `60d621983`.

## At exit, over the corpus

A seeded sample of 400 of the 2,033 programs that native accepted in the
2026-12-05 sweep (seed 20270101). Each program is compiled on four legs and run
with the LeakSanitizer library preloaded, so C and LLVM artifacts are judged
the same way.

| Leg | Clean | Leak | Refused | Other exit | Clean among those that ended |
|---|---|---|---|---|---|
| Native C | 205 | 187 | 2 | 6 | 52% |
| Native LLVM | 209 | 184 | 1 | 6 | 53% |
| Default C | 223 | 106 | 66 | 5 | 68% |
| Default LLVM | 276 | 41 | 79 | 4 | 87% |

- 207 of the 400 are clean on both default legs, and 132 on all four.
- 63 leak on default C and are clean on default LLVM. 6 are the other way
  round.
- A program that allocates nothing counts as clean, so the share says little
  about programs that build data.

## While running

One step repeated 100,000 and 1,000,000 times. The program keeps the same
amount of data in both. The cells give the peak resident size.

| Step | Native C | Native LLVM | Default C | Default LLVM |
|---|---|---|---|---|
| A text made from a number | 2, 2 MB | 2, 2 MB | **5, 33 MB** | 2, 2 MB |
| An `Array<Int>` local | **5, 33 MB** | **5, 33 MB** | 2, 2 MB | 2, 2 MB |
| An `Array<String>` local | 2, 2 MB | 2, 2 MB | 2, 2 MB | 2, 2 MB |
| An Array of records with a String | **13, 109 MB** | **13, 109 MB** | 2, 2 MB | 2, 2 MB |
| A record passed to a function and returned | 2, 2 MB | 2, 2 MB | 2, 2 MB | 2, 2 MB |
| An `Array<Int>` returned by a function | **5, 33 MB** | **5, 33 MB** | 2, 2 MB | 2, 2 MB |
| A String inside a returned `Option` | 2, 2 MB | 2, 3 MB | **5, 33 MB** | **5, 33 MB** |
| A method that replaces a String field | **5, 33 MB** | **5, 33 MB** | **5, 33 MB** | **5, 33 MB** |

## Native gives up the releases of a whole function

One loop makes a text in each step, 100,000 and 1,000,000 times. Each row adds
one statement before the loop that has nothing to do with that text.

| Added before the loop | Native C | Native LLVM | Default C | Default LLVM |
|---|---|---|---|---|
| Nothing | 2, 2 MB | 2, 2 MB | **5, 33 MB** | 2, 2 MB |
| `var xs: Array<Int> = [1]` | **5, 33 MB** | **5, 33 MB** | 2, 2 MB | 2, 2 MB |
| A push onto that Array | **5, 33 MB** | **5, 33 MB** | 2, 2 MB | 2, 2 MB |
| A write to a record field | **5, 33 MB** | **5, 33 MB** | **5, 33 MB** | 2, 2 MB |
| A method call on a class value | **5, 33 MB** | **5, 33 MB** | **5, 33 MB** | 2, 2 MB |
| A `defer` block | **5, 33 MB** | **5, 33 MB** | **5, 33 MB** | 2, 2 MB |

`mir_string_result_local_reader` in `src/compiler/mir/mir_string_result_local.c`
walks the function against a list of known statements. The first one that is not
on the list turns off every text release it plans in that function.

Steps that replace a value leak natively too: a text local, an Array local, a
String field, `xs[0] = text`, `xs[0] = Enemy(...)`, and a field written by a
method of a class or a subject all went from 5 or 6 MB to 33 or 40 MB. So did a text returned by a
function and an `Array<Int>` local of a called function.

Over the 187 sampled programs that leak on native C, the runtime call that made
the lost storage was `pgy_array_new_Int` in 64 and `StringConcat` in 55, then
`pgy_array_new_String` in 23 and `pgy_array_push_Int` in 22. A program can be in
more than one group.

## Causes seen in fourteen small programs

Each has one to three statements. Native C leaks in 9 of them. Default C leaks
in 9 and refuses 2.

- **The AST round trip of default C.** It wrote 7 of the 14, and all 7 leak.
  The general MIR emitter writes 5 of those 7 without a leak.
- **Native frees no `Array<Int>` local.** The C it writes for
  `var xs: Array<Int> = [1, 2]` and one push holds no release call.
- **The general emitter gives up a release when a use is not one it proves.**
  An Array of records with a String is released when the program reads its
  length, an `Int` field or walks it in a loop, and is left when the program
  logs `xs[0].name` (68 bytes in 2 blocks). The rule is
  `DirectMirOwnedRecordArrayConfined` in
  `src/self_hosted/compiler/owned_local_record_array_owner.pgy`. A String kept
  in an Array literal, or read out of an `Option` by `match`, stays allocated
  too.

Found on the way: native C does not compile a program with a type named `H`,
because `pgy_runtime_qubit_inline.h` defines a function of that name.

Not measured: the other 1,633 programs, and programs that run tasks for a long
time.
