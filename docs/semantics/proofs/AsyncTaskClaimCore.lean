/- Standalone draft; with an already-installed Lean checker, run
   lean AsyncTaskClaimCore.lean in an isolated source snapshot.
   Generic row model only; trusted wait-event and real scheduler refinement are open. -/
import Std
namespace Pergyra.AsyncLifecycleDraftV31

abbrev TaskId := Nat
abbrev ScopeId := Nat
abbrev WaitId := Nat
inductive Phase where
  | running | completed
  deriving DecidableEq
structure UserToken where
  task : TaskId
  scope : ScopeId
  generation : Nat
  deriving DecidableEq
-- Internal only. The actual implementation must not expose this type to source.
structure ClaimReceipt where
  task : TaskId
  scope : ScopeId
  generation : Nat
  waitId : WaitId
  deriving DecidableEq
inductive Life where
  | owned (scope : ScopeId) (generation : Nat) (phase : Phase) (requested : Bool)
  | awaiting (scope : ScopeId) (generation : Nat) (phase : Phase) (requested : Bool)
      (waitId : WaitId)
  | joined (generation : Nat)
structure Task where
  id : TaskId
  life : Life
def owner (t : Task) : Option ScopeId :=
  match t.life with
  | .owned s _ _ _ | .awaiting s _ _ _ _ => some s
  | .joined _ => none
def generation (t : Task) : Nat :=
  match t.life with
  | .owned _ g _ _ | .awaiting _ g _ _ _ | .joined g => g
def requested (t : Task) : Bool :=
  match t.life with
  | .owned _ _ _ c | .awaiting _ _ _ c _ => c
  | .joined _ => false
def handle (t : Task) : Option UserToken :=
  match t.life with
  | .owned s g _ _ => some ⟨t.id,s,g⟩
  | _ => none
def claim (t : Task) : Option ClaimReceipt :=
  match t.life with
  | .awaiting s g _ _ waitId => some ⟨t.id,s,g,waitId⟩
  | _ => none

-- This trusted interface models internal provenance, not a source API.
-- minted tok waitId holds only if runtime atomically reserved a fresh wait ID
-- for this exact current token. observedReturn holds only for its actual
-- successful wait return. Numeric equality alone does not establish either.
structure TrustedWait where
  minted : UserToken → WaitId → Prop
  observedReturn : ClaimReceipt → Prop
inductive Event where
  | transfer (tok : UserToken) (toScope : ScopeId)
  | cancel (tok : UserToken)
  | acquireClaim (tok : UserToken) (waitId : WaitId)
  | complete (id : TaskId)
  | joinReturn (receipt : ClaimReceipt)

inductive TaskStep (active : ScopeId → Prop) (trusted : TrustedWait) :
    Event → Task → Task → Prop where
  | transfer (id fromScope toScope g p c)
      (hf : active fromScope) (ht : active toScope) (ne : fromScope ≠ toScope) :
      TaskStep active trusted (.transfer ⟨id,fromScope,g⟩ toScope)
        ⟨id,.owned fromScope g p c⟩ ⟨id,.owned toScope (g+1) p c⟩
  | cancel (id s g p c) (hs : active s) :
      TaskStep active trusted (.cancel ⟨id,s,g⟩)
        ⟨id,.owned s g p c⟩ ⟨id,.owned s g p true⟩
  | acquire (id s g p c w) (hs : active s)
      (hm : trusted.minted ⟨id,s,g⟩ w) :
      TaskStep active trusted (.acquireClaim ⟨id,s,g⟩ w)
        ⟨id,.owned s g p c⟩ ⟨id,.awaiting s g p c w⟩
  | completeOwned (id s g c) (hs : active s) :
      TaskStep active trusted (.complete id)
        ⟨id,.owned s g .running c⟩ ⟨id,.owned s g .completed c⟩
  | completeAwaiting (id s g c w) (hs : active s) :
      TaskStep active trusted (.complete id)
        ⟨id,.awaiting s g .running c w⟩ ⟨id,.awaiting s g .completed c w⟩
  | joinReturn (id s g c w) (hs : active s)
      (hr : trusted.observedReturn ⟨id,s,g,w⟩) :
      TaskStep active trusted (.joinReturn ⟨id,s,g,w⟩)
        ⟨id,.awaiting s g .completed c w⟩ ⟨id,.joined g⟩

