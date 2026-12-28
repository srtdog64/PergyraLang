# V1 game tasks, joins and resource lifetime

Design and regression proposal. The examples adapt OpenSeason, raid rewards
and tavern state to small tests. They make no claim that the games already
use these constructs. See [the async contract](05_async_concurrency.md),
[the memory model](113_memory_concurrency_model.md) and
[parallel joins](181_parallel_surface_full_design.md).

## What gets tracked separately

A colour is a compiler fact in this proposal. It adds no keyword or type.
A call can have several independent facts. A synchronous helper that only
calculates a value does not acquire a suspension obligation because its
caller can suspend.

| Question | Evidence | End of obligation |
| --- | --- | --- |
| Who must join a named task? | Future binding ID, producing spawn occurrence, transfer edge and current owner | One await on each reachable exit path, or an explicit transfer to the next owner |
| What can run concurrently? | Fork instance, arm or index, read and write places, capture mode and result index | Every arm retires before continuation of an all-join |
| What did cancellation do? | Task identity, request and observed safe point | Request alone retires neither the Future nor a live resource |
| Who still has access? | Claim occurrence, resource ID, generation, place, Reader or Writer and live interval | Last access ends before release, transfer or incompatible use |

Reader and Writer denote access modes, not proposed user-visible classes.
Separate a snapshot of a copyable scalar from a live loan. Track aliases
by place and generation, including projected fields. A reused numeric slot
does not make an old handle live again. A loop can revisit one syntax ID
and create a different dynamic claim each time.

The semantic producer resolves bindings, places and effects. RIR checks
lifetimes and the outstanding obligations at every branch exit. Canonical
MIR carries the verified task, fork, claim and access facts with their
program identity. Both emitters consume the same join and cleanup order.
Reject missing, foreign or stale facts before publishing an artifact.
Never infer a task or a resource from the spelling of a local. Preserve
the normal synchronous ABI on independent calculation paths.

## 1. Economy game, precompute the OpenSeason price

Copy the scalar balance into a named task. Keep the World on the parent.
The parent applies a result only after the join and an application-level
check that the season is still current.

```pergyra
func Price(balance: Int) -> Int { return balance + 7; }

async func Main() -> Void {
    let quote: Future<Int> = spawn Price(100);
    let value: Int = await quote;
    Log(value);
}
```

Expect 107 once. One negative returns from one branch with quote pending.
Another awaits the same quote in two parallel arms. Both must fail before
emission. A successful own transfer moves the join obligation to the
callee. Reject a subsequent cancel or await through the old binding.

On leaving a season, request Cancel(quote), await it once, and discard the
stale result. Assert zero price writes. A worker may already have finished
or may see IsCancelled at a safe point. Do not assert a scheduling-dependent
return value. A variant with only Cancel and no join must be refused.

Existing witnesses in tests/cases/structured_spawn_lifecycle are
positive_cancel_join.pgy, negative_branch_divergence.pgy,
negative_parallel_double_join.pgy and negative_cancel_after_own_transfer.pgy.

## 2. Raid, compute rewards in parallel and commit in roster order

```pergyra
func Main() -> Void {
    var damage: Array<Int> = [];
    ArrayPush(damage, 9);
    ArrayPush(damage, 2);
    ArrayPush(damage, 5);
    let rewards: Array<Int> = parallel (n in damage) join with all {
        give n * 2;
    };
    for i in 0..3 { Log(rewards[i]); }
}
```

Require 18, 4, 10 on separate lines even when the last arm finishes first.
Only the parent writes the ledger after all arms finish. Replacing give with
a shared outer total update must fail. Separately reject an expression arm
with no final give. A repeated recipient is not proof of disjoint writes.
Do not apply any-join scheduling rules to all-join collection.

See tests/cases/backend_compare/parallel_join_expr/main.pgy and
tests/cases/parallel_join/{reject_outer_write,reject_expr_missing_give}.pgy.

## 3. Tavern, close the ledger while a state preview is pending

```pergyra
func Preview(value: Int) -> Int { return value + 1; }

async func Main() -> Void {
    let ledger: Slot<Int> = ClaimSlot();
    Write(ledger, 7);
    let snapshot: Int = Read(ledger);
    let pending: Future<Int> = spawn Preview(snapshot);
    let result: Int = await pending;
    Write(ledger, result);
    Log(Read(ledger));
    Release(ledger);
}
```

Expect 8 and exactly one release. The child receives an Int, so it has no
live access to the Slot. On a close request, cancel and join the task,
discard its result, keep the value 7 and release once. In a separate case
with a real live Reader, a conflicting Writer or early release must be
refused unless the existing resource protocol proves synchronization.
Cancellation alone cannot end that interval. Reject a second release or
use of an old alias after reclaim. A same-named local in a later iteration
is a new claim. Check the existing scalar snapshot exception independently
with tests/cases/parallel_snapshot/snapshot_read.pgy, which must log 42
then 1. See tests/cases/slot_contract/reject and
tests/cases/rir_resource_flow/nested_slot_claims.pgy.

## G7 regression boundary and G8 identity work

G7 at 7c9134ad16f43dd74c2be791f4982df931ffac85 checks a participant owner
against topology in the same identity epoch. Keep the check at the external
MIR boundary. Put role permutations, deliberately inconsistent identifiers,
the slow reference comparison and fixture-specific expected outputs only
in tests. The independent [permutation test](../../tests/self_hosted/parity/domain/participant_owner_permutations.py)
uses the real zone_layer_projection_runtime MIR and the installed driver.
A test on generated MIR cannot replace input validation for external MIR.

For G8, emit layer_type_decl_syntax_id on each resolved layer slot. Bind
the referenced declaration to the canonical domain owner in that program
even if the layer owns no directive. A zone ID, a slot ID and the slot's
type declaration ID are different keys. Keep the explicit epoch mapping
when canonicalization renumbers graph owners. Check field identity, nominal
kind, program, graph, receiver authority, occurrence and generation before
selecting an instance. Seal the ordered role-to-field writes in the plan.
C and LLVM then only project those writes. Labels serve as consistency
checks and diagnostics. Missing target IDs get no spelling-based fallback.

After the common path passes, remove the layer constructor relookup,
the layer type-name lookup and C's independent choice of left/right slots.
Inventory the LLVM path before claiming a deletion there. Keep all three
unsupported Direct MIR participant guards until general emission works on
both targets. Measure removed production paths and effective source lines
separately from test additions. Check physical live count, instance ID and
epoch through reset and cancellation. A true HasState flag alone proves
none of them.

## Acceptance evidence still required

Run each positive through the public driver and verified MIR on C and LLVM.
Compare values, write counts, cleanup counts and per-index ordering across
worker counts. Exercise cancel before start, while running and after worker
completion but before joining. Observe happens-before edges without sleeps.
Check each negative in isolation with its exact refusal and no partial
artifact. Preserve the existing World refusal cases. Record the exact tree,
runtime and fixed point before marking either design implemented.
