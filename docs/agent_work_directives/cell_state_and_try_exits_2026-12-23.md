# Cells, early exits and generic instances on the general route, 2026-12-23

Status: landed on 2026-12-24 as `8f3b435ee` to `1c7d88cfc`; [evidence](../truth/evidence/2026-12-23_cell_state_and_try_exits.md).
Base revision: `9c22f1767`. One lane (this session); no parallel tracks.

## Objective card

- Objective: programs with zones, worlds and vessels, programs that use `?`
  or leave a `defer` by several exits, and generic functions over wrappers,
  records and Arrays compile through the general route on C and LLVM.
- Priority: no wrong read of a cell and no skipped cleanup, then one lowering
  of `?` for both compilers, then new programs.
- Fact owners: `direct_mir_identity_cell_state_owner.pgy` for the fields of a
  cell, `src/self_hosted/mir/try_materialization_owner.pgy` for `?`,
  `direct_mir_scalar_cfg_deferred_statement_owner.pgy` for a `defer` body,
  `src/self_hosted/mir/abi_layout_static_row_owner.pgy` for the ABI row of a
  type, the loop summary's `header_block` for the header of a loop.
- Last consumers: the store, call and constructor emitters of both targets
  and the exit emission of each routine.
- Forbidden: a copy of a cell that native shares, a `?` left in the MIR for a
  backend to interpret, a `defer` body emitted for one exit only, a second
  scan of the program for the layout of an instance.
- Gates: `direct_mir_cell_state_owner.sh`, `direct_mir_receiver_record_owner.sh`,
  `direct_mir_record_clone_source_owner.sh`, `direct_mir_try_operator_owner.sh`,
  `direct_mir_deferred_read_owner.sh`, `direct_mir_own_formal_release_owner.sh`,
  `direct_mir_generic_instance_owner.sh`, `direct_mir_returning_loop_owner.sh`,
  the 2,746-program comparison, the integration battery.

## Rules

1. A subject, zone or world is one cell. A binding, a parameter and a slot
   that name it read and write the same fields.
2. A vessel is a value. A constructor argument and a `let` take a copy; a call
   shares it for the length of the call.
3. A shared field's declared default is part of the MIR. A constructor that
   omits the field takes it from there.
4. `let x = F()?;` becomes a held wrapper, a test, a `return` and a read. The
   exit is an ordinary `return`, so it writes `inout` values back and runs
   every `defer`. A `?` in any other position is refused.
5. The native compiler decides each `?` in its first analysis of the source.
   The landing rounds go on with the lowered program, from the landings that
   analysis selected. A refused program is analyzed as written last, so its
   diagnostics name the source.
6. An `own` Array of texts that the callee only reads is released by its
   caller as the state of its elements requires: borrowed elements stay.
7. A generic instance carries the ABI row its actual type has in the
   producer. A parameter without a producer row gets none.
8. One runner, `direct_mir_forged_rows.py`, feeds the altered MIRs of every
   gate that uses them.

## Next

Texts in the fields of a cell are not released. Records, Arrays, `Long`,
`Float` and enum fields of a cell are refused, and so is a shared field whose
default is not a literal. Operation 38 of the old `?` stays until the fixed
DRV-2 input is replaced: that input still holds four of them.