theorem acquire_exact_internal_receipt {active trusted tok w x y}
    (h : TaskStep active trusted (.acquireClaim tok w) x y) :
    handle x = some tok ∧ handle y = none ∧
    claim y = some ⟨tok.task,tok.scope,tok.generation,w⟩ ∧
    owner y = some tok.scope ∧ trusted.minted tok w := by
  cases h
  refine ⟨rfl,rfl,rfl,rfl,?_⟩
  assumption
theorem awaiting_no_second_claim {active trusted id s g p c w tok w2 y}
    (h : TaskStep active trusted (.acquireClaim tok w2) ⟨id,.awaiting s g p c w⟩ y) :
    False := by
  cases h
theorem return_exact_internal_receipt {active trusted receipt x y}
    (h : TaskStep active trusted (.joinReturn receipt) x y) :
    claim x = some receipt ∧ trusted.observedReturn receipt ∧
    owner y = none ∧ claim y = none ∧ handle y = none := by
  cases h
  refine ⟨rfl,?_,rfl,rfl,rfl⟩
  assumption
theorem awaiting_wrong_receipt_refused {active trusted id s g c w receipt y}
    (wrong : receipt ≠ ⟨id,s,g,w⟩)
    (h : TaskStep active trusted (.joinReturn receipt) ⟨id,.awaiting s g .completed c w⟩ y) :
    False := by
  have matched := (return_exact_internal_receipt h).1
  apply wrong
  exact (Option.some.inj matched).symm
theorem return_without_internal_observation_refused {active trusted receipt x y}
    (missing : ¬ trusted.observedReturn receipt)
    (h : TaskStep active trusted (.joinReturn receipt) x y) :
    False :=
  missing (return_exact_internal_receipt h).2.1

-- Replaces only v3's claim field and TaskStep parameter.
def RowRefines (x y : Task) : Prop :=
  x.id = y.id ∧ generation x ≤ generation y ∧
  (owner x = none → x = y) ∧
  (requested x = true → owner y ≠ none → requested y = true) ∧
  (∀ receipt, claim x = some receipt → owner y ≠ none → claim y = some receipt)
theorem step_row {active trusted e x y} (h : TaskStep active trusted e x y) :
    RowRefines x y := by
  cases h <;> simp [RowRefines,owner,generation,requested,claim,Nat.le_succ]

theorem claim_excludes_handle {t : Task} {receipt : ClaimReceipt}
    (h : claim t = some receipt) : handle t = none := by
  cases t with
  | mk id l => cases l <;> simp_all [claim,handle]
theorem closed_excludes_handle {t : Task} (h : owner t = none) : handle t = none := by
  cases t with
  | mk id l => cases l <;> simp_all [owner,handle]
theorem later_after_claim_no_handle {x y : Task} {receipt : ClaimReceipt}
    (h : RowRefines x y) (hc : claim x = some receipt) : handle y = none := by
  by_cases closed : owner y = none
  · exact closed_excludes_handle closed
  · exact claim_excludes_handle (h.2.2.2.2 receipt hc closed)
theorem later_after_claim_no_acquire {active trusted x y receipt tok w z}
    (href : RowRefines x y) (hc : claim x = some receipt)
    (hstep : TaskStep active trusted (.acquireClaim tok w) y z) : False := by
  have noneHandle := later_after_claim_no_handle href hc
  have someHandle := (acquire_exact_internal_receipt hstep).1
  rw [noneHandle] at someHandle
  cases someHandle

-- Transfer consumes the old generation, not global task identity.
theorem transfer_preserves_task_changes_token {active trusted tok toScope x y}
    (h : TaskStep active trusted (.transfer tok toScope) x y) :
    handle x = some tok ∧
    handle y = some ⟨tok.task,toScope,tok.generation+1⟩ ∧
    owner y = some toScope ∧ x.id = y.id ∧
    requested x = requested y := by
  cases h
  exact ⟨rfl,rfl,rfl,rfl,rfl⟩

-- Cancellation is a request; no handle is retired or owner released.
theorem cancel_preserves_live_token {active trusted tok x y}
    (h : TaskStep active trusted (.cancel tok) x y) :
    handle x = some tok ∧ handle y = some tok ∧
    owner y = some tok.scope ∧ requested y = true := by
  cases h
  exact ⟨rfl,rfl,rfl,rfl⟩

-- This row is terminal in this model. Registry reuse / scheduler refinement
-- is an independent obligation, not a conclusion of this theorem.
theorem joined_no_step {active trusted e id g y}
    (h : TaskStep active trusted e ⟨id,.joined g⟩ y) : False := by
  cases h

end Pergyra.AsyncLifecycleDraftV31
