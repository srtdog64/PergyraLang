(* Both schedules execute on the same canonical heap. The manual order is
   chosen independently, with the loan end before the owner drop. *)
Require Import OwnershipCleanCore OwnershipCleanCostFloor.
Require Import Stdlib.Lists.List.
Require Import Stdlib.Sorting.Permutation.
Require Import Stdlib.micromega.Lia.
Import ListNotations.

Definition cost_owners : TEnv :=
  [(Src 0, (SNode [SLeaf 7], [(0, 0); (0, 1)]));
   (Src 1, (SLeaf 8, [(1, 0)]))].
Definition cost_loans : TEnv := [(Src 2, (SLeaf 9, [(2, 0)]))].
Definition cost_frame : list Block := [(2, 0)].
Definition cost_heap : list Block := heap_of cost_owners ++ cost_frame.
Definition surviving_owners : TEnv := [(Src 1, (SLeaf 8, [(1, 0)]))].
Definition surviving_heap : list Block := [(1, 0); (2, 0)].
Definition no_routines : TTable := fun _ => None.
Definition automatic_example := settle [0; 1; 0; 2] [1] [2].
Definition manual_example := TSeq (TEnd (Src 2)) (TDrop (Src 0)).
Definition example_weights : CleanupWeights :=
  {| owner_drop_weight := 3; retired_block_weight := 2; loan_end_weight := 0 |}.

Lemma example_invariant : INV cost_owners cost_loans cost_heap 3 cost_frame.
Proof.
  refine (conj _ (conj _ (conj _ (conj _ (conj _ (conj _ _)))))).
  - change (NoDup [Src 0; Src 1; Src 2]).
    repeat (apply NoDup_cons; [simpl; intuition congruence|]). apply NoDup_nil.
  - change (NoDup [(0, 0); (0, 1); (1, 0); (2, 0)]).
    repeat (apply NoDup_cons; [simpl; intuition congruence|]). apply NoDup_nil.
  - reflexivity.
  - intros [g i] Hin. change (In (g, i) [(0, 0); (0, 1); (1, 0); (2, 0)]) in Hin.
    destruct Hin as [H|[H|[H|[H|[]]]]]; inversion H; cbn; lia.
  - intros [x|x] value blocks H; [destruct x as [|[|[|x]]]|];
      cbn [cost_loans tlookup tvar_eq_dec] in H; try discriminate.
    inversion H; subst. apply incl_refl.
  - intros [x|x] value blocks H; [destruct x as [|[|x]]|];
      cbn [cost_owners tlookup tvar_eq_dec] in H; try discriminate;
      inversion H; reflexivity.
  - intros [x|x] value blocks H; [destruct x as [|[|[|x]]]|];
      cbn [cost_loans tlookup tvar_eq_dec] in H; try discriminate;
      inversion H; reflexivity.
Qed.

Lemma example_drop : forall beta,
  texec no_routines no_routines cost_owners beta cost_heap 3 (TDrop (Src 0))
    surviving_owners beta surviving_heap 3 [].
Proof.
  intros beta.
  change (texec no_routines no_routines cost_owners beta cost_heap 3 (TDrop (Src 0))
    (tremove (Src 0) cost_owners) beta (free [(0, 0); (0, 1)] cost_heap) 3 []).
  destruct (inv_drop _ _ _ _ _ (Src 0) (SNode [SLeaf 7]) [(0, 0); (0, 1)]
    example_invariant eq_refl) as [Hblocks [Hdistinct _]].
  eapply TE_Drop; [reflexivity|exact Hblocks|exact Hdistinct].
Qed.

Lemma automatic_example_runs :
  texec no_routines no_routines cost_owners cost_loans cost_heap 3 automatic_example
    surviving_owners [] surviving_heap 3 [].
Proof.
  change (texec no_routines no_routines cost_owners cost_loans cost_heap 3
    (TSeq (TDrop (Src 0)) (TSeq (TEnd (Src 2)) TSkip))
    surviving_owners [] surviving_heap 3 []).
  eapply TE_Seq; [apply example_drop| |reflexivity].
  eapply TE_Seq.
  - eapply TE_End. reflexivity.
  - apply TE_Skip.
  - reflexivity.
Qed.

Lemma manual_example_runs :
  texec no_routines no_routines cost_owners cost_loans cost_heap 3 manual_example
    surviving_owners [] surviving_heap 3 [].
Proof.
  unfold manual_example. eapply TE_Seq.
  - eapply TE_End. reflexivity.
  - apply example_drop.
  - reflexivity.
