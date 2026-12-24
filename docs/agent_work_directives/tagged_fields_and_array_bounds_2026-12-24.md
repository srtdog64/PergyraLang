# Tagged fields, array bounds and match patterns on the general route, 2026-12-24

Status: landed on 2026-12-24 as `7aa693734` to `2d296c23c`; [evidence](../truth/evidence/2026-12-24_tagged_fields_and_array_bounds.md).
Base revision: `21ed04f79`. One lane (this session); no parallel tracks.

## Objective card

- Objective: records, cells and Options hold any tagged value, every element
  access is checked, and `match` patterns run through the general route on C
  and LLVM.
- Priority: no read outside an Array first, then one representation of tagged
  values, then new programs.
- Fact owners: `direct_mir_scalar_program_tagged_wrapper_layout_owner.pgy` for
  the layout of an `Option` or `Result`,
  `direct_mir_scalar_program_tagged_copy_plan_owner.pgy` for its copy,
  `direct_mir_identity_cell_type_join_owner.pgy` for what a cell field holds,
  `direct_mir_scalar_cfg_match_guard_condition_owner.pgy` for a guard,
  `src/self_hosted/semantic/ast_match_guard_type_owner.pgy` for its type.
- Last consumers: the constructor, read, copy and branch emitters of both
  targets.
- Forbidden: a second layout for a wrapper, an element access whose index no
  rule checked, a guard that is dropped when its graph is missing, a check
  that depends on the number of functions in the program.
- Gates: the gates of the evidence, the 2,746-program comparison, the
  integration battery.

## Rules

1. A storable `Option<T>` or `Result<T, E>` is a row of the referenced enums
   with no declaration of its own. `Some` and `Ok` are variant 0.
2. A copy of a record with a tagged field copies the text of the live variant
   only.
3. An element read, write or member read checks its index against the length
   in the Array, whatever the element type is.
4. A loop variable has the type its own iterable gives it. A second loop with
   the same variable name has its own.
5. A guard is an operand of its `case` branch. A `case` row with a guard text
   needs its graph.
6. A cell field holds a number, a text, an enum without a payload or a record of
   those. A payload that lives in the cell of another subject is refused.
7. A program with one callee is judged as every other program.
8. Slot shorthand and `pin` blocks are source forms of slot calls
   (`src/self_hosted/hir/slot_surface_lowering_owner.pgy`). A form the pass
   does not recognize stays as written, so an existing check refuses it.
9. The right side of `??` is evaluated once at most, and only when the left
   side is empty, unless nothing can observe the difference.
10. `return r.f` moves the text out of a local record only when every other use
    of `r` reads it and the operand of that field is new text. The exit then
    releases the rest of `r`. Otherwise nothing of `r` is released there.
11. In the native parameter flow a recursive group closes by itself. An entry
    that reaches an incomplete frame is held back and evaluated again against
    the finished summaries of the group. A pass demands a callee it has not
    evaluated yet. An entry that is still incomplete when no group is left to
    close refuses the program.

## Next

The default C route still refuses guards. Texts in cells are not released. An
`Array` of enums in a local, a write to a member of an element and a record of
an Array in a cell are refused.

A record whose producer returns `""` on a failing exit and new text on the
other has no release recipe, so 29 of the 48 `return r.f` in the fixed input
release nothing. The next change keeps all text literals of an artifact in one
static object, and every text release skips an address inside it. Such a record
then has a recipe. The same change releases each text that a rebound local
held.
