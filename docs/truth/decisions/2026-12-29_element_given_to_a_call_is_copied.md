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
  copied for that call when the Array is changed afterwards, here or by a
  function that takes it `inout`. A function that returns the element as a
  `String` copies it, so its caller adds nothing. An `Option<String>` result
  is a copy only where the function builds the `Option` from the element
  itself. After `return Pass(items[0])` it still names the element.
- The variable of `for one in items` names an element as `items[i]` does.
- A local Array may be changed after a call that returned one of its
  elements, once that result is copied. The call must have no `inout`
  argument and may not hand the element on elsewhere.
- `ArraySetOwnedString` and `ArrayPop` count as a change that frees an
  element. The checker lands its own stores under these names, so a store
  landed in an earlier round used to hide the release from the loan proof.

## Why

Seventeen programs in `tests/cases/inout_formal_element_store/` cover the
rule. Eleven printed freed memory before the fix (`77 77`) and print the kept
text after it, on C and LLVM. Three were refused and are admitted with a
copy: an Array handed to a routine that keeps its element in a node, then
dropped with its elements; a record of an element whose Array is dropped the
same way; and a local Array set after a getter returned a record.

The `Option<String>`, `for` and changed-by-a-call cases came out of a
[review](../../agent_work_directives/review_native_element_copy_2026-12-29.md)
and the programs generated from its finding.

What this costs: one String copy per such argument, or one copy of the Array
for a getter that returns a record.

A routine with no `inout` argument whose result is a number, a `Bool` or
nothing cannot keep the text, so its callers copy nothing.

## Not covered

- Taking elements from an Array in a loop that also changes it is refused.
- The copies native lands are not always released
  ([weak points](../../audits/random_program_weak_points_2026-12-28.md)).

Replaces: the "String of unknown source" item under "Not covered" of the
2026-12-08 decision.
