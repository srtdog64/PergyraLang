(* One String result stored in a collection that retires its elements.
   The caller supplies the complete normal exits, the actual allocator
   bindings and the sharing graph for this call. A generation is a logical
   storage identity, never a recyclable address. A static value has an
   external custodian, just as a loan has an enclosing owner. *)
From Stdlib Require Import Lists.List Bool.Bool Arith.PeanoNat micromega.Lia.
Require Import CollectionOwnershipTransfer OwnershipRefusalExplanation.
Import ListNotations RefusalExplanation.

Module StringReturn.

Record Location := location { binding : nat; generation : nat }.
Inductive Allocator := ResultLane | Pool (custodian : Location) | Unresolved.
Definition Actuals := list (nat * Allocator).
Inductive Origin :=
| Independent (at_result : Location)
| Borrowed (from : Location)
| Literal (from : Location)
| Finish (ordinal formal : nat) (at_result : Location)
| Unknown.
Inductive Right := Own | ReadOnly.

(* The ordinal belongs to this invocation. A missing, duplicate or swapped
   formal must not turn a pool borrow into an independent allocation.
   A rebound or exposed allocator is represented by Unresolved. *)
Definition resolve (args : Actuals) (o : Origin) : option (Right * Location) :=
  match o with
  | Independent x => Some (Own, x)
  | Borrowed x | Literal x => Some (ReadOnly, x)
  | Finish i formal x =>
      match nth_error args i with
      | Some (id, lane) =>
          if (id =? formal) && (count_occ Nat.eq_dec (map fst args) formal =? 1)
          then match lane with
               | ResultLane => Some (Own, x)
               | Pool root => Some (ReadOnly, root)
               | Unresolved => None
               end
          else None
      | None => None
      end
  | Unknown => None
  end.

Theorem result_lane_bound : forall args i formal x loc,
  resolve args (Finish i formal x) = Some (Own, loc) ->
  nth_error args i = Some (formal, ResultLane) /\
  count_occ Nat.eq_dec (map fst args) formal = 1 /\ loc = x.
Proof.
  intros args i formal x loc. simpl.
  destruct (nth_error args i) as [[id a]|]; [|discriminate].
  destruct ((id =? formal) && _) eqn:E; [|discriminate].
  apply andb_true_iff in E as [I N]. apply Nat.eqb_eq in I, N.
  destruct a; intros H; inversion H; subst; auto.
Qed.

Record Exit := exit_path {
  origin : Origin;
  (* The generation allocated by an actual return Clone, if present. *)
  return_copy : option nat
}.
Inductive Receipt := OwnElements (allow_copy : bool) | Shallow | Missing.
Inductive Plan := MoveResult | CopyAtPush.

(* Negative information is meaningful only for a node in the admitted
   graph. A fresh, isolated binding can be registered by a seed guarded by
   a false adverse fact. Absence from the graph is never exclusivity. *)
Definition can_move (p : Program) (s : Summary) (x : Location) :=
  member Nat.eq_dec (binding x) (universe p) &&
  negb (member Nat.eq_dec (binding x) (saturated p s)).

Lemma can_move_spec : forall p s x,
  can_move p s x = true <->
  In (binding x) (universe p) /\ Exclusive p s (binding x).
Proof.
  intros p s x. unfold can_move, Exclusive.
  rewrite andb_true_iff, member_spec, negb_true_iff, <- saturation_is_sharing.
  rewrite <- (member_spec _ Nat.eq_dec (binding x) (saturated p s)).
  destruct (member Nat.eq_dec (binding x) (saturated p s)); intuition discriminate.
Qed.

(* A return Clone is a branch-local operation. The caller may move its
   result, but must not allocate a second copy of that result. *)
Definition route (p : Program) (s : Summary) (args : Actuals)
    (allow_copy : bool) (e : Exit) : option Plan :=
  match resolve args (origin e), return_copy e with
  | Some (Own, x), None => if can_move p s x then Some MoveResult else None
  | Some (ReadOnly, _), Some _ => Some MoveResult
  | Some (ReadOnly, _), None => if allow_copy then Some CopyAtPush else None
  | _, _ => None
  end.

