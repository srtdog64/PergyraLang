# Option and Result as tagged values, 2026-12-23

Status: landed on 2026-12-23 as `ec92c7421`, `50e11c54c` and `87b9d67b1`;
the run record is in [the evidence](../truth/evidence/2026-12-23_tagged_option_result.md).
Base revision: `b45c96e65`. One lane (this session); no
parallel tracks.

## Objective card

- Objective: one representation for every `Option<T>` and `Result<T, E>`
  whose layout no compiler ABI row fixes.
- Priority: no wrong payload read, then deletion of the per-payload families,
  then new programs.
- Fact owner: `direct_mir_scalar_program_referenced_enum_fact_owner.pgy`. A
  wrapper is one of its rows, with the variants None and Some or Ok and Err.
- Last consumers: the enum constructor and match emitters of both targets, and
  the reads in `direct_mir_scalar_program_tagged_wrapper_expression_owner.pgy`.
- Forbidden: a module for one payload type, a payload type read from the
  spelling of an expression.
- Gates: `direct_mir_tagged_value_owner.sh`,
  `default_llvm_unwrap_panic_owner.sh`, the `coalesce_float_to_string` case of
  the backend comparison, the 2,746-program comparison, the integration
  battery.

## Rules

1. A wrapper with a compiler ABI row keeps that layout: `Option` of Int,
   String and Bool, `Result<Int>` and `Result<Bool>`.
2. Any other wrapper is a tagged value when its payloads can be stored: a
   scalar, a text, a record or class, an enum, another wrapper.
3. `Result<T>` without an error type holds a String error, in the front end,
   in the MIR and on the routes.
4. A number literal beside a wrapper takes the payload's type.
5. A failed unwrap stops through the runtime panic contract on both targets,
   with its reason.

## Next

`Option` of a payload enum and `Option` of a record still have their own
modules. A record that holds an enum or a wrapper is refused, and so are a
wrapper around an Array, `Array<Option<T>>` and `option ?? F()` when `F` has
an effect.