Qed.

Example both_orders_have_floor_seven :
  cleanup_floor example_weights cost_owners cost_loans cost_heap
    surviving_owners [] surviving_heap = 7 /\
  cleanup_counts automatic_example = Some (1, 1) /\
  cleanup_counts manual_example = Some (1, 1).
Proof. repeat split; reflexivity. Qed.

Example supplied_extra_work_sets_the_order : forall automatic_extra manual_extra,
  (cleanup_primitive_charge example_weights 1 1 2 + automatic_extra <=
   cleanup_primitive_charge example_weights 1 1 2 + manual_extra <->
   automatic_extra <= manual_extra).
Proof.
  intros automatic_extra manual_extra.
  exact (same_cleanup_cost_order example_weights automatic_extra manual_extra no_routines no_routines
    cost_owners cost_loans cost_heap 3 cost_frame
    automatic_example surviving_owners [] surviving_heap 1 1
    manual_example surviving_owners [] surviving_heap 1 1
    example_invariant automatic_example_runs eq_refl manual_example_runs eq_refl
    (Permutation_refl _) (Permutation_refl _) (Permutation_refl _)).
Qed.

Example one_unit_of_extra_work_changes_the_order :
  cleanup_primitive_charge example_weights 1 1 2 <
    cleanup_primitive_charge example_weights 1 1 2 + 1 /\
  ~ cleanup_primitive_charge example_weights 1 1 2 + 1 <=
    cleanup_primitive_charge example_weights 1 1 2.
Proof. lia. Qed.

Example omitting_the_drop_leaves_the_owned_footprint : forall owners loans heap,
  texec no_routines no_routines cost_owners cost_loans cost_heap 3 (TEnd (Src 2)) owners loans heap 3 [] ->
  ~ Permutation heap surviving_heap.
Proof.
  intros owners loans heap Run Hheap. inversion Run; subst.
  apply Permutation_length in Hheap. discriminate.
Qed.

Example fixed_cleanup_count_refuses_copy_and_unselected_control :
  cleanup_counts (TCopy (Src 3) (Src 0)) = None /\
  cleanup_counts (TIf (Src 1) automatic_example manual_example) = None.
Proof. split; reflexivity. Qed.

Definition clone_target := Src 3.
Definition clone_body := TCopy clone_target (Src 0).
Definition clone_footprint := alloc 3 2.
Definition cloned_owners : TEnv :=
  (clone_target, (SNode [SLeaf 7], clone_footprint)) :: cost_owners.
Definition cloned_heap := clone_footprint ++ cost_heap.

Definition clone_runs :
  texec no_routines no_routines cost_owners cost_loans cost_heap 3
    clone_body cloned_owners cost_loans cloned_heap 4 [].
Proof.
  refine (TE_Copy no_routines no_routines cost_owners cost_loans cost_heap 3
    clone_target (Src 0) (SNode [SLeaf 7]) [(0, 0); (0, 1)] _ _ _ _).
  - split; reflexivity.
  - reflexivity.
  - intros block Hin. cbn in Hin |- *. tauto.
  - intros [generation slot] H.
    cbn in H. destruct H as [E|[E|[E|[E|[]]]]]; inversion E; discriminate.
Defined.

Lemma clone_work : core_ownership_events no_routines no_routines clone_runs [Cloned 2].
Proof. unfold clone_runs. apply ObserveCopy. Qed.

Definition drop_clone_runs :
  texec no_routines no_routines cloned_owners cost_loans cloned_heap 4
    (TDrop clone_target) cost_owners cost_loans cost_heap 4 [].
Proof.
  refine (TE_Drop no_routines no_routines cloned_owners cost_loans cloned_heap 4
    clone_target (SNode [SLeaf 7]) clone_footprint _ _ _).
  - reflexivity.
  - intros block Hin. cbn in Hin |- *. tauto.
  - cbn. repeat (apply NoDup_cons; [simpl; intuition congruence|]). apply NoDup_nil.
Defined.

Lemma drop_clone_work : core_ownership_events no_routines no_routines drop_clone_runs [Dropped 2].
Proof.
  unfold drop_clone_runs.
  apply (ObserveDrop no_routines no_routines cloned_owners cost_loans cloned_heap
    4 clone_target (SNode [SLeaf 7]) clone_footprint).
Qed.

