# Slot values on the general LLVM route

Observed 2026-11-29 KST in WSL `Ubuntu-C-WSL` tree `/root/ls`. The change
was developed on `996738224` (driver `drv_a5`) and validated again on the
compiler source of main `c0b91e0c1`, which reverts the inout field copy and
S2 commits (driver `drv_tip`, built from a fresh bootstrap; the tree it was
built from differs from the final commit only in docs). Drivers are the
test profile (`-O0`). Baselines: `/root/ts4-drv-int3` (the integrated
`996738224` driver) with its sweep rows `/root/sweep/int3_{c,l}.tsv`, and
`/root/ts4-drv-rv` (the `c0b91e0c1` driver). V1 goal 2 (self-host
generality).

## Why

On the baseline, default LLVM refused 144 of 144 native-admitted sweep
programs that name a slot type. Two refusal groups were code generation on
the general route (the scalar CFG emitter):

- 38 programs: `direct MIR scalar CFG value type plan rejected:
  stage=definition-projection local=X type=Slot<Int>` (plus 2 with
  `Slot<String>`), for example `examples/ownership_demo.pgy`.
- 15 programs: `direct MIR scalar program route rejected:
  owner=callable-route-envelope stage=parameter-type-or-carriage ...
  type=Slot<Int> carriage=readonly-ref`, for example
  `tests/cases/backend_compare/helper_ref_slot_in_while/main.pgy`.

The other groups (surface_not_covered, let_type_mismatch,
statement_native_pipeline_only, machine-layer projection, parser codes) are
front-end refusals shared with default C and stay as they were.

## Chain, mapped on `ownership_demo` and `helper_ref_slot_in_while`

