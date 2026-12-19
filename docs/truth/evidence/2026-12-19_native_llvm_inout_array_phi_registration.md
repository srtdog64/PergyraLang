# Native LLVM Array registration of a joined inout parameter · 2026-12-19 KST

Finding 4 of the [composed backend fuzz record](2026-12-19_composed_ownership_fuzz.md),
on top of `199a433cd`.

## Defect

`bin/pgy X.pgy --native-pipeline --backend=llvm` stopped with
`LLVM array operation 'ArraySet' requires registered Array<T> local 'xs'`
when a loop rebound an inout `Array<Int>` parameter before the set. Native
C ran the program and printed 2. One straight-line `xs = Clone(xs);`
compiled.

Native MIR gives the loop header a PHI `xs.2` for the parameter
(`local_ref` `parameter:1:0`) with no ABI type of its own. The blocks after
the loop bind `xs` to the storage of `xs.2`, and an array operation finds
its receiver by name and storage. `llvm_mir_local_allocas.c` registers a
version made by a reassignment or a join PHI with the element type of its
binding's declared type, but it looked the binding up among source-local
declarations only, and a parameter is not one. So `xs.2` was never
registered. A straight-line rebind worked because that assignment carries
`Array<Int>` as its own ABI type. An `if`/`else` that rebinds the parameter
on both branches joins at a PHI too and failed the same way
(`ArrayPush ... requires registered Array<T> local 'xs'`), as did a range
loop over an inout `Array<String>`.

## Change

- The registration resolves the binding with
  `mir_collection_binding_type_name`, the MIR owner that maps a binding
  identity to a local's or a parameter's declared type and returns NULL
  when the identity is unknown or names both. Its declaration moves from
  `mir_branch_source_facts_internal.h` to the public
  `mir_branch_source_facts.h`.
- A binding with no resolvable type still registers nothing, so the
  array operation keeps its refusal.

## Runs

gcc 13.3.0 and LLVM 18 in WSL Ubuntu 24.04. Base native is
`/root/ts4-pf4/bin/pgy` (native code equal to `199a433cd`).

| Program | native C | native LLVM, base | native LLVM, change |
|---|---|---|---|
| loop rebind, then set (the finding) | `2` | refused | `2` |
| same, reads `xs[0]` after the set and the caller's `a[0]` | `4 2 4` | refused | `4 2 4` |
| `if`/`else` rebind, push, set, index read | `9 6 10 9` | refused | `9 6 10 9` |
| range loop over inout `Array<String>`, push, set | `5 z n` | refused | `5 z n` |
| one straight-line rebind, then set | `2` | `2` | `2` |

The default LLVM route still refuses these programs at
`stage=indexed_assignment_target`; that self-host gap is not part of this
change.

## Gates

- `tests/backend/compare_backends.sh` with three new cases
  (`inout_array_loop_rebind_set`, `inout_array_loop_rebind_set_read`,
  `inout_array_branch_rebind_push`, each with `expected.stdout`), run on
  the 78 cases whose names contain `inout`, `phi`, `rebind` or `loop`:
  78 PASS in 23 s. The base native passes 75 and fails the three new cases
  with the registration refusal.
- The whole backend_compare corpus with the changed native compiler
  (`PGY_BACKEND_COMPARE_JOBS=4`): exit 0, 995 PASS in 279 s.
- The backend_compare inventory check passes.
- Native LLVM IR of `src/self_hosted/codegen/main.pgy` (1,118,852 lines)
  is the same, byte for byte, from the base and the changed compiler; both
  compile it with exit 0 at 1.5 GB peak RSS.
