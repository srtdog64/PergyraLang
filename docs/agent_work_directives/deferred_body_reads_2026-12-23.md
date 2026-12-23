# What a deferred body reads, 2026-12-23

Status: landed on 2026-12-23 as `19f6e6ed7`;
the run record is in [the evidence](../truth/evidence/2026-12-23_deferred_body_reads.md).
Base revision: `1df7b6274`. One lane (this session); no
parallel tracks.

## Objective card

- Objective: the general C and LLVM routes run a `defer` whose body reads
  locals, and no route runs one that reads storage the routine released
  before its exit.
- Priority: the refusal of freed storage on every route, then the output
  native prints, then admission.
- Fact owners: `ast_collection_deferred_statement_owner.pgy` for the place of
  a defer in its routine's order;
  `direct_mir_scalar_cfg_deferred_local_read_owner.pgy` for the local a leaf
  of the body names.
- Last consumers: `ast_collection_deferred_use_owner.pgy` and
  `array_storage_deferred_read_owner.pgy` in the source checks,
  `direct_mir_scalar_cfg_deferred_statement_owner.pgy` in the general route.
- Forbidden: a copy of the text at the registration, a rule that only the
  general route applies to a program the default route also compiles.
- Gate: `direct_mir_deferred_read_owner.sh`,
  `direct_mir_general_route_defer_owner.sh`, the 2,746-program comparison,
  the integration battery.

## Rules

1. The body runs after every statement written below the defer. An event
   written after the defer and outside its body comes before the body; one
   inside the same body keeps its written order.
2. The source checks refuse a deferred read of a text loan, a map value or an
   Array that such an event ended: a release, a replacement, or a hand-off to
   an `own` parameter. A hand-off that defines the same local again in one
   statement gives the local storage at the exit.
3. The MIR row of a deferred body carries no use, so the general route takes
   the local by its spelling, which one local alone may carry, and requires a
   definition that dominates the registration.
4. The body may hold numbers, Bools and Strings, observe an `Array<String>`,
   `Array<Int>` or `Array<Bool>` element or length, and call routines that
   take their arguments by value.

## Not in this slice

An assignment, a drop, a record member or a map read inside the body; an
Array passed whole to a routine; a defer that reaches two exits.