- Producer (self-host MIR, `--emit-mir-json-verified`): the `def` of a slot
  local initialized by `ClaimSlot()` carries the ABI-layout tuple
  `abi_type_name=Slot<Int>`, `abi_layout_id=651190230`,
  `abi_layout_required=true` and the static row (size 8, align 4, fields
  `value` 0/4/4 and `occupied` 4/1/1, `inner_c_type=int32_t`), plus the
  registry row `native-resource Slot<Int>.Claim pgy_claim_Int
  returns_container`. Each `Write`/`Read`/`Release` statement carries its
  primary `runtime_call_abi` row and nested operations in
  `runtime_call_abi_aux` (`Write(s, Read(s) + 1)` carries Write and an aux
  Read). A `ref` slot parameter carries the same tuple with
  `resource=slot`, `carriage=readonly-ref`. `source_locals` record the
  binding as `Slot<Unknown>` (the ClaimSlot builtin's registered type).
- `mir_lower`: `abi_layout_fact_owner.pgy` validates row shape and ID;
  `resource_runtime_abi_fact_owner.pgy` validates the runtime-call rows
  against the registry.
- Refusal 1: `direct_mir_scalar_cfg_value_type_owner.pgy` projects the
  definition's ABI type through `DirectMirScalarCfgValueTypeFamilyReady`,
  which had no slot family.
- Refusal 2: route admission's callable envelope
  (`direct_mir_scalar_program_callable_parameter_policy_owner.pgy`) had no
  slot parameter policy.
- Native LLVM (`--native-pipeline --backend=llvm`): the local is an alloca
  of `%PgySlot_Int = { i32, i1 }`; the claim is inlined (zero, presence
  set) because the runtime's struct-returning claim has a by-value C ABI
  the LLVM aggregate does not match (`llvm_expr_constructor_calls.c`);
  `Write`/`Read`/`Release` call `pgy_write_Int(ptr, i32)`,
  `pgy_read_Int(ptr)`, `pgy_release_Int(ptr)`; a `ref` slot is passed as
  `ptr`; nothing releases a slot at scope end.

## Change

- `direct_mir_scalar_program_resource_slot_family_owner.pgy`: a plain
  resource slot is a type whose Claim/Read/Write/Release registry rows exist
  with the plain container call shapes and whose semantic Read payload
  (`SemanticPolymorphicBuiltinReturnTypeOpt`) is Int, Long, Float or Bool.
- `direct_mir_scalar_program_resource_slot_abi_owner.pgy`: the program's
  slot storage from the MIR rows of every slot-typed instruction and
  parameter (required static row admission, `{ value, i1 }` checked against
  offsets, size and alignment; two rows of one type must agree). Sealed in
  the extension ABI seal and the program extension fact.
- `direct_mir_scalar_program_resource_slot_expression_owner.pgy` (kind 164,
  `Last` 164, the record Clone admission marker moves to 165): the four
  builtins as one node whose runtime-call identity is the operation's
  registry row, sealed at the instruction (primary or aux row required).
- `direct_mir_scalar_program_resource_slot_parameter_policy_owner.pgy`, a
  `resource_slot` role in the callable parameter-role plan, the direct-call
  carriage check, and `direct_mir_scalar_cfg_program_resource_slot_identity_owner.pgy`:
  a `ref` slot parameter with its ABI row; default, `own` and `inout` slot
  parameters stay refused.
- `direct_mir_scalar_program_llvm_resource_slot_owner.pgy`: the container
  alloca, the in-place claim, Read/Write/Release at the row's C width
  (`sext`/`trunc` for Int, `fpext`/`fptrunc` for Float, `i1 zeroext` for a
  bool argument) and one declaration per registry symbol. A slot in an
  expression is its storage address.
- Hooks: value-type family and source-type join, builtin signature and
  runtime-call identity, typed plan readiness, LLVM local/definition/type
  mapping. Capped owners are folded to stay at their caps.
- The direct C projection has no slot plan: `--mir-json-backend=c` refuses
  a slot local (`direct MIR C local has no admitted type representation`).
  Default C is unchanged (its scalar-C substitution does not claim these
  routines).
- Gate `tests/self_hosted/parity/direct_mir/direct_mir_resource_slot_owner.sh`
  (self-host gates shard) with fixture
  `tests/self_hosted/fixtures/resource_slot_general_route.pgy`.

## Results

- Sweep of the 2,746 programs against `int3_{c,l}.tsv`:
  - `drv_a5` (on `996738224`): default C 1428 equal, 0 changed rows;
    default LLVM 984 -> 1026 equal, 42 rows refused -> equal, 0 lost equal
    or admitted, no other row changed.
  - `drv_tip` (on `c0b91e0c1` source): default C 0 changed rows; default
    LLVM 984 -> 1025 equal: the same 42 rows refused -> equal, and
    `function_param_flow_summary/formal_string_store_landing_map_array_set_valid.pgy`
    equal -> refused, the effect of main's revert (that row is equal on
    `drv_a5`, which carries the reverted commits).
  - The 43 default-LLVM rows that differ from `int3_l.tsv`, rerun with
    `/root/ts4-drv-rv`: the 42 slot rows are refused there as in int3, and
    the `formal_string_store_landing_map_array_set_valid` row is refused
    there as on `drv_tip`. The other rows are the same on int3 and
    `drv_tip` and were not rerun with `ts4-drv-rv`.
- The two groups: `definition-projection Slot<Int>` 38 -> 0 (29 equal; 9
  now stop later), `callable-route-envelope ... Slot<Int>` 15 -> 0 (13
  equal; 2 stop later). Slot programs equal on default LLVM: 0 -> 42 of
  144.
- Native-admitted slot programs still refused on default LLVM by code
  generation, with the first refusal line:
  - `defer_after_slot_log`, `defer_with_param_write`,
    `multi_defer_param_write`, `nested_helper_defer_slot`,
    `three_params_defer_slot`: `routine admission stage is invalid:
    stage=statement ... source=AST_DEFER_STMT` (no defer on the route).
  - `async_slot_accumulator`, `multi_spawn_accumulator`,
    `spawn_future_await_slot`: `value type plan rejected:
    stage=definition-projection local=X type=Future<Int>`.
  - `option_pipeline_slot`: `direct MIR scalar terminal return is invalid:
    routine=3 block=18 row=-1 expected=Option<Int> ...`.
  - `slot_wrapper_array_ref_valid` (`[TakeSlot(slot)]`): `expression
    admission is invalid: stage=literal ... AST_LET_DECL`; the same program
    with an Int parameter is refused the same way.
  - `slot_wrapper_index_base_ref_valid`: `stage=literal ...
    AST_ARRAY_LITERAL` (an `Array<Bool>` literal of a parameter).
  - `array_result_owned_element_slot_write_concat_copy_valid`,
    `implicit_main_string_read_valid`: `value type plan rejected:
    stage=definition-projection local=X type=Slot<String>`. The producer
    emits the `Slot<String>` row, but the runtime slot keeps the `char*`
    without ownership and the route has no release plan for it, so the
    family admits no String payload.
  - `slot_read_payload_same_write_valid`: `callable-route-envelope ...
    type=Slot<TextLedger>` (a record payload).
