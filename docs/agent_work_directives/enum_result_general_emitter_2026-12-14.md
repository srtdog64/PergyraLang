# A Result with an enum error and an Option<Int> formal on the general MIR emitter (2026-12-14)

Status: ACTIVE. Base revision `44943049b`. One agent, branch `rl-ge`.
Outputs are implementation candidates; the integration gate decides.

Edit scope: the payload-free-enum Result owners, the callable parameter
policy and role owners, the Option<Int> and Result match condition owners,
the exhaustive match owner and the direct-call argument rule under
`direct_mir/scalar_program/`; a new contextual expected type owner; the gate
and its push step. Budgets: the gate under a minute; the integration is the
one named in the readonly String directive of the same day.

## Objective card

- Objective: the general MIR emitter (C and LLVM) passes, matches and
  returns a `Result<P, E>` whose error `E` is a payload-free enum, and
  matches an `Option<Int>` formal, with output equal to native and no leak.
- Measured start (sweep `rl2`, `44943049b`): 54 natively admitted programs
  that use `Result` stop on general LLVM. The first stops are a Result value
  formal (`parameter-type`), a bare variant inside `Err(...)` with no
  expected type (`leaf-operand AST_CALL`), a match on a formal
  (`enum-match node=-1`) and a routine whose match returns from every arm
  (`terminal return is invalid ... exhaustive_code=3`). The last two also
  stop 20 `Option<Int>` programs.
- Priority: one tagged value layout per type (the existing projection);
  then admission count.
- Fact owners: `payload_free_enum_result_projection_owner.pgy` (the type and
  its by-value carriage), `enum_exhaustive_match_owner.pgy` (which match
  shapes prove a routine returns), the match condition owners (which
  subjects a match reads).
- Change: a Result value formal with no resource and no layout row is
  admitted and takes the payload-enum role. The expected type of an `Ok` or
  `Err` argument is the wrapper's own expected type, read by
  `contextual_expected_type_owner.pgy` (moved out of the call argument
  owner, whose cap went from 129 to 101). A match subject may be a formal;
  each arm reads it again. A Result match (shape 4) and an Option<Int> match
  (shape 5) prove exhaustiveness as the Option<record> match does. A direct
  call may take an `Ok` or `Err` value as an argument.
- Last consumers: the C and LLVM expression emitters, which already take
  the subject and the argument as expressions.
- Forbidden: a Result whose error or payload holds storage (a `String`
  error) taken without a release plan; it stays refused by name.
- Not taken: the `?` try on a Result (it needs its own operation kind, as
  the Option<Int> try has); `Result<P, String>`.

## Result

The slice driver moves 29 Result programs and 15 Option<Int> programs to
runtime-equal on general LLVM; the default C leg is unchanged. The full
sweep (`rl2`, before the Option<Int> part) reads LLVM equal 1,217 to 1,253
with no other row moved.

## Gate

`direct_mir_general_route_enum_result_owner.sh`: three Result programs (a
call chain, a nested error match, and a routine of all-returning arms that
also takes `Ok(7)` and `Err(Overflow)` as arguments) and two Option<Int>
programs (a formal match, all arms returning) print native's output on
general C and LLVM under ASan with leak detection. A `Result<Int, String>`
is refused on both legs with the routine named.
