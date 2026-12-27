# Installed MIR driver and collection lifetimes · 2026-12-26 KST

## What changed

The [previous run](2026-12-26_compiler_scale.md) could emit the verified
MIR but exhausted the address space on both direct source requests.
A scratch trace of the older projection recorded 38,904,313 fragments
for a 435,038,620-byte join. The general MIR build from the same source
already finished both requests. The [installer](../../../tests/self_hosted/parity/driver/self_host_compiler_build.sh)
now checks the seed, source graph, both generations and binary before
installing gen2. A host that compiles transferred C checks the versioned
source receipt. The fixed-point join still requires the independent
native oracle in CI. No increase to the 14 GiB process limit.

The [C source claim](../../../src/self_hosted/compiler/driver/driver_rung2_scalar_c_substitution_owner.pgy)
uses the admitted current-source evidence and [local storage demand](../../../src/self_hosted/compiler/direct_mir/scalar_program/direct_mir_scalar_program_local_storage_demand_owner.pgy).
A claim commits the request to general MIR emission. A refusal there
ends the request. An unclaimed program can still go through MIR to AST.
The [written copy](../../../tests/self_hosted/parity/fixture/formal_element_copy_stage1/explicit.pgy)
and [inferred copy](../../../tests/cases/inout_formal_element_store/constructor_argument_then_set_copied_valid.pgy)
are now both strict controls. The call handoff records zero compiler
copies in the former and one in the latter. Both print `first` and
`77`. Previously the written copy leaked 71 bytes in five allocations
on default C.

- In s14 the general emitters clone each supported record element and
  its independent Int arrays. The [release plan](../../../src/self_hosted/compiler/owned_record_array_copy_owner.pgy)
  binds each owned child. A record with an unsupported text array
  still fails projection. The two-array control reads `56, 12, 12, 22`.
  Its read-only twin needs no compiler copy.
- In s18 every insertion into a fresh, unshared local array must carry
  the normalized mixed String result. A zero source binding cannot
  justify a release. A second output through an inout holder must stay
  live. The [field path check](../../../tests/self_hosted/parity/direct_mir/direct_mir_string_result_field_path_owner.sh)
  caught an earlier candidate retiring that output too soon.
- The first corpus comparison on `446a019a0` found one newly accepted
  [negative](../../../tests/cases/function_param_flow_summary/by_value_lend_then_shallow_clone_grown_invalid.pgy)
  on both backends. The copy for a field write had also authorized
  growth. The [statement planner](../../../src/self_hosted/semantic/ast_collection/ast_collection_exclusive_statement_mutation_owner.pgy)
  keeps the growth refusal. With and without a preceding write, the
  [refusal owner](../../../src/self_hosted/semantic/ast_collection/ast_collection_exclusive_refusal_site_owner.pgy)
  reports `grown`, `Array<Int>` and the first push. Neither publishes MIR.
  This conservative check can refuse a fresh redefinition of the same
  holder until the planner can prove which definition reaches the growth.

## Installed driver and DRV-2

Code at `fd6f657e74d43f1ad637288ba23c8cda3c7ed871` includes the AIR
changes from `d74e908e6`. We compared all changed files with the Linux
snapshot. We used the unchanged local native compiler and codegen seed
on Ubuntu under WSL. The comparison installation came from `ec18364d5`. SHA-256 values follow.

