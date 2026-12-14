# A String result beside a readonly ref String formal on the general MIR emitter (2026-12-14)

Status: ACTIVE. Base revision `429c1f043`. One agent, branch `rl-ge`.
Outputs are implementation candidates; the integration gate decides.

Edit scope: `owned_result_lifetime_owner.pgy`, the readonly String
parameter and result rules under `direct_mir/scalar_program/`, the new gate
and its push step. Budgets: the gate under a minute; the integration is
`make ci-push-linux` all, the codegen and full driver bootstraps, native
oracle emission, the 2,746-program sweep and the DRV-2 pair against main,
whose time and peak RSS may not rise.

## Objective card

- Objective: the general MIR emitter (C and LLVM) admits a routine that takes
  a readonly ref `String` formal and returns a `String`, with output equal to
  native and no dangling or leaked String.
- Measured start (sweep `sq3` on `2067dc402`): 27 natively admitted programs
  stop on general LLVM at `callable-route-envelope` for a readonly ref
  `String` formal. 20 return a `String`, 7 an `Option<String>` or a record.
- Priority: the caller frees its own argument, so the result is never the
  formal's loan (no dangling result); then no leak; then admission count.
- Fact owner: `owned_result_lifetime_owner.pgy`, which already proves a
  fresh String result and copies a borrowed return (a formal or a literal)
  at the return when the routine also has an owned one (`return_clones`).
- Change: a routine whose borrowed returns include a readonly ref `String`
  formal copies all of them even with no owned return, so its result is
  fresh. After the fresh-result fixpoint, a routine that still has a
  readonly ref `String` formal and an unproved `String` result is refused
  by name unless every return is a literal. The envelope admits the
  `String` result and leaves the proof to that owner.
- Last consumers: the C and LLVM return emission, which already copies a
  return the owner marks, and each caller's release of a fresh result.
- Forbidden: admitting a result that may still name the formal (a local
  bound to it, a member of a ref record); a copy chosen at the caller.
- Not taken: `Option<String>` results. The release plan gives that type no
  mode, so no fresh-result proof exists for it yet.

## Result

The slice driver moves 7 of the 27 to runtime-equal on general LLVM (the
default C leg is unchanged). Of the other 13 `String` programs, 3 are the
named refusal for a local that may name the formal (`Alias`), 7 stop at a
`Slot<String>` ref formal, and 3 at other rules (a readonly ref `Int` given
a literal, an inout argument holding a lent local).

## Gate

`direct_mir_general_route_readonly_string_result_owner.sh`: five programs
(the formal returned, returned into a record, returned beside an inout
argument, a literal returned, and a formal or literal by branch) print
native's output on general C and LLVM under ASan with leak detection and
leak nothing. A local bound to the formal and a branch that may rebind a
local to it are refused on both legs with the routine named.
