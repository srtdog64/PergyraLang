# The compiler source on its general route, 2026-12-23

Status: landed on 2026-12-23 as `28f8d6528` and `4be9fb6f0`; the run
record is in [the evidence](../truth/evidence/2026-12-23_compiler_source_general_route.md). Base revision: `5a8b9c435`. One lane (this session); no
parallel tracks.

## Objective card

- Objective: the general C and LLVM routes compile today's compiler source,
  both the canonical entry and the installed driver's entry, and the program
  they emit behaves as the default build does.
- Priority: the same meaning as native, no missing copy, then patch size.
- Fact owners: `ast_collection_exclusive_argument_boundary_owner.pgy` for the
  copies beside an `inout` argument, the collection ownership binding owner
  for a moved member Array, `direct_mir_scalar_cfg_program_phi_type_owner.pgy`
  for the types a join carries, the host-I/O runtime owners for `ReadStdin`.
- Last consumer: the C and LLVM projections of the general route.
- Forbidden: an exemption by routine or module name, a copy the MIR lacks, a
  change to the compiler source that only avoids the shape.
- Gates: `direct_mir_compiler_source_shape_owner.sh`, the native C/LLVM
  comparison of the two rebinding cases, the 2,746-program sweep, the
  self-compile comparison of the emitted driver, the fixed DRV-2 replay, the
  integration battery.

## Reproduction

The fixed DRV-2 input is the compiler of 2026-12-08. The general route
emitted it whole, and refused the source of the day in four places.

## Rules

1. A push into an `Array<String>` moved out of an `inout` member copies the
   element when the Array owns its elements. The move row of the MIR says so.
2. A mode-0 argument whose type holds no storage needs no copy beside an
   `inout` argument of the same call: it is a copy already.
3. A HashMap may meet itself at a join.
4. `ReadStdin` is one more host-I/O row: the native runtime reads, the caller
   owns the text.
5. The native C and LLVM backends name the type of a rebound collection local
   the same way at its first definition and at a join.

## Not in this slice

The build of the installed driver still uses the default route. Moving it is
the next step, and removes the round trip from the self-host build.
