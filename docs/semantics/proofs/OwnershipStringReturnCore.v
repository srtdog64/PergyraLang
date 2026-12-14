(* One admitted element, observed and dropped by its receiving array.
   Interpret the selected source generation as one leaf block in the
   existing cleanup semantics. The enclosing frame can hold other values.
   The template starts just before any recorded return copy. *)
From Stdlib Require Import Lists.List Sorting.Permutation micromega.Lia.
Require Import OwnershipCleanCore OwnershipCleanReadOnly.
Require Import OwnershipRefusalExplanation OwnershipStringReturn.
Import ListNotations RefusalExplanation StringReturn.

Module StringReturnCore.

(* Local roles are receiver 0, original 1, normalized result 2.
   A direct borrowed push lets elab insert the copy. A clone already
   recorded at return is represented once by SCopy before the push. *)
Definition body (e : Exit) :=
  match return_copy e with
  | None => SSeq (SPush 0 1) (SEmit 0)
  | Some _ => SSeq (SCopy 2 1) (SSeq (SPush 0 2) (SEmit 0))
  end.

Definition inputs (e : Exit) : list Var :=
  match return_copy e with None => [0;1;0] | Some _ => [1;0;0] end.
Definition loans (right : Right) : list Var :=
  match right with Own => [] | ReadOnly => [1] end.

(* Pin copy placement as well as allocation count. Observe the three
   possible push operands in the code produced by elab. The execution
   theorem below checks the cleanup following each of them. *)
Definition realizes (e : Exit) (plan : Plan) (t : TStmt) : Prop :=
  match return_copy e, plan, t with
  | None, MoveResult, TSeq (TSeq (TPush (Src 0) (Src 1)) _) _ => True
  | None, CopyAtPush,
    TSeq (TSeq (TSeq (TCopy (Tmp 1) (Src 1)) (TPush (Src 0) (Tmp 1))) _) _ => True
  | Some _, MoveResult, TSeq (TSeq (TCopy (Src 2) (Src 1)) _)
      (TSeq (TSeq (TPush (Src 0) (Src 2)) _) _) => True
  | _, _, _ => False
  end.

Lemma elaborates : forall p s args r exits e right x plan,
  decide p s args r exits = Some plan -> In e exits ->
  resolve args (origin e) = Some (right, x) ->
  exists t, elab no_summaries (body e) [] (loans right) = Some (t, inputs e) /\
    realizes e plan t /\
    fixed_allocations t = Some (match right with Own => 0 | ReadOnly => 1 end).
Proof.
  intros p s args r exits [o copy] right x plan D I E.
  apply all_exits in D as [allow [_ [_ R]]]. specialize (R _ I).
  unfold route in R. rewrite E in R.
  cbn [return_copy] in R.
  destruct right, copy; try discriminate.
  - destruct (can_move p s x); [|discriminate]. injection R as <-.
    eexists. split; [reflexivity|]. split; [constructor|reflexivity].
  - injection R as <-. eexists. split; [reflexivity|]. split; [constructor|reflexivity].
  - destruct allow; [|discriminate]. injection R as <-.
    eexists. split; [reflexivity|]. split; [constructor|reflexivity].
Qed.

Lemma executes : forall e sg cs value,
  sg 0 = Some (SNode cs) -> sg 1 = Some value ->
  exists after, sexec no_funs no_procs sg (body e) after [SNode (cs ++ [value])].
Proof.
  intros [o [g|]] sg cs value A V; cbn [body return_copy].
  - eexists. eapply SE_Seq.
    + apply SE_Copy. exact V.
    + eapply SE_Seq.
      * eapply SE_Push with (cs := cs) (v := value); [exact A|reflexivity].
      * apply SE_Emit. apply supd_same.
      * reflexivity.
    + reflexivity.
  - eexists. eapply SE_Seq.
    + eapply SE_Push; eassumption.
    + apply SE_Emit. apply supd_same.
    + reflexivity.
Qed.

Lemma no_locals : forall sg rho beta B,
  CORR sg rho beta [] B -> rho = [] /\ beta = [].
Proof.
  intros sg rho beta B [O [L P]]. apply (corr_empty_envs sg rho beta).
  split; [|split; [|exact P]]; intros x; [rewrite O|rewrite L]; simpl; tauto.
Qed.

(* The input block is in the local footprint for a moved result.
   For a borrowed result it belongs to the surrounding frame. *)
