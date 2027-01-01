# 2027-01-01: an Array a parameter still holds is copied when it is returned

Decided by: the Claude lane, applying two rules that are in force:
[a value used again is copied](2026-10-22_moved_argument_used_again_is_copied.md)
and [`Clone` of a record copies every part](2026-10-19_struct_clone_is_deep.md).
The user can overturn it.

## Rule

- `func Rows(state: State) -> Array<Row> { return state.rows; }` is allowed
  for every parameter mode. The result is a value of its own: when the caller
  keeps both the source and the result and one of them changes, the call takes
  the `Clone`. A result that is only read, or whose source is not used again,
  costs no copy.
- The function itself needs no annotation and no written `Clone`. The copy is
  chosen at the call and recorded in MIR.
- `Clone` of an Array copies each element whole when every part of the element
  has a whole copy. This now includes records, enums, `Option` and nested
  Arrays on native.
- Where an element holds a List, Set, Queue or a map without a whole copy, the
  return stays refused, because the `Clone` would share that part.

## What is not there yet

The self-host `Clone` does not copy an Array of records. Its front end still
refuses a program that needs that copy, and native runs it.

## Why

A getter that returns a list is the first function most programs with state
need. Native refused it unless the parameter was `own`, and no annotation the
author could add said what they meant.

Replaces: nothing.
