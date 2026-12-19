# Nine manual semantic-owner-probe gates brought to the current front ends · 2026-12-19 KST

Nine gates that use the shared semantic owner probe
(`tests/self_hosted/parity/semantic_owner_probe_owner.sh`) failed on
`f76734bb2`. Eight run by hand or from a make target no CI job calls; the
type env gate runs only in the `Self-host parity` workflow (tags and
manual dispatch). All nine
still failed on `199a433cd`. Gates stop at their first failure, so every
input of each gate was also run through the probe to list all mismatches
before anything was changed.

Tree: WSL `Ubuntu-C-WSL`, `/root/sess-probegates` at `199a433cd`, native
`pgy` built from the main native code, self-host driver `driver_g4` (the
compiler code of main). The box ran about twelve sessions; load average
was 13 to 17 during the base runs and about 1 to 2 for the final runs.

## Per gate

| Gate | First failure on the base | Cause | Change |
|---|---|---|---|
| `codegen/codegen_qualified_kind_match_owner.sh` | `c values failed` (exit 16 on C and LLVM) | The probe changed `texts` with `ArraySet` after giving it to two constructors and expected the graph to see the change. A local handed to a constructor and set after is copied (decision 2026-10-22, `f4ff972c8`), so the graph keeps the old text. | The probe builds one graph per member text. Native C under ASan and native LLVM print the pass line. |
| `ownership/collection_bootstrap_closure_rules.sh` | `loop_constructor_late_push_negative lost its - boundary: ArrayPush refusal` | Three stale rows. The late push is still refused at the same site (`names`, `"late"`, `Build`) by `unproved_exclusive_member_mutation`. `push_after_consume_negative` is refused at its `ArrayPush` (atom `ids`). `nonterminal_consumption_negative` was refused as `immutable_binding_write` since the 2026-11-08 binding rule, so its ownership falsifier no longer ran. | Pins name the current boundaries; the fixture declares `var result`, and is refused with `owned_argument_storage_not_live` again. Native also refuses the late push program, at MIR validation (`invalid-empty-birth`). |
| `ownership/collection_borrowed_descriptor_read.sh` | cap 45 for `ast_collection_descriptor_retention_entry_owner.pgy` (47 lines) | Already fixed on the base by `1e5a4b52f`: the pin now follows the component contract (47). On the base the analysis part passed and the first native probe compile hit its 120 s limit at load 15. | None. |
| `ownership/collection_copy_field_owner.sh` | `failed at 44` | Nine of its ten negatives are admitted by both front ends with a Clone (decisions 2026-10-22 and 2026-11-12). `collection_inout_effect_owner.sh`, which push CI runs, checks the same twelve inputs with the same probe mode and the current classes. The copy-field gate was in no make target and no inventory row; it was reached only through a `sha256sum` line in the inout effect gate. | Deleted, with that line. |
| `ownership/collection_member_place_rules.sh` | `c accepted text_formal_retaining_forward_negative` | All three `text_formal_*_negative` inputs are admitted by both front ends. | Moved to the positives. |
| `ownership/value_wrapper_usage_readonly_view_owner.sh` | `c admitted inout_borrowed_push_deferred_indexed_negative` (after a value compile timeout under load) | That input and `inout_shallow_accumulator_owned_mutation_negative` are admitted under the 2026-10-19 String landing decision, as the inout effect gate expects. | Moved to the positives. The awk/grep check of the mutation owner's source text is removed (a text scan, against AGENTS.md); the source observer keeps the behavioural verdicts. |
| `semantic/generic_instance_owned_actuals_owner.sh` | `c retained borrowed tuple text` | `generic_tuple_borrowed_scalar_store_negative` is admitted: native C pushes a `strdup` copy of the borrowed element and drops the tuple. The self-host general and default routes refuse its tuple cleanup (`direct MIR Array<String> cleanup requires an admitted ownership row`). | Expected admitted; the unproved returned-array drop refusal stays. |
| `semantic/type_env_state_retirement_owner.sh` | `c value 0 did not build` | The probe called the API `8a56b31e4` replaced on 2026-11-10 (`CodegenTypeEnvStateView`, six-argument `AppendTypedValueBinding`). | Ported to `CodegenTypeEnvStateBindView` and the five-argument call. Native C under ASan and native LLVM print the pass line; the probe admits it. |
| `codegen/codegen_type_env_preseal_epoch_owner.sh` (first script of the same make target) | `call_arg_type_mismatch`: `CodegenTypeEnvAdvancePresealRows` expects `String`, gets `Array<String>` (native: cannot assign `Array<String>` to `String`) | `8a56b31e4` also changed the global rows argument from a one-element `Array<String>` to an `inout String`. Found when the make target was run whole after the state retirement probe was fixed. | The probe keeps the rows in a `String`. |
| `ownership/collection_descriptor_effect_owner.sh` | its own 120 s identity unit build timed out (`failed at 39`) | Two causes. The identity unit imports the semantic owners but was still built per gate with a 120 s limit; it took 391 s (C) and 175 s (LLVM) at load 15. Second, `descriptor_text_escape_{read,loop,forward}_positive` are refused by the self-host (`unproved_indexed_read_entry`), the generality gap `collection_inout_effect_owner.sh` already lists, and the identity unit used the read input as its admitted baseline. The opaque and lambda inputs are refused as `undefined_symbol`, also as that gate expects. | The unit is a mode (`collection-descriptor-effect-identity`) of the shared probe, as the 2026-11-11 decision requires. Its eight identity modes run on `descriptor_text_escape_recursive_positive`, which the self-host admits. The three gap inputs are expected refused with their boundary, so admitting one fails the gate. |

