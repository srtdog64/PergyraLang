(* The cost of an executed cleanup segment in the canonical ownership core.
   Both strategies use the same individual drop and loan-end primitives. *)
Require Import OwnershipCleanCore.
Require Import Stdlib.Lists.List.
Require Import Stdlib.Arith.PeanoNat.
Require Import Stdlib.Sorting.Permutation.
Require Import Stdlib.micromega.Lia.
Import ListNotations.

(* The two counts are owner drops and loan ends. A cleanup segment has
   already selected its path. Other instructions require their own model. *)
Fixpoint cleanup_counts (target : TStmt) : option (nat * nat) :=
  match target with
  | TSkip => Some (0, 0)
  | TDrop _ => Some (1, 0)
  | TEnd _ => Some (0, 1)
  | TSeq first rest =>
      match cleanup_counts first, cleanup_counts rest with
      | Some (d1, e1), Some (d2, e2) => Some (d1 + d2, e1 + e2)
      | _, _ => None
      end
  | _ => None
  end.

Lemma counted_drops : forall inputs borrowed,
  cleanup_counts (drops inputs borrowed) =
    Some (length (vdiff inputs borrowed),
          length (filter (fun x => vmem x borrowed) inputs)).
Proof.
  induction inputs as [|x rest IH]; intros borrowed; [reflexivity|].
  cbn [drops cleanup_counts]. rewrite IH.
  unfold vdiff, vmem. cbn [filter].
  destruct (in_dec Nat.eq_dec x borrowed); simpl; f_equal; f_equal; lia.
Qed.

Lemma cleanup_removes_one_binding : forall rho x value,
  NoDup (dom rho) -> tlookup x rho = Some value ->
  length rho = S (length (tremove x rho)).
Proof.
  induction rho as [|[key current] rest IH]; intros x value Hnames Hlookup;
    cbn [tlookup tremove] in *; [discriminate|].
  inversion Hnames as [|? ? Hkey Hrest]; subst.
  destruct (tvar_eq_dec key x) as [<-|Hdifferent].
  - rewrite tremove_notin by exact Hkey. reflexivity.
  - cbn. f_equal. eapply IH; eassumption.
Qed.

Lemma cleanup_drop_partitions_heap : forall rho beta heap next frame x value blocks,
  INV rho beta heap next frame -> tlookup x rho = Some (value, blocks) ->
  Permutation heap (blocks ++ free blocks heap).
Proof.
  intros rho beta heap next frame x value blocks HI HX.
  pose proof (inv_drop _ _ _ _ _ _ _ _ HI HX) as [_ [_ Hafter]].
  destruct HI as [Hnames [_ [Hheap _]]].
  destruct Hafter as [_ [_ [Hremaining _]]].
  eapply Permutation_trans; [exact Hheap|].
  assert (Hremoved : Permutation (heap_of rho ++ frame)
      (blocks ++ heap_of (tremove x rho) ++ frame)).
  { rewrite app_assoc. apply Permutation_app_tail.
    eapply heap_tremove; [eapply doms_l; exact Hnames|exact HX]. }
  eapply Permutation_trans; [exact Hremoved|].
  apply Permutation_app_head. apply Permutation_sym. exact Hremaining.
Qed.

(* Counts are justified by executions. Every counted drop removes one live
   owner and exactly its footprint. A loan end removes only a binding. *)
Theorem cleanup_counts_account_for_execution :
  forall tf tp rho beta heap next target rho' beta' heap' next' trace,
  texec tf tp rho beta heap next target rho' beta' heap' next' trace ->
  forall frame d e, INV rho beta heap next frame ->
  cleanup_counts target = Some (d, e) ->
  next' = next /\ trace = [] /\ INV rho' beta' heap' next frame /\
  length rho = length rho' + d /\ length beta = length beta' + e /\
  exists released : list Block,
    Permutation heap (released ++ heap') /\ NoDup (released ++ heap').
