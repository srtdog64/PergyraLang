# Cell and alias cleanup · 2026-12-27 KST

The [collection lane](../lanes/collection_field_cleanup.md) tested the
[planned changes](../../agent_work_directives/driver_ownership_closure_2026-12-26.md#cell-storage-and-live-aliases-on-bf74153a7)
on top of `bf74153a71e4f379f5e730938cba6c80eb8a1e24`. That commit
is the published baseline on `codex/c-parity-record-cleanup-1226`.
This run covers an uncommitted follow-up in a separate Linux tree.

## Fixed replay

The original 21 [cell programs](../../../tests/self_hosted/parity/fixture/cell_state)
are unchanged apart from removing their measured leak allowances. We
checked each body against the baseline. The four [loan and alias
controls](2026-12-27_driver_ownership_and_declarations.md#limits) run
as programs in the [record-array gate](../../../tests/self_hosted/parity/direct_mir/direct_mir_record_field_array_abi_owner.sh).
The baseline numbers below are per general MIR backend. Both backends
gave the same counts. We compared stdout independently of leak status.

| Program | Old bytes | Old allocations | New bytes / allocations |
|---|---:|---:|---:|
| 21 cell programs combined | 431 | 63 | 0 / 0 |
| `local_record_other_slot` | 235 | 7 | 0 / 0 |
| `local_record_skipped` | 221 | 5 | 0 / 0 |
| `local_array_holder` | 16 | 2 | 0 / 0 |
| `local_array_donor` | 16 | 2 | 0 / 0 |
| All 25 | 919 | 79 | 0 / 0 |

The published default C driver left 2,279 bytes in 139 allocations
across these 25 programs (1,791 / 123 in cells and 488 / 16 in controls).
Default LLVM matched the general total of 919 / 79.

The 25 programs ran on general MIR C and LLVM and on default source C
and LLVM. All 100 executions exited zero with expected stdout and empty
sanitizer stderr. Each source artifact matched the general artifact
byte for byte on the same backend. The direct replay used Clang 18.1.3
at `-O0`, ASan and UBSan, with leak detection enabled, stack and
register roots disabled, and a distinct leak exit code (69). For LLVM
we marked the emitted functions `sanitize_address` before compiling
the IR and linked the sanitized runtime. This does not add source-level
UBSan checks to pre-existing IR.

## Ownership decisions

- [Cell storage](../../../src/self_hosted/compiler/direct_mir/direct_mir_identity_cell_state_owner.pgy)
  keeps independent storage for String fields and supported text records.
  A store copies before retiring its previous backing. An earlier read that
  survives replacement uses the reader's frame. Only independently owned
  inputs with a proven final use can be released. A value-result copy
  crossing the frame has a separate [receiving owner](../../../src/self_hosted/compiler/owned_inout_argument_owner.pgy).
  A second unproved alias still blocks that transfer.
- [Record-array loans](../../../src/self_hosted/compiler/owned_record_array_loan_owner.pgy)
  follow each proven slot. A write to another slot or a skipped branch
  used to prevent cleanup of the entire array. The frame now tracks which
  elements still belong to the caller when that can differ at exit.
  The taken branch, skipped branch and interleaved writes all run.
- [Replacement](../../../src/self_hosted/compiler/owned_local_replacement_owner.pgy)
  checks the entire member path. A reader that still holds the old field
  keeps its release until exit. For whole-array assignment the destination
  releases the old buffer and becomes the sole final owner of the new
  one, even when the donor remains readable. This covers a bounded
  straight-line assignment with proven uses.
- The old source C handoff bypassed these decisions. An intermediate
  build passed all 25 MIR tests while the same 21 cell programs still
  leaked on default C. The existing
  [storage demand](../../../src/self_hosted/compiler/direct_mir/scalar_program/direct_mir_scalar_program_local_storage_demand_owner.pgy)
  now uses the declaration, receiver and parameter facts. Refusal after
  handoff is terminal. A missing shared initializer preserves the field
  name along with the original stage, node and row.

## Test-profile build and replay

The [earlier receipts](2026-12-27_driver_ownership_and_declarations.md#local-build-and-scale)
identify the native compiler, code generator and baseline driver.
We compared all 2,716 source paths in the earlier receipt. Only the 33
compiler files in this patch differed. The 33 compiler files, 33 test
files and generated word inventory matched the branch worktree
after line-ending normalization.

The recorded code generator compiled `driver_bootstrap_main.pgy` with
`--source`. Clang built the local candidate at `-O0` with
`-fwrapv -fno-strict-aliasing -std=c11 -DPGY_RUNTIME_MAX_FILE_BYTES=2147483647u`,
the source and runtime include paths, and pthreads. It reported 397
warnings in generated C (312 discarded qualifiers, 63 missing returns,
22 unused values). The native manifest and the driver's validated
replay matched. This executable was compiled from seed C.

| File | SHA-256 |
|---|---|
| Driver C | `76b5cc74037d895288007f9b8fb4121dfb435e13ddc505525a9664a448595a02` |
| Candidate driver | `1beea0da4f84cd8be6457c3e9065fd36ea81255e8543099a81433f44c9d89ecb` |
| Machine manifest | `44872a80153f54b29a207a5b96abd746ef289b0ebbfdc4220bdfd28c8789b4f2` |

To repeat the focused gates on Linux, set `PGY_BIN` and
`PGY_SELF_DRIVER_BIN` to the corresponding absolute executable paths
and put the matching machine manifest beside the driver.

```bash
set -euo pipefail
export PGY_SELFHOST_CC=clang
suite=tests/self_hosted/parity
bash "$suite/direct_mir/direct_mir_cell_state_owner.sh"
bash "$suite/direct_mir/direct_mir_record_field_array_abi_owner.sh"
bash "$suite/direct_mir/default_route_native_runtime_parity_owner.sh"
bash "$suite/ownership/ownership_cleanup_stress_owner.sh"
```

## Integration checks

- The [cell gate](../../../tests/self_hosted/parity/direct_mir/direct_mir_cell_state_owner.sh)
  ran 100 accepted cases per general backend with no leaks, checked
  11 refusals and rejected all 1,780 forged rows. It also compared 24
  source projections per backend and checked terminal copy-out refusal
  without an artifact. The record gate compared five more per backend.
- [Stress](../../../tests/cases/ownership_cleanup_stress/baseline.tsv)
  matched the sorted baseline exactly. All 19 admitted programs per
  route were clean, including `s05_record_array`. The 16 expected
  refusals across the four routes were unchanged.
- Default runtime parity passed, including four C storage boundaries
  and the `Count.current` diagnostic. The canonical MIR projection,
  subject clone, parallel block, Zone/World sync and carriage, SoT
  authority, component and language registry checks passed. Zone sync
  used the prebuilt code generator. The parallel gate rejected all
  1,246 forged rows and retained its measured 12 leaking cases out of 78.
- The String rebind, left-argument release, tagged-value, String return
  path, moved-field, observed-record, owned String result, record-clone
  source, inout rebind and moved formal gates passed with their existing
  control cases. Five more prior leak expectations were removed after
  measurement (three parallel field cases, one rebound and one retained
  field). The tagged-value gate rejected 554 forged rows.

## Release driver

The separate [driver build](../../../tests/self_hosted/parity/driver/self_host_compiler_build.sh)
used the prior code generator, Clang release profile and a fresh
output directory. The driver seed C matched the earlier test-profile
input. The fixed-point seed job and local installation took 806.35 s.
Both generated C files matched byte for byte at 597,697 lines.
The installed executable matched gen2. Clang issued 36,277 warnings
for gen2, including 32,900 declarations after labels and 3,372
parenthesized equality checks. The release build was not warning-free.

| File | SHA-256 |
|---|---|
| Source graph | `1c2d1456e290ff58c92fa37e99e8a4740eb11a0edefbf4689062583cb2db1462` |
| Full bootstrap MIR | `18c69ced2777d5f6b11da480171558f86a8b386f121db68ef89dbb1b36c12569` |
| Gen2 and gen3 C | `6251d397211247d92e744fcf8391f4e6061d51b8a0004ab80d097767df194d54` |
| Installed driver | `dabb85e9eb2945ba3c136ad5973760d1ffe36c4a6f2fe62cf648019a847ccaee` |

We repeated the 25 programs on all four routes with this executable.
Each of the 100 runs matched its expected output with no sanitizer
findings. All 50 C and LLVM artifacts matched the corresponding
test-profile projections. The cell, record-array, stress
and default-parity gates passed again. We also repeated the full
default-source cell sweep on this driver.

The [full source check](../../../tests/self_hosted/parity/driver/installed_driver_source_scale.sh)
first ran on the unoptimized seed. Its C request hit the existing
14 GiB virtual address limit (exit 134 after 1,106.39 s including
process cleanup, peak 13,843,636 KiB resident). It did not reach LLVM.
With the installed release driver, the same check rejected an
unobserved bootstrap request and produced C and LLVM directly from
`driver_rung2_main.pgy` within the original limit. Both process
receipts validated. GCC accepted the C with warnings and
`opt -passes=verify` accepted the LLVM IR.

| Target | Seconds | Peak KiB | Artifact SHA-256 |
|---|---:|---:|---|
| C | 174.45 | 11,002,140 | `86a8e8a73b1ddce69035a32fb65b84a2cc17292bee2ac9629fc1d314690bb786` |
| LLVM | 159.58 | 10,133,000 | `d7196cf7b81a2935334abccac2c362bc2d320450e179ab16027898cc0f688d3b` |

The prebuilt generator and seed-side fixed point do not cover the
separate oracle join or required CI.

## Fixed default-driver comparison

We repeated the [previous comparison](2026-12-27_driver_ownership_and_declarations.md#fixed-input-comparison)
on the same 2,882 paths with the same native reference and limits.
The inventory SHA-256 was
`073ac3ea81be2cc0ab9b9584a1e739478e30bb16e48816f5b551f4849879b721`.
The 5,764 build attempts took 491.50 s with the unoptimized seed.
The installed release replay took 176.09 s and matched every recorded
outcome from the test profile. The recorded build and
execution outcomes for the 2,159 inputs with a native reference were
unchanged. Equal nonzero results still count as unsuccessful.

| Target | Equal, exit 0 | Equal, nonzero | Different | Codegen refusal | Other build failure |
|---|---:|---:|---:|---:|---:|
| C | 1,755 | 16 | 0 | 78 | 310 |
| LLVM | 1,711 | 16 | 0 | 130 | 302 |

For the other 723 inputs we checked admission only. Default C now
builds 60 and LLVM 45. C stopped accepting
`receiver_unsupported_ref_return_invalid` and
`subject_action_returns_self_ref_invalid`. Both fail in terminal
return admission. This does not establish the native semantic reason.

## Integration preview

Against `9b218b26dc057f384668d060b4b6f946be01cb93`, the combined
source and test changes from this branch applied in a separate tree.
The only overlapping path was the generated language-word inventory.
We rendered it from the combined inputs. The registry, component and
SoT gates passed there after the scratch tree was given its own Git
index and the referenced documentation. This is a static integration
check. Executable results above belong to the isolated branch inputs.

## Limits

The separate default-source sweep also ran the same 100 positive
cell inputs per target without leaks. LLVM refused all 11 negative
inputs. C refused ten. The remaining
[array-field clone](../../../tests/self_hosted/parity/fixture/cell_state/array_in_subject_clone.pgy)
has a growable field outside the in-place storage contract. General
MIR rejects it. The pre-existing default C path prints 1 and 3 and
leaves 32 bytes in two allocations. Baseline and candidate emitted
identical C and reproduced the same leak. Refusing all such source
programs would lose an existing native-equivalent C execution.

Two other cases in the tagged-value suite still have a listed leak.
`fallback_cell_none` now retains 4 bytes in one allocation and
`fallback_cell_some` retains 3 in one. Both need the origin of
the selected String at the coalescing expression. Neither case
belongs to the 25-program replay. Other suites still contain
listed leaks. No whole-language safety, same-revision CI or V1
claim follows from this local run.
