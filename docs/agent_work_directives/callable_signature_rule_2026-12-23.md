# One rule for a callable signature, 2026-12-23

Status: landed on 2026-12-23 as `401650002` and `01bce80b2`;
the run record is in [the evidence](../truth/evidence/2026-12-23_callable_signature_rule.md).
Base revision: `b45c96e65`. One lane (this session); no
parallel tracks.

## Objective card

- Objective: the general routes admit a routine when they support its result
  type and each of its parameters, whatever the combination.
- Priority: no signature admitted without its layout and carriage, then
  deletion of the per-shape owners, then new programs.
- Fact owners: `direct_mir_scalar_program_callable_signature_owner.pgy` (the
  result type), `..._callable_parameter_policy_owner.pgy` (the role of each
  parameter), `owned_text_formal_retention_owner.pgy` (whether a text given by
  reference stays with the caller).
- Last consumers: `..._callable_route_envelope_owner.pgy` and
  `..._route_admission_owner.pgy`.
- Forbidden: a rule for one count, order or mix of parameters, a rule that
  names a routine, a parameter with two roles.
- Gates: `direct_mir_callable_signature_owner.sh`,
  `direct_mir_general_route_readonly_string_result_owner.sh`, the
  2,746-program comparison, the integration battery.

## Rules

1. The routes can return the result type.
2. Every parameter has exactly one role, decided from its own type, carriage
   and layout row.
3. The Array layout of each Array parameter and result is captured for every
   routine. No shape decides whether it is captured.
4. A `ref String` parameter is admitted with any result. When a return may
   hand that text back, the routine returns a copy, so the caller's text stays
   the caller's.

## Not in this slice

A result or parameter type the routes have no layout for: `Array<Double>`,
`Array<Float>`, `Slot<String>`, `Slice<Int>` as a result, generic instances.
