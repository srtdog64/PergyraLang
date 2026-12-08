# 2026-12-08: an element of an inout Array<String> formal is copied where it crosses into storage

Decided by: the Claude lane, fixing a native use-after-free found while
probing the [self-host List loan decision](2026-12-08_selfhost_list_string_loans_and_struct_literal_loans.md).
It applies the [String crossing decision](2026-10-22_string_crossing_copied_where_it_crosses.md)
to `inout` formals. The user can overturn it.

## Rule

In the native checker, a String read from an element of an `inout`
`Array<String>` formal that crosses into storage is copied there, as an
element of a local `Array<String>` that owns its elements or of a
`List<String>` is: a struct literal field or a constructor argument takes
`Clone(element)`, and a builtin push stores an owned copy. A call to a declared function is governed by that function's
summary, as before.

## Why

A local `Array<String>` has an ownership fact from its binding, and the
store check copies its elements where they cross. A formal has no such
fact, so the check skipped it and stored the element shallow. The caller's
Array may own its elements, and an owned `ArraySet` or `ArrayPop` on the
formal frees one; the loan check in `indexed_string_borrow_records.c`
already treats such a call as a release for a String local. A struct field
or pushed element was not covered: native admitted the programs in
`tests/cases/inout_formal_element_store/` and printed freed memory on C and
LLVM ([run](../evidence/2026-12-08_selfhost_list_string_loans.md)).

What this costs: one String copy per crossing, whether or not the routine
releases the formal's elements. The native MIR of the 2,167 corpus programs
native compiles on its own is unchanged.

## Not covered

- A String of unknown source while an `inout` `Array<String>` formal is in
  scope is not copied for that formal (a `List<String>` in scope copies it).
- The self-host front end still refuses these programs
  (`unproved_formal_element_use_entry`).

Replaces: nothing.
