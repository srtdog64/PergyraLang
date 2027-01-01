# Fast Linux push gate. Full platform coverage remains in ci_linux_steps.sh.

run 'make check-build-tools CC="$CI_LINUX_CC"'
run 'make check-linux-toolchain'
case "${PGY_CI_SELF_HOST_MODE:-build}" in
    build)
        run 'make CC="$CI_LINUX_CC" self-host-compiler'
        ;;
    prebuilt)
        if [[ ! -x "$PWD/bin/pgy" || ! -x "$PWD/bin/pgy-self-driver" ||
              ! -s "$PWD/bin/pgy-self-driver.machine-layer-manifest.json" ]]; then
            echo "ci-push-linux: prebuilt self-host toolchain artifact is incomplete" >&2
            exit 1
        fi
        # Every make target below that depends on self-host-compiler admits
        # this pair instead of rebuilding DRV-2 (Makefile, self-host-compiler).
        export PGY_SELF_HOST_COMPILER_ADMITTED=1
        ;;
    *)
        echo "ci-push-linux: invalid PGY_CI_SELF_HOST_MODE=${PGY_CI_SELF_HOST_MODE}" >&2
        exit 2
        ;;
esac
export PGY_SELF_DRIVER_BIN="$PWD/bin/pgy-self-driver"

PGY_CI_PUSH_LINUX_SHARD="${PGY_CI_PUSH_LINUX_SHARD:-all}"
PGY_CI_PUSH_LINUX_RUN_CORE=0
PGY_CI_PUSH_LINUX_RUN_SELF_HOST=0
PGY_CI_PUSH_LINUX_RUN_SELF_HOST_GATES=0
PGY_CI_PUSH_LINUX_RUN_SELF_HOST_PREPARATION=0
case "$PGY_CI_PUSH_LINUX_SHARD" in
    all)
        PGY_CI_PUSH_LINUX_RUN_CORE=1
        PGY_CI_PUSH_LINUX_RUN_SELF_HOST=1
        PGY_CI_PUSH_LINUX_RUN_SELF_HOST_GATES=1
        PGY_CI_PUSH_LINUX_RUN_SELF_HOST_PREPARATION=1
        ;;
    core)
        PGY_CI_PUSH_LINUX_RUN_CORE=1
        ;;
    self-host)
        PGY_CI_PUSH_LINUX_RUN_SELF_HOST=1
        ;;
    self-host-gates)
        PGY_CI_PUSH_LINUX_RUN_SELF_HOST_GATES=1
        ;;
    self-host-preparation)
        PGY_CI_PUSH_LINUX_RUN_SELF_HOST_PREPARATION=1
        ;;
    *)
        echo "ci-push-linux: invalid PGY_CI_PUSH_LINUX_SHARD=$PGY_CI_PUSH_LINUX_SHARD; expected all, core, self-host, self-host-gates, or self-host-preparation" >&2
        exit 2
        ;;
esac

