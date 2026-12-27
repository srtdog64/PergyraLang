# V1 integration design: one verified MIR plan, two emitters

Status: working design for the source-backed direct MIR integration lane.
The V1 decision remains [ownership automation and self-host generality](../agent_work_directives/v1_scope_ownership_and_selfhost_generality_2026-10-14.md).
This design describes the handoff and its falsification criteria; it is not a
release-completion claim.

## 1. Boundary and invariant

The source pipeline parses and resolves a program once. Semantic owners issue
typed facts for exact source identity, type, call identity, storage origin,
move/borrow/exposure and cleanup obligations. Canonical MIR carries the
serialized facts that can be independently validated from the admitted
program. Current-source receipts that depend on source identity are attached
in the same process from the actual typed projection; an arbitrary raw MIR
file cannot manufacture those receipts.

After machine-layer admission, the common direct MIR graph plan partitions
routines, blocks, values, locals, operations, expression graphs and ABI
records. It owns verified identity joins and derived lifetime information.
C and LLVM consume the same plan. Their differences are target spelling,
representation and ABI projection, not a second ownership inference.

```
Resolved typed source
    -> fact owners (origin, use, allocation, flow, retirement)
    -> canonical MIR + current-source receipt
    -> machine-layer admission and graph-plan seal
    -> common lifetime/retirement plan
       -> C target projection
       -> LLVM target projection
```

The raw MIR route has the same validated canonical wire, but not current
source authority. Paired absence of a new wire facet is legacy Unknown.
Malformed or partially present facets refuse. Unknown is not a zero mask,
an empty proof, or permission to choose a backend-specific fallback.

## 2. Ownership sources and consumers

| Obligation | Source or canonical owner | Consumer boundary |
|---|---|---|
| Parameter flow summary | typed ownership/flow fact producer | canonical count + rows, strict reader |
| Required backing | source relation, selected leaf and dependency closure | current source receipt attached to the admitted graph |
| Exact use | normalized parameter identity and source leaf join | shared plan readiness; duplicate/substituted/missing observation refuses |
| Borrow and release | collection/returned-domain owners, exact use-to-definition graph | common lifetime recipe per admitted local, result and exit |
| Physical representation | registry-owned runtime ABI and target layout | C/LLVM descriptor materializers and retirement emitters |
| Phi identity | canonical result uniqueness and block coverage | shared predecessor/dominance/shadow selection |

The current backing selection is an alternative source of authority only
for its exact covered formal and normalized leaf. It must not replace
unrelated legacy inference or turn a contradiction into admission. The
independent legacy comparison belongs in verification, not a competing
production authority. A repaired outer digest cannot excuse missing,
duplicated, wrongly joined, or blocked inner evidence.

## 3. Storage and retirement

For an admitted fresh value, the producer identifies the allocation and its
ownership domain. A lifetime recipe must be justified at the corresponding
definition and survive alias/escape/transfer/exit checks. The emitter first
evaluates a replacement, retires the prior proven owner, then stores the new
value. The common plan decides what is retired; target lowering only performs
the registered physical operation.

The primitive MapKeys snapshot length case uses a single proven observer and
the registered fresh snapshot allocator. Both backends retain the allocation
and read its length exactly once, then retire the snapshot backing, leaving
the map alive. This is distinct from a named snapshot or nested String-key
ownership, neither of which inherits that temporary proof. Canonical explicit
String Clone is a copy observation, not a transfer of the source element's
loan. The fresh returned allocation must remain distinct from its original.

Unsupported or contradictory ownership uses refuse at the correct owner.
Neither a raw source name, a type-name coincidence, nor a hash alone grants
move or release authority.

## 4. Performance without new authority

A cache is permitted only derived from one immutable admitted index and
consumed by that exact scope. The routine-local result lookup stores unique
result rows, duplicate sentinels, and block coverage. It preserves the
original distinction among missing, duplicate and uniquely malformed
definitions. Dominance, predecessor selection and shadowing checks are not
relaxed. The original linear lookup is retained as a test oracle, not a
production fallback. Measure at the exact input, same toolchain profile,
same artifact/runtime contract; track peak memory as well as elapsed time.