Proof.
  intros tf tp rho beta heap next target rho' beta' heap' next' trace Run.
  induction Run; intros frame d e HI Hcount;
    cbn [cleanup_counts] in Hcount; try discriminate.
  - inversion Hcount; subst.
    split; [reflexivity|]. split; [reflexivity|]. split; [exact HI|].
    split; [lia|]. split; [lia|]. exists []. cbn.
    split; [reflexivity|exact (proj1 (proj2 HI))].
  - inversion Hcount; subst.
    match goal with
    | HX : tlookup x rho = Some (c, bs) |- _ =>
        pose proof (inv_drop _ _ _ _ _ _ _ _ HI HX) as [_ [_ Hafter]];
        pose proof (cleanup_drop_partitions_heap _ _ _ _ _ _ _ _ HI HX) as Hpartition;
        pose proof (cleanup_removes_one_binding rho x (c, bs)
          (doms_l _ _ (proj1 HI)) HX) as Hlength
    end.
    split; [reflexivity|]. split; [reflexivity|]. split; [exact Hafter|].
    split; [lia|]. split; [lia|]. exists bs. split; [exact Hpartition|].
    eapply Permutation_NoDup; [exact Hpartition|exact (proj1 (proj2 HI))].
  - inversion Hcount; subst.
    match goal with
    | HX : tlookup x beta = Some v |- _ =>
        pose proof (inv_end _ _ _ _ _ _ _ HI HX) as Hafter;
        pose proof (cleanup_removes_one_binding beta x v
          (doms_r _ _ (proj1 HI)) HX) as Hlength
    end.
    split; [reflexivity|]. split; [reflexivity|]. split; [exact Hafter|].
    split; [lia|]. split; [lia|]. exists []. cbn. split; [reflexivity|exact (proj1 (proj2 HI))].
  - destruct (cleanup_counts t1) as [[d1 e1]|] eqn:HA; try discriminate.
    destruct (cleanup_counts t2) as [[d2 e2]|] eqn:HB; try discriminate.
    inversion Hcount; subst d e.
    destruct (IHRun1 frame d1 e1 HI eq_refl) as
      [Hnext1 [Htrace1 [HI1 [HL1 [HE1 [released1 [HP1 _]]]]]]].
    subst n2.
    destruct (IHRun2 frame d2 e2 HI1 eq_refl) as
      [Hnext2 [Htrace2 [HI2 [HL2 [HE2 [released2 [HP2 _]]]]]]].
    assert (HP : Permutation H1 ((released1 ++ released2) ++ H3)).
    { eapply Permutation_trans; [exact HP1|].
      rewrite <- app_assoc. apply Permutation_app_head. exact HP2. }
    split; [exact Hnext2|]. split; [subst tr1 tr2 tr; reflexivity|]. split; [exact HI2|].
    split; [lia|]. split; [lia|]. exists (released1 ++ released2).
    split; [exact HP|].
    eapply Permutation_NoDup; [exact HP|exact (proj1 (proj2 HI))].
Qed.

Record CleanupWeights := {
  owner_drop_weight : nat;
  retired_block_weight : nat;
  loan_end_weight : nat
}.

Definition cleanup_primitive_charge (weights : CleanupWeights)
    (drops ends retired_blocks : nat) : nat :=
  owner_drop_weight weights * drops +
  retired_block_weight weights * retired_blocks +
  loan_end_weight weights * ends.

