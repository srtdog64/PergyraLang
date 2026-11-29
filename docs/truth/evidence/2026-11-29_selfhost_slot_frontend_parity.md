# Self-host slot front end against native: escapes, parameter modes, dead arms

Observed 2026-11-29 KST on `996738224` plus this change, in WSL
`Ubuntu-C-WSL` tree `/root/sf`. Drivers (test profile, `-O0`): `drv-a4`
and `drv-fin` (this change; the same compiler source), `/root/ts4-drv-int3`
(the integrated `996738224` driver, copied as `base-int3`) as the baseline.

## Why

`2026-11-29_selfhost_slot_borrow_escape.md` listed slot programs where the
default routes and native disagree ("Found, not changed"). Probing each with
variations (Slot, SecureSlot, DeviceSlot; every parameter mode; loops,
defer, dead branches) found more disagreements in the same owners. Two
kinds: the default routes ran programs native refuses (fail open), and they
refused programs native admits.

## Native rules, measured

About 160 probes and fixtures on native C (`bin/pgy --native-pipeline`).

1. A `ref` handle formal handed to a callee with no source declaration at an
   argument `builtin_argument_retention_registry.def` does not list is a
   call escape in the parameter summary (`slot_analyzer_escape.c`, the
   `!handled` branch), `PGY_SEM_BORROW_ESCAPE`: `DeviceRead`, `DeviceWrite`
   and `ReleaseDeviceSlot` of a `ref DeviceSlot`, in every executed position
   (let, condition, both `&&` operands, array element, loop, defer, match
   arm, method, a function never called, a `ref` callee that reads it). Not
   in a statement native does not execute (`if false`, the else of
   `if true`, `while false`, `for 0..0`, a skipped arm, after a return).
   `Read` and `Write` have rows. Earlier body-walk codes win: `Release` of a
   `ref` slot is `PGY_SEM_BUILTIN_ARGS_INVALID`, `ReleaseDeviceSlot` then
   `DeviceRead` is `PGY_SEM_SLOT_RELEASED`, `Clone`, `Some` and `ArrayPush` of
   a slot are `PGY_SEM_ANCHORED_HANDLE_COPY`, `SubmitDeviceRead` is
   `PGY_SEM_TASK_LIFECYCLE`.
2. An executed `return slot` of a `ref` formal is a return escape,
   `PGY_SEM_BORROW_ESCAPE`, for Slot, SecureSlot and DeviceSlot. A returned
   `own` formal passes the semantic and fails in native C.
3. A default-mode Slot, SecureSlot or DeviceSlot formal is
   `PGY_SEM_TYPE_MISMATCH` ("require explicit 'own' or 'ref'",
   `type_checker_func_param_contract.c`), called or not, second position,
   method. An anchored argument of a default-mode formal (a type
   parameter's) is the same code (`type_checker_ownership_call.c`), also in
   an arm a literal skips: the body walk checks every argument.
4. Release state (`slot_info.state`) follows executed statements only. A
   `Release`, `ReleaseDeviceSlot`, or an own call of a local Slot in a match
   arm a literal subject skips does not run (Int and Bool subjects,
   or-patterns, nested matches, an arm after the selected one, in a loop),
   so a later read, release or move is admitted.
5. An `own` or `ref` Slot or SecureSlot formal handed to an `own` parameter
   is no move: moved twice, moved then read, moved in a loop, all admitted.
6. An `own` parameter moves a DeviceSlot, local or formal, in native's
   moved-argument owner (`default_aggregate_move_owner.c`), which walks every
   path: `if false`, `while false`, `for 0..0`, the else of `if true`, a
   skipped arm. It walks each loop body twice from where the body ended, so
   a move in a single-iteration range or before a `break` or `return` in
   the body repeats. It walks nothing after a terminator, and keeps no state
   past arms that all end the path. A later use is
   `PGY_SEM_MOVE_FROM_RELEASED`.
7. A `ref` DeviceSlot handed to an `own` parameter is refused by the
   call-argument check (`semantic_validate_borrowed_boundary_call_argument`,
   `PGY_SEM_BORROW_ESCAPE`) on those paths too, dead ones included, not after
   a return. A `ref` Slot or SecureSlot is not:
   `identifier_is_borrowed_boundary_param` names a general boundary type
   only, so those escape only where they execute (rule 1 of the previous
   change).

## What the default routes did (baseline `base-int3`)

- Admitted rules 1 and 2's builtin escapes (a borrowed DeviceSlot read,
  written or released by its callee ran) and refused `return slot` with
  `anchored_handle_copy`.
- Admitted every rule 3 program and ran it.
- Refused rule 4's programs: the slot release admission walked every arm of
  a literal match (`slot_read_after_release`, `slot_double_release`).
- Refused rule 5's programs (`slot_move_from_released`): it counted an own
  call of any handle formal as a move, also of a `ref` formal in a skipped
  arm, which native never counts.
