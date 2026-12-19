# Default C for-each collection temporary scope · 2026-12-19 KST

Finding 3 of the [composed backend fuzz record](2026-12-19_composed_ownership_fuzz.md),
on top of `199a433cd`.

## Defect

The self-host C emitter (`stmt_emit.pgy`, the default C route) wrote a
for-each loop over a collection as

```
pgy_ai _pgyc_id = a;
for (int64_t _pgyi_id = 0; _pgyi_id < ...; _pgyi_id++) { ... }
```

with the collection temporary in the enclosing C block. Its name comes
from the loop variable (`CompilerSymbolCForEachCollectionTempName`), so a
second loop with the same loop name in that block declared it again and
gcc stopped with `redefinition of '_pgyc_id'`. Native C, native LLVM and
default LLVM ran the program and printed 33. The index temporary was
already scoped by the `for` header.

## Change

- The collection temporary and its loop are emitted inside their own C
  block (`{ pgy_ai _pgyc_id = a; for (...) { ... } }`). Range loops are
  unchanged, and the emitter admits nothing it did not admit before.
- `stmt_emit.pgy` counts 789 lines under its responsibility cap of 800;
  no cap was raised.
- No codegen seed is checked in. `codegen_bootstrap.sh` builds gen0 with
  native C and gen1 and gen2 from source, and its fingerprint receipt under
  `.tmp` changes with `stmt_emit.pgy`, so the seed is rebuilt; no tracked
  file holds emitted `_pgyc_`/`_pgyi_` C.

## Runs

gcc 13.3.0 and LLVM 18 in WSL Ubuntu 24.04. The base pair is
`/root/ts4-pf4/bin/pgy` and `/root/sweep/driver_g4`, both with compiler
code equal to `199a433cd`.

| Program | native C | native LLVM | default C, base | default C, change | default LLVM |
|---|---|---|---|---|---|
| two loops named `id` (the finding) | `33` | `33` | redefinition | `33` | `33` |
| two loops named `id`, with `break` and `continue` | `53` | `53` | redefinition | `53` | `53` |

A variant with a third loop inside an `if` and a loop named `id` over an
`Array<String>` is refused by both default routes at
`stage=range_facts` with the base and the changed driver alike; that
refusal is outside this change.

## Gates

- `PGY_SELFHOST_CODEGEN_SEED_GATES=deferred make CC=gcc -j4
  self-host-compiler`: exit 0 in 1811 s, 4.1 GB peak RSS. The installed
  driver carries the changed emitter (its default C route now runs the
  programs below).
- `/root/heavy.sh make CC=gcc self-host-codegen-bootstrap-test-smoke`
  (`codegen_bootstrap.sh`, then `foreach_slice_codegen_source_owner.sh`):
  `fixpoint ok: gen2 == gen3 (133701 lines)`; the Pergyra-built tool, lexer,
  parser, semantic, the 14 audit tools and mir_lower match their
  oracle-built copies. The run stopped at the fuzz generator step, 2255 s,
  4.1 GB peak RSS: `for-each collection type fact is outside the bounded
  graph subset`. That refusal comes before the changed emission. The base
  generator iterates `scope.arrays`, the same refusal that failed CI on
  `199a433cd` and that `0baa5e15f` on main fixes in the generator. An older
  gen2 (from `08797a87c`) refuses the same AST the same way.
- The remaining steps with this run's gen2 and parser AST producer, and the
  generator file from `0baa5e15f` in the scratch tree only (not part of
  this change): gen2 emits the generator with no `CODEGEN ERROR`, gcc
  builds it, and its stdout and corpus equal the native-built generator's
  on seed 1001 x8 (the bootstrap's arguments), 1001 x40 and 20261220 x60.
  `foreach_slice_codegen_source_owner.sh` (c, llvm): PASS in 12 s.
- `default_route_scalar_value_owner.sh` with two new inline programs
  (`foreach-reused-loop-name`, `foreach-reused-loop-name-exit`) on native
  C, native LLVM, default C and default LLVM: PASS in 36 s with the new
  pair. The base pair fails it at
  `default-c did not compile foreach-reused-loop-name`.