Definition source (right : Right) (x : Location) (value : nat) (rho beta : TEnv) :=
  tlookup (Src 1) (match right with Own => rho | ReadOnly => beta end) =
    Some (SLeaf value, [(generation x, 0)]).

Lemma frame_blocks : forall rho beta H n R right x value,
  INV rho beta H n R -> source right x value rho beta ->
  (~ In (target x n right, 0) R) /\
  (In (generation x, 0) R <-> right = ReadOnly).
Proof.
  intros rho beta H n R right x value J L.
  destruct (heap_is_live_footprint _ _ _ _ _ J) as [P N].
  destruct right; cbn [source target] in *.
  - assert (M : In (generation x, 0) (heap_of rho)).
    { eapply lookup_heap_incl; [exact L|left; reflexivity]. }
    pose proof (proj2 (proj2 (NoDup_app_split _ _ _ N)) _ M).
    split; [assumption|]. intuition discriminate.
  - split.
    + intros I. apply (inv_fresh _ _ _ _ _ J (n, 0)); [|reflexivity].
      eapply Permutation_in; [apply Permutation_sym; exact P|].
      apply in_or_app. right. exact I.
    + split; [reflexivity|]. intros _.
      eapply (proj1 (proj2 (proj2 (proj2 (proj2 J))))); [exact L|left; reflexivity].
Qed.

(* Use the actual cleanup elaborator and its execution theorem. The caller
   provides the correspondence of the array, frame and selected result
   with its source bindings. The final heap is exactly the frame, even
   when the frame is nonempty, up to order. *)
Theorem checked_core_release :
  forall p s args r exits i bs past n dst path plan events,
  validate p s args r exits i bs past n dst path plan events = true ->
  exists e right x t,
    nth_error exits i = Some e /\ resolve args (origin e) = Some (right, x) /\
    events = [target x n right] /\
    elab no_summaries (body e) [] (loans right) = Some (t, inputs e) /\
    realizes e plan t /\
    forall sg cs value rho beta H R,
      INV rho beta H n R -> CORR sg rho beta (inputs e) (loans right) ->
      sg 0 = Some (SNode cs) -> source right x value rho beta ->
      exists H',
        texec (tfuns_of no_summaries no_funs) (tprocs_of no_summaries no_procs)
          rho beta H n t [] [] H' (advance n right) [SNode (cs ++ [SLeaf value])] /\
        Permutation H' R /\ NoDup H' /\ ~ In (target x n right, 0) H' /\
        (In (generation x, 0) H' <-> right = ReadOnly).
Proof.
  intros p s args r exits i bs past n dst path plan events C.
  destruct (validate_sound _ _ _ _ _ _ _ _ _ _ _ _ _ C)
    as (e & right & x & last & v & I & X & _ & _ & D & _ & _ & E).
  destruct (elaborates _ _ _ _ _ _ _ _ _ D (nth_error_In _ _ I) X) as [t [A [W Count]]].
  exists e, right, x, t. split; [exact I|]. split; [exact X|].
  split; [exact E|]. split; [exact A|]. split; [exact W|].
  intros sg cs value rho beta H R J K G L.
  assert (V : sg 1 = Some (SLeaf value)).
  { destruct K as [_ [_ [_ [_ [O B]]]]]. destruct right.
    - eapply O. exact L.
    - eapply B. exact L. }
  destruct (executes e sg cs _ G V) as [after S].
  destruct (elab_sound no_summaries no_funs no_procs
    ltac:(intros; discriminate) ltac:(intros; discriminate)
    _ _ _ _ S _ _ _ _ _ _ _ _ _ A J K)
    as (rho' & beta' & H' & n' & Run & J' & K').
  destruct (no_locals _ _ _ _ K') as [-> ->].
  pose proof (fixed_allocations_sound _ _ _ _ _ _ _ _ _ _ _ _ Run _ Count) as Cost.
  assert (U : n' = advance n right) by (destruct right; simpl; lia).
  rewrite U in Run. destruct (frame_blocks _ _ _ _ _ _ _ _ J L) as [Dead Live].
  destruct J' as [_ [N [P _]]]. change (Permutation H' R) in P.
  exists H'. split; [exact Run|]. split; [exact P|]. split; [exact N|].
  split.
  - intros Z. apply Dead. eapply Permutation_in; eassumption.
  - split.
    + intros Z. apply Live. eapply Permutation_in; eassumption.
    + intros Z. eapply Permutation_in; [apply Permutation_sym; exact P|].
      apply Live. exact Z.
Qed.

End StringReturnCore.