| Input | SHA-256 |
|---|---|
| Local native | `f8d8b5536da4dae1acdc03f1880a8520315a8edfd33e9e5b5ce14f1f189ffa5b` |
| Codegen seed | `1643e30b331e4f8632a2d3b97ce40076e7e074d9d316673026181afdee229c79` |
| Comparison driver from [CI](https://github.com/srtdog64/PergyraLang/actions/runs/51911581277) | `a62a23c72d834b5c2bee919f3dc136c89ea353d93d37ae61939e9cf121d69112` |
| Gen2 and gen3 C | `33dada22ea0209605351d2ad177a67a4cd529cd8482811052837c300bae038c3` |
| Installed gen2 executable | `5be18e613ec547ea091da39b58d7d1a0916c41e9139cd892fec3f45b7327cbfe` |
| [Fixed MIR](../decisions/2026-12-17_fixed_drv2_input_owned_string_paths.md), 377,264,796 bytes | `9d809a103efffbf6c3227fe0a1671e5be73a0a02893a51b58c93a8c01c5cf183` |

The release build used Clang 18.1.3. The gen2 and gen3 outputs were
byte-identical (36,115,042 bytes). A second invocation reused the same
binary. Clang emitted 35,984 warnings while compiling gen2, mainly
labels before declarations and parentheses around comparisons.

| Request | Wall seconds | Peak RSS KiB | Artifact SHA-256 |
|---|---:|---:|---|
| Direct source C | 200.37 | 10,934,948 | `70152771898920e770a2ee6b856e350b7fe0ca496d7634361dea8acbf8e9a9c7` |
| Direct source LLVM | 212.98 | 10,021,636 | `d02397c6af8cddbe5919bb5ab8d1a3eb3e16dc6ff06a510f43c50b13363edcb9` |
| Fixed MIR C | 105.84 | 2,369,376 | `9de5b718b4e562ed3d248e216536e5ea17bb86132649ff7c8f96067cebe4dc8b` |
| Fixed MIR LLVM | 107.52 | 3,213,452 | `8e3952bd49cc1783dd337ebc62241e03e340283a2ca1df9b4eecea9c08116116` |

The source requests ran in separate processes with a 14 GiB address
space and 1,800 s per producer. The [scale gate](../../../tests/self_hosted/parity/driver/installed_driver_source_scale.sh)
also checks the missing pressure observation on the bootstrap root.
Both C artifacts passed GCC syntax checks with qualifier warnings.
LLVM `opt -passes=verify` accepted both IR files. This checks emission.
It does not establish an optimized LLVM executable for the entire driver.
The [earlier default llc timeout](2026-12-26_compiler_scale.md#executable-drivers)
remains a separate measurement.

## Collection results

Each row covers 19 positive programs and four required borrow refusals.
The [older baseline](2026-12-26_ownership_review.md#stress-measurements)
had 18 runnable positives per route. The C projections used to differ
on thirteen. The [runner](../../../tests/self_hosted/parity/ownership/ownership_cleanup_stress_owner.sh)
now compares each pair of unsanitized artifacts and each program's
execution against native. It also checks leaks and refusal identities.

| Route | Admitted | Leak-free | Bytes leaked | Allocations leaked | Refusals |
|---|---:|---:|---:|---:|---:|
| Verified MIR C | 19/19 | 8 | 396,397 | 20,435 | 4/4 |
| Verified MIR LLVM | 19/19 | 8 | 396,397 | 20,435 | 4/4 |
| Default C | 19/19 | 8 | 396,397 | 20,435 | 4/4 |
| Default LLVM | 19/19 | 8 | 396,397 | 20,435 | 4/4 |

The [baseline](../../../tests/cases/ownership_cleanup_stress/baseline.tsv)
keeps the remaining 11 leaks visible. The most expensive is s05 with
148,050 bytes in 4,800 allocations per route. s14 printed `11100` and
s18 printed `2125`. Both now have zero reported leaks. The two nested
landing examples each lost an 88-byte leak on C. The [17-case comparison](../../../tests/self_hosted/parity/ownership/collection_copy_landing_execution_owner.sh)
still permits its other listed leaks.

The [strict leak gate](../../../tests/backend/algorithm_ownership_lsan_gate.py)
covered 84 fixtures. Of these, 79 ran leak-free on source C, source
LLVM, default C and both verified MIR backends, 395 runs in all.
The other five Stage 1 controls check refusals or inputs outside that
copy contract. The three mandatory compile-only
[negative cases](../../../tests/backend/memory_algorithm_negative_gate.py)
passed. Sanitizers ran with their normal virtual address space. An
initial run had inherited the compiler limit, preventing ASan from
reserving shadow memory. We discarded it.

The scalar source authority, current Intent admission, String field
paths, CLI and record-array controls passed. Generator drift, component
line caps and gate reachability passed. Rocq 9.3.0 and Stdlib 9.2.0
checked the SoT authority model with zero assumptions. No production
cleanup implementation is proved by that model.

Eleven Intent programs matched on 44 legs. The malformed MIR gate
preserved 95 refusals. An initial 300 s wrapper expired partway through
the combined CLI checks on an earlier build. The final integration run
completed all four make targets within the 1,800 s budget. A separate
manual MIR JSON parity sweep did not finish in 300 s on the earlier
candidate. No full-suite result is claimed.

## Default driver comparison

We took the sorted list of tracked `.pgy` files from `examples`,
`tests/cases`, `src/self_hosted/mir_lower/fixture` and
`src/self_hosted/codegen/fixture`. The first two directories define
the [V1 scope](../../agent_work_directives/v1_scope_ownership_and_selfhost_generality_2026-10-14.md#finish-line).
The last two add 151 controls. The LF-terminated path list has SHA-256
`073ac3ea81be2cc0ab9b9584a1e739478e30bb16e48816f5b551f4849879b721`.

We built each source on both native backends and both installed
backends with `bin/pgy INPUT --backend=BACKEND --opt=dev -o OUTPUT`.
Only the native runs used `--native-pipeline`. We required exit 0
and an executable within 120 s. For the 723 files rejected by both native
backends we recorded build outcomes only. A self-host-only build is a
discrepancy to review. The compiler's refusal reason matters.

Of 2,882 inputs, native LLVM built 2,155 and native C built 2,154, with
2,150 in common. We used LLVM when available and C for its four unique
admissions. Five common builds differed across native backends in this
run, including three qubit examples, `channel_parallel` and the tavern
player. The comparison is relative to that recorded oracle. We ran in a
fresh Bubblewrap work directory with no network, read-only examples,
empty stdin, no arguments and a ten-second timeout. We compared exit
status and SHA-256 of stdout with CR removed. Matching nonzero exits,
including timeouts, never count as success.

| Inputs | Driver | Equal, exit 0 | Same nonzero | Different | CODEGEN ERROR | Other build failures | Self-host only |
|---|---|---:|---:|---:|---:|---:|---:|
| V1, 2,009 native admissions | Earlier C | 1,600 | 16 | 2 | 78 | 313 | 65 |
| V1 | Current C | 1,603 | 16 | 2 | 78 | 310 | 62 |
| V1 | Earlier LLVM | 1,557 | 16 | 0 | 134 | 302 | 45 |
| V1 | Current LLVM | 1,558 | 16 | 0 | 133 | 302 | 45 |
| All, 2,159 native admissions | Earlier C | 1,750 | 16 | 2 | 78 | 313 | 65 |
| All | Current C | 1,753 | 16 | 2 | 78 | 310 | 62 |
| All | Earlier LLVM | 1,704 | 16 | 0 | 137 | 302 | 45 |
| All | Current LLVM | 1,705 | 16 | 0 | 136 | 302 | 45 |

Self-host-only counts are outside the native denominator. Of the 2,009
V1 admissions, 1,981 exited 0 on the oracle. Both installed backends
matched successful runs for 1,522, up from 1,519. Including controls,
the count rose from 1,666 to 1,669. No previously built native-admitted
program was lost, no matching execution changed and no new self-host-only
admission remained. Both backends gained s14. C also gained
`clamp_every_width` and `array_result_default_formal_transfer_valid`.
Three prior C-only admissions that both native backends refused now fail
to build. The per-input TSV has SHA-256
`b59c6e09b025df67ced1a3e1699d13656f75e85fdc967eaefd81f944bbc1c4e7`.

Two pre-existing runtime discrepancies on C remain. The output for
[party_role_bind](../../../tests/cases/backend_compare/party_role_bind/main.pgy)
differs at exit 0. The [Intent receiver](../../../tests/cases/function_param_flow_summary/receiver_of_intent_action_waits_valid.pgy)
exits 139 where native exits 0. On the earlier candidate, the [node projection](../../../tests/cases/raw_view_ownership/node_projection_probe.pgy)
needed an argument. Native, C and LLVM all returned `true` on the graph
input and all aborted without it. A matching abort is still a failed run.

## Reproduction

Use a fresh Linux checkout with the matching native compiler, bootstrap
seed, GCC, Clang, LLVM, GNU time and a verified copy of the fixed MIR.
These commands assume a new work directory for each receipt.

```bash
set -eu
make -j8 compiler
make CC=clang self-host-compiler
export PGY_BIN="$PWD/bin/pgy" PGY_SELF_DRIVER_BIN="$PWD/bin/pgy-self-driver"
export PGY_SELF_HOST_COMPILER_ADMITTED=1
p=tests/self_hosted/parity
bash "$p/driver/installed_driver_source_scale.sh"
bash "$p/direct_mir/direct_mir_record_field_array_abi_owner.sh"
bash "$p/direct_mir/direct_mir_string_result_field_path_owner.sh"
bash "$p/direct_mir/default_route_native_runtime_parity_owner.sh"
bash "$p/ownership/collection_copy_landing_execution_owner.sh"
bash "$p/ownership/ownership_cleanup_stress_owner.sh"
work=$(mktemp -d .tmp/installed-recheck.XXXXXXXX)
for scope in formal-element-copy-stage1 formal-element-copy-stage2 \
             inout-literal-copy map-payload-copy algorithms string-window
do
    python3 tests/backend/algorithm_ownership_lsan_gate.py --root "$PWD" \
        --driver bin/pgy-self-driver --scope "$scope" --work "$work/$scope"
done
python3 tests/backend/memory_algorithm_negative_gate.py --root "$PWD" --work "$work/refusals"
git ls-files -- examples tests/cases src/self_hosted/mir_lower/fixture \
    src/self_hosted/codegen/fixture | grep '\.pgy$' > "$work/corpus"
sha256sum "$work/corpus"
```

The fixed-input replay uses `--mir-json-backend=c` and
`--mir-json-backend=llvm` with the same [process limits](2026-12-26_compiler_scale.md#reproduction).
The independent hosted join, required CI jobs and Windows execution are
outside these Linux measurements.
