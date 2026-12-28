(* Generic affine task claim row model. This is a bounded formal model, not
   a compiler/runtime refinement or a proof of scheduler atomicity. *)
Require Import Stdlib.Lists.List Stdlib.Bool.Bool Stdlib.Arith.PeanoNat.
Module PergyraAsyncLifecycleDraftV31.
Definition TaskId := nat.
Definition ScopeId := nat.
Definition WaitId := nat.
Inductive Phase := Running | Completed.
Record UserToken := mkUserToken {
  token_task : TaskId; token_scope : ScopeId; token_generation : nat
}.
Record ClaimReceipt := mkClaimReceipt {
  receipt_task : TaskId; receipt_scope : ScopeId; receipt_generation : nat; receipt_wait : WaitId
}.
Inductive Life :=
  | Owned : ScopeId -> nat -> Phase -> bool -> Life
  | Awaiting : ScopeId -> nat -> Phase -> bool -> WaitId -> Life
  | Joined : nat -> Life.
Record Task := mkTask { task_id : TaskId; life : Life }.
Definition owner t :=
  match life t with
  | Owned s _ _ _ | Awaiting s _ _ _ _ => Some s
  | Joined _ => None
  end.
Definition generation t :=
  match life t with
  | Owned _ g _ _ | Awaiting _ g _ _ _ | Joined g => g
  end.
Definition requested t :=
  match life t with
  | Owned _ _ _ c | Awaiting _ _ _ c _ => c
  | Joined _ => false
  end.
Definition handle t :=
  match life t with Owned s g _ _ => Some (mkUserToken (task_id t) s g) | _ => None end.
Definition claim t :=
  match life t with Awaiting s g _ _ w => Some (mkClaimReceipt (task_id t) s g w) | _ => None end.

(* Trusted internal provenance: these relations are admitted only for genuine
   runtime events; they are not predicates recoverable from source input. *)
Record TrustedWait := mkTrustedWait {
  minted : UserToken -> WaitId -> Prop;
  observed_return : ClaimReceipt -> Prop
}.
Inductive Event :=
  | EvTransfer : UserToken -> ScopeId -> Event
  | EvCancel : UserToken -> Event
  | EvAcquire : UserToken -> WaitId -> Event
  | EvComplete : TaskId -> Event
  | EvJoinReturn : ClaimReceipt -> Event.
Inductive task_step (a : ScopeId -> Prop) (trusted : TrustedWait) : Event -> Task -> Task -> Prop :=
  | Transfer : forall id from_scope to_scope g p c,
      a from_scope -> a to_scope -> from_scope <> to_scope ->
      task_step a trusted (EvTransfer (mkUserToken id from_scope g) to_scope)
        (mkTask id (Owned from_scope g p c)) (mkTask id (Owned to_scope (S g) p c))
  | Cancel : forall id s g p c, a s ->
      task_step a trusted (EvCancel (mkUserToken id s g))
        (mkTask id (Owned s g p c)) (mkTask id (Owned s g p true))
  | Acquire : forall id s g p c w, a s -> minted trusted (mkUserToken id s g) w ->
      task_step a trusted (EvAcquire (mkUserToken id s g) w)
        (mkTask id (Owned s g p c)) (mkTask id (Awaiting s g p c w))
  | CompleteOwned : forall id s g c, a s ->
      task_step a trusted (EvComplete id)
        (mkTask id (Owned s g Running c)) (mkTask id (Owned s g Completed c))
  | CompleteAwaiting : forall id s g c w, a s ->
      task_step a trusted (EvComplete id)
        (mkTask id (Awaiting s g Running c w)) (mkTask id (Awaiting s g Completed c w))
  | JoinReturn : forall id s g c w, a s ->
      observed_return trusted (mkClaimReceipt id s g w) ->
      task_step a trusted (EvJoinReturn (mkClaimReceipt id s g w))
        (mkTask id (Awaiting s g Completed c w)) (mkTask id (Joined g)).
Theorem acquire_exact_internal_receipt : forall a trusted tok w x y,
  task_step a trusted (EvAcquire tok w) x y ->
  handle x = Some tok /\ handle y = None /\
  claim y = Some (mkClaimReceipt (token_task tok) (token_scope tok) (token_generation tok) w) /\
  owner y = Some (token_scope tok) /\ minted trusted tok w.
Proof.
  intros a trusted tok w x y H; inversion H; subst; simpl; repeat split; auto.
Qed.
Theorem awaiting_no_second_claim : forall a trusted id s g p c w tok w2 y,
  ~ task_step a trusted (EvAcquire tok w2) (mkTask id (Awaiting s g p c w)) y.
Proof. intros a trusted id s g p c w tok w2 y H; inversion H. Qed.
Theorem return_exact_internal_receipt : forall a trusted receipt x y,
  task_step a trusted (EvJoinReturn receipt) x y ->
  claim x = Some receipt /\ observed_return trusted receipt /\
  owner y = None /\ claim y = None /\ handle y = None.