if [[ "$PGY_CI_PUSH_LINUX_RUN_CORE" == "1" ]]; then
    run 'make self-host-llvm-option-member-assignment-context-test-smoke'
    run 'make self-host-llvm-intent-value-argument-abi-test-smoke'
    run 'make self-host-replacement-frontier-installed-test-smoke'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_array_named_value_boundary_owner.sh'
    run 'bash tests/self_hosted/parity/ownership/string_interpolation_escape_parity_owner.sh'
    run 'bash tests/self_hosted/parity/semantic/match_or_pattern_owner.sh'
    run 'bash tests/self_hosted/parity/ownership/never_return_type_owner.sh'
    run 'bash tests/self_hosted/parity/frontend/missing_return_flow_owner.sh'
    run 'bash tests/self_hosted/parity/frontend/parser_surface_coverage_owner.sh'
    run 'bash tests/self_hosted/parity/semantic/enum_variant_identity_owner.sh'
    run 'bash tests/self_hosted/parity/ownership/destructure_temporary_hygiene_owner.sh'
    run 'bash tests/self_hosted/parity/ownership/defer_multi_statement_owner.sh'
    run 'bash tests/self_hosted/parity/semantic/builtin_name_shadow_owner.sh'
    run 'bash tests/self_hosted/parity/ownership/text_conversion_argument_owner.sh'
    run 'bash tests/self_hosted/parity/codegen/runtime_panic_leg_owner.sh'
    run 'bash tests/self_hosted/parity/codegen/entrypoint_exit_status_leg_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_general_emitter_coverage_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_general_emitter_builtin_rows_owner.sh'
    run 'bash tests/self_hosted/parity/one_mir/one_mir_array_param_projection.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_runtime_helper_materialization_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_general_route_collection_iteration_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_general_route_match_binding_local_ref_owner.sh'
    run 'bash tests/self_hosted/parity/ownership/element_release_loan_refusal_owner.sh'
    run 'bash tests/self_hosted/parity/ownership/copy_report_owner.sh'
    run 'bash tests/self_hosted/parity/ownership/selfhost_region_allocation_owner.sh'
    run 'bash tests/self_hosted/parity/ownership/selfhost_compiler_clone_carriage_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_general_route_collection_programs_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_general_route_collection_value_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_general_route_floating_value_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_scalar_logical_record_branch_member_rebind_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_general_route_nominal_literal_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_general_route_argument_order_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_general_route_readonly_string_result_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_string_result_lending_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_string_result_field_path_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_string_result_kept_record_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_moved_record_field_owner.sh'
    run 'bash tests/self_hosted/parity/ownership/direct_mir_owned_string_return_exit_owner.sh'
    run 'bash tests/self_hosted/parity/ownership/formal_iteration_element_read_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_inout_formal_rebind_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_formal_current_value_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_stale_storage_access_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_element_bounds_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_left_text_release_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_static_text_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_rebound_text_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_map_text_loan_owner.sh'
    run 'bash tests/self_hosted/parity/mir/current_backing_authority_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_clone_of_ref_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_deferred_change_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_constructor_array_input_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_own_formal_release_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_inout_store_release_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_inout_call_fill_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_compiler_source_shape_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_tagged_value_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_match_pattern_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_function_value_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_slot_shorthand_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_channel_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_parallel_block_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_parallel_join_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_record_enum_field_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_rowed_wrapper_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_try_operator_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_general_route_defer_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_returning_loop_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_loop_binding_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_general_route_log_stderr_order_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_general_route_observed_record_release_owner.sh'
    run 'bash tests/self_hosted/parity/ownership/ownership_cleanup_stress_owner.sh'
    run 'bash tests/self_hosted/parity/ownership/handed_storage_store_copy_owner.sh'
    run 'bash tests/self_hosted/parity/ownership/collection_replacement_cleanup_owner.sh'
    run 'bash tests/self_hosted/parity/ownership/rebound_string_array_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_owned_string_result_composition.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_owned_string_reachable_proof.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_general_route_moved_record_formal_release_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_mutable_declaration_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/default_route_native_runtime_parity_owner.sh'
    run 'bash tests/self_hosted/parity/mir/json_projection_output_lifetime.sh'
    run 'bash tests/self_hosted/parity/mir/json_projection_join_contract.sh'
    run 'bash tests/self_hosted/parity/codegen/array_growth_allocation_failure.sh'
    run 'bash tests/self_hosted/parity/semantic/default_route_method_receiver_order_owner.sh'
    run 'bash tests/self_hosted/parity/driver/parent_relative_output_path_owner.sh'
    run 'bash tests/self_hosted/parity/codegen/extern_block_identity_owner.sh'
    run 'bash tests/self_hosted/parity/codegen/extern_member_call_owner.sh'
    run 'bash tests/self_hosted/parity/driver/single_owner_handle_owner.sh'
    run 'bash tests/self_hosted/parity/codegen/containment_embedding_copy_owner.sh'
    run 'make text-builder-owner-test-smoke'
    run 'bash tests/self_hosted/parity/codegen/numeric_literal_conversion_owner.sh'
    run 'bash tests/self_hosted/parity/ownership/loop_stack_storage_owner.sh'
    run 'bash tests/self_hosted/parity/semantic/default_llvm_unwrap_panic_owner.sh'
    run 'bash tests/backend/llvm_runtime_entrypoint_attrs_smoke.sh'
    run 'bash tests/self_hosted/parity/semantic/default_route_empty_literal_site_owner.sh'
    run 'bash tests/self_hosted/parity/semantic/default_route_inout_prototype_payload_owner.sh'
    run 'bash tests/self_hosted/parity/driver/io_result_builtin_owner.sh'
    run 'bash tests/self_hosted/parity/semantic/reserved_name_ref_alias_refusal_owner.sh'
    run 'bash tests/self_hosted/parity/semantic/contextual_constructor_type_argument_owner.sh'
    run 'bash tests/self_hosted/parity/semantic/argument_dependent_literal_call_type_owner.sh'
    run 'bash tests/self_hosted/parity/semantic/double_arithmetic_result_type_owner.sh'
    run 'bash tests/self_hosted/parity/semantic/option_some_payload_constructor_owner.sh'
    run 'bash tests/backend/native_option_specialization_registry_smoke.sh'
    run 'bash tests/self_hosted/parity/semantic/call_scalar_widening_argument_owner.sh'
    run 'bash tests/self_hosted/parity/ownership/own_argument_after_returning_branch_owner.sh'
    run 'bash tests/self_hosted/parity/ownership/member_alias_write_moves_formal_owner.sh'
    run 'bash tests/self_hosted/parity/ownership/handed_off_row_entry_ownership_owner.sh'
    run 'bash tests/self_hosted/parity/ownership/copy_family_write_owner.sh'
    run 'bash tests/self_hosted/parity/ownership/caller_storage_write_owner.sh'
    run 'bash tests/self_hosted/parity/ownership/one_storage_one_holder_owner.sh'
    run 'bash tests/self_hosted/parity/ownership/growth_definition_copy_owner.sh'
    run 'bash tests/self_hosted/parity/codegen/string_array_sort_c_owner.sh'
    run 'bash tests/runtime/string_sort_runtime_smoke.sh'

    run 'make build-source-inventory-test-smoke'
    run 'make gate-subject-declaration-test-smoke'
    run 'make gate-script-reachability-test-smoke'
    run 'make builtin-effect-registry-test-smoke'
    run 'make language-keyword-registry-test-smoke'
    run 'make call-handoff-rule-test-smoke'
    run 'make native-unsafe-negative-refusal-test-smoke'
    run 'make foreach-string-borrow-refusal-test-smoke'
    run 'make inout-call-string-loan-refusal-test-smoke'
    run 'make unknown-string-store-copy-test-smoke'
    run 'make owned-string-result-borrowed-payload-test-smoke'
    run 'make inout-formal-element-store-copy-test-smoke'
    run 'make readonly-map-query-test-smoke'
    run 'make target-capability-test-smoke'
    run 'make long-literal-exactness-test-smoke'
    run 'make string-window-extent-test-smoke'
    run 'make call-argument-evaluation-order-test-smoke'
    run 'make self-host-driver-fixed-point-receipt-test-smoke'
    run 'make self-host-codegen-seed-receipt-test-smoke'
    run 'make ci-step-runner-test-smoke'
    run 'make grammar-examples-compile-test-smoke'
    run 'make source-utf8-test-smoke'
    run 'make package-module-resolver-test-smoke'
    run 'make diagnostic-identity-typed-test-smoke'
    run 'make lsp-air-canonical-authority-test-smoke'
    run 'make backend-fail-closed-test-smoke'
    run 'make worker-boundary-ub-test-smoke'
    run 'make parallel-capture-reach-test-smoke'
    run 'make generic-falsification-test-smoke'
    run 'make CC="$CI_LINUX_CC" runtime-spawn-context-propagation-test-smoke'
    run 'make CC="$CI_LINUX_CC" structured-spawn-lifecycle-test-smoke'
    run 'make CC="$CI_LINUX_CC" BUILD_DIR="$CI_LINUX_BUILD_DIR" BIN_DIR="$CI_LINUX_BIN_DIR" clean'
    run 'make CC="$CI_LINUX_CC" BUILD_DIR="$CI_LINUX_BUILD_DIR" BIN_DIR="$CI_LINUX_BIN_DIR" test-all'
    run 'make CC="$CI_LINUX_CC" BUILD_DIR="$CI_LINUX_BUILD_DIR" BIN_DIR="$CI_LINUX_BIN_DIR" runtime-typed-write-root-resolution-test-smoke'
    # After test-all, which builds the same binary with the same flags in the
    # cleaned CI build directory; before it, this build was thrown away by the clean.
    run 'make CC="$CI_LINUX_CC" BUILD_DIR="$CI_LINUX_BUILD_DIR" BIN_DIR="$CI_LINUX_BIN_DIR" release-primary-debug-section-hygiene-test-smoke'
    run 'make CC="$CI_LINUX_CC" BUILD_DIR="$CI_LINUX_BUILD_DIR" BIN_DIR="$CI_LINUX_BIN_DIR" hir-function-param-flow-summary-test-smoke air-function-param-flow-summary-test-smoke'
    run 'make CC="$CI_LINUX_CC" BUILD_DIR="$CI_LINUX_BUILD_DIR" BIN_DIR="$CI_LINUX_BIN_DIR" dir-resource-flow-identity-test-smoke rir-resource-flow-identity-test-smoke air-mir-binding-test-smoke'
