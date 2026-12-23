# The compiler source without its manual releases · 2026-12-23 KST

The compiler source frees nothing by hand. 466 release statements are
deleted, and the bootstrap builds its second and third driver on the general
C route, which releases what a routine owns. Tree: WSL `/root/d26`, `8d6fa9788`, `aab64af70`, `ef68964f6`
on `1df7b6274`.
[Directive](../../agent_work_directives/manual_release_deletion_2026-12-23.md)

## Size

| | Files | Added | Deleted |
|---|---:|---:|---:|
| `src/self_hosted` | 85 | 139 | 1,009 |
| Whole commit | 166 | 498 | 1,927 |

Four source files are gone: `owned_string_join_owner.pgy`,
`ast_arena_storage_lifetime_owner.pgy`,
`body_type_bundle_storage_lifetime_owner.pgy` and
`routine_build_storage_lifetime_owner.pgy`. A fifth,
`ast_collection_indexed_string_borrow_storage_lifetime_owner.pgy`, is a test
fixture now.

## A shape the general route refused

With the manual releases gone, `CodegenTypeEnvStateOwned` fills a new
`Array<String>`, puts it into a record held by a local and returns the
record, and another routine grows the member. The general route refused it
with `final-retired-claim`. It now follows the Array to the constructor.
`direct_mir_compiler_source_shape_owner.sh` gained 23 programs: 20 run on
general C and LLVM under ASan with native's output, 10 of them without a
leak, and 3 are refused (a use after the constructor, a push after it, a
constructor on one branch only).

## Bootstraps

Both reach `gen2 == gen3` on the last commit of this landing: codegen at
134,420 lines, and the driver at 491,815 lines, its second and third
generation emitted by general C (2,316 s for the whole step, native build of
the first driver included). On the source before the last four commits, one
run each: codegen 908.92 s and 4,977,948 KiB, driver 1,708.24 s and
9,459,572 KiB, both under the 14 GiB limit.

## The driver the general route builds

The installed driver's whole source, as MIR and then through general C, one
run each under the 14 GiB limit:

| Step | User time | Peak RSS (KiB) |
|---|---:|---:|
| Source to MIR (402,853,374 bytes) | 28.25 s | 5,666,352 |
| MIR to general C (30,795,878 bytes) | 150.33 s | 7,053,204 |

The driver built from that C and the default build of the same source gave the
same output, status and diagnostics on 2,108 repository programs in nine modes
(tokens, AST, DIR, MIR, capability manifest, C from source and from MIR on the
default route, general C and general LLVM).

## Tests that went

- `type_env_state_borrowed_input_negative.pgy` pinned a refusal: a caller
  lent its Array to a routine that kept it. The routine copies its input now,
  so the program is safe and the refusal had no cause left.
- `routine_build_storage_lifetime_owner.sh`,
  `owned_statement_prefix_lifetime_owner.sh`, the two
  `json_owned_fragment_empty` files and
  `body_bundle_typed_retirement_probe.pgy` tested a deleted routine.
- `routine_build_copy_retire_probe.sh` failed on `main` before this change:
  native lands 1,680 whole-build clones in `SelfMirLowerForFromArtifact`. It
  is split into `routine_append_copy_probe.sh`, which passes, and
  `routine_entry_exact_rebind_probe.sh`, which still fails on that count. No
  CI target ran it.

## Fixed DRV-2

14 GiB address-space limit, 1,800 s per process, one run each, C and LLVM
side by side, nothing else running.

| Driver | Target | Wall time | User time | Peak RSS (KiB) | Outcome |
|---|---|---:|---:|---:|---|
| `47a5bbb3…` (`00375f52d`) | C | 2:04.30 | 119.60 s | 6,172,652 | Emits the program |
| `47a5bbb3…` (`00375f52d`) | LLVM | 2:06.01 | 119.26 s | 8,289,020 | Emits the program |

The C has 28,163,373 bytes (sha `c8f947b97ef80c4d`), the LLVM 90,482,607
(`46b966f063776d2b`). Time and memory are within 1.4% of the
[`4be9fb6f0` runs](2026-12-23_compiler_source_general_route.md#fixed-drv-2).

## Still open

- `CompilerRetireArrayStorage` and its caller registry, held by the fixed
  DRV-2 input.
- A record whose Array came through a constructor and which an `inout` callee
  grows inside the same routine keeps its storage until the process ends.
- An Array a constructor takes on one branch only is refused.

## Integration

- One battery ran on the twelfth commit. Passed: codegen bootstrap
  gen2 == gen3 (134,420 lines), driver bootstrap gen2 == gen3 (491,815
  lines), domain runtime zone sync, the preparation contract, the bootstrap
  policy corpus, all 125 core steps, 16 self-host steps and 62 gates steps,
  the Platform driver shard on C and LLVM, and 22 ownership, runtime and
  scalar gates run next to them, 15 of those with gcc's C23 default.
- The seed-step targets failed on one gate.
  `public_llvm_ir_json_diagnostic_receipt_owner.sh` keeps three programs the
  general route refuses, and one of them was `Clamp`, which `c96742a95` admits.
  Its own comment says to take another refusal of the same owner then. It is
  `IsErr(TryReadFile(…))` now, refused at the same stage; `Clamp` runs in
  `direct_mir_library_call_owner.sh`. With that edit in `c96742a95` all seed-step
  targets pass. No compiler source changed, so the other steps stand.
- An earlier round found the own-enum defect that `00375f52d` closes: the driver
  built by general C crashed on an invalid machine manifest.
- Platform `ci-linux` passed 98 of 99 steps. The other one compiles
  `slot_security.c`, which needs the OpenSSL headers.
- Sweep of 2,746 programs on the default routes against the 2026-12-05
  native rows: equal on C 1,557 before and 1,562 now, on LLVM 1,352 and
  1,399. Every changed row went from refused to equal, five on C and 47 on
  LLVM.
- Lowest free memory during the battery: 11.3 GB of 31 GB.
