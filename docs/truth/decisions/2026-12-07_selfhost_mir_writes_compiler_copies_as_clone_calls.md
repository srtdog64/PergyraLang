# 2026-12-07: self-host MIR writes compiler copies as `Clone` calls

Decided by: Claude, on 2026-12-07, under the user's standing instruction
to choose the option that is better in the long term and to make the
scheduled Platform full CI green. The user may replace it.

## Problem

Native and self-host MIR record the same compiler copy in two forms.

- Native wraps each selected node in `Clone(...)` in the AST and analyses
  the program again (`ast_wrap_nodes_in_builtin_call`, the
  `semantic_landing` rounds). Its MIR carries the call in the expression
  text and graph, for example `Clone(ArraySort(xs))` and `return Clone("")`,
  plus a `call_handoff.clones` row for the site.
- The self-host lists the copied node beside an unchanged graph
  (`expr0_clone_sites`, `expr1_clone_sites`;
  `mir/clone_site_projection_owner.pgy`). The direct emitter appends the
  copy (`direct_mir_scalar_program_compiler_clone_site_owner.pgy`). The
  static String literal return is decided in the emitter itself
  (`return_clones` in `owned_local_lifetime_owner.pgy`), not in the front
  end.

The MIR to AST text round trip prints expression text only, so it drops
the list and the next analysis derives the copies again. Driver rung2
compares the canonical MIR of both producers through that round trip.
For a program with a compiler copy the two never agree:
`valid_array_builtins` (`Clone(ArraySort(xs))`) and `nested_loop_cfg`
(`return Clone("")`) fail on every Platform full run.

## Choice

Self-host MIR writes a compiler copy the way native MIR does: a `Clone`
call in the expression text and graph. The checker still selects the
copies (`mir/clone_site_projection_owner.pgy`); the MIR producer writes
each selected node as `Clone(node)` in the instruction's lane
(`mir/compiler_clone_landing_owner.pgy`), before canonical ids are
assigned, so every later consumer reads the call. The static literal
return copy is selected in the front end with the other copies
(`SemanticAstFreshStringResultStaticReturnClones`).

Revised on 2026-12-07 before landing: the first plan wrapped the node in
the AST and analysed the program again, as native does. Writing the call
from the selected node gives the same MIR without a second analysis
round and without source extents for expression nodes, which the
self-host parser does not have.

Rejected:

- Printing the listed sites as `Clone(...)` in the round trip. The round
  trip is deleted by work list item G13, and the printed text would no
  longer match the carried graph, so the graph would need the same
  rewrite anyway.
- Removing native's `Clone` calls before the rung2 comparison. Both sides
  would then derive copies with the self-host analysis, and rung2 would
  stop checking that the self-host selects the copies native selects.
- Wrapping in the AST and analysing again. It needs expression source
  extents and a second analysis round for the same result.

## Consequences

- One representation. MIR producer parity compares compiler copies
  directly, and the round trip carries them as explicit `Clone` calls.
- Deleted: the `expr*_clone_sites` lists, the emitter clone site
  admission (`direct_mir_scalar_program_compiler_clone_site_owner.pgy`)
  and the emitter's literal `return_clones` branch. A MIR instruction
  that still carries an `expr0_clone_sites` or `expr1_clone_sites` list
  is refused where the MIR is read.
- The producer rewrites a lane whose text is its root's text, the root in
  one pair of parentheses (a binary condition, `(a && F(xs[i]).ok)`), or a
  statement call whose last top-level argument is the root (`Log(x)`,
  `ArrayPush(b, x)`, as native writes them). A selected node the producer
  cannot write (no lane holds it, another lane text, or an ancestor whose
  text it cannot respell) fails closed with
  `mir_compiler_clone_landing_invalid`.
- The default C round trip now reads a landed copy as a source `Clone`,
  so the self-host front end gives an explicit `Clone` the facts native
  gives it: a local defined by `Clone(...)` owns its elements, a String
  `Clone` result is fresh text rather than a borrow of its argument, and
  a `Clone` of a map payload does not let the payload escape.
