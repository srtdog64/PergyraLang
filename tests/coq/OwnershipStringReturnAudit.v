(* Independent observations for one owning String element. Unfold the two
   release obligations here so that weakening the discharge predicate or
   replacing it by uniqueness alone breaks this consumer. *)
From Stdlib Require Import Lists.List Arith.PeanoNat Sorting.Permutation micromega.Lia.
Require Import CollectionOwnershipTransfer OwnershipRefusalExplanation OwnershipStringReturn.
Require Import OwnershipCleanCore OwnershipStringReturnCore.
Import ListNotations RefusalExplanation StringReturn StringReturnCore.

Module StringReturnAudit.

Theorem release_contract : forall p s args r exits i bs past n dst path plan events,
  validate p s args r exits i bs past n dst path plan events = true ->
  exists e right x last v,
    nth_error exits i = Some e /\ resolve args (origin e) = Some (right, x) /\
    lookup bs (binding x) = Some (generation x) /\
    decide p s args r exits = Some plan /\
    store_and_finish p s args r exits i (initial bs past) n dst path = Some (last, v) /\
    ledger_inv last /\ v = generation x /\ retired last = events ++ past /\
    (forall z, z <> binding x -> owner (ledger_heap last) z = lookup bs z) /\
    match right with
    | Own => Exclusive p s (binding x) /\ events = [generation x] /\
             count_occ Nat.eq_dec (retired last) (generation x) = 1 /\
             owner (ledger_heap last) (binding x) = None
    | ReadOnly => events = [n] /\ count_occ Nat.eq_dec (retired last) n = 1 /\
                  generation x <> n /\ ~ In (generation x) (retired last) /\
                  owner (ledger_heap last) (binding x) = Some (generation x)
    end.
Proof.
  intros p s args r exits i bs past n dst path plan events H.
  destruct (validate_sound _ _ _ _ _ _ _ _ _ _ _ _ _ H)
    as (e & right & x & last & v & I & R & L & M & D & A & T & ->).
  destruct T as [[J _] [V [E [C [_ [_ [W F]]]]]]].
  exists e, right, x, last, v.
  split; [exact I|]. split; [exact R|]. split; [exact L|].
  split; [exact D|]. split; [exact A|]. split; [exact J|].
  split; [exact V|]. split; [exact E|]. split; [exact W|].
  destruct right.
  - split; [apply M; reflexivity|]. split; [reflexivity|]. exact (conj C F).
  - destruct F as [S [N U]]. split; [reflexivity|]. exact (conj C (conj N (conj U S))).
Qed.

Definition mixed_contract : forall p s args r exits f g x y,
  In (exit_path f None) exits -> In (exit_path g None) exits ->
  resolve args f = Some (Own, x) -> resolve args g = Some (ReadOnly, y) ->
  decide p s args r exits = None := mixed_returns_refused.

Definition no_leak_inference_from_uniqueness : forall l n src dst g,
  bounded l n -> owner (ledger_heap l) src = Some g ->
  owner (ledger_heap l) dst = None ->
  let last := dropped (copied l src dst n) dst in
    ledger_inv last /\ retired last = n :: retired l /\
    owner (ledger_heap last) src = Some g /\ ~ In g (retired last)
  := copy_only_misses_owned_source.

Definition graph := program [seed UnconsumedAlias 3 (Some 9)]
  [edge ArgumentToResult 3 0 None] [] (fun _ => false).
Definition quiet : Summary := fun _ => false.
Definition src := location 0 10.
Definition lender := location 2 7.
Definition owned := exit_path (Independent src) None.
Definition static := exit_path (Literal lender) None.
Definition normalized := exit_path (Borrowed lender) (Some 11).
Definition slots := [Some 10; None; Some 7].
Definition check exits i plan trace :=
  validate graph quiet [] (OwnElements true) exits i slots [4] 11 1 [3; 4] plan trace.

Example owned_after_two_transfers : check [owned; owned] 1 MoveResult [10] = true.
Proof. reflexivity. Qed.
Example clone_at_insertion : check [static] 0 CopyAtPush [11] = true.
Proof. reflexivity. Qed.
Example clone_only_on_borrowed_exit :
  check [owned; normalized] 0 MoveResult [10] = true /\
  check [owned; normalized] 1 MoveResult [11] = true.
Proof. split; reflexivity. Qed.
Example borrowed_branch : decide graph quiet [] (OwnElements true) [owned; static] = None.
Proof. reflexivity. Qed.
Example transitive_sharing :
  decide graph (fun _ => true) [] (OwnElements true) [owned] = None.
Proof. reflexivity. Qed.
Example omitted_release : check [owned] 0 MoveResult [] = false.
Proof. reflexivity. Qed.
Example double_release : check [owned] 0 MoveResult [10; 10] = false.
Proof. reflexivity. Qed.
Example released_lender : check [static] 0 CopyAtPush [7] = false.
Proof. reflexivity. Qed.
Example stale_return_copy :
  check [exit_path (Borrowed lender) (Some 4)] 0 MoveResult [4] = false.
