# Slots, library builtins and operand order on the general routes, 2026-12-23

Status: landed on 2026-12-23 as `9b2ae207c`, `02563819d`, `c96742a95` and `7fbba77ea`;
the run record is in [the evidence](../truth/evidence/2026-12-23_general_route_slots_builtins_and_operand_order.md).
Base revision: `1df7b6274`. One lane (this session); no
parallel tracks.

## Objective card

- Objective: the general C and LLVM routes run the scalar builtins that the
  native compiler runs, and run the operands of every C operation from left
  to right.
- Priority: the value native prints, then admission, then patch size.
- Fact owners: `runtime_call_abi_row_owner.pgy` for the symbol and shape of a
  library call; `library_call_runtime_owner.pgy` for its source name;
  `direct_mir_scalar_program_numeric_select_owner.pgy` for `Abs`, `Min`,
  `Max` and `Clamp`; `direct_mir_scalar_program_c_operand_order_owner.pgy`
  for which operands C must hold in temporaries.
- Last consumer: the C and LLVM expression emitters.
- Forbidden: a route per builtin, a symbol spelled in an emitter, an order
  that depends on the C compiler.
- Gates: `direct_mir_resource_slot_routes_owner.sh`,
  `direct_mir_library_call_owner.sh`, `direct_mir_numeric_operation_owner.sh`,
  `direct_mir_slice_element_write_owner.sh`,
  `direct_mir_operand_order_owner.sh`, the comparison case
  `clamp_every_width`, the 2,746-program comparison, the fixed DRV-2 replay,
  the integration battery.

## Rules

1. A slot in an expression is the address of its container on C, as it is on
   LLVM. The four slot operations call the registry's symbols.
2. A builtin that is one call of a runtime function over scalar values is a
   row of the registry. One emitter writes all of them.
3. `Abs`, `Min`, `Max` and `Clamp` compare and select in the type of their
   operands. Operands of two types are refused.
4. When one operand of a C operation can change state or stop the program and
   another is more than a literal, both are bound to temporaries, left first.
   `&&` and `||` keep their form. An aggregate that names a place stays a
   place.

## Not in this slice

An `Int` value in a `Long` place; `Array<Long>`, `Array<Float>` and the other
element types the general routes do not store yet; `Option` and `Result` over
those types; `Slot<String>`, `DeviceSlot` and `Channel`; a slice held across a
branch. Two operands that can each only stop the program still leave it to the
C compiler which message appears.