fi

if [[ "$PGY_CI_PUSH_LINUX_RUN_SELF_HOST" == "1" ]]; then
    run 'make self-host-identity-cell-receiver-test-smoke'
    # Forged native MIR against the owned-collection flow of the same identity program.
    run 'make self-host-direct-mir-owned-collection-execution-test-smoke'
    run 'make self-host-collection-ownership-semantic-test-smoke'
    run 'make self-host-semantic-query-reuse-test-smoke'
    run 'make self-host-dir-intent-source-receipt-test-smoke'
fi

# Gates that do not read the semantic owner probe, split from the self-host
# shard (2026-12-27): the probe build alone took 6 to 16 minutes of that
# job's 30 on main, and the job stopped at its limit on 9b218b26d.
if [[ "$PGY_CI_PUSH_LINUX_RUN_SELF_HOST_PREPARATION" == "1" ]]; then
    run 'make self-host-direct-mir-array-string-cleanup-test-smoke'
    run 'make self-host-shared-storage-copy-landing-test-smoke'
    run 'make self-host-mir-round-trip-semantic-test-smoke'
    run 'make self-host-task-is-cancelled-builtin-test-smoke'
    run 'make self-host-slice-copy-semantic-bridge-test-smoke'
    run 'make self-host-future-aggregate-storage-admission-test-smoke'
    run 'make effect-admission-test-smoke'
    run 'make self-host-preparation-contract-test-smoke'
    run 'make self-host-mir-function-param-flow-summary-test-smoke'
    # Same MIR lowering tool build as the step above; the flow rows' identity gates.
    run 'make self-host-mir-resource-flow-identity-test-smoke self-host-mir-loop-flow-summary-test-smoke self-host-mir-receiver-carriage-admission-test-smoke'