Definition unpack_runs :
  texec no_routines no_routines cost_owners cost_loans cost_heap 3
    (TUnpack (Src 0) [3])
    ((Src 3, (SLeaf 7, [(0, 1)])) :: surviving_owners) cost_loans
    [(0, 1); (1, 0); (2, 0)] 3 [].
Proof.
  refine (TE_Unpack no_routines no_routines cost_owners cost_loans cost_heap 3
    (Src 0) [3] [SLeaf 7] (0, 0) [(0, 1)] eq_refl eq_refl _ _).
  - constructor; [simpl; tauto|constructor].
  - intros x [<-|[]]. split; reflexivity.
Defined.

Example unpack_charges_only_the_wrapper : forall weights,
  core_ownership_events no_routines no_routines unpack_runs [Unpacked] /\
  ownership_event_cost weights [Unpacked] = retired_block_weight (cleanup_weights weights).
Proof.
  intros. split.
  - unfold unpack_runs.
    apply (ObserveUnpack no_routines no_routines cost_owners cost_loans cost_heap 3
      (Src 0) [3] [SLeaf 7] (0, 0) [(0, 1)]).
  - cbn. lia.
Qed.

Example unselected_clone_costs_nothing :
  exists run : texec no_routines no_routines cost_owners cost_loans cost_heap 3
    (TIf (Src 1) TSkip clone_body) cost_owners cost_loans cost_heap 3 [],
    core_ownership_events no_routines no_routines run [].
Proof.
  assert (Hlive : incl [(1, 0)] cost_heap) by (intros block Hin; cbn in Hin |- *; tauto).
  exists (TE_IfT no_routines no_routines cost_owners cost_loans cost_heap 3
    cost_owners cost_loans cost_heap 3 (Src 1) TSkip clone_body (SLeaf 8) [(1, 0)] []
    eq_refl Hlive eq_refl (TE_Skip no_routines no_routines cost_owners cost_loans cost_heap 3)).
  apply ObserveIfTrue. apply ObserveAtom. reflexivity.
Qed.

Definition no_drop_flags : DropFlags := fun _ => None.
Definition clone_flag_armed := set_drop_flag no_drop_flags clone_target true.
Definition clone_flag_cleared := set_drop_flag clone_flag_armed clone_target false.

Definition clone_with_flagged_cleanup :=
  CleanupSequence (CleanupCore clone_body)
    (CleanupSequence (WriteDropFlag clone_target true)
      (CleanupSequence (ReadDropFlagAndDrop clone_target)
        (CleanupSequence (WriteDropFlag clone_target false) (ReadDropFlagAndDrop clone_target)))).

Definition clone_and_drop_events := [Cloned 2; Dropped 2].
Definition flag_execution_events :=
  [Cloned 2; DropFlagWritten clone_target true; DropFlagTested clone_target true;
   Dropped 2; DropFlagWritten clone_target false; DropFlagTested clone_target false].

Example direct_clone_and_cleanup_execute :
  exists run : texec no_routines no_routines cost_owners cost_loans cost_heap 3
    (TSeq clone_body (TDrop clone_target)) cost_owners cost_loans cost_heap 4 [],
    core_ownership_events no_routines no_routines run clone_and_drop_events.
Proof.
  exists (TE_Seq no_routines no_routines cost_owners cost_loans cost_heap 3
    cloned_owners cost_loans cloned_heap 4 cost_owners cost_loans cost_heap 4
    clone_body (TDrop clone_target) [] [] [] clone_runs drop_clone_runs eq_refl).
  change clone_and_drop_events with ([Cloned 2] ++ [Dropped 2]).
  apply ObserveSequence; [exact clone_work|exact drop_clone_work].
Qed.

Example flagged_clone_and_cleanup_execute :
  flagged_cleanup_exec no_routines no_routines cost_owners cost_loans cost_heap 3 no_drop_flags
    clone_with_flagged_cleanup cost_owners cost_loans cost_heap 4 clone_flag_cleared []
    flag_execution_events.
Proof.
  unfold clone_with_flagged_cleanup, flag_execution_events.
  eapply ExecuteCleanupSequence with (out1 := []) (out2 := []) (first := [Cloned 2]).
  - eapply ExecuteCleanupCore. exact clone_work.
  - eapply ExecuteCleanupSequence with (out1 := []) (out2 := [])
      (first := [DropFlagWritten clone_target true]).
    + apply ExecuteFlagWrite. reflexivity.
    + eapply ExecuteCleanupSequence with (out1 := []) (out2 := [])
        (first := [DropFlagTested clone_target true; Dropped 2]).
      * eapply ExecuteFlaggedDrop; [reflexivity|exact drop_clone_work].
      * eapply ExecuteCleanupSequence with (out1 := []) (out2 := [])
          (first := [DropFlagWritten clone_target false]).
        -- apply ExecuteFlagWrite. reflexivity.
        -- apply ExecuteFlaggedSkip; reflexivity.
