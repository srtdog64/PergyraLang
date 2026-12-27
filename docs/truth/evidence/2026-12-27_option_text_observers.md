# Selected String operands · 2026-12-27 KST

The two original concatenations and three additional controls ran with
native output and no reported leak on both general backends. The source
drivers produced the same bytes as the corresponding verified MIR requests.
This is a local [collection lane](../lanes/collection_field_cleanup.md)
test-profile run on `b0282a5ff895f20bd041d788198b69adb12d00fb`, starting
with the [pending changes](2026-12-27_main_cell_buffers_and_option.md).

## Findings

1. The [temporary owner](../../../src/self_hosted/compiler/owned_expression_temporary_owner.pgy)
   only retired a fresh operand presented directly to a String observer.
   A selected operand lost the proof already used by nonretaining calls.
   The [shared operand check](../../../src/self_hosted/compiler/owned_call_operand_retirement_owner.pgy)
   now requires one use of both the selection and the fresh fallback.
   The [C slot](../../../src/self_hosted/compiler/owned_selected_text_c_owner.pgy)
   encloses ordered evaluation and the read. LLVM selects null for a held
   payload using the original branch condition. Neither replays the operand.
2. The [local loan check](../../../src/self_hosted/compiler/owned_local_storage_recipe_owner.pgy)
   withheld an independent Some payload through a concatenation. It now
   asks the observer classification at the unique consuming edge. A named
   fallback can also lend its text to that read. Keeping the left edge
   alone still leaked five bytes in the borrowing control. Returning the
   selection or saving it in another binding does not gain this proof.
3. Default C emitted separate code for all five controls, even after
   general emission was clean. The [storage demand](../../../src/self_hosted/compiler/direct_mir/scalar_program/direct_mir_scalar_program_local_storage_demand_owner.pgy)
   now sends eligible Option<String> locals through GraphPlan. The shared
   [parameter ABI check](../../../src/self_hosted/compiler/direct_mir/scalar_program/direct_mir_scalar_program_referenced_enum_fact_owner.pgy)
   excludes unimplemented value-result carriage before the claim.
   The inout Option control kept its original C artifact and matched
   native output. Both general routes still refused it.

## Reproduction and results

Use the [test build](2026-12-27_cell_and_alias_cleanup.md#test-profile-build-and-replay)
with the [native, code generator and starting driver](2026-12-27_main_cell_buffers_and_option.md#replay).
The code generator emitted C for `driver_bootstrap_main.pgy` with
`--source`. Clang 18.1.3 built the test driver at `-O0` under the 14 GiB
address-space limit. Manifest replay matched. Clang reported 332
discarded qualifiers, 63 return-path warnings and 22 unused values.

| SHA-256 input | Digest |
|---|---|
| Candidate driver | `aeb43025ad29570c8336601cf3913306379f65c4c291b78092172b5407eace57` |
| Generated C | `86fbf154e3b07f309e5e5f592bd28337e57ff892346728ea456efdb9bd8fa705` |
| Machine manifest | `44872a80153f54b29a207a5b96abd746ef289b0ebbfdc4220bdfd28c8789b4f2` |
| Before, 14,419 file manifest | `7ee79a3e859012b94f4908a9fa03bbbbcd9aca3cc91ca6e4d6588f53e23c955b` |
| After, 14,423 file manifest | `0b239f5f5ca624bd8794e2c926f1a48bddfae9dacf610ce4377dfe635294fdbf` |

The sorted UTF-8 manifests list SHA-256, two spaces, relative path and
LF per tracked or nonignored new file in src, tests, scripts, stdlib and
Makefile. CRLF was normalized before hashing. Both Linux snapshots
matched their corresponding workspace inputs.

| Program in [tagged_value](../../../tests/self_hosted/parity/fixture/tagged_value/) | Earlier MIR C and LLVM each, bytes / allocations | Earlier default C | Final per target |
|---|---:|---:|---:|
| fallback_concat_left_none | 4 / 1 | 12 / 3 | 0 / 0 |
| fallback_concat_left_some | 3 / 1 | 10 / 3 | 0 / 0 |
| fallback_concat_both | 15 / 5 | 30 / 8 | 0 / 0 |
| fallback_concat_borrow | 5 / 1 | 17 / 3 | 0 / 0 |
| fallback_observe_loop | 15 / 5 | 15 / 5 | 0 / 0 |

The focused runs compared native C and LLVM, verified LLVM with
`opt -passes=verify`, and used ASan and LSan with
`use_stacks=0:use_registers=0:exitcode=69`, plus UBSan for C.
An initial ASan launch inherited the compiler build's address limit and
failed before main. The ordinary sanitizer environment used for both
versions completed all ten final runs with exit zero and empty stderr.
Source/MIR comparison was bytewise. Each identical artifact ran once.

With matching `PGY_BIN` and `PGY_SELF_DRIVER_BIN` and Clang as
`PGY_SELFHOST_CC`, the following gates passed.

```bash
set -eu
suite=tests/self_hosted/parity
for name in tagged_value rowed_wrapper general_route_argument_order \
            left_text_release owned_string_call_result cell_state
do
    bash "$suite/direct_mir/direct_mir_${name}_owner.sh"
done
bash "$suite/direct_mir/default_route_native_runtime_parity_owner.sh"
bash "$suite/ownership/ownership_cleanup_stress_owner.sh"
```

Tagged values ran 101 programs, 68 leak-free, with eight refusals and
554 rejected mutations. Rowed wrappers ran 69, 48 leak-free, with five
refusals and 2,258 rejected mutations. The expected invalid unwraps
aborted. All 105 cell programs were clean, with 13 refusals and 1,838
rejected mutations. Left-text release ran 70, 42 clean. Stress matched
the unchanged baseline of 76 clean runs and 16 required refusals.
Component caps, generated keyword inventory and the SoT authority gate
passed. The SoT check used the Git checkout for its source index.

## Default C and remaining limits

We compared source C production on the earlier 2,882 paths and 91
additional standalone Option inputs. Of 2,973 paths, 1,986 produced C
on both versions, 981 were refused on both, five gained C and none lost
it. Both test drivers timed out at 30 seconds on
`raw_view_ownership/node_projection_probe.pgy`, also in separate runs.
Two earlier exploratory lists hit that limit on compiler-import probes
`generic_constraint_admission_fact.pgy` and `sealed_member_read_probe.pgy`.
Those exploratory lists have no complete verdict.

All 64 changed artifacts and five new ones matched native C stdout and
exit status. With the same leak detector the 64 fell from 1,793 bytes
in 224 allocations to 741 in 115. No individual measure grew. The five
new artifacts matched the earlier general MIR C byte for byte. They
still leaked 49 bytes total across seven allocations. The cases are
`result_frame_option_multi_exit_valid` (27), `some_temp` (10),
`second_only` (5), `text_in_record_match` (3) and `formal_text_wrapped` (4).
Unchanged artifacts were compared by SHA-256 without a full runtime replay.
This run did not build a release fixed point, install a driver or run CI.