Proof.
  intros a trusted receipt x y H; inversion H; subst; simpl; repeat split; auto.
Qed.
Theorem awaiting_wrong_receipt_refused : forall a trusted id s g c w receipt y,
  receipt <> mkClaimReceipt id s g w ->
  ~ task_step a trusted (EvJoinReturn receipt) (mkTask id (Awaiting s g Completed c w)) y.
Proof.
  intros a trusted id s g c w receipt y Wrong Step.
  destruct (return_exact_internal_receipt _ _ _ _ _ Step) as [Matched _].
  simpl in Matched. apply Wrong; symmetry; injection Matched; auto.
Qed.
Theorem return_without_internal_observation_refused : forall a trusted receipt x y,
  ~ observed_return trusted receipt ->
  ~ task_step a trusted (EvJoinReturn receipt) x y.
Proof.
  intros a trusted receipt x y Missing Step.
  destruct (return_exact_internal_receipt _ _ _ _ _ Step) as [_ [Observed _]].
  exact (Missing Observed).
Qed.
Definition RowRefines x y :=
  task_id x = task_id y /\ generation x <= generation y /\
  (owner x = None -> x = y) /\
  (requested x = true -> owner y <> None -> requested y = true) /\
  (forall receipt, claim x = Some receipt -> owner y <> None -> claim y = Some receipt).
Theorem step_row : forall a trusted e x y,
  task_step a trusted e x y -> RowRefines x y.
Proof.
  intros a trusted e x y H; inversion H; subst; unfold RowRefines; simpl;
    repeat split; try reflexivity; try apply Nat.le_refl; try apply Nat.le_succ_diag_r;
    intros; try assumption; try discriminate; try contradiction;
    try match goal with Hlive : None <> None |- _ => exfalso; apply Hlive; reflexivity end.
Qed.

(* Claim and user handle never coexist; an owned/current token cannot be
   recreated in any same-ID row after the claim persists or Joined. *)
Theorem claim_excludes_handle : forall t receipt,
  claim t = Some receipt -> handle t = None.
Proof.
  intros [id l] receipt H; destruct l; simpl in *; try discriminate; reflexivity.
Qed.
Theorem closed_excludes_handle : forall t,
  owner t = None -> handle t = None.
Proof.
  intros [id l] H; destruct l; simpl in *; try discriminate; reflexivity.
Qed.
Theorem later_after_claim_no_handle : forall x y receipt,
  RowRefines x y -> claim x = Some receipt -> handle y = None.
Proof.
  intros x y receipt [_ [_ [_ [_ Claim]]]] Hclaim.
  destruct (owner y) as [s|] eqn:Howner.
  - apply (claim_excludes_handle y receipt). apply Claim; [exact Hclaim|].
    rewrite Howner; discriminate.
  - apply closed_excludes_handle; exact Howner.
Qed.
Theorem later_after_claim_no_acquire : forall a trusted x y receipt tok w z,
  RowRefines x y -> claim x = Some receipt ->
  ~ task_step a trusted (EvAcquire tok w) y z.
Proof.
  intros a trusted x y receipt tok w z Refinement Hclaim Step.
  pose proof (later_after_claim_no_handle _ _ _ Refinement Hclaim) as NoneHandle.
  destruct (acquire_exact_internal_receipt _ _ _ _ _ _ Step) as [SomeHandle _].
  rewrite NoneHandle in SomeHandle; discriminate.
Qed.
(* Transfer consumes the old generation, not global task identity. *)
Theorem transfer_preserves_task_changes_token : forall a trusted tok dst x y,
  task_step a trusted (EvTransfer tok dst) x y ->
  handle x = Some tok /\
  handle y = Some (mkUserToken (token_task tok) dst (S (token_generation tok))) /\
  owner y = Some dst /\ task_id x = task_id y /\ requested x = requested y.
Proof.
  intros a trusted tok dst x y H; inversion H; subst; simpl;
    repeat split; reflexivity.
Qed.

(* Cancellation is only a request; no handle or owner is retired. *)
Theorem cancel_preserves_live_token : forall a trusted tok x y,
  task_step a trusted (EvCancel tok) x y ->
  handle x = Some tok /\ handle y = Some tok /\
  owner y = Some (token_scope tok) /\ requested y = true.
Proof.
  intros a trusted tok x y H; inversion H; subst; simpl;
    repeat split; reflexivity.
Qed.

(* Terminal row, not a whole-world registry or scheduler theorem. *)
Theorem joined_no_step : forall a trusted e id g y,
  ~ task_step a trusted e (mkTask id (Joined g)) y.
Proof. intros a trusted e id g y H; inversion H. Qed.

End PergyraAsyncLifecycleDraftV31.
