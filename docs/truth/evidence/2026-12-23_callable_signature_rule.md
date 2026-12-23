# One rule for a callable signature · 2026-12-23 KST

The general routes decide a signature parameter by parameter.
Tree: WSL `/root/d26`, `401650002`, `01bce80b2` on `b45c96e65`.
[Directive](../../agent_work_directives/callable_signature_rule_2026-12-23.md)

## What was deleted

Eleven `*_policy_owner.pgy` modules each admitted one shape: two
`Array<String>` copyouts with two `Array<Int>` copyouts and a Bool result, a
String result after two Strings, and so on. A routine whose parameters were
all supported was refused when no module listed its shape.

With them went fourteen gates and their fourteen MIR rewriting scripts. Those
gates compared refusal text, source symbols and MIR digests. Eleven of the fourteen
already failed on `b45c96e65`. Most missed a wording check on the emitted text;
others failed because a rewritten MIR they expected to be refused is valid
under the general rules. Three passed.

`ref String` parameters had a list of result types. That list is gone too.

## Gates

`direct_mir_callable_signature_owner.sh` runs 27 programs on general C and
LLVM under ASan and LSan, 19 of them without a leak, and checks two refusals.
The fourteen fixtures of the old gates are among them. It then rewrites the
result type, the parameter type, the carriage and the layout row of each
signature: 378 rewritten signatures are refused on both targets.

`direct_mir_general_route_readonly_string_result_owner.sh` runs 29 programs,
9 of them without a leak, and checks one refusal, a borrowed text pushed into
an `inout` Array.

Two programs moved from refused to run in that gate: a local bound to a
`ref String` parameter and returned, and a local that names it on one branch
only. Both print what native prints without a memory error.

The MIR rewriting scripts of all other direct_mir gates describe 757 wrong
MIRs. Every one that was refused before is still refused, except
`func F(inout r: R) -> R`, a valid signature that no module had listed.

## The retention rule has a gate

Two drivers were built with one rule broken each, and the gate fails on both.

- **Returned texts counted as left with the caller.** `alias_returned` gives a
  memory error, `alias_or_fresh` leaves 16 bytes where 26 are expected, and
  `loop_kept_last` and `member_lent` leave nothing where 24 and 10 are.
- **Kept texts counted as left.** `array_pushed` leaves nothing where 10 bytes
  are expected. Only the leak count moved, without a memory error.

## Two drivers over the sweep list

2,746 programs on C and LLVM against `b45c96e65`: 19 programs that were refused
run on each target now, 5 of them without a leak. No program changed its
output and none gave a memory error. The 14 that leak lose a text a call
returns inside a larger expression, or a record passed by value.

## Integration

One battery ran on the last commit of this landing. Its record and the fixed
DRV-2 replay are in [the tagged value run](2026-12-23_tagged_option_result.md#integration).