Definition cleanup_floor weights (rho beta : TEnv) (heap : list Block)
    (rho' beta' : TEnv) (heap' : list Block) : nat :=
  cleanup_primitive_charge weights (length rho - length rho')
    (length beta - length beta') (length heap - length heap').

Theorem cleanup_primitive_charge_matches_floor :
  forall weights tf tp rho beta heap next frame target rho' beta' heap' d e,
  INV rho beta heap next frame ->
  texec tf tp rho beta heap next target rho' beta' heap' next [] ->
  cleanup_counts target = Some (d, e) ->
  cleanup_primitive_charge weights d e (length heap - length heap') =
  cleanup_floor weights rho beta heap rho' beta' heap'.
Proof.
  intros weights tf tp rho beta heap next frame target rho' beta' heap' d e HI HE HC.
  destruct (cleanup_counts_account_for_execution _ _ _ _ _ _ _ _ _ _ _ _ HE _ _ _ HI HC)
    as [_ [_ [_ [HD [HB _]]]]].
  unfold cleanup_floor.
  replace (length rho - length rho') with d by lia.
  replace (length beta - length beta') with e by lia. reflexivity.
Qed.

(* Matching boundaries fix the primitive charge. The extra work on either
   side is an input from a separate model or measurement. *)
Theorem same_cleanup_cost_order :
  forall weights auto_extra manual_extra tf tp rho beta heap next frame
    auto ar ab ah ad ae manual mr mb mh md me,
  INV rho beta heap next frame ->
  texec tf tp rho beta heap next auto ar ab ah next [] ->
  cleanup_counts auto = Some (ad, ae) ->
  texec tf tp rho beta heap next manual mr mb mh next [] ->
  cleanup_counts manual = Some (md, me) ->
  Permutation ar mr -> Permutation ab mb -> Permutation ah mh ->
  (cleanup_primitive_charge weights ad ae (length heap - length ah) + auto_extra <=
   cleanup_primitive_charge weights md me (length heap - length mh) + manual_extra
   <-> auto_extra <= manual_extra).
Proof.
  intros weights aextra mextra tf tp rho beta heap next frame
    auto ar ab ah ad ae manual mr mb mh md me HI HA HCA HM HCM Hr Hb Hh.
  rewrite (cleanup_primitive_charge_matches_floor weights tf tp rho beta heap next frame
    auto ar ab ah ad ae HI HA HCA).
  rewrite (cleanup_primitive_charge_matches_floor weights tf tp rho beta heap next frame
    manual mr mb mh md me HI HM HCM).
  unfold cleanup_floor.
  rewrite (Permutation_length Hr), (Permutation_length Hb), (Permutation_length Hh). lia.
Qed.

Theorem automatic_cleanup_attains_floor : forall weights tf tp A L B sg rho beta heap next frame,
  incl L A -> INV rho beta heap next frame -> CORR sg rho beta A B ->
  exists rho' beta' heap' d e,
    texec tf tp rho beta heap next (settle A L B) rho' beta' heap' next [] /\
    INV rho' beta' heap' next frame /\ CORR sg rho' beta' L B /\
    cleanup_counts (settle A L B) = Some (d, e) /\
    cleanup_primitive_charge weights d e (length heap - length heap') =
      cleanup_floor weights rho beta heap rho' beta' heap'.
Proof.
  intros weights tf tp A L B sg rho beta heap next frame Hsub HI HC.
  destruct (settle_exec tf tp A L B sg rho beta heap next frame Hsub HI HC)
    as [rho' [beta' [heap' [HE [HI' HC']]]]].
  pose proof (counted_drops (nodup Nat.eq_dec (vdiff A L)) B) as Hcount.
  fold (settle A L B) in Hcount.
  do 5 eexists. split; [exact HE|]. split; [exact HI'|]. split; [exact HC'|].
  split; [exact Hcount|]. eapply cleanup_primitive_charge_matches_floor; eassumption.
Qed.

(* Once extra work is measured in the same units, the budget has an exact
   interpretation for every valid execution of the segment. *)
Corollary cleanup_budget_iff :
  forall weights extra budget tf tp rho beta heap next frame target rho' beta' heap' d e,
  INV rho beta heap next frame ->
  texec tf tp rho beta heap next target rho' beta' heap' next [] ->
  cleanup_counts target = Some (d, e) ->
  (cleanup_primitive_charge weights d e (length heap - length heap') + extra <=
   cleanup_floor weights rho beta heap rho' beta' heap' + budget <-> extra <= budget).
Proof.
  intros. rewrite (cleanup_primitive_charge_matches_floor _ _ _ _ _ _ _ _ _ _ _ _ _ _ H H0 H1). lia.
Qed.

Inductive OwnershipEvent :=
| Cloned (blocks : nat)
| Dropped (blocks : nat)
| Unpacked
| EndedLoan
| DropFlagWritten (owner : TVar) (armed : bool)
| DropFlagTested (owner : TVar) (armed : bool).

Definition uncharged_ownership_atom (target : TStmt) : bool :=
  match target with
  | TSkip | TDef _ _ _ | TMove _ _ | TPack _ _ | TPush _ _
  | TField _ _ _ | TEmit _ => true
  | _ => false
  end.

Scheme texec_derivation_ind := Induction for texec Sort Prop.

Section CoreOwnershipEvents.
Context (tf tp : TTable).

(* Index the observation by the canonical derivation. The selected arm,
   loop iterations and callee body come from that derivation. *)
Inductive core_ownership_events :
  forall {rho beta heap next target rho' beta' heap' next' output},
    texec tf tp rho beta heap next target rho' beta' heap' next' output ->
    list OwnershipEvent -> Prop :=
| ObserveAtom : forall rho beta heap next target rho' beta' heap' next' output
    (run : texec tf tp rho beta heap next target rho' beta' heap' next' output),
    uncharged_ownership_atom target = true ->
    core_ownership_events run []
| ObserveCopy : forall rho beta heap next x y value blocks Hx Hy Hlive Hfresh,
    core_ownership_events
      (TE_Copy tf tp rho beta heap next x y value blocks Hx Hy Hlive Hfresh)
      [Cloned (vsize value)]
| ObserveDrop : forall rho beta heap next x value blocks Hx Hlive Hunique,
    core_ownership_events
      (TE_Drop tf tp rho beta heap next x value blocks Hx Hlive Hunique)
      [Dropped (length blocks)]
| ObserveUnpack : forall rho beta heap next y xs cs b0 rest Hy Hlen Hunique Hbound,
    core_ownership_events
      (TE_Unpack tf tp rho beta heap next y xs cs b0 rest Hy Hlen Hunique Hbound)
      [Unpacked]
| ObserveEnd : forall rho beta heap next x value Hx,
    core_ownership_events (TE_End tf tp rho beta heap next x value Hx) [EndedLoan]
| ObserveSequence : forall r1 b1 h1 n1 r2 b2 h2 n2 r3 b3 h3 n3 a b out1 out2 out
    (left : texec tf tp r1 b1 h1 n1 a r2 b2 h2 n2 out1)
    (right : texec tf tp r2 b2 h2 n2 b r3 b3 h3 n3 out2)
    Hout first rest,
    core_ownership_events left first ->
    core_ownership_events right rest ->
    core_ownership_events
      (TE_Seq tf tp r1 b1 h1 n1 r2 b2 h2 n2 r3 b3 h3 n3 a b out1 out2 out left right Hout)
      (first ++ rest)
| ObserveIfTrue : forall r b h n r' b' h' n' c yes no v bs out Hc Hlive Htruth
    (run : texec tf tp r b h n yes r' b' h' n' out) events,
    core_ownership_events run events ->
    core_ownership_events
      (TE_IfT tf tp r b h n r' b' h' n' c yes no v bs out Hc Hlive Htruth run) events
| ObserveIfFalse : forall r b h n r' b' h' n' c yes no v bs out Hc Hlive Htruth
    (run : texec tf tp r b h n no r' b' h' n' out) events,
    core_ownership_events run events ->
    core_ownership_events
      (TE_IfF tf tp r b h n r' b' h' n' c yes no v bs out Hc Hlive Htruth run) events
| ObserveWhileFalse : forall r b h n c body v bs Hc Hlive Htruth,
    core_ownership_events (TE_WhileF tf tp r b h n c body v bs Hc Hlive Htruth) []
| ObserveWhileTrue : forall r b h n r1 b1 h1 n1 r2 b2 h2 n2 c body v bs out1 out2 out
    Hc Hlive Htruth (current : texec tf tp r b h n body r1 b1 h1 n1 out1)
    (remaining : texec tf tp r1 b1 h1 n1 (TWhile c body) r2 b2 h2 n2 out2)
    Hout first rest,
    core_ownership_events current first ->
    core_ownership_events remaining rest ->
    core_ownership_events
      (TE_WhileT tf tp r b h n r1 b1 h1 n1 r2 b2 h2 n2 c body v bs out1 out2 out
        Hc Hlive Htruth current remaining Hout)
      (first ++ rest)
| ObserveCall : forall r b h n k x g sys bys svs bvs sps bps body ret v h' n' out
    Hm Hsv Hx Hbv Hlive Hg Hsp Hbp
    (run : texec tf tp (tbind sps svs) (tbind bps bvs) h n body [(Src ret, v)] [] h' n' out)
    events,
    core_ownership_events run events ->
    core_ownership_events
      (TE_Call tf tp r b h n k x g sys bys svs bvs sps bps body ret v h' n' out
        Hm Hsv Hx Hbv Hlive Hg Hsp Hbp run)
      events
| ObserveFocus : forall r b h n t y p body c bs cv off r1 b1 h1 n1 out cv' bf' c'
    Hy Hget Hoff Hbound
    (run : texec tf tp ((t, (cv, firstn (vsize cv) (skipn off bs))) :: tremove y r)
        b h n body r1 b1 h1 n1 out) Ht Hy' Hset events,
    core_ownership_events run events ->
    core_ownership_events
      (TE_Focus tf tp r b h n t y p body c bs cv off r1 b1 h1 n1 out cv' bf' c'
        Hy Hget Hoff Hbound run Ht Hy' Hset)
      events.

Theorem core_execution_has_ownership_events :
  forall rho beta heap next target rho' beta' heap' next' output
    (run : texec tf tp rho beta heap next target rho' beta' heap' next' output),
    exists events, core_ownership_events run events.
Proof.
  intros rho beta heap next target rho' beta' heap' next' output run.
  induction rho, beta, heap, next, target, rho', beta', heap', next', output, run
    using (texec_derivation_ind tf tp);
    try (solve [exists []; apply ObserveAtom; reflexivity
      | eexists; apply ObserveCopy | eexists; apply ObserveDrop
      | eexists; apply ObserveUnpack | eexists; apply ObserveEnd
      | exists []; apply ObserveWhileFalse]).
  - destruct IHrun1 as [first Hfirst], IHrun2 as [rest Hrest].
    exists (first ++ rest). now apply ObserveSequence.
  - destruct IHrun as [events Hevents]. exists events. now apply ObserveIfTrue.
  - destruct IHrun as [events Hevents]. exists events. now apply ObserveIfFalse.
  - destruct IHrun1 as [first Hfirst], IHrun2 as [rest Hrest].
    exists (first ++ rest). now apply ObserveWhileTrue.
  - destruct IHrun as [events Hevents]. exists events. now apply ObserveCall.
  - destruct IHrun as [events Hevents]. exists events. now apply ObserveFocus.
Qed.
End CoreOwnershipEvents.

Record OwnershipEventWeights := {
  cleanup_weights : CleanupWeights;
  clone_weight : nat;
  cloned_block_weight : nat;
  drop_flag_write_weight : nat;
  drop_flag_test_weight : nat
}.

Definition ownership_event_charge (weights : OwnershipEventWeights) (event : OwnershipEvent) : nat :=
  match event with
  | Cloned blocks => clone_weight weights + cloned_block_weight weights * blocks
  | Dropped blocks => cleanup_primitive_charge (cleanup_weights weights) 1 0 blocks
  | Unpacked => retired_block_weight (cleanup_weights weights)
  | EndedLoan => cleanup_primitive_charge (cleanup_weights weights) 0 1 0
  | DropFlagWritten _ _ => drop_flag_write_weight weights
  | DropFlagTested _ _ => drop_flag_test_weight weights
  end.

Definition ownership_event_cost weights events := list_sum (map (ownership_event_charge weights) events).

Definition is_core_ownership_event (event : OwnershipEvent) : bool :=
  match event with
  | DropFlagWritten _ _ | DropFlagTested _ _ => false
  | _ => true
  end.

Lemma core_events_are_unflagged :
  forall tf tp rho beta heap next target rho' beta' heap' next' output
    (run : texec tf tp rho beta heap next target rho' beta' heap' next' output) events,
    core_ownership_events tf tp run events ->
    filter is_core_ownership_event events = events.
Proof.
  intros tf tp rho beta heap next target rho' beta' heap' next' output run events observed.
  induction observed; simpl; auto;
    now rewrite filter_app, IHobserved1, IHobserved2.
Qed.

Theorem observed_clone_matches_allocation :
  forall tf tp rho beta heap next x y rho' beta' heap' next' output
    (run : texec tf tp rho beta heap next (TCopy x y) rho' beta' heap' next' output) events,
    core_ownership_events tf tp run events ->
    exists blocks, events = [Cloned blocks] /\ length heap' = length heap + blocks.
Proof.
  intros tf tp rho beta heap next x y rho' beta' heap' next' output run events observed.
  inversion observed; subst; try discriminate.
  eexists. split; [reflexivity|]. rewrite length_app, alloc_length. lia.
Qed.

Theorem observed_unpack_retires_wrapper :
  forall tf tp rho beta heap next y xs rho' beta' heap' next' output
    (run : texec tf tp rho beta heap next (TUnpack y xs) rho' beta' heap' next' output) events,
    core_ownership_events tf tp run events ->
    exists wrapper, events = [Unpacked] /\ heap' = free [wrapper] heap.
Proof.
  intros tf tp rho beta heap next y xs rho' beta' heap' next' output run events observed.
  inversion observed; subst; try discriminate.
  eexists. split; reflexivity.
Qed.

Definition DropFlags := TVar -> option bool.

Definition set_drop_flag (flags : DropFlags) (owner : TVar) (armed : bool) : DropFlags :=
  fun binding => if tvar_eq_dec binding owner then Some armed else flags binding.

Definition owner_present (owner : TVar) (rho : TEnv) : bool :=
  match tlookup owner rho with Some _ => true | None => false end.

Inductive FlaggedCleanup :=
| CleanupCore (target : TStmt)
| WriteDropFlag (owner : TVar) (armed : bool)
| ReadDropFlagAndDrop (owner : TVar)
| CleanupSequence (first rest : FlaggedCleanup).

Section FlaggedOwnershipExecution.
Context (tf tp : TTable).

(* An optional backend representation. A flag read must agree with actual
   owner presence. A transfer or drop needs a separate write to update its bit. *)
Inductive flagged_cleanup_exec :
  TEnv -> TEnv -> list Block -> nat -> DropFlags -> FlaggedCleanup ->
  TEnv -> TEnv -> list Block -> nat -> DropFlags -> list SVal -> list OwnershipEvent -> Prop :=
| ExecuteCleanupCore : forall r b h n flags target r' b' h' n' output
    (run : texec tf tp r b h n target r' b' h' n' output) events,
    core_ownership_events tf tp run events ->
    flagged_cleanup_exec r b h n flags (CleanupCore target) r' b' h' n' flags output events
| ExecuteFlagWrite : forall r b h n flags owner armed,
    owner_present owner r = armed ->
    flagged_cleanup_exec r b h n flags (WriteDropFlag owner armed)
      r b h n (set_drop_flag flags owner armed) [] [DropFlagWritten owner armed]
| ExecuteFlaggedDrop : forall r b h n flags owner r' h'
    (run : texec tf tp r b h n (TDrop owner) r' b h' n []) events,
    flags owner = Some true -> core_ownership_events tf tp run events ->
    flagged_cleanup_exec r b h n flags (ReadDropFlagAndDrop owner)
      r' b h' n flags [] (DropFlagTested owner true :: events)
| ExecuteFlaggedSkip : forall r b h n flags owner,
    flags owner = Some false -> tlookup owner r = None ->
    flagged_cleanup_exec r b h n flags (ReadDropFlagAndDrop owner)
      r b h n flags [] [DropFlagTested owner false]
| ExecuteCleanupSequence : forall r1 b1 h1 n1 flags1 a r2 b2 h2 n2 flags2 b
    r3 b3 h3 n3 flags3 out1 out2 first rest,
    flagged_cleanup_exec r1 b1 h1 n1 flags1 a r2 b2 h2 n2 flags2 out1 first ->
    flagged_cleanup_exec r2 b2 h2 n2 flags2 b r3 b3 h3 n3 flags3 out2 rest ->
    flagged_cleanup_exec r1 b1 h1 n1 flags1 (CleanupSequence a b)
      r3 b3 h3 n3 flags3 (out1 ++ out2) (first ++ rest).

Theorem flagged_cleanup_erases_to_core :
  forall r b h n flags target r' b' h' n' flags' output events,
    flagged_cleanup_exec r b h n flags target r' b' h' n' flags' output events ->
    exists target' (run : texec tf tp r b h n target' r' b' h' n' output),
      core_ownership_events tf tp run (filter is_core_ownership_event events).
Proof.
  intros r b h n flags target r' b' h' n' flags' output events Run.
  induction Run.
  - exists target, run. rewrite (core_events_are_unflagged _ _ _ _ _ _ _ _ _ _ _ _ run _ H).
    exact H.
  - exists TSkip, (TE_Skip tf tp r b h n). apply ObserveAtom. reflexivity.
  - exists (TDrop owner), run. simpl.
    rewrite (core_events_are_unflagged _ _ _ _ _ _ _ _ _ _ _ _ run _ H0). exact H0.
  - exists TSkip, (TE_Skip tf tp r b h n). apply ObserveAtom. reflexivity.
  - destruct IHRun1 as [core1 [run1 Hfirst]], IHRun2 as [core2 [run2 Hrest]].
    exists (TSeq core1 core2),
      (TE_Seq tf tp r1 b1 h1 n1 r2 b2 h2 n2 r3 b3 h3 n3
        core1 core2 out1 out2 (out1 ++ out2) run1 run2 eq_refl).
    rewrite filter_app. now apply ObserveSequence.
Qed.

Theorem flagged_cleanup_core_cost_bound :
  forall weights r b h n flags target r' b' h' n' flags' output events,
    flagged_cleanup_exec r b h n flags target r' b' h' n' flags' output events ->
    let core_events := filter is_core_ownership_event events in
    let flag_events := filter (fun event => negb (is_core_ownership_event event)) events in
    exists target' (run : texec tf tp r b h n target' r' b' h' n' output),
      core_ownership_events tf tp run core_events /\
      ownership_event_cost weights core_events <= ownership_event_cost weights events /\
      ownership_event_cost weights events =
        ownership_event_cost weights core_events + ownership_event_cost weights flag_events.
Proof.
  intros weights r b h n flags target r' b' h' n' flags' output events Run.
  destruct (flagged_cleanup_erases_to_core _ _ _ _ _ _ _ _ _ _ _ _ _ Run)
    as [target' [run Observed]].
  exists target', run. split; [exact Observed|].
  assert (Cost : ownership_event_cost weights events =
    ownership_event_cost weights (filter is_core_ownership_event events) +
    ownership_event_cost weights
      (filter (fun event => negb (is_core_ownership_event event)) events)).
  { clear - weights events. unfold ownership_event_cost.
    induction events as [|event rest IH].
    - reflexivity.
    - destruct event; simpl in *; lia. }
  split; [lia|exact Cost].
Qed.
End FlaggedOwnershipExecution.
