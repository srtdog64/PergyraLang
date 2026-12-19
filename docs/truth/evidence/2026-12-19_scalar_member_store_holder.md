# Scalar member store is not another holder (2026-12-19)

## Change

`DirectMirOwnedHeldStorageWalk` (`src/self_hosted/compiler/owned_record_held_storage_owner.pgy`)
walks the storage a grown record may share. It walked every member store
root, including an Int local, so `s.k = a` after `let a: Int = s.n` made `a`
another holder of `s`, and the member-path mutation owner refused the routine
on default LLVM:

```
CODEGEN ERROR: direct MIR member path mutation changes storage another holder still names: holder=0 local=1
```

The walk now drops a node whose type is a known scalar (Int, Bool, Long,
Float), through `DirectMirOwnedKnownScalarType` in
`owned_storage_release_plan_owner.pgy`. The two places that spelled the same
rule inline (the record storage mode and the return closure) use it too. Any
other type, including one no retirement recipe supports, is still walked.
The walk's result only decides refusals; it does not change emitted code.

The composed fuzz generator met this refusal when default LLVM compiled the
generator itself (`scope.inout_array = changed;`), and worked around it with
a direct constructor.

## Runs

Driver: quick build (`PGY_SELFHOST_CC_PROFILE=test`) of 199a433cd plus the
change, against `/root/sweep/driver_g4` (compiler code equal to main).

| Program | Old default LLVM | New default LLVM | Native C under ASan |
|---|---|---|---|
| scalar member store (`s.k = a`) | refused, holder=0 local=1 | prints `1 1` | `1 1` |
| scalar call result stored (`s.k = Count(rows)`) | prints 10 | prints 10 | 10 |
| Array local stored, then grown (`s.xs = a`) | refused, holder=1 local=0 | refused, holder=1 local=0 | 9 |

The ten `tests/cases/function_param_flow_summary` programs the last sweep
(it11) refused with the member-path messages keep the same verdict on default
LLVM with both drivers: the four `_invalid` programs and the six `_valid`
programs whose other holder is rebound or unused after the mutation (the
ordering limit recorded in 8cf70d196).

`shared_storage_copy_landing_owner.sh` now runs the scalar member store on C
and LLVM and refuses the Array member store and two of those invalid programs
on direct LLVM: PASS in 8 s with the new driver; the old driver fails it at
`scalar_member_store was refused on llvm`.