fi

# Installed-pair gates that build nothing native, split from the core and
# self-host shards (2026-11-24): on a runner up to 1.8x slower than usual both
# of those jobs reached their 30-minute limit with these steps in them.
if [[ "$PGY_CI_PUSH_LINUX_RUN_SELF_HOST_GATES" == "1" ]]; then
    run 'bash tests/self_hosted/parity/semantic/match_subject_family_owner.sh'
    run 'bash tests/self_hosted/parity/semantic/default_route_scalar_value_owner.sh'
    run 'bash tests/self_hosted/parity/mir/phi_dominance_owner.sh'
    run 'bash tests/self_hosted/parity/mir/air_current_intent_installed_owner.sh'
    run 'bash tests/self_hosted/parity/mir/mir_cfg_graph_query_owner_smoke.sh'
    run 'bash tests/self_hosted/parity/domain/effect_builtin_normalized_owner.sh'
    run 'bash tests/self_hosted/parity/one_mir/one_mir_string_case_math_projection.sh'
    run 'bash tests/self_hosted/parity/frontend/builtin_surface_parity_owner.sh'
    run 'bash tests/self_hosted/parity/semantic/default_route_diagnostic_position_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_record_field_array_abi_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_record_array_literal_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_destructure_temporary_owner.sh'
    run 'bash tests/self_hosted/parity/ownership/record_storage_sharing_guard_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_aggregate_storage_retirement_owner.sh'
    run 'bash tests/self_hosted/parity/ownership/direct_mir_held_storage_release_owner.sh'
    run 'bash tests/self_hosted/parity/ownership/collection_copy_landing_execution_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_generic_struct_instance_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_generic_instance_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_receiver_field_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_subject_clone_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_cell_state_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_receiver_record_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_written_receiver_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_nested_place_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_argument_sharing_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_record_clone_source_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_option_record_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_option_enum_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_option_coalesce_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_opaque_zone_call_carriage_owner.sh'
    run 'bash tests/self_hosted/parity/mir/mir_loop_flow_carriage_owner.sh'
    run 'bash tests/self_hosted/parity/mir/mir_never_fallthrough_loop_owner.sh'
    run 'bash tests/self_hosted/parity/semantic/slot_release_flow_owner.sh'
    run 'bash tests/self_hosted/parity/semantic/slot_borrow_escape_owner.sh'
    run 'bash tests/self_hosted/parity/semantic/transaction_compensation_owner.sh'
    run 'bash tests/self_hosted/parity/public_route/public_semantic_json_receipt_registry_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_resource_slot_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_resource_slot_routes_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_library_call_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_numeric_operation_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_slice_element_write_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_operand_order_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_type_and_duration_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_task_call_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_deferred_read_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_own_enum_payload_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_callable_signature_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_array_int_combinator_owner.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_match_guard_owner.sh'
    run 'bash tests/self_hosted/parity/mir/default_c_parameter_foreach_owner.sh'
    run 'bash tests/self_hosted/parity/mir/default_c_float_text_and_nested_defer_owner.sh'
    run 'bash tests/self_hosted/parity/mir/default_c_slot_runtime_header_text_owner.sh'
    run 'bash tests/self_hosted/parity/frontend/diagnostic_catalog_checker_parity.sh'
    run 'bash tests/self_hosted/parity/domain/role_override_mir_replacement.sh'
    run 'bash tests/self_hosted/parity/direct_mir/direct_mir_scalar_safe_literal_divisor_owner.sh'
    run 'bash tests/self_hosted/parity/mir/enum_validation_receipt_owner.sh'
    run 'bash tests/self_hosted/parity/mir/logical_record_validation_receipt_owner.sh'
    run 'bash tests/self_hosted/parity/mir/sealed_member_read_verification_owner.sh'
    run 'bash tests/self_hosted/parity/mir/source_mir_reuse_verification_owner.sh'
    run 'bash tests/backend/c_array_literal_element_store_smoke.sh'
    run 'bash tests/self_hosted/parity/ownership/selfhost_cleanup_release_owner.sh replaced-call-result'
    run 'bash tests/self_hosted/parity/ownership/selfhost_cleanup_release_owner.sh record-buffer'
    run 'bash tests/self_hosted/parity/ownership/selfhost_cleanup_release_owner.sh log-temporary'
    run 'bash tests/self_hosted/parity/ownership/selfhost_cleanup_release_owner.sh observed-argument'
    run 'bash tests/self_hosted/parity/ownership/inout_field_loan_owner.sh'
    run 'bash tests/self_hosted/parity/ownership/direct_mir_owned_bare_retired_return_lifetime_owner.sh'
    run 'bash tests/self_hosted/parity/ownership/borrow_boundary_class_owner.sh'
    run 'make self-host-domain-runtime-zone-sync-test-smoke'
    run 'make self-host-zone-spawn-transport-admission-test-smoke'
    run 'PGY_SELFHOST_ROUTE_DIAGNOSTIC=1 bash tests/self_hosted/parity/driver/selfhost_compile_memory_owner.sh'
    # Generator fuzz on native and default C and LLVM, with the emitted C
    # under ASan and UBSan. Fixed seeds keep a push's result independent of
    # the seed; fuzz_rotation.yml runs a new seed every day.
    run 'make fuzz-backend-parity-matrix-test-smoke'
fi