Definition agrees (want : Plan) (got : option Plan) :=
  match want, got with
  | MoveResult, Some MoveResult | CopyAtPush, Some CopyAtPush => true
  | _, _ => false
  end.

Definition decide (p : Program) (s : Summary) (args : Actuals)
    (r : Receipt) (returns : list Exit) : option Plan :=
  match r, returns with
  | OwnElements allow, e :: tail =>
      match route p s args allow e with
      | Some a =>
          if forallb (fun t => agrees a (route p s args allow t)) tail
          then Some a else None
      | None => None
      end
  | _, _ => None
  end.

Lemma agrees_spec : forall a o, agrees a o = true <-> o = Some a.
Proof. intros [] [[]|]; simpl; intuition congruence. Qed.

Theorem all_exits : forall p s args r returns a,
  decide p s args r returns = Some a <->
  exists allow, r = OwnElements allow /\ returns <> [] /\
    forall e, In e returns -> route p s args allow e = Some a.
Proof.
  intros p s args r returns a. split.
  - destruct r as [allow| |], returns as [|e rest]; try discriminate.
    simpl. destruct (route p s args allow e) as [want|] eqn:E; [|discriminate].
    destruct (forallb _ rest) eqn:T; [|discriminate].
    intros H. injection H as ->. exists allow. split; [reflexivity|].
    split; [discriminate|]. intros f [<-|I]; [assumption|].
    apply agrees_spec. exact (proj1 (forallb_forall _ _) T f I).
  - intros [allow [-> [N R]]]. destruct returns as [|e rest]; [contradiction|].
    simpl. rewrite (R e (or_introl eq_refl)).
    assert (H : forallb (fun f => agrees a (route p s args allow f)) rest = true).
    { apply forallb_forall. intros f I. apply agrees_spec, R. right. exact I. }
    rewrite H. reflexivity.
Qed.

Theorem mixed_returns_refused : forall p s args r returns f g x y,
  In (exit_path f None) returns -> In (exit_path g None) returns ->
  resolve args f = Some (Own, x) -> resolve args g = Some (ReadOnly, y) ->
  decide p s args r returns = None.
Proof.
  intros p s args r returns f g x y F G A B.
  destruct (decide p s args r returns) as [a|] eqn:D; [|reflexivity].
  apply all_exits in D as [allow [_ [_ R]]].
  pose proof (R _ F) as U. pose proof (R _ G) as V.
  unfold route in U, V. simpl in U, V. rewrite A in U. rewrite B in V.
  destruct (can_move p s x), allow; congruence.
Qed.

Theorem shared_result_refused : forall p s args r returns e x,
  In e returns -> resolve args (origin e) = Some (Own, x) ->
  Shared p s (binding x) -> decide p s args r returns = None.
Proof.
  intros p s args r returns e x I E H.
  destruct (decide p s args r returns) as [a|] eqn:D; [|reflexivity].
  apply all_exits in D as [allow [_ [_ R]]]. specialize (R _ I).
  unfold route in R. rewrite E in R. destruct (return_copy e); [discriminate|].
  destruct (can_move p s x) eqn:M; [|discriminate].
  apply can_move_spec in M as [_ Ex]. contradiction.
Qed.

(* Live bindings and the history come from CollectionOwnershipTransfer.
   The allocator supplies the next unused logical generation. Its bound
   covers *both* live and retired identities and advances on a copy. *)
Definition bounded (l : TransferLedger) (next : nat) :=
  ledger_inv l /\
  (forall b g, owner (ledger_heap l) b = Some g -> g < next) /\
  (forall g, In g (retired l) -> g < next).

Definition holds (l : TransferLedger) (x : Location) :=
  owner (ledger_heap l) (binding x) = Some (generation x).

Definition live_at (l : TransferLedger) (x : Location) :=
  match owner (ledger_heap l) (binding x) with
  | Some g => g =? generation x
  | None => false
  end.