- New gate on `drv_a5`: PASS (8 programs equal to native LLVM; the slot
  definition with its ABI-layout row removed or its ID mutated is refused
  with `direct MIR scalar program extension ABI is invalid:
  stage=resource-slot`, the Write without its Read aux row with `expression
  admission is invalid: stage=resource-slot-call-row`). On
  `/root/ts4-drv-int3`: FAIL (`default LLVM refused
  tests/self_hosted/fixtures/resource_slot_general_route.pgy`).
- On `drv_a5`, also pass: `slot_release_flow_owner` (its default-LLVM
  gap count falls from 2 to 1: `slot_release_loop_claim_ok` now runs),
  `slot_borrow_escape_owner`, `direct_mir_subject_clone_owner`,
  `direct_mir_option_coalesce_owner`, `direct_mir_option_record_match_owner`,
  `direct_mir_receiver_field_owner`, `direct_mir_record_array_literal_owner`,
  `direct_mir_general_emitter_coverage_owner`,
  `direct_mir_runtime_helper_materialization_owner`,
  `direct_mir_scalar_safe_literal_divisor_owner`,
  `default_route_scalar_value_owner`, `default_c_parameter_foreach_owner`,
  `inout_field_copy_owner`, `mir_loop_flow_carriage_owner`,
  `selfhost_cleanup_release_owner` (record-buffer, replaced-call-result),
  `make slot-contract-test-smoke`, `runtime-panic-codegen-test-smoke`,
  `self-host-mir-receiver-carriage-admission-test-smoke`.
- On the `c0b91e0c1` source with the change: native build; codegen
  bootstrap fixpoint `gen2 == gen3 (126956 lines)` (1699 s); oracle emit
  rc 0 (847 s); component contract (line caps), SoT authority edge and
  adequacy, gate reachability (`undeclared=0 stale=0`), and the
  language-word inventory and registry checks after regeneration pass.
  `drv_tip` built (271 s). The new gate passes on `drv_tip` and fails on
  `/root/ts4-drv-rv` and `/root/ts4-drv-int3` (`default LLVM refused
  tests/self_hosted/fixtures/resource_slot_general_route.pgy`).
- With `drv_tip` and its manifest installed as `bin/pgy-self-driver`:
  - `make self-host-driver-bootstrap-full-test-smoke`: rc 0, 4731 s,
    `integrated MIR-consumer fixpoint ok: gen2 == gen3 (223042 lines)`.
  - `make self-host-domain-runtime-zone-sync-test-smoke`: rc 0, 1553 s.
  - `make self-host-preparation-contract-test-smoke`: rc 0, 1844 s, run
    with the CI shard's layout and environment: `bin/pgy.exe` (the copy
    `make pgy` leaves) removed, so the installed-pair check does not look
    for `pgy-self-driver.exe`, and `PGY_ALLOW_MISSING_COQ=1` (this WSL has
    no `rocq`). With `bin/pgy.exe` present it stops at
    `semantic_enum_variant_builtin_collision_installed_owner.sh` (`self-host
    driver is not installed beside the public launcher`), and without the
    skip at `sot_authority_adequacy_smoke.sh` (`no Rocq`).
- `ts4-drv-rv` and `drv_tip` both spend over 9 minutes and about 2.3 GB
  emitting C for the 19-line `statement_type_place_contract_ready.pgy`
  (stopped by hand at 9:53, still running on both); the time is not this
  change's.

## Not done

- `inout` slot parameters: native LLVM admits one (native C does not
  compile it); no sweep program has one. The route refuses it at the
  callable envelope (`carriage=value-result`).
- `SecureSlot` (token call shapes) and `DeviceSlot` (DeviceRead/DeviceWrite,
  machine layer): every such program is refused earlier, by the front end or
  the machine-layer projection, on both default routes.