- Admitted DeviceSlot moves on paths native's move owner takes but a literal
  prunes (`if false`, `while false`, the else of `if true`, a single-iteration
  range, a body ending in `break`) and ran them; refused a move before a
  `return` in a loop body with no public code.
- Admitted rule 7's dead-path own calls of a `ref` DeviceSlot.
- Reported the escape before release authority: a program releasing an own
  formal in one function and escaping in a later one got
  `PGY_SEM_BORROW_ESCAPE`; native's body walk reports
  `PGY_SEM_BUILTIN_ARGS_INVALID` first.

## Owners

- `ast_borrowed_handle_escape_owner.pgy` (rules 1, 2). Native decides the
  builtin and return escapes in the same parameter summary as the
  own-parameter escape this owner already held, on the same executed
  statements. A call bound to no source declaration escapes at an argument
  the retention projection (`SemanticBuiltinArgumentBorrowedForCall`, the
  generated copy of the registry) does not borrow. The per-call retention
  rows of `ast_builtin_argument_retention_call_fact_owner.pgy` exist only
  for collection-ownership builtins, so they cannot answer for `Read`. The
  executed-statement set (termination facts plus reachable defer blocks)
  is `SemanticAnchoredHandleExecutedStatements`, now shared with the release
  admission.
- `ast_single_owner_handle_verdict_owner.pgy` (rule 3, and the return of a
  `ref` formal). It holds the self-host counterpart of native's parameter
  contract for handles (the TextBuilder boundary) and of its per-call handle
  checks, and runs before the release and escape owners, which is native's
  order (declaration, body walk, summary). Not the escape owner: the rule is
  a contract on the signature and the call, checked in dead code too. New
  code `anchored_handle_parameter_mode` maps to `PGY_SEM_TYPE_MISMATCH`,
  cause `semantic:slot_param:qualifier_missing`, fix
  `annotate-slot-param-qualifier`. Its return rule no longer refuses a
  returned `ref` anchored formal; the escape owner refuses it where it
  executes. A returned `own` formal stays `anchored_handle_copy` (native
  admits it and then fails in C).
- `ast_slot_release_admission_owner.pgy` (rules 4 to 7). It already owned
  release state and DeviceSlot moves; it now walks each body twice, once per
  native mechanism:
  - the release pass on the executed statements: a match arm whose first
    statement does not execute is skipped, and a block stops at the first
    statement that does not execute after one that does. It counts no move
    of an `own` or `ref` Slot/SecureSlot formal; an `inout` one stays a move
    (native fails in its C backend on those programs, so there is no native
    verdict to follow). It runs on source artifacts only: a tree rebuilt
    from MIR has lost the literal subjects, and the source pass already ran
    it (the escape owner and the body flow verdict do the same). On a
    `--mir-json` input with no source pass it does not run; the move pass
    does.
  - the move pass on every path up to a terminator, no literal pruning, each
    loop body walked again from its end state (break and return states
    included), no state past arms that all end; DeviceSlot own calls move,
    a later use is `slot_move_from_released`, and a `ref` DeviceSlot handed
    to `own` is `slot_borrow_escape` (native's call-argument check).
- `ast_body_type_bundle_assembly_owner.pgy`: the release admission now runs
  before the escape owner (native reports its body walk before the summary).
  This is safe for the escape cases the previous change ordered the other
  way: the release state no longer counts a borrowed Slot's own call as a
  move, so an escape in a loop or before a read still reports the escape.

Nothing is keyed on a fixture's name or shape. The handle class split
(DeviceSlot against Slot/SecureSlot) is native's: Slot and SecureSlot are its
`TYPE_KIND_SLOT` symbols with slot state, DeviceSlot a general boundary type
its move owner and call-argument check track.

## Results

- Gates (each extended here, all three already in the CI push steps):
  - `slot_borrow_escape_owner.sh`: 27 programs refused on native C and both
    default routes with native's first code (new: DeviceRead, DeviceWrite,
    ReleaseDeviceSlot of a borrowed device, `return slot`, and release
    authority reported before the escape), 2 programs run equal on native
    C/LLVM and default C (`slot_borrow_escape_paths_ok` now reads the slot
    after the skipped arm; new `slot_borrow_escape_builtin_paths_ok`).
  - `slot_release_flow_owner.sh`: 20 refused (new: four DeviceSlot move
    paths and the borrowed DeviceSlot own call on a loop that never runs),
    3 run equal (new `slot_release_dead_arm_paths_ok`).
  - `single_owner_handle_owner.sh`: six new parameter-mode programs refused
    with `PGY_SEM_TYPE_MISMATCH` on native C and both default routes, and
    `slot_parameter_modes_positive` running equal on native C/LLVM and
    default C.
  - All three PASS on `drv-a4` and `drv-fin`, and FAIL on `base-int3`
    (default C accepts `slot_borrow_escape_device_read`,
    `slot_release_device_dead_move` and `slot_default_parameter`).