Lemma live_at_spec : forall l x, live_at l x = true <-> holds l x.
Proof.
  intros. unfold live_at, holds. destruct (owner _ _) as [g|].
  - rewrite Nat.eqb_eq. intuition congruence.
  - intuition discriminate.
Qed.

(* A shallow view needs the same lender at every point through its last
   read. Here the trace is supplied separately and includes that last read. *)
Definition loan_through (x : Location) (start : TransferLedger) rest :=
  live_at start x && forallb (fun l => live_at l x) rest.

Theorem loan_through_spec : forall x start rest,
  loan_through x start rest = true <->
    forall l, In l (start :: rest) -> holds l x.
Proof.
  intros. unfold loan_through. rewrite andb_true_iff, forallb_forall.
  split.
  - intros [H T] l [<-|I]; apply live_at_spec; auto.
  - intros H. split; [|intros l I]; apply live_at_spec; apply H; simpl; auto.
Qed.

(* A checker consumes the copy already observed at the return, or the
   selected copy at the push. The two operations are never stacked. *)
Inductive Store := TransferValue | DuplicateValue.
Definition operation (e : Exit) (a : Plan) (next : nat) : option Store :=
  match return_copy e, a with
  | None, MoveResult => Some TransferValue
  | None, CopyAtPush => Some DuplicateValue
  | Some g, MoveResult => if g =? next then Some DuplicateValue else None
  | Some _, CopyAtPush => None
  end.

Definition required (right : Right) :=
  match right with Own => TransferValue | ReadOnly => DuplicateValue end.

Theorem selected_operation : forall p s args r returns a i e right x next op,
  decide p s args r returns = Some a ->
  nth_error returns i = Some e ->
  resolve args (origin e) = Some (right, x) ->
  operation e a next = Some op ->
  op = required right /\ (right = Own -> Exclusive p s (binding x)).
Proof.
  intros p s args r returns a i e right x next op D I E A.
  apply all_exits in D as [allow [_ [_ R]]].
  specialize (R e (nth_error_In _ _ I)).
  unfold route in R. rewrite E in R. unfold operation in A.
  destruct right, (return_copy e) as [g|]; try discriminate.
  - destruct (can_move p s x) eqn:M; [|discriminate].
    injection R as <-. injection A as <-.
    split; [reflexivity|]. intros _. exact (proj2 (proj1 (can_move_spec _ _ _) M)).
  - injection R as <-. destruct (g =? next); [|discriminate].
    injection A as <-. split; [reflexivity|discriminate].
  - destruct allow; [|discriminate]. injection R as <-. injection A as <-.
    split; [reflexivity|discriminate].
Qed.

(* All transfers below use an empty destination. The raw move operation
   has a self-move case, but that cannot discharge a handoff here. *)
Definition moved l src dst := fst (transfer_exec l (Transfer src dst)).
Definition copied l src dst next :=
  {| ledger_heap := clone (ledger_heap l) src dst next; retired := retired l |}.

Lemma move_effect : forall l next src dst g,
  bounded l next -> owner (ledger_heap l) src = Some g ->
  owner (ledger_heap l) dst = None ->
  let after := moved l src dst in
    bounded after next /\ owner (ledger_heap after) dst = Some g /\
    owner (ledger_heap after) src = None /\
    (forall b, b <> src -> b <> dst ->
      owner (ledger_heap after) b = owner (ledger_heap l) b) /\
    content (ledger_heap after) = content (ledger_heap l) /\
    retired after = retired l.
Proof.
  intros l n src dst g [L [B T]] H F after.
  assert (Inv : ledger_inv after) by (apply ledger_step_preserves; exact L).
  assert (Lt : forall b k, owner (ledger_heap after) b = Some k -> k < n).
  { intros b k K. destruct (moved_owner_origin _ _ _ _ _ K) as [z Z]. eauto. }
  split; [exact (conj Inv (conj Lt T))|].
  assert (D : dst <> src) by congruence.
  unfold after, moved. cbn [transfer_exec fst ledger_heap]. unfold move.
  rewrite (proj2 (Nat.eqb_neq src dst) (not_eq_sym D)), H, F.
  cbn. unfold set_owner. rewrite (proj2 (Nat.eqb_neq _ _) D), !Nat.eqb_refl.
  repeat split. intros b S E. rewrite (proj2 (Nat.eqb_neq _ _) S),
    (proj2 (Nat.eqb_neq _ _) E). reflexivity.
