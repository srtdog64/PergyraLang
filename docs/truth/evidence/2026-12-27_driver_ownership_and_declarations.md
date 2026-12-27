# DRV-2 declarations and cleanup · 2026-12-27 KST

This [collection lane](../lanes/collection_field_cleanup.md) run used
`365f8de759bbcf28a4f32de171601d4aabec7427` plus the changes in the
[execution plan](../../agent_work_directives/driver_ownership_closure_2026-12-26.md#follow-up-on-365f8de75).
The Linux source tree and output directories were separate from main.
The comparison used the native executable and fixed input inventory from
the [previous run](2026-12-26_installed_driver_ownership.md#default-driver-comparison).
No source program in that inventory changed.

## One write per expression node

The first local fixed point agreed at 595,800 lines. It still refused a
single source-to-C request for `driver_rung2_main.pgy` with
`borrow_boundary_escape`, `unproved_inout_copy_entry`, binding `types`.
Source-to-MIR and a separate general MIR-to-C request succeeded.
The direct source request also checks the reconstructed program.

A scratch trace of the expression admission import closure exposed two
rejected arguments to `DirectMirScalarProgramCellOperandsTaken`. Both
`types` and `literals` come from the expression set. Building a local
tree first still left two write paths. Moving both paths into the same
function with separate writes also made the ordinary clone call fail
that check. The final [operand planner](../../../src/self_hosted/compiler/direct_mir/scalar_program/direct_mir_scalar_program_cell_operand_owner.pgy)
builds child rows before parents. The [existing writer](../../../src/self_hosted/compiler/direct_mir/scalar_program/direct_mir_scalar_program_logical_record_clone_owner.pgy)
appends each typed step once for both kinds of plan. The depth guard,
declared types, shared literals and operand spans remain checked.
No change to the collection admission rule was needed.

The scratch trace temporarily collected more than the first rejection.
A whole-source diagnostic build exhausted the original address-space
limit. Neither its verdict nor its output counts as acceptance.
The regular installed driver ran the checks below without instrumentation.

## Local build and scale

We used Clang 18.1.3 on Linux with the release profile and the existing
14 GiB address-space limit. The single seed-only job timed out at 1,800 s
during Clang compilation of the second code generator. We compared
`gen1.c` and `gen2.c` byte for byte, checked the captured raw output,
source graph and build key, then compiled that same `gen2.c` with
[the bootstrap compile step](../../../tests/self_hosted/parity/codegen_bootstrap_compile_leg.sh).
The [receipt owner](../../../tests/self_hosted/parity/codegen/codegen_bootstrap_seed_receipt_owner.sh)
recorded its source and binary. The normal prebuilt-seed gate admitted
the receipt and ran eight positive and twenty refusal checks in 1,102 s.
This does not turn the original timeout into a passing single job.

The [driver build](../../../tests/self_hosted/parity/driver/self_host_compiler_build.sh)
took 1,591 s. Both C files had 595,588 lines and matched byte for byte.
The installed executable matched the second generation. The bootstrap
reported 19 unreachable-statement warnings. Generated C diagnostics
included const qualification, non-void fallthrough and declarations
after labels. The build was not warning-free.

| Receipt or file | SHA-256 |
|---|---|
| Native compiler | `f8d8b5536da4dae1acdc03f1880a8520315a8edfd33e9e5b5ce14f1f189ffa5b` |
| Self-host source graph | `d27b494416e4e7230f8bd8212b3e2280f08c1f89f3aa7b49cfc43b72de6c2bae` |
| Code generator | `d1faaae5d3b93d6e1de8ab8b387c404b2f4085702805ef37ad4eaee5c1fab635` |
| Driver gen2.c and gen3.c | `92d88ba0be99f3923d19b38fbba2a5dd6a047bf59f1573be61f5968c683b08b2` |
| Installed driver | `9511b1d628a2750f4302f06aeea7db8c1db40ce6af7f973150cc5fe7c0b2cd33` |

The [installed source test](../../../tests/self_hosted/parity/driver/installed_driver_source_scale.sh)
rejected an unobserved bootstrap request without writing a file.
It compiled the full `driver_rung2_main.pgy` directly in one process
per target, validated both process receipts, then checked C with GCC
and LLVM with `opt -passes=verify`.

| Target | Seconds | Peak KiB | Artifact SHA-256 |
|---|---:|---:|---|
| C | 344.10 | 10,972,216 | `4ac9fb2f032eb942880264b3a879d4032fa8e6ecf05524a22f78e11b4366a675` |
| LLVM | 400.71 | 10,094,928 | `89941c471ef91a7cef11a6723b19bdb24ed8965024f606735d6604e4d2e0eafc` |

## Execution and refusal checks

- The [default route gate](../../../tests/self_hosted/parity/direct_mir/default_route_native_runtime_parity_owner.sh)
  requires successful native-equivalent C and LLVM executions of the
  party, the recursive receiver, explicit and omitted shared defaults
  and the zero-initialized field. The party prints `1`. The receiver
  prints `[]`. The [clone gate](../../../tests/self_hosted/parity/direct_mir/direct_mir_subject_clone_owner.sh)
  also runs the two original programs through the general MIR backends
  with stack and register roots disabled for leak detection.
- [Shared defaults](../../../src/self_hosted/hir/ast_shared_field_default_owner.pgy)
  are admitted by type before use. The [role slot reader](../../../src/self_hosted/mir_lower/program_declaration_role_slot_owner.pgy)
  checks the name, ability, dynamic flag and uniqueness. The party check
  covers six altered slot rows on both backends. Missing, repeated or undeclared
  abilities must fail before publication.
- The [cell checks](../../../tests/self_hosted/parity/direct_mir/direct_mir_cell_state_owner.sh)
  ran 99 programs on each target, 78 without leaks. Ten negatives
  were refused. The two backends rejected all 1,766 altered cell
  projections and all 12 separate party slot projections. The SoT
  edge gate checked 80 authorities and 147 derived carriers.
  Component caps, generator drift and keyword checks passed.
- The [landing test](../../../tests/self_hosted/parity/ownership/collection_copy_landing_execution_owner.sh)
  matched native execution on 17 programs per target with its existing
  leak list. The [algorithm gate](../../../tests/backend/algorithm_ownership_lsan_gate.py)
  passed 57 fixtures and another 27 in the element, literal, map and
  String scopes. All three [negatives](../../../tests/backend/memory_algorithm_negative_gate.py)
  passed. That LLVM sanitizer check covers the linked runtime. The
  record array and subject clone checks also instrument generated IR.
  All nine additional lifetime checks passed, covering rebound text,
  moved fields, owned and inout formals, observed and moved records,
  String call results, clone sources and terminal String arrays.

## Where the allocations went

The previous plan could lose the cleanup obligation when a local had
several definitions, when a fresh String crossed a call, or when a
record held a temporary loan. Overwriting a descriptor then lost the
old allocation. A missing exit recipe also left the final generation
alive. The [replacement owner](../../../src/self_hosted/compiler/owned_local_replacement_owner.pgy)
checks the origins, readers and recipe of each generation. Both emitters
consume the same per-operation displacement after the held-release check.
The [result owner](../../../src/self_hosted/compiler/owned_result_lifetime_owner.pgy)
checks copied returns across recursive calls, including a grounded
copying exit in each participating routine.

| Previously leaking stress input | Bytes per route before | Allocations before |
|---|---:|---:|
| s01_deep_tree_churn | 93,581 | 7,344 |
| s02_alias_web | 53,336 | 2,934 |
| s03_string_storm | 14,370 | 900 |
| s04_collections_mix | 66,243 | 1,860 |
| s06_inout_recursion | 861 | 163 |
| s07_recursive_build | 12,154 | 1,184 |
| s10_handoff_matrix | 1,600 | 200 |
| s12_escape_traps | 4,982 | 800 |
| s15_static_return_text | 920 | 200 |
| s17_formal_lane_text_uses | 300 | 50 |
| Total | 248,347 | 15,635 |

The [stress check](../../../tests/self_hosted/parity/ownership/ownership_cleanup_stress_owner.sh)
first timed out at 300 s with 71 of 92 rows while other tests ran.
With a Linux-only PATH the complete run took 112.22 s and a repeat
under the original 300 s limit took 103.70 s. Both returned identical
verdicts. The sorted rows matched the [new baseline](../../../tests/cases/ownership_cleanup_stress/baseline.tsv).
The verdict file has SHA-256
`8b5f2c37e771988db431685f45e46fa6a6218554d4e7b43772ca22f4d56b37dc`.
Each of general C, general LLVM, default C and default LLVM had 19
clean runs, zero bytes leaked and four expected borrow refusals.
The stress programs were unchanged.

The [two controls](../../../tests/self_hosted/parity/direct_mir/direct_mir_record_field_array_abi_owner.sh)
previously retained 235 bytes in seven allocations and 219 bytes in five.
The [loan analysis](../../../src/self_hosted/compiler/owned_record_array_loan_owner.pgy)
tracks an exact borrowed slot up to its overwrite. The displaced loan
belongs to the caller. A read-only iterator returning text copies the
selected field before the caller can retire the array. Both controls
and their interleaved and post-return overwrite variants require native
output and zero leaks on both general backends. The retained variant
also exercises the literal fallback.

## Fixed input comparison

We repeated all 5,764 default builds in 1,312.75 s. The 2,882 paths
have the same SHA-256 as the [original inventory](2026-12-26_installed_driver_ownership.md#default-driver-comparison).
The reference is the recorded native LLVM execution when available
and native C for four more inputs. The two native runs disagreed on
five shared inputs. For the 723 files with no reference executable
we compared only admission. As before, builds had a 120 s limit.
We compared exit status and SHA-256 of stdout after removing CR
in an isolated Bubblewrap directory with a ten-second run limit.
An equal nonzero status, including a timeout, is still a failed run.

| Inputs | Target | Equal, exit 0 | Equal, nonzero | Different | CODEGEN ERROR | Other build failures |
|---|---|---:|---:|---:|---:|---:|
| V1, 2,009 native admissions | C | 1,605 | 16 | 0 | 78 | 310 |
| V1 | LLVM | 1,564 | 16 | 0 | 127 | 302 |
| All, 2,159 native admissions | C | 1,755 | 16 | 0 | 78 | 310 |
| All | LLVM | 1,711 | 16 | 0 | 130 | 302 |

On the larger set both targets matched 1,675 successful executions,
or 1,690 including equal failures. Outside that set C built 62 files
and LLVM built 45 for which neither native backend had an executable.
Compared with the [C and s05 fix](2026-12-26_c_parity_record_array.md),
neither target lost a build, lost a matching execution or added a
self-host-only admission. LLVM gained six programs. In addition to
the party and receiver they were `declared_result_unbuilt_intent_audit_valid`,
`intent_step_action_route_valid`, `intent_subject_keeps_string_landed_valid`
and `world_member_subject_action_route_valid`.

The ordered comparison rows had SHA-256
`491acbbf10e5fc54935b5b27cecff8a49d05db25ba8912ced68dbbe695f648f7`.
The default C route still uses reconstruction for some programs.
Runtime agreement here does not establish identical C artifacts
or removal of that path.

## Limits

The separate cell suite still lists 21 programs with leaks.
The separate record and clone gates still check existing allowances,
including the unproved builder and the returned Option and lent
outcome cases. No allowance was added.

Four extra controls preserve native output on both general backends
but retain memory. We disabled the sanitizer's leak exit status for these probes,
compared stdout and counted each report separately. Each measurement below
is per backend. These are observations, not permitted leak budgets.

| Variation | Missing lifetime fact | Bytes / allocations |
|---|---|---:|
| Replace index 0 while the loan remains at 1 | Mixed owned and borrowed slots at exit | 235 / 7 |
| Skip the overwrite when `values[0] != 3` | Which generation survives each branch | 221 / 5 |
| Keep `held = pack.rows`, replace the field and read both | Last read of the previous field through its surviving alias | 16 / 2 |
| Set `rows = next` and read both names | One final owner when the donor remains live | 16 / 2 |

For the first two controls start with `local_record_borrowed` in the
[record test](../../../tests/self_hosted/parity/direct_mir/direct_mir_record_field_array_abi_owner.sh).
Change only the index of its `ArraySet` from 1 to 0 for the first run.
For the second, keep index 1 and wrap that write in
`if values[0] == 3 { ... }`. The input supplies 11. For the other
two controls run each of these sources separately through the same
verified MIR and sanitizer steps.

```pergyra
struct Pack {
    rows: Array<Int>;
}
func Main() -> Int {
    var pack: Pack = Pack([4, 5]);
    let held: Array<Int> = pack.rows;
    pack.rows = [8, 9];
    Log(held[0]);
    Log(pack.rows[0]);
    return 0;
}
```

```pergyra
func Main() -> Int {
    var rows: Array<Int> = [4, 5];
    let next: Array<Int> = [6, 7];
    rows = next;
    Log(next[0]);
    Log(rows[0]);
    return 0;
}
```

This run does not close the nominal-field SoT bridge, establish
whole-language memory safety or certify V1. The separate oracle join
and required CI jobs on a single published revision remain with
integration.
