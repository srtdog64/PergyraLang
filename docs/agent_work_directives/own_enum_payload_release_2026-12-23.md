# Which enum formals take their payload over, 2026-12-23

Status: landed on 2026-12-23 as `50c0cd279` and `00375f52d`;
the run record is in [the evidence](../truth/evidence/2026-12-23_own_enum_payload_release.md).
Base revision: `1df7b6274`. One lane (this session); no
parallel tracks.

## Objective card

- Objective: a routine releases what an `own` payload enum holds only when it
  owns it.
- Priority: no release of storage another place owns, then admission, then
  the leaks that remain.
- Fact owner: `owned_payload_enum_taking_owner.pgy`.
- Last consumers: the exits in `owned_payload_enum_parameter_lifetime_owner.pgy`
  and the result recipe of a returned match binding in
  `owned_storage_result_recipe_owner.pgy`.
- Forbidden: reading ownership from the parameter's type or its `own` word, a
  rule that names a routine.
- Gate: `direct_mir_own_enum_payload_owner.sh`, the seed step of the bootstrap
  job with the general C driver installed, the 2,746-program comparison, the
  integration battery.

## Rules

1. A formal takes its payload when each call gives it a constructor over new
   storage, or a formal of the caller that takes its own payload.
2. It does not when a place outside its routine may name that storage, when a
   cell lends it, when the routine writes the formal, or when an exit may or
   may not have handed it on.
3. A by-value formal without a flow summary takes its payload when its
   routine hands it whole to a formal that does.
4. An exit whose returned value may name the payload does not release it.
5. A formal that does not take its payload borrows it. Nothing releases that
   payload, and a result read out of it does not count as owned.

## Not in this slice

The caller's release of a payload that its callee only borrows, and an `own`
enum formal given a constructor directly, which the type readiness refuses.