Qed.

Example guarded_schedule_charges_two_reads_and_two_writes : forall weights,
  ownership_event_cost weights flag_execution_events =
  ownership_event_cost weights clone_and_drop_events +
    2 * drop_flag_write_weight weights + 2 * drop_flag_test_weight weights.
Proof.
  intros. unfold ownership_event_cost, flag_execution_events, clone_and_drop_events.
  simpl. lia.
Qed.

Example stale_false_flag_cannot_skip_a_live_owner : forall r b h n flags output events,
  ~ flagged_cleanup_exec no_routines no_routines cloned_owners cost_loans cloned_heap 4
       clone_flag_cleared (ReadDropFlagAndDrop clone_target) r b h n flags output events.
Proof.
  intros r b h n flags output events Run.
  inversion Run; subst; discriminate.
Qed.

Example stale_true_flag_cannot_drop_again : forall r b h n flags output events,
  ~ flagged_cleanup_exec no_routines no_routines cost_owners cost_loans cost_heap 4
       clone_flag_armed (ReadDropFlagAndDrop clone_target) r b h n flags output events.
Proof.
  intros r b h n flags output events Run.
  inversion Run; subst.
  - match goal with
    | Drop : texec _ _ _ _ _ _ (TDrop _) _ _ _ _ _ |- _ =>
        inversion Drop; subst; discriminate
    end.
  - discriminate.
Qed.

Example missing_drop_flag_is_refused : forall r b h n flags output events,
  ~ flagged_cleanup_exec no_routines no_routines cost_owners cost_loans cost_heap 3
       no_drop_flags (ReadDropFlagAndDrop clone_target) r b h n flags output events.
Proof.
  intros r b h n flags output events Run.
  inversion Run; subst; discriminate.
Qed.

Definition aggregate_clone_audit (value : SVal) (blocks : nat) : Prop :=
  let source := alloc 0 (vsize value) in
  let copy := alloc 1 (vsize value) in
  let owners := [(Src 0, (value, source))] in
  exists run : texec no_routines no_routines owners [] source 1 (TCopy (Src 1) (Src 0))
    ((Src 1, (value, copy)) :: owners) [] (copy ++ source) 2 [],
    core_ownership_events no_routines no_routines run [Cloned blocks] /\
    length (copy ++ source) = 2 * blocks.

Lemma aggregate_clone_counts_all_blocks : forall value,
  aggregate_clone_audit value (vsize value).
Proof.
  intros value. unfold aggregate_clone_audit.
  assert (Fresh : fresh 1 (alloc 0 (vsize value))).
  { intros block Hin. unfold alloc in Hin. apply in_map_iff in Hin.
    destruct Hin as [offset [<- _]]. discriminate. }
  exists (TE_Copy no_routines no_routines [(Src 0, (value, alloc 0 (vsize value)))]
    [] (alloc 0 (vsize value)) 1 (Src 1) (Src 0) value (alloc 0 (vsize value))
    (conj eq_refl eq_refl) eq_refl (incl_refl _) Fresh).
  split; [apply ObserveCopy|]. rewrite length_app, !alloc_length. lia.
Qed.

Definition audit_rows := SNode [SNode [SLeaf 0; SLeaf 1]; SNode [SLeaf 2; SLeaf 3]].
Definition audit_two_collections := SNode [SNode [SLeaf 0; SLeaf 1]; SNode [SLeaf 2]].
Definition audit_nested_batch := SNode [audit_rows; SNode [SLeaf 4; SLeaf 5]].

Example nested_aggregate_clones_allocate_the_full_footprint :
  aggregate_clone_audit audit_rows 7 /\
  aggregate_clone_audit audit_two_collections 6 /\
  aggregate_clone_audit audit_nested_batch 11.
Proof.
  split; [exact (aggregate_clone_counts_all_blocks audit_rows)|].
  split; [exact (aggregate_clone_counts_all_blocks audit_two_collections)
         |exact (aggregate_clone_counts_all_blocks audit_nested_batch)].
Qed.

Print Assumptions observed_clone_matches_allocation.
Print Assumptions observed_unpack_retires_wrapper.
Print Assumptions flagged_cleanup_core_cost_bound.