Qed.

Lemma copy_effect : forall l next src dst g,
  bounded l next -> owner (ledger_heap l) src = Some g ->
  owner (ledger_heap l) dst = None ->
  let after := copied l src dst next in
    bounded after (S next) /\ owner (ledger_heap after) dst = Some next /\
    (forall b, b <> dst -> owner (ledger_heap after) b = owner (ledger_heap l) b) /\
    content (ledger_heap after) next = content (ledger_heap l) g /\
    (forall k, k < next -> content (ledger_heap after) k = content (ledger_heap l) k) /\
    retired after = retired l.
Proof.
  intros l n src dst g [[U [N R]] [B T]] H F after.
  assert (Fresh : forall z, owner (ledger_heap l) z <> Some n).
  { intros z E. specialize (B z n E). lia. }
  assert (Uniq : unique_owner (ledger_heap after)) by
    (apply clone_keeps_unique; assumption).
  unfold after, copied in Uniq |- *. cbn [ledger_heap retired] in Uniq |- *.
  unfold clone in Uniq |- *. rewrite H in Uniq |- *.
  cbn. unfold set_owner.
  split.
  - split.
    + split; [exact Uniq|]. split; [assumption|].
      intros k I b. simpl. unfold set_owner. destruct (b =? dst).
      * specialize (T k I). intros E. injection E as E. lia.
      * apply R. assumption.
    + split.
      * intros b k. simpl. unfold set_owner. destruct (b =? dst).
        -- intros E. injection E as E. lia.
        -- intros E. specialize (B b k E). lia.
      * intros k I. specialize (T k I). lia.
  - rewrite !Nat.eqb_refl. repeat split.
    + intros b E. rewrite (proj2 (Nat.eqb_neq _ _) E). reflexivity.
    + intros k Hk. rewrite (proj2 (Nat.eqb_neq k n) ltac:(lia)). reflexivity.
Qed.

(* The element may be handed to another empty binding any finite number
   of times. The last consumer observes its contents and releases it.
   Failure is explicit, including an occupied or self destination. *)
Definition dropped l b := fst (transfer_exec l (Retire b)).

Fixpoint finish (l : TransferLedger) (b : nat) (path : list nat)
    : option (TransferLedger * nat) :=
  match owner (ledger_heap l) b with
  | None => None
  | Some g =>
      match path with
      | [] => Some (dropped l b, content (ledger_heap l) g)
      | dst :: tail =>
          match owner (ledger_heap l) dst with
          | None => finish (moved l b dst) dst tail
          | Some _ => None
          end
      end
  end.

Lemma finish_effect : forall path l n b g last v,
  bounded l n -> owner (ledger_heap l) b = Some g ->
  finish l b path = Some (last, v) ->
  bounded last n /\ v = content (ledger_heap l) g /\
  retired last = g :: retired l /\
  owner (ledger_heap last) b = None /\
  (forall z, z <> b -> owner (ledger_heap last) z = owner (ledger_heap l) z) /\
  content (ledger_heap last) = content (ledger_heap l).