## Programs whose expected verdict changed to admitted

Each was compiled by native C under ASan and UBSan (leaks off), native
LLVM, the self-host general MIR route (C and LLVM, ASan, UBSan and LSan)
and the public default C and LLVM routes (same sanitizers).

| Program | Native C / LLVM | General C / LLVM | Default C / LLVM |
|---|---|---|---|
| `text_formal_retaining_forward_negative` | clean / runs | clean / clean | clean / clean |
| `text_formal_tostring_binding_negative` | clean / runs | clean / clean | clean / clean |
| `text_formal_writable_callee_negative` | clean / runs | clean / clean | clean / clean |
| `inout_shallow_accumulator_owned_mutation_negative` | clean / runs | clean / clean | clean / clean |
| `inout_borrowed_push_deferred_indexed_negative` | clean, prints `true` / runs | refused at codegen (defer leaf operand) | refused, same |
| `generic_tuple_borrowed_scalar_store_negative` | clean, prints `1` / runs | refused at codegen (Array<String> cleanup row) | refused, same |

Native C also ran `descriptor_text_escape_{read,loop,forward,recursive}_positive`
clean under ASan; the self-host refuses the first three.

## Final runs

Shared probe rebuilt with every change in this record:
`PGY_BIN=bin/pgy bash tests/self_hosted/parity/semantic/semantic_owner_probe_build.sh .tmp/self_hosted/semantic_owner_probe 1200`
built 4 binaries in 779 s (limit 1200 s, load about 10, max RSS 1.7 GB).
The build with the identity unit but before the preseal fix took 973 s at
load 20.

Each gate ran as `bash GATE` with `PGY_SEMANTIC_OWNER_PROBE_DIR` set to
that probe, `PGY_BIN` and `PGY_NATIVE_LLVM_BIN` set to the native `pgy`
and `PGY_SELF_DRIVER_BIN` set to `driver_g4`; load average 8 to 11.

| Gate | Result | Time |
|---|---|---|
| `codegen/codegen_qualified_kind_match_owner.sh` | PASS | 141 s |
| `ownership/collection_bootstrap_closure_rules.sh` | PASS (8 positives, 16 refusals) | 1 s |
| `ownership/collection_member_place_rules.sh` | PASS (21 positives, 17 refusals) | 3 s |
| `ownership/value_wrapper_usage_readonly_view_owner.sh` | PASS | 112 s |
| `semantic/generic_instance_owned_actuals_owner.sh` | PASS | 6 s |
| `codegen/codegen_type_env_preseal_epoch_owner.sh` | PASS | 4 s |
| `semantic/type_env_state_retirement_owner.sh` | PASS | 6 s |
| `ownership/collection_descriptor_effect_owner.sh` | PASS (14 verdicts, 8 identity checks) | 1 s |
| `ownership/collection_inout_effect_owner.sh` (push CI) | PASS | 81 s |
| `ownership/collection_borrowed_descriptor_read.sh` | FAIL: `c MIR binding type scalar did not compile` (empty log, 120 s limit) | 402 s |

The descriptor read gate passed its analysis (32 positives, 40 refusals),
the copied type value, typed result cleanup and array snapshot sections
before the failing compile. The same compile run alone at load 10 took
117 s (C) and 108 s (LLVM), and both binaries printed
`MIR BINDING TYPE SCALAR COPY PASS`. The gate compiles seven probes that
import compiler owners, each with its own 120 s limit, and on this shared
box the compile is at that limit; the limit was not raised.

Other checks: `python3 tests/repo/gate_script_reachability_smoke.py`
(943 scripts, 0 undeclared, 0 stale) and
`bash tests/registry/language_keyword_registry_smoke.sh` PASS after the
inventory was regenerated.

## Open

- `descriptor_text_escape_{read,loop,forward}_positive`: native admits and
  runs them clean; the self-host refuses the read of `values` after a call
  that returned one of its elements (`unproved_indexed_read_entry`, from
  `SemanticAstCollectionMutableCallMayBeRetired` in
  `ast_collection_call_argument_effect_admission_owner.pgy`). This is the
  generality gap already in [blocker](../state/blocker.md); this change does
  not close it.
- `loop_constructor_late_push_negative` is a valid program under the
  2026-10-22 copy rule, but native fails MIR validation on it
  (`invalid-empty-birth`) and the self-host refuses it, so it stays a
  refusal here.
- The descriptor read gate compiles seven owner-importing probes, and the
  value wrapper gate one, each under a 120 s limit (117 s and 119 s
  measured at load 10 and 17). The 2026-11-11 decision moves such probes
  into the shared build; doing that for these eight is not in this change,
  so the descriptor read gate fails on this box whenever it is loaded.
