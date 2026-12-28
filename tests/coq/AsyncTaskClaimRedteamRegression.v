Require Import AsyncTaskClaimCore.
Module M := PergyraAsyncLifecycleDraftV31.
Definition active (_ : M.ScopeId) : Prop := True.
Definition tok := M.mkUserToken 7 1 0.
Definition receipt := M.mkClaimReceipt 7 1 0 11.
Definition trusted := M.mkTrustedWait
  (fun t w => t = tok /\ w = 11)
  (fun c => c = receipt).
Definition before := M.mkTask 7 (M.Owned 1 0 M.Running false).
Definition waiting := M.mkTask 7 (M.Awaiting 1 0 M.Running false 11).
Definition finished_wait := M.mkTask 7 (M.Awaiting 1 0 M.Completed false 11).
Definition joined := M.mkTask 7 (M.Joined 0).

Example fresh_claim_is_reachable :
  M.task_step active trusted (M.EvAcquire tok 11) before waiting.
Proof.
  unfold active, trusted, tok, before, waiting; apply M.Acquire.
  - exact I.
  - simpl; split; reflexivity.
Qed.
Example complete_while_waiting_is_reachable :
  M.task_step active trusted (M.EvComplete 7) waiting finished_wait.
Proof. unfold active, waiting, finished_wait; apply M.CompleteAwaiting; exact I. Qed.
Example matched_return_is_reachable :
  M.task_step active trusted (M.EvJoinReturn receipt) finished_wait joined.
Proof.
  unfold active, trusted, receipt, finished_wait, joined; apply M.JoinReturn.
  - exact I.
  - simpl; reflexivity.
Qed.
Example wrong_wait_id_refused :
  ~ M.task_step active trusted (M.EvJoinReturn (M.mkClaimReceipt 7 1 0 12))
      finished_wait joined.
Proof.
  unfold finished_wait.
  apply M.awaiting_wrong_receipt_refused.
  discriminate.
Qed.
Example second_claim_refused_after_first :
  ~ M.task_step active trusted (M.EvAcquire tok 12) waiting joined.
Proof. unfold waiting; apply M.awaiting_no_second_claim. Qed.
Example no_rejoin : ~ M.task_step active trusted (M.EvJoinReturn receipt) joined joined.
Proof. unfold joined; apply M.joined_no_step. Qed.
