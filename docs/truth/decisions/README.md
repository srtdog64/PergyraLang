# Decisions

One decision per file. A file is never rewritten; a later decision names
the one it replaces. OPEN files wait for the user.

| Date | Decision | Status |
|---|---|---|
| 2026-10-14 | [V1 is two goals](2026-10-14_v1_scope.md) | in force |
| 2026-10-16 | [One main, integrated by the GPT root lane](2026-10-16_main_only_integration.md) | in force |
| 2026-10-17 | [State and decisions live in docs/truth/](2026-10-17_docs_truth_facade.md) | in force |
| 2026-10-17 | [Is the new native ownership checker part of V1?](2026-10-17_open_native_checker_scope.md) | answered 2026-10-18 |
| 2026-10-18 | [The native ownership checker is part of V1](2026-10-18_native_checker_in_v1.md) | in force |
| 2026-10-18 | [A call moves a default-mode aggregate the callee changes](2026-10-18_default_aggregate_move.md) | in force |
| 2026-10-18 | [The flow work cap counts closure entries, not frame nodes](2026-10-18_flow_budget_counts_closure_entries.md) | in force |
| 2026-10-18 | [Copy or move a String the proof route cannot alias?](2026-10-18_open_string_push_landing.md) | answered 2026-10-19 |
| 2026-10-19 | [Is Clone of a struct a deep copy?](2026-10-19_open_struct_clone_depth.md) | answered 2026-10-19 |
| 2026-10-19 | [An unprovable String store lands as an owned copy](2026-10-19_string_landing_copy_then_move.md) | in force |
| 2026-10-19 | [Clone of a struct is a deep copy](2026-10-19_struct_clone_is_deep.md) | in force |
| 2026-10-19 | [A result may lend storage of a `ref` input](2026-10-19_results_lend_ref_inputs.md) | in force |
| 2026-10-19 | [Lend or move a by-value aggregate to a getter?](2026-10-19_open_by_value_getter_lend_or_move.md) | answered 2026-10-19 |
| 2026-10-19 | [A by-value getter call lends a formal used again](2026-10-19_by_value_getter_lends_when_used_again.md) | in force, partly replaced |
| 2026-10-19 | [A callee that returns a String element lends it](2026-10-19_returned_string_element_lends.md) | in force |
| 2026-10-19 | [Text finished with a non-result allocator borrows it](2026-10-19_finished_text_borrows_its_allocator.md) | in force |
| 2026-10-19 | [A getter lends a local too, until a call hands it on](2026-10-19_local_getter_lends_until_handed_on.md) | in force |
| 2026-10-23 | [An exactly replaced inout field may be handed to an exact releasing `own` formal](2026-10-23_field_take_before_own_handoff.md) | DECIDED |
| 2026-10-19 | [A generated projection may change with its registry](2026-10-19_generated_projection_in_canonical.md) | in force |
| 2026-10-19 | [A local or loop variable that takes a path is the formal's alias](2026-10-19_path_aliases_follow_the_formal.md) | in force |
| 2026-10-20 | [A getter's loan that cannot be proved: copy or move?](2026-10-20_open_escaping_loan_copy_or_move.md) | answered 2026-10-20 |
| 2026-10-20 | [An unprovable getter loan is copied where the proof fails](2026-10-20_escaping_loan_copies_where_it_fails.md) | in force |
| 2026-10-20 | [A formal's storage an output keeps is copied where it is stored](2026-10-20_formal_storage_kept_by_output_is_copied.md) | in force |
| 2026-10-20 | [A loan is copied where it is made when its exit cannot be](2026-10-20_loan_copied_where_made_when_its_exit_cannot_be.md) | in force |
| 2026-10-21 | [Loop-local Array retirement preserves the birth check](2026-10-21_loop_local_array_cleanup.md) | bounded implementation contract |
| 2026-10-21 | [ArraySort and ArrayReverse permute their receiver in place](2026-10-21_array_sort_permutes_in_place.md) | in force |
| 2026-10-21 | [Every loan of a path is checked](2026-10-21_every_loan_of_a_path_is_checked.md) | in force |
| 2026-10-21 | [A flow pass evaluates only entries whose reads changed](2026-10-21_flow_passes_evaluate_only_changed_reads.md) | in force |
| 2026-10-21 | [A change through one side of a local copy refuses the other](2026-10-21_local_copies_refuse_the_other_side_after_a_change.md) | in force |
| 2026-10-21 | [A String argument no proof admits is copied at the call](2026-10-21_string_argument_no_proof_admits_is_copied.md) | in force |
| 2026-10-21 | [Copy a moved argument the caller uses again?](2026-10-21_open_copy_a_moved_argument_used_again.md) | answered 2026-10-22 |
| 2026-10-21 | [The rows check's intent-step owner clauses lost their falsifier](2026-10-21_open_intent_step_owner_clauses_unfalsified.md) | OPEN |
| 2026-10-21 | [Each formal's Array preservation verdict is published](2026-10-21_array_preservation_published_per_formal.md) | in force |
| 2026-10-22 | [A re-entered loop exports the transfer of its last check](2026-10-22_reentered_loop_exports_last_transfer.md) | in force |
| 2026-10-22 | [A formal's storage assigned into an output is copied there](2026-10-22_formal_storage_assigned_into_output_is_copied.md) | in force |
| 2026-10-22 | [A moved argument used again is copied where the call takes it](2026-10-22_moved_argument_used_again_is_copied.md) | in force |
| 2026-10-22 | [Borrowed storage handed to a changing or keeping callee is copied there](2026-10-22_borrowed_storage_handed_on_is_copied.md) | in force |
| 2026-10-22 | [A loan copy never stands at an own or ref argument](2026-10-22_loan_copy_never_stands_at_own_or_ref_argument.md) | in force |
| 2026-10-22 | [An alias returned inside a result is the formal's own return](2026-10-22_returned_alias_is_the_formals_return.md) | in force |
| 2026-10-22 | [A copy changed under a loan of its source copies the loan](2026-10-22_copy_changed_under_a_loan_is_copied.md) | in force |
| 2026-10-22 | [A `ref` call's loan no proof admits is copied where it is made](2026-10-22_ref_call_loan_copied_where_made.md) | in force |
| 2026-10-22 | [An `inout` formal written through nowhere preserves the caller's storage](2026-10-22_unwritten_inout_formal_preserves_storage.md) | in force |
| 2026-10-22 | [A String leaving its Array owner with no copy operation is copied there](2026-10-22_string_crossing_copied_where_it_crosses.md) | in force |
| 2026-10-22 | [A Clone of a lent owner reads it and changes nothing](2026-10-22_clone_reads_a_lent_owner.md) | in force |
| 2026-10-25 | [A real sharing site in the canonical source may take an explicit Clone](2026-10-25_real_sharing_site_may_take_explicit_clone.md) | in force |
| 2026-10-25 | [The ownership direction is re-evaluated on 2026-11-08](2026-10-25_ownership_direction_reevaluated_2026-11-08.md) | in force |
| 2026-11-05 | [v0.05 closes the SoT spine and raw-pointer ownership cleanup](2026-11-05_v0_05_sot_and_unsafe_ownership_scope.md) | future milestone |
| 2026-11-11 | [The fixed point's native oracle emission runs in its own CI job](2026-11-11_native_oracle_emission_runs_in_its_own_job.md) | in force |
| 2026-11-11 | [Probes that import the semantic owners merge into one build per job](2026-11-11_semantic_owner_probes_merge_into_one_build.md) | in force |
| 2026-11-12 | [The unadopted split exclusive-copy owners and their unit are deleted](2026-11-12_unadopted_split_copy_owners_are_deleted.md) | in force |
| 2026-11-12 | [A grown field copy never assigned back: copy or write back?](2026-11-12_open_unwritten_field_copy_copy_or_write_back.md) | answered 2026-11-12 |
| 2026-11-12 | [A grown field copy never assigned back is a copy](2026-11-12_unwritten_field_copy_is_a_copy.md) | in force |
| 2026-11-13 | [Reorganize the folder structure right after CI is green](2026-11-13_reorganize_folders_after_ci_green.md) | in force |
| 2026-11-15 | [Does a value returned from `Main` set the process exit status?](2026-11-15_open_main_int_return_exit_status.md) | answered 2026-11-15 |
| 2026-11-15 | [An Int returned from `Main` is the process exit status](2026-11-15_main_int_result_is_exit_status.md) | in force |
| 2026-11-19 | [Claude takes over the GPT root lane's work](2026-11-19_claude_takes_over_gpt_root_lane.md) | in force |
| 2026-11-20 | [ListSet and ListRemove retire String loans; a List loan keeps the unknown source](2026-11-20_list_string_release_retires_unknown_loans.md) | in force |
| 2026-11-20 | [A call whose inout formal frees a String element retires the loans of its actual](2026-11-20_inout_call_freeing_an_element_retires_loans.md) | in force |
| 2026-11-20 | [A String of unknown source stored past a List or a promoted Array is copied](2026-11-20_unknown_string_store_copied_past_list_or_promoted_array.md) | in force |
| 2026-11-20 | [An element release ends the String loans of its array](2026-11-20_element_release_ends_string_loans.md) | in force |
| 2026-11-28 | [What closes `semantic.loop_flow_summary` and `semantic.resource_flow_universe`?](2026-11-28_open_flow_state_rows_closure_scope.md) | answered 2026-11-29 |
| 2026-11-29 | [`semantic.loop_flow_summary` and `semantic.resource_flow_universe` close by scope](2026-11-29_flow_state_rows_close_by_scope.md) | in force |
| 2026-11-29 | [`semantic.callable_receiver_carriage` closes by scope](2026-11-29_receiver_carriage_closes_by_scope.md) | in force |
| 2026-11-29 | [`air.evidence_graph` closes by scope](2026-11-29_air_evidence_graph_closes_by_scope.md) | in force |
| 2026-11-29 | [What a callee stores into, or keeps from, storage it was handed](2026-11-29_open_stores_into_handed_storage.md) | answered 2026-11-29 |
| 2026-11-29 | [A callee copies what it stores into storage it was handed](2026-11-29_stores_into_handed_storage_are_copied.md) | in force |
| 2026-11-30 | [What replaces the lent-beside-inout guard where the String-store landing does not reach](2026-11-30_open_ref_loan_keeps_the_store_landing_misses.md) | answered 2026-11-30 |
| 2026-11-30 | [The front end owns what a callee keeps of a ref loan, in two slices](2026-11-30_front_end_owns_ref_loan_escapes.md) | in force |
| 2026-11-30 | [V2 uses tiered region and boundary reclamation](2026-11-30_v2_tiered_region_and_boundary_reclamation.md) | future milestone |
| 2026-12-02 | [Palea is the Pergyra package manager](2026-12-02_palea_package_manager_name.md) | in force |
| 2026-12-07 | [A function value borrows its arguments](2026-12-07_function_values_borrow_their_arguments.md) | in force |
| 2026-12-09 | [Regenerate the fixed DRV-2 input for the new LocalRef fields?](2026-12-09_open_fixed_drv2_input_for_new_local_refs.md) | answered 2026-12-10 |
| 2026-12-10 | [The fixed DRV-2 input carries the new LocalRefs](2026-12-10_fixed_drv2_input_carries_local_refs.md) | in force |
| 2026-12-10 | [Bind repeated scans to scoped reuse first, then close SoT rows](2026-12-10_scoped_reuse_before_sot_closure.md) | in force |
| 2026-12-12 | [Regenerate fixed DRV-2 MIR with exact Intent call clauses](2026-12-12_fixed_drv2_intent_clause_mir.md) | in force |
| 2026-12-19 | [Which typed read for the compiler's own large input files?](2026-12-19_open_typed_read_for_compiler_artifacts.md) | answered 2026-12-20 |
| 2026-12-20 | [The compiler reads its own input files through one typed read, after V1](2026-12-20_compiler_artifact_read_after_v1.md) | in force |
| 2026-12-26 | [One resource-flow authority, hybrid by default](2026-12-26_hybrid_resource_flow_and_static_research.md) | decided; static precision/performance OPEN |
| 2026-12-29 | [One main, and a review by another AI before a change lands](2026-12-29_one_main_and_review_by_another_ai.md) | in force |
| 2026-12-29 | [An element given to a call is copied when the Array later frees it](2026-12-29_element_given_to_a_call_is_copied.md) | in force |
| 2026-12-29 | [GPT continues the remaining work](2026-12-29_gpt_continues_the_remaining_work.md) | replaced 2027-01-01 |
| 2026-12-29 | [What does a class method without `inout self` that changes a field mean?](2026-12-29_open_class_method_changes_a_field.md) | decided: `inout self`; [in force 2027-01-01](../evidence/2027-01-01_receivers_and_shared_arguments.md) |
| 2026-12-29 | [Is a loop variable or `match` payload a value or a name?](2026-12-29_open_loop_variable_value_or_name.md) | decided: an independent value; [in force on native 2027-01-02](../evidence/2027-01-02_native_text_and_record_release.md) |
| 2027-01-01 | [Claude takes the remaining work back](2027-01-01_claude_takes_the_remaining_work_back.md) | in force |
| 2027-01-01 | [Storage a call changes beside another argument is copied](2027-01-01_storage_a_call_changes_beside_another_argument_is_copied.md) | in force |
| 2027-01-01 | [An Array a parameter still holds is copied when it is returned](2027-01-01_array_a_parameter_holds_is_copied_when_returned.md) | in force |
| 2027-01-01 | [Programs that leak nothing are V1's first condition](2027-01-01_no_leaks_is_the_first_v1_condition.md) | in force |
| 2027-01-01 | [V1.5 comes right after V1](2027-01-01_v1_5_follows_v1.md) | future milestone |