- Probes (`/root/sf-results/all_*.tsv`, 194 programs: my 160 probes and the
  slot fixtures), default C against native C: 90 moved to native's verdict,
  82 already agreed, none moved away. 17 still differ for the reasons under
  "Found, not changed"; 5 changed but still differ: two Bool match subjects
  (now refused by the MIR producer), one SecureSlot program (refused later
  on the default route), `Clone` of a borrowed slot (now
  `PGY_SEM_BORROW_ESCAPE`, native `PGY_SEM_ANCHORED_HANDLE_COPY`), and the
  static-match program listed below.
- Every repository program that names a slot type and is outside the
  2,746-program list (69 files) plus the previous change's 66 probes, on
  default C and LLVM against the baseline (`sx_*.tsv`): 28 rows changed on
  C, every one to native's verdict; 28 on LLVM, 26 to native's verdict and
  two path programs now semantically admitted and refused by the LLVM
  route's Slot code generation, as the gates allow.
- Sweep of the 2,746 programs with `drv-fin` against
  `/root/sweep/int3_{c,l}.tsv`: no row changed on C or LLVM.
- On the final tree (`975979be1`, compiler source equal to this commit):
  codegen bootstrap gen2 == gen3 (127,253 lines); native oracle C emission
  of the driver source rc 0 (429 s); component contract and owner size caps,
  SoT edge (79 authorities, 145 carriers, CLOSED=65 BRIDGE=12 ACTIVE=2),
  SoT adequacy and gate reachability PASS; the language-word inventory
  regenerated for the new fixtures and this file, then the language
  registry PASS; `make slot-contract-test-smoke` and
  `make runtime-panic-codegen-test-smoke` PASS.
- Results are kept in WSL `/root/sf-results/` (probe tables `all_*.tsv`,
  `sx_*.tsv`, sweep rows `sweep_fin_{c,l}.tsv`, row diffs
  `rowdiff_fin_{c,l}.txt`).

## The previous list, item by item

1. A `ref` DeviceSlot passed to `DeviceRead`, `DeviceWrite` or
   `ReleaseDeviceSlot`: refused, native's first code (rule 1).
2. A default-mode slot formal and a slot passed to a default-mode generic
   formal: refused, `PGY_SEM_TYPE_MISMATCH` (rule 3).
3. An own call in a match arm a literal subject skips: admitted, with the
   same executed statements the escape owner reads (rules 4, 5). For
   DeviceSlot moves native counts that arm (rule 6), so the move pass does
   too; applying the escape owner's reachability there would have admitted
   programs native refuses.
4. First codes:
   - `return slot` of a `ref` formal: now `PGY_SEM_BORROW_ESCAPE` (rule 2).
   - Channel send of a `ref` handle: not aligned. The default route refuses
     every channel send at artifact admission
     (`statement_native_pipeline_only`, `PGY_MIR_SIGNATURE_UNSUPPORTED`)
     before any body fact exists; an escape owner cannot run first.
   - The four probes: the two that `Release` an own formal in an earlier
     function now report `PGY_SEM_BUILTIN_ARGS_INVALID` first, as native
     (release admission before the escape owner). A defer inside a dynamic
     `while` (native `PGY_SEM_DEFER_DYNAMIC_CONTROL`) and an `own T` generic
     formal (native "'own' parameter mode requires a boundary-visible type",
     `PGY_SEM_TYPE_MISMATCH`) still report `PGY_SEM_BORROW_ESCAPE`: the
     self-host front end has neither rule, and both are general rules (any
     defer, any `own`/`ref` type-parameter formal, `ref T` too), not slot
     rules. Adding them would change programs with no slot.

## Found, not changed

- `let c: Slot<Int> = Clone(slot)` and `let s: Slot<Int> = Make()` (a call
  returning a slot): native `PGY_SEM_ANCHORED_HANDLE_COPY` (any anchored
  initializer but a fresh claim, `type_checker_ownership_let.c`). The default
  route refuses them later with no public code, and `Clone` of a `ref` slot
  now with `PGY_SEM_BORROW_ESCAPE` (no retention row). The owner would be the
  single-owner verdict's anchored let rule, which needs the call's return
  type before it is resolved there.
- `Release(dev)` of a DeviceSlot: native `PGY_SEM_TYPE_MISMATCH` ("is not a
  slot"); the default route refuses it later with no public code.
- `inout` Slot formals: native fails in its own C backend, so these keep the
  move rule they had.
- A Bool match subject (`match true { ... }`): the semantic now admits the
  skipped-arm programs, and the default route's MIR producer refuses them
  ("MIR match subject type or variant fact is missing").
- `for i in 0..0` and a DeviceSlot move before an `if`/`else` return in a
  loop: native admits and runs them; the default route fails in MIR
  expression occurrence admission and MIR loop flow, as before.
- SecureSlot claims (`ClaimSecureSlot`) and SecureSlot C types are not on the
  default route, so SecureSlot programs that native runs are refused there,
  as before.
- A static match whose only selected arm returns (`match 1 { case 1: return
  1; }`) followed by a second `Release`: native's semantic admits it and its
  MIR fails; the default route used to refuse it (`slot_double_release`) and
  now admits and runs it (the statement after is not executed).
