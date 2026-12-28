# 2026-12-29: an element given to a call is copied when the Array later frees it

Decided by: the Claude lane, fixing native use-after-frees found while
comparing the self-host element copies with native output. It extends the
[inout formal decision](2026-12-08_inout_formal_element_crossing_is_copied.md)
to calls. The user can overturn it.

## Rule

In the native checker, a String that may name an element of an `Array<String>`
whose elements a later statement frees is copied where it leaves the
expression:

- An argument of a declared function that keeps its String (in its result or
  in an `inout` argument) takes `Clone(element)` when the Array is changed
  afterwards. The Array is a local that owns its elements or an `inout` formal.
- A String of unknown source, such as `Pass(items[0])` or `ToString(items[0])`,
  counts as naming an element when one of its operands does.
- An Array given to a function whose result names one of its elements is
  copied for that call. A function that returns the element itself as a
  `String` or `Option<String>` already copies it, so its caller adds nothing.
- `ArraySetOwnedString` and `ArrayPop` count as a change that frees an
  element. The checker lands its own stores under these names, so a store
  landed in an earlier round used to hide the release from the loan proof.

## Why

Native printed freed memory for seven of the nine programs added to
`tests/cases/inout_formal_element_store/`: they print `77 77` before the fix
and the kept text after it, on C and LLVM.

What this costs: one String copy per such argument, or one copy of the Array
for a getter that returns a record.

## Not covered

- A local Array changed after a getter returned a record with its element's
  text is refused, even when the record is no longer read.
- The copies native lands are not always released
  ([weak points](../../audits/random_program_weak_points_2026-12-28.md)).

Replaces: the "String of unknown source" item under "Not covered" of the
2026-12-08 decision.