Source analysis cache work must similarly retain exact source context and
the ordering of whole writes, right-hand reads, branch coverage and lifetime
observations. Reuse only facts derived from unchanged typed inputs.
Optimization is subordinate to source-of-truth and bootstrap proofs.

## 5. Acceptance and falsification

The final result requires one published revision, not a sum of partial
receipts from different branches.

1. Fresh canonical-source ownership verification, including positive and
   negative source controls; no weakening to reach zero.
2. Exact unchanged frozen DRV-2 input successfully emitted through both
   general MIR backends.
3. Fresh native-admitted corpus comparison on both C and LLVM, retaining
   existing compile-only negatives and treating timeouts/non-determinism
   separately. A source or route refusal is not an equal runtime result.
4. Non-skipped bootstrap and installed-driver fixed-point CI, including
   exact source revision and toolchain provenance.

For each change, preserve the earliest refusal, not merely the last exit
code. Validate both raw-wire corruption and current-source receipt
corruption. Compare fresh runtime output and status, pointer allocation
identity and retirement counts where ownership changes. A removed-free
mutation must be detected. Any benchmark must identify its input,
binary/profile, sample count, artifact or runtime equivalence, and memory.

## 6. Integration policy

Continue the existing main-line compiler and preserve concurrent
channel/parallel and other owner work. Do not revive old shape-specific
admission, add a second AST-text backend meaning, or merge a branch tested
only against an obsolete main. Build and verify the exact latest clean
combination, then publish and merge only after the required non-skipped CI
passes. The dated evidence record documents actual runs; scope and current
state stay in their respective existing truth owners.

### 2026-12-24: integration candidate evidence (not V1 closure)

Published main `d1ec25c94d60efcfd830fee35ad1edc0a9d8fef3`
has the exact tree of the reviewed PR head `a45270f9`. CI run
51561017996 completed 34 jobs successfully, including the non-skipped
fixed-point and backend comparison jobs. Its freshly generated canonical
MIR and gen2/gen3 C equality are distinct from the original frozen DRV-2
input. Neither proves final V1 by itself.

The separate test-profile candidate `b38deaf41721605346ce2cf3ed6937919aa5d37d`
was compared against `a45270f9` using the same fresh native oracle and
exact source hashes. Across 2,281 native-comparable programs of the 3,144
case universe, baseline C/LLVM/both were 1,797/1,801/1,796 and candidate
1,804/1,804/1,804; eight new common successes, zero lost successes and
zero newly wrong executable outputs. The 697 non-executed negative
compilation controls yielded no new publications. Candidate remaining
477 = 329 source-to-MIR refusals + 148 backend mismatches/refusals.
The negative controls include 64 already-publishing entries on both
versions; this historical admission count is not a soundness claim.

The 12 alternating medium-test samples over independently reproduced
byte-identical canonical MIR and native-equivalent executable outputs
measured C median 4.198 → 3.416 s, LLVM 4.303 → 3.667 s, and graph-plan
C 3.333 → 2.338 s, LLVM 3.193 → 2.380 s. Peak RSS medians were
40,428 → 39,052 KiB and 62,908 → 62,884 KiB. These are combined
test-profile results at one fixed medium input, not release-wide speed
estimates.

The next candidate's new lifetime/retained-storage changes must be
verified separately. Source-issued returned-formal provenance still
needs a private carrier, canonical join and verified consumption without
broadening raw external MIR authority. The original frozen DRV-2,
current-source ownership, the general corpus and fixed-point CI must
ultimately be satisfied on the same published revision.

## Future performance work

See [single-authority caching and measured hot paths](single_authority_cache_and_hot_path_roadmap.md)
for the proposed owner-scoped reuse, invalidation, correctness gates, and benchmark plan.
This does not change the V1 closure criteria.
