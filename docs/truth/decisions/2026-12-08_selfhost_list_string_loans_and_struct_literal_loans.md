# 2026-12-08: the self-host front end retires List String loans, and a struct literal carries its fields' loans

Decided by: the Claude lane, fixing the `List<String>` use-after-free the
self-host front end admits once List, Queue and Set arguments go through
the general argument loop (SoT `selfhost.semantic_artifact_admission`). It
moves the native [List loan decision](2026-11-20_list_string_release_retires_unknown_loans.md)
to the self-host front end and closes a struct literal gap of the
[element release decision](2026-11-20_element_release_ends_string_loans.md).
The user can overturn it.

## Rule

1. `ListSet` and `ListRemove` on a `List<String>`, or on a receiver no
   local proves to be another List, release List elements. They end every
   String loan of the routine that is unresolved or joined, as a direct
   `ArraySet` ends them; a later read of one is refused.
2. A call releases List elements when it hands an argument to a freeing
   formal: a `List<String>` formal of any mode but `ref` that its callee
   hands to `ListSet` or `ListRemove`, directly or through another freeing
   formal. At the call's completion it ends the loans rule 1 ends, and a
   loan the call took as an earlier argument is refused.
3. A `ListGet` on a `List<String>` local or formal, and a `for` binding over
   one, read an element in place, as an index of an owned `Array<String>`
   does. Where the value crosses into a struct field, a default or `own`
   formal or a pushed element, it is copied there (2026-10-22
   string_crossing_copied_where_it_crosses).
4. In a routine that releases List elements (rule 1 or 2), a String local
   bound or assigned from such a read is copied where it is bound, as
   native copies a retired `let` List loan where it is defined.
5. A use of a `for` binding over a `List<String>` that may read an element
   a List release of the same pass freed is refused, as native refuses it:
   a use after the release inside the `for`, in source order, or a use
   inside a loop nested in the `for` whose body releases. Each pass binds a
   fresh element, so a use before the release stays admitted.
6. A struct literal carries the exact element loans of its field values,
   nested literals included, as a constructor call carries its arguments'
   loans. So does an `ArrayPush` of a struct literal. A use of the carrier
   after an element release or deep drop ends one is refused. A field value
   a selected compiler `Clone` copies carries nothing.

## Why

- `pgy_list_set_string` and `pgy_list_remove_string` free the String they
  replace or remove, and `pgy_list_get_string` returns the element itself.
  The self-host front end treated a `ListGet` result as a String with no
  storage source, so no release ended it.
- A `ListGet` loan has no exact List source (List loan decision, "Why"), so
  a carrier cannot follow it the way it follows an `Array<String>` loan.
  Copying where the String is bound keeps the program admitted with the
  native output, where refusing every carrier of an unresolved loan would
  refuse struct reads after any release in the routine.
- The struct literal carried nothing, while `Row(name)` carried the loan of
  `name`. On the LLVM route an owned `ArraySet` or `ArrayPop` freed the
  String a struct literal field shared, and the read printed freed memory.
  The default C route printed the old text only because its `ArraySet`
  does not free.

What this costs:

- Every `ListGet` String bound to a local in a routine that releases List
  elements is copied, whether or not the release can reach it.
- Rule 1 also ends unresolved loans that no List lends (a field read, a
  builtin result); a later read of one is refused, as after an owned
  `ArraySet`.
- Rule 5 refuses a use after a release that only some paths through the
  pass reach (a release in a branch), and a release of another List.
- A struct literal built from an `Array<String>` element loan and read
  after that element is released is refused where native copies the
  String, as the constructor call already was.
- A carrier reassigned before the release still holds the loan it had
  (assignments join loans, as for a String local).

## Not covered

- A List receiver reached through a path (`ListGet(bag.items, 0)`).
- A `ListGet` passed straight to a borrowed-text formal of a call that also
  frees the List (`Show(ListGet(items, 0), Drop(items))`); the Array index
  has the same limit.
- A `for` binding over an `Array<String>` that crosses into a declared
  callee or a struct stored elsewhere than a pushed literal.
