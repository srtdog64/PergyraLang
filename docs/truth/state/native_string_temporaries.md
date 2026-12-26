# Native temporary String lifetime

Owner is the native temporary String lane. Local source tested on 2026-12-26
was `47555764611265101ca6a9378f24475de1ff0225` on main. The 43 unrelated
working-tree entries, including self-host collection edits, were excluded.
Publication and remote CI belong to the main worker.

## Scope at 475557646

- Checked semantic publications identify independent heap expressions and
  synchronous reads. Region allocations keep their existing owner.
- After DCE, [MIR](../../../src/compiler/mir/mir_string_result.c) carries a
  fresh String through a proven last read of a matched Result record or
  CharFromCode Option. Only the allocating edge grants retirement.
  Forwarding, retaining calls and missing flow rows grant no release.
- The C and LLVM emitters retire the allocation after the consumer evaluates.
  Ordinary callers keep the existing ABI. The [regression gate](../../../tests/ownership/temporary_string_smoke.sh)
  exercises mixed fresh and borrowed branches, skipped copies, invalid scalars
  and an external consumer that saves, reads and frees the original pointer.

## Local evidence at 475557646

- On Ubuntu-C-WSL, both native backends ran Alrescha's
  `tests/compiler_repros/text_edit_lifetime.pgy` and the earlier
  `measured-edit/repeat.pgy` unchanged. Each checked 1,000 replacements
  with text 420, caret 1 and anchor 1. LSan went from 10,000 B in 4,000
  allocations to zero per backend. The nine-case edit loop also ran clean.
- The temporary String gate, 3,421 semantic tests, 760 MIR tests and 115
  region checks passed. Six refusals retained their diagnostic codes and
  positions, five positive fixtures still emitted, on C and LLVM.
- The separate Alrescha candidate adds seven existing candidate5 files.
  Only that build ran the broader GUI set. All 44 C/LLVM stdout pairs
  matched and 30 emission checks passed. Generated C had unused-variable
  warnings. Main alone still refuses `ControlTargetAt` at gui_controls.pgy:189.
- Local binaries, SHA-256, fixture hashes and logs are under
  `.tmp/alrescha-string-475557646/`. The binaries use the same runtime.

## Open boundaries at 475557646

- The integrated IME snapshot retains 4,105 B in two transferred buffers.
  The compose contract retains 4,141 B in nine allocations. Both LSan runs
  exit 86 on each backend. Neither trace contains CharFromCode any longer.
  Next falsifier is successful HostComposition followed by a final read in
  Commit. Also check forwarding before any nested payload retirement.
- The repository size gate fails on the unchanged self-host
  `ast_collection_ownership_verdict_owner.pgy` at 600 counted lines, cap 599.
  Its blob matches base `372b55fb6`. Native size checks pass.
  No self-host substitution, bootstrap or remote CI result is claimed.
