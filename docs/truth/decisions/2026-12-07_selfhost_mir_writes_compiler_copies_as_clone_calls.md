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
call in the expression text and graph, and the site row in
`call_handoff.clones`. The front end places the call by wrapping the
selected node and analysing again, as native does. The static literal
return copy is selected in the front end with the other copies.

Rejected:

- Printing the listed sites as `Clone(...)` in the round trip. The round
  trip is deleted by work list item G13, and the printed text would no
  longer match the carried graph, so the graph would need the same
  rewrite anyway.
- Removing native's `Clone` calls before the rung2 comparison. Both sides
  would then derive copies with the self-host analysis, and rung2 would
  stop checking that the self-host selects the copies native selects.

## Consequences

- One representation. MIR producer parity can compare compiler copies
  directly, and the round trip carries them without deriving them again.
- Deleted when the change lands: the `expr*_clone_sites` lists, the
  clone site projection owner, the emitter clone site admission and the
  emitter's literal `return_clones` branch.
- Needed first: source extents for expression nodes in the self-host
  parser, so the front end can wrap a node by identity, and a second
  analysis round in the self-host driver.
- Until it lands, rung2 stops at `nested_loop_cfg` on Platform full. The
  remaining obligation is in [blocker](../state/blocker.md).