Proof. reflexivity. Qed.
Example rebinding_breaks_loan :
  loan_through lender (initial slots [4])
    [initial [Some 10; None; Some 8] [7; 4]] = false.
Proof. reflexivity. Qed.

(* Reach each elaborated path from a concrete state. The array already
   contains a value. The source generation either belongs to this local
   scope or lives in the frame and must survive the drop of the array. *)
Definition array := (Src 0, (SNode [SLeaf 2], [(5,0);(5,1)])).
Definition argument (g : nat) := (Src 1, (SLeaf 42, [(g,0)])).
Definition rho (right : Right) :=
  match right with Own => [array;argument 10] | ReadOnly => [array] end.
Definition beta (right : Right) :=
  match right with Own => [] | ReadOnly => [argument 7] end.
Definition frame (right : Right) : list Block :=
  match right with Own => [(7,0)] | ReadOnly => [(7,0);(10,0)] end.
Definition heap (right : Right) : list Block :=
  match right with
  | Own => [(5,0);(5,1);(10,0);(7,0)]
  | ReadOnly => [(5,0);(5,1);(7,0);(10,0)]
  end.
Definition values := supd (supd sempty 0 (SNode [SLeaf 2])) 1 (SLeaf 42).

Lemma inhabited : forall right,
  INV (rho right) (beta right) (heap right) 11 (frame right).
Proof.
  intros right. unfold INV.
  split; [destruct right; simpl; repeat constructor; simpl; intuition congruence|].
  split; [destruct right; simpl; repeat constructor; simpl; intuition congruence|].
  split; [destruct right; apply Permutation_refl|].
  split.
  - destruct right; intros b [<-|[<-|[<-|[<-|[]]]]]; simpl; lia.
  - split; [|split]; destruct right; intros [z|z] c bs H;
      destruct z as [|[|z]]; cbn in H; try discriminate;
      injection H as <- <-; try reflexivity; intros b [<-|[]]; left; reflexivity.
Qed.

Lemma corresponds : forall e right,
  CORR values (rho right) (beta right) (inputs e) (loans right).
Proof.
  intros [o [g|]] []; unfold CORR.
  all: refine (conj _ (conj _ (conj _ (conj _ (conj _ _)))));
    intros [|[|z]]; cbn; try (intuition congruence);
    intros c bs H; try discriminate; injection H as <- <-; reflexivity.
Qed.

Definition executed (e : Exit) (right : Right) (plan : Plan) (next : nat) :=
  exists t H',
    elab no_summaries (body e) [] (loans right) = Some (t, inputs e) /\
    realizes e plan t /\
    texec (tfuns_of no_summaries no_funs) (tprocs_of no_summaries no_procs)
      (rho right) (beta right) (heap right) 11 t [] [] H' next
      [SNode [SLeaf 2; SLeaf 42]] /\
    Permutation H' (frame right) /\ NoDup H' /\
    ~ In (match right with Own => 10 | ReadOnly => 11 end, 0) H'.

Lemma replay_core : forall exits i plan events e right x,
  check exits i plan events = true ->
  nth_error exits i = Some e -> resolve [] (origin e) = Some (right, x) ->
  generation x = (match right with Own => 10 | ReadOnly => 7 end) ->
  executed e right plan (advance 11 right).
Proof.
  intros exits i plan events e right x C I R G.
  destruct (checked_core_release _ _ _ _ _ _ _ _ _ _ _ _ _ C)
    as (e' & right' & x' & t & I' & R' & _ & A & Place & Run).
  rewrite I in I'. injection I' as <-. rewrite R in R'. injection R' as <- <-.
  assert (L : source right x 42 (rho right) (beta right)).
  { unfold source. rewrite G. destruct right; reflexivity. }
  destruct (Run values [SLeaf 2] 42 _ _ _ _ (inhabited right)
    (corresponds e right) eq_refl L) as (H' & T & P & N & D & _).
  exists t, H'. split; [exact A|]. split; [exact Place|]. split; [exact T|]. split; [exact P|].
  split; [exact N|]. unfold target in D. rewrite G in D. destruct right; exact D.
Qed.

Example owned_core_run : executed owned Own MoveResult 11.
Proof.
  exact (replay_core [owned; normalized] 0 MoveResult [10] owned Own src
    eq_refl eq_refl eq_refl eq_refl).
Qed.
Example return_copy_core_run : executed normalized ReadOnly MoveResult 12.
Proof.
  exact (replay_core [owned; normalized] 1 MoveResult [11] normalized ReadOnly lender
    eq_refl eq_refl eq_refl eq_refl).
Qed.
Example push_copy_core_run : executed static ReadOnly CopyAtPush 12.
Proof.
  exact (replay_core [static] 0 CopyAtPush [11] static ReadOnly lender
    eq_refl eq_refl eq_refl eq_refl).
Qed.

End StringReturnAudit.