Proof.
  induction path as [|dst tail IH]; intros l n b g last v L H A;
    cbn [finish] in A; rewrite H in A.
  - injection A as <- <-.
    destruct L as [J [B T]].
    assert (K : ledger_inv (dropped l b)) by (apply ledger_step_preserves; exact J).
    split.
    + split; [exact K|]. unfold dropped. cbn [transfer_exec]. rewrite H.
      cbn. split.
      * intros z k. unfold set_owner. destruct (z =? b); [discriminate|apply B].
      * intros k [<-|I]; eauto.
    + unfold dropped. cbn [transfer_exec]. rewrite H. cbn. unfold set_owner.
      rewrite Nat.eqb_refl. repeat split. intros z E.
      rewrite (proj2 (Nat.eqb_neq _ _) E). reflexivity.
  - destruct (owner (ledger_heap l) dst) eqn:F; [discriminate|].
    destruct (move_effect _ _ _ _ _ L H F) as [M [D [S [W [C R]]]]].
    destruct (IH _ _ _ _ _ _ M D A) as [L' [V [T [Z [O P]]]]].
    rewrite C in V, P. rewrite R in T. split; [assumption|].
    split; [assumption|]. split; [assumption|]. split.
    + rewrite O; [assumption|congruence].
    + split; [|assumption]. intros z E. destruct (Nat.eq_dec z dst) as [->|N].
      * congruence.
      * rewrite O, W; auto.
Qed.

Definition target (x : Location) (n : nat) (right : Right) :=
  match right with Own => generation x | ReadOnly => n end.
Definition advance (n : nat) (right : Right) :=
  match right with Own => n | ReadOnly => S n end.

(* This is an element transaction, not a whole-program memory machine.
   The selected index is in the very exit list used for admission. *)
Definition replay (decision : option Plan) (args : Actuals)
    (returns : list Exit) (i : nat) (l : TransferLedger)
    (next dst : nat) (path : list nat) : option (TransferLedger * nat) :=
  match decision, nth_error returns i, owner (ledger_heap l) dst with
  | Some plan, Some e, None =>
      match resolve args (origin e), operation e plan next with
      | Some (_, x), Some op =>
          if live_at l x then
            let stored := match op with
                          | TransferValue => moved l (binding x) dst
                          | DuplicateValue => copied l (binding x) dst next
                          end in
            finish stored dst path
          else None
      | _, _ => None
      end
  | _, _, _ => None
  end.

Definition store_and_finish p s args r returns i l next dst path :=
  replay (decide p s args r returns) args returns i l next dst path.

(* The retired history grows by precisely the allocation owed on this
   path. Every other binding and all prior contents survive. *)
Definition discharged (right : Right) (x : Location)
    (l : TransferLedger) (n : nat) (last : TransferLedger) (v : nat) :=
  let g := target x n right in
    bounded last (advance n right) /\
    v = content (ledger_heap l) (generation x) /\
    retired last = g :: retired l /\
    count_occ Nat.eq_dec (retired last) g = 1 /\
    (forall z, owner (ledger_heap last) z <> Some g) /\
    (forall k, k < n -> content (ledger_heap last) k = content (ledger_heap l) k) /\
    (forall z, z <> binding x -> owner (ledger_heap last) z = owner (ledger_heap l) z) /\
    match right with
    | Own => owner (ledger_heap last) (binding x) = None
    | ReadOnly => holds last x /\ generation x <> g /\
                  ~ In (generation x) (retired last)
    end.

Lemma just_retired : forall last n g prior,
  bounded last n -> retired last = g :: prior ->
  count_occ Nat.eq_dec (retired last) g = 1 /\
  forall z, owner (ledger_heap last) z <> Some g.
Proof.
  intros last n g prior [[_ [U R]] _] T.
  assert (I : In g (retired last)) by (rewrite T; left; reflexivity).
  split; [apply (proj1 (NoDup_count_occ' Nat.eq_dec _) U); assumption|auto].
Qed.

Theorem store_and_finish_sound : forall p s args r returns i l n dst path last v,
  bounded l n ->
  store_and_finish p s args r returns i l n dst path = Some (last, v) ->
  exists e right x, nth_error returns i = Some e /\
    resolve args (origin e) = Some (right, x) /\ holds l x /\
    (right = Own -> Exclusive p s (binding x)) /\
    discharged right x l n last v.
Proof.
  intros p s args r returns i l n dst path last v L A.
  unfold store_and_finish, replay in A.
  destruct (decide p s args r returns) as [plan|] eqn:D; [|discriminate].
  destruct (nth_error returns i) as [e|] eqn:I; [|discriminate].
  destruct (owner (ledger_heap l) dst) eqn:F; [discriminate|].
  destruct (resolve args (origin e)) as [[right x]|] eqn:E; [|discriminate].
  destruct (operation e plan n) as [op|] eqn:O; [|discriminate].
  destruct (live_at l x) eqn:H; [|discriminate]. apply live_at_spec in H.
  destruct (selected_operation p s args r returns plan i e right x n op D I E O) as [-> X].
  exists e, right, x. split; [reflexivity|]. split; [assumption|].
  split; [assumption|]. split; [assumption|].
  unfold holds in H. assert (NE : binding x <> dst) by congruence.
  unfold discharged. destruct right; cbn [required] in A; cbn [advance target].
  - destruct (move_effect _ _ _ _ _ L H F) as [M [B [S [W [C R]]]]].
    destruct (finish_effect _ _ _ _ _ _ _ M B A) as [K [V [T [Z [P Q]]]]].
    destruct (just_retired _ _ _ _ K T) as [U R'].
    rewrite C in V, Q. rewrite R in T. rewrite P, S by assumption.
    split; [assumption|]. split; [assumption|]. split; [assumption|].
    split; [assumption|]. split; [assumption|]. split; [congruence|].
    split; [|reflexivity]. intros z Nz. destruct (Nat.eq_dec z dst) as [->|Nd].
    + congruence.
    + rewrite P, W; auto.
  - destruct (copy_effect _ _ _ _ _ L H F) as [M [B [W [C [Y R]]]]].
    destruct (finish_effect _ _ _ _ _ _ _ M B A) as [K [V [T [Z [P Q]]]]].
    destruct (just_retired _ _ _ _ K T) as [U R'].
    rewrite C in V. rewrite R in T.
    split; [assumption|]. split; [assumption|]. split; [assumption|].
    split; [assumption|]. split; [assumption|]. split; [rewrite Q; exact Y|].
    split.
    + intros z Nz. destruct (Nat.eq_dec z dst) as [->|Nd]; [congruence|].
      rewrite P, W; auto.
    + assert (J : holds last x) by (unfold holds; rewrite P, W; assumption).
      split; [exact J|]. split.
      * pose proof (proj1 (proj2 L) _ _ H). lia.
      * intros Hret. eapply (proj2 (proj2 (proj1 K)) _ Hret). exact J.
Qed.

(* The check is constructive. After admission, a current source, an
   unoccupied element and a matching copy generation suffice to execute the
   direct path. A policy rejecting every successful push cannot satisfy it. *)
Theorem immediate_progress : forall p s args r returns a i e right x l n dst op,
  bounded l n -> decide p s args r returns = Some a ->
  nth_error returns i = Some e -> resolve args (origin e) = Some (right, x) ->
  holds l x -> owner (ledger_heap l) dst = None ->
  operation e a n = Some op ->
  exists last, store_and_finish p s args r returns i l n dst [] =
    Some (last, content (ledger_heap l) (generation x)).
Proof.
  intros p s args r returns a i e right x l n dst op L D I E H F O.
  unfold store_and_finish, replay. rewrite D, I, F, E, O, (proj2 (live_at_spec _ _) H).
  destruct op; cbn [finish].
  - destruct (move_effect _ _ _ _ _ L H F) as [_ [B [_ [_ [C _]]]]].
    rewrite B, C. eauto.
  - destruct (copy_effect _ _ _ _ _ L H F) as [_ [B [_ [C _]]]].
    rewrite B, C. eauto.
Qed.

(* A generic falsifier for the all-copy policy exposed by borrowed-branch.
   After copying a genuinely owned temporary and dropping only the element,
   the old ledger invariant still holds, even though the temporary was not
   retired. The caller's last reference to that temporary is about to end. *)
Theorem copy_only_misses_owned_source : forall l n src dst g,
  bounded l n -> owner (ledger_heap l) src = Some g ->
  owner (ledger_heap l) dst = None ->
  let last := dropped (copied l src dst n) dst in
    ledger_inv last /\ retired last = n :: retired l /\
    owner (ledger_heap last) src = Some g /\ ~ In g (retired last).
Proof.
  intros l n src dst g L H F last.
  destruct (copy_effect _ _ _ _ _ L H F) as [B [D [W [_ [_ R]]]]].
  assert (A : finish (copied l src dst n) dst [] =
    Some (last, content (ledger_heap (copied l src dst n)) n)).
  { cbn [finish]. rewrite D. reflexivity. }
  destruct (finish_effect _ _ _ _ _ _ _ B D A) as [[J _] [_ [T [_ [P _]]]]].
  assert (S : owner (ledger_heap last) src = Some g)
    by (rewrite P, W by congruence; assumption).
  rewrite R in T. split; [assumption|]. split; [assumption|]. split; [assumption|].
  intros I. exact (proj2 (proj2 J) g I src S).
Qed.

(* Compare a proposed caller operation and its chronological release events
   against replay. No failed transition or missing event certifies cleanup. *)
Definition check_cleanup p s args r returns i l n dst path proposed events :=
  let d := decide p s args r returns in
  match d, replay d args returns i l n dst path with
  | Some a, Some (last, _) =>
      agrees proposed (Some a) &&
      (if list_eq_dec Nat.eq_dec (retired last) (rev events ++ retired l)
       then true else false)
  | _, _ => false
  end.

Theorem check_cleanup_spec : forall p s args r returns i l n dst path proposed events,
  check_cleanup p s args r returns i l n dst path proposed events = true <->
    decide p s args r returns = Some proposed /\
    exists last v, store_and_finish p s args r returns i l n dst path = Some (last, v) /\
      retired last = rev events ++ retired l.
Proof.
  intros. unfold check_cleanup, store_and_finish.
  destruct (decide p s args r returns) as [a|]; [|intuition congruence].
  destruct (replay (Some a) args returns i l n dst path) as [[last v]|].
  - rewrite andb_true_iff, agrees_spec.
    destruct (list_eq_dec _ _ _); split.
    + intros [E _]. split; eauto.
    + intros [E _]. auto.
    + intros [_ F]. discriminate.
    + intros [_ [l' [v' [H T]]]]. congruence.
  - split; [discriminate|]. intros [_ [l' [v [H _]]]]. discriminate.
Qed.

Theorem checked_release_exact : forall p s args r returns i l n dst path proposed events,
  bounded l n ->
  check_cleanup p s args r returns i l n dst path proposed events = true ->
  exists e right x, nth_error returns i = Some e /\
    resolve args (origin e) = Some (right, x) /\
    events = [target x n right].
Proof.
  intros p s args r returns i l n dst path proposed events L A.
  apply check_cleanup_spec in A as [_ [last [v [R E]]]].
  destruct (store_and_finish_sound _ _ _ _ _ _ _ _ _ _ _ _ L R)
    as (e & right & x & I & X & _ & _ & _ & _ & T & _).
  exists e, right, x. split; [assumption|]. split; [assumption|].
  rewrite T in E. symmetry in E.
  change (rev events ++ retired l = [target x n right] ++ retired l) in E.
  apply app_inv_tail in E. apply (f_equal (@rev nat)) in E.
  rewrite rev_involutive in E. exact E.
Qed.

(* Public entry for finite model observations. Check the complete supplied
   owner table before replay: no implicit uniqueness, no resurrection of a
   retired identity, and no allocation from an old generation. *)
Definition lookup (bs : list (option nat)) (b : nat) :=
  match nth_error bs b with Some x => x | None => None end.

Fixpoint occupied (bs : list (option nat)) :=
  match bs with
  | [] => []
  | None :: more => occupied more
  | Some g :: more => g :: occupied more
  end.

Definition initial (bs : list (option nat)) (past : list nat) :=
  {| ledger_heap := {| owner := lookup bs; content := fun g => g |};
     retired := past |}.

Lemma lookup_occupied : forall bs b g,
  lookup bs b = Some g -> In g (occupied bs).
Proof.
  induction bs as [|[x|] rest IH]; intros [|b] g; cbn [lookup nth_error occupied];
    try discriminate; try (intros E; injection E as <-; left; reflexivity).
  - intros E. right. exact (IH b g E).
  - intros E. exact (IH b g E).
Qed.

Lemma unique_slots : forall bs, NoDup (occupied bs) ->
  forall a b g, lookup bs a = Some g -> lookup bs b = Some g -> a = b.
Proof.
  induction bs as [|x rest IH]; intros N a b g A B.
  - destruct a; discriminate.
  - destruct a as [|a], b as [|b]; [reflexivity| | |].
    + destruct x as [x|]; [|discriminate]. injection A as ->.
      exfalso. inversion N. apply (lookup_occupied rest b g) in B. contradiction.
    + destruct x as [x|]; [|discriminate]. injection B as ->.
      exfalso. inversion N. apply (lookup_occupied rest a g) in A. contradiction.
    + f_equal. refine (IH _ a b g A B). destruct x; [inversion N|]; assumption.
Qed.

Definition valid_initial bs past n :=
  let issued := occupied bs ++ past in
  if list_eq_dec Nat.eq_dec (nodup Nat.eq_dec issued) issued
  then forallb (fun g => g <? n) issued else false.

Lemma valid_initial_bounded : forall bs past n,
  valid_initial bs past n = true -> bounded (initial bs past) n.
Proof.
  intros bs past n. unfold valid_initial.
  destruct (list_eq_dec _ _ _) as [E|]; [|discriminate].
  pose proof (NoDup_nodup Nat.eq_dec (occupied bs ++ past)) as N.
  rewrite E in N. clear E.
  intros B. rewrite forallb_forall in B.
  split.
  - split.
    + exact (unique_slots bs (NoDup_app_remove_r _ _ N)).
    + split; [eapply NoDup_app_remove_l; exact N|].
      intros g I b H. apply (lookup_occupied bs b g) in H.
      destruct (in_split _ _ H) as [left [right E]]. rewrite E, <- app_assoc in N.
      apply (NoDup_remove_2 _ _ _ N). apply in_or_app. right.
      apply in_or_app. right. exact I.
  - split.
    + intros b g H. apply Nat.ltb_lt, B, in_or_app. left. eapply lookup_occupied; exact H.
    + intros g I. apply Nat.ltb_lt, B, in_or_app. right. assumption.
Qed.

Definition validate p s args r returns i bs past n dst path proposed events :=
  valid_initial bs past n &&
  check_cleanup p s args r returns i (initial bs past) n dst path proposed events.

Theorem validate_sound : forall p s args r returns i bs past n dst path proposed events,
  validate p s args r returns i bs past n dst path proposed events = true ->
  exists e right x last v,
    nth_error returns i = Some e /\ resolve args (origin e) = Some (right, x) /\
    holds (initial bs past) x /\ (right = Own -> Exclusive p s (binding x)) /\
    decide p s args r returns = Some proposed /\
    store_and_finish p s args r returns i (initial bs past) n dst path = Some (last, v) /\
    discharged right x (initial bs past) n last v /\ events = [target x n right].
Proof.
  intros p s args r returns i bs past n dst path proposed events H.
  apply andb_true_iff in H as [B C]. apply valid_initial_bounded in B.
  destruct (checked_release_exact _ _ _ _ _ _ _ _ _ _ _ _ B C)
    as (e' & right' & x' & I' & X' & E).
  apply check_cleanup_spec in C as [D [last [v [A _]]]].
  destruct (store_and_finish_sound _ _ _ _ _ _ _ _ _ _ _ _ B A)
    as (e & right & x & I & X & L & M & T).
  exists e, right, x, last, v.
  split; [assumption|]. split; [assumption|]. split; [assumption|].
  split; [assumption|]. split; [assumption|]. split; [assumption|].
  split; [assumption|].
  rewrite I in I'. injection I' as <-. rewrite X in X'. congruence.
Qed.

End StringReturn.
