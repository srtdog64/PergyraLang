# Owned-collection execution gate repair, 2026-12-19

Gate: `tests/self_hosted/parity/direct_mir/direct_mir_owned_collection_execution_owner.sh`.
Base `199a433cd`. Run in WSL `Ubuntu-C-WSL` (16 threads, 31 GB) in a clone
at `/root/sess-occoll`, with native `bin/pgy` and installed driver
`bin/pgy-self-driver` copied in for this session. Other sessions kept the
load average between 5 and 16 throughout. This record is not edited after
it is written.

## Base

The gate had no make target and no CI step. On the base, run by hand:

- Probe compile, `bin/pgy --native-pipeline
  tests/self_hosted/fixtures/direct_mir_owned_collection_execution_probe.pgy
  --backend=c --opt=dev`: 825 s wall, 1,754,168 KB max RSS, against the
  gate's 120 s limit. All of the time was in the native front end.
- The same probe through the installed driver (`bin/pgy PROBE
  --backend=c`): 775 s wall, 727 s user, 5,612,444 KB. `--backend=llvm`
  refused after 804 s with `program_readiness=26 failed=program-extension`.
- Controls on native MIR: `live`, `retired`, `clone`, `branch_unborn`
  admitted; `balanced_loop` and `fresh_loop_live` refused with
  `stage=range_facts ordinal=0 block=-1 row=-1 source=`.
- Modes: `missing-receipt` admitted (`true`, status 0);
  `prior-live-final-drop` refused at `range_facts`, because its control
  is; `flip-final`, `delete-drop`, `wrong-receipt-op`, `wrong-receipt-root`
  and `wrong-receipt-source` refused with the protocol's exact lines.

## 1. Probe compile

The probe's import closure is 1,227 files and 183,236 lines. The graph
admission owner alone pulls 1,217 of them, and 213 files (32,879 lines)
of `semantic/ast_collection` arrive through the routine fact index and
the collection ownership fact owner. The probe checks the GraphPlan that
this closure builds, so no smaller probe keeps the checks, and the
installed driver is not faster.

The 2026-11-11 decision moves every probe that imports the direct-MIR
admission owner into one shared build per backend. This probe was missed
because no target ran it. The identity program of that build
(`tests/self_hosted/parity/fixture/identity_cell_receiver_probe.pgy`) has
a closure that contains both of this gate's probe closures; only the probe
file differs. The two probes are now its `owned-collection` and
`signature-projection` modes, the separate probe files are deleted, and
the gate reads the binaries through `pgy_semantic_owner_probe_binary`,
which checks the receipts naming the compiler, every source and every
binary. The gate builds nothing. Its 120 s and 30 s limits and the shared
build's 1,200 s limit are unchanged.

With the change, `semantic_owner_probe_build.sh` (the producer of
`make self-host-semantic-owner-probe-build`) built its four binaries in
961 s against its 1,200 s limit, at load average 16 on 16 threads, with
`PGY_DEBUG_PIPELINE_TIMING=1`:

| Program | Backend | Total | `semantic` phase | `backend` phase |
|---|---|---:|---:|---:|
| identity (with the two new modes) | C | 960 s | 790 s | 110 s |
| identity | LLVM | 955 s | 760 s | 133 s |
| semantic owner probe | C | 744 s | 628 s | 63 s |
| semantic owner probe | LLVM | 800 s | 602 s | 142 s |

The native semantic phase over the shared closure is the cost; the gate
no longer pays it.

## 2. `missing-receipt`

History: the gate came in `78cc0ba23` (2026-10-16). `8a56b31e4`
(2026-11-10) added `cfg_drop_ready` to the transition admission: a drop
without a receipt is admitted when the row's CFG terminal is retired, with
the comment that the typed drop operation and the retired terminal are the
single proof the emitters consume. The rule was written for member-move
rows but applies to every tracked owned row. `588f13191` (2026-12-03)
generalized it to `explicit_owned_effect`. The mode has been admitted
since `8a56b31e4`.

Why the receipt adds nothing for this row: a drop receipt has three
fields. Its kind is fixed by the typed `ArrayDropOwnedStrings` builtin, its
receiver is the expression's receiver local, which
`DirectMirCollectionOwnershipExpectedOperationEffect` already derives, and
its source must be 0 for a drop. A present receipt must agree with all
three (`wrong-receipt-op`, `-root`, `-source` are refused). The owned flow
independently requires the drop to meet the current owned generation with
a known element class and allows one release. The emitters read the
expression kind.

Measured on the base driver: `--mir-json-backend=c` and `llvm` on the
retired control and on the same MIR without the receipt produce the same
bytes (C 3,396, LLVM 7,610). Both C artifacts ran under ASan and LSan with
no report. A receipt-less second drop with a fresh instruction identity is
refused by the flow:
`stage=collection_ownership_transition ordinal=0 block=-1 row=-1
source=owned-flow binding=22 block-output block=0`. Keeping the first
drop's receipt gives the same line.

So this is not an admission hole, and the mode changes: `receiptless-drop`
is an accepted presentation of the retired control, and
`receiptless-second-drop` is a refused fault with the exact line above.
Native's own MIR validation still refuses a missing receipt where its
semantic issued the effect (`mir_collection_transition_validation.c`);
that checks the native producer, not this consumer.

## 3. Loop controls and `prior-live-final-drop`

Native MIR of the old `balanced_loop` (`loop` with `break`) and
`fresh_loop_live` (`while`) carries loop entry and exit state rows for the
HashMap declared before the loop: one entry and one exit state, two state
rows. `DirectMirScalarCfgLoopFlowFactsReady` refuses any state row; the
2026-11-29 decision says the general route consumes no loop state. Native
`loop` and `while true` also lower a header without a branch, which
`LoopFlowSummaryProjectionReady` refuses for a backedge target. Both are
fail-closed boundaries of native MIR input, and the `range_facts` refusal
names no reason (`source=` is empty).

With the map declared inside the loop body and a `while row < 2` header,
native MIR carries no state rows and both controls are admitted. The
`Array<String>` generations under test are unchanged: one birth and one
drop per pass, and one birth per pass left live.

`prior-live-final-drop` moves the one drop of the balanced control to the
exit and requires the birth to dominate the exit, so that the refusal
cannot be the drop of a possibly unborn generation. No loop the general
route admits from native MIR has that shape: a `while` header can exit
before the first pass (the mutator refuses the new balanced control with
"control has an UNBORN exit"), and `loop` or `while true` stops at
`range_facts`. On self-host MIR of the old fixture the control is
admitted, but its `loop` header keeps a false edge, so the same premise
fails, and moving the drop there is refused at expression admission
(`stage=leaf-operand node=2 row=11 source=AST_CALL`) before ownership.
Separately, since `e09df9bb2` (2026-11-28) a map-key, clone or call-result
definition whose reach holds only the unborn or the live generation
releases the live one, so moving the drop of a single-birth loop to its
exit no longer leaves an unreleased generation in the flow's model. The
prior-generation bit is set only when the reach also holds a retired or
prior generation.

The mode is removed. BLOCKED: a native-MIR falsifier for the prior
generation. Missing fact: admission of a native loop header without a
branch condition, or of native loop state rows, on the general route
(`direct_mir_scalar_cfg_loop_flow_admission_owner.pgy`,
`LoopFlowSummaryProjectionReady`). Falsifier once that exists: the old
`loop`/`break` control with a live generation born before the loop and
one birth and drop per pass, which must be refused at the exit with the
prior bit set.

## Gates

Run on the change in `/root/sess-occoll`, shared build above:

- `direct_mir_owned_collection_execution_owner.sh` (as its make target
  runs it): PASS in 8 s, "6 fullgraph controls + 3 accepted presentations
  + 23 faults" on C and LLVM, plus the signature projection control and
  3 faults per backend. A first run failed on the six expectations in the
  next section; that is how they were found.
- `tests/concept_semantics/identity_cell_receiver_execution.py` (target
  `self-host-identity-cell-receiver-test-smoke`, which shares the changed
  identity program): PASS, 208 checks, 36 s.
- `collection_inout_effect_owner.sh` (reads both changed loop fixtures as
  source admissions and hashes the probe files): PASS, 109 s.
- `render_language_keyword_registry.py --check` after regenerating the word
  inventory: clean. `tests/repo/gate_script_reachability_smoke.py`:
  undeclared 0, stale 0, dual 0.
- The base protocol given an admitted `missing-receipt` (status 0) refuses
  it, so the base gate cannot pass on the base probe.

## Six more stale expectations

Once the controls passed, six forged inputs were refused by a different
owner than the protocol named, on both backends. All are now refused by
the value type plan (`direct_mir_scalar_cfg_value_type_owner.pgy`), which
joins each declaration LocalRef with the type of its values and dies when
the declared type does not project:

- `wrong-declaration` (LocalRef to a declaration that does not exist):
  `stage=declaration-conflict local=keys type=`, instead of routine
  admission `stage=local_inventory`.
- `wrong-operand-type` (map operand typed `HashMap<Int, Int>`):
  `stage=declaration-conflict local=values type=`, instead of
  `stage=local_inventory`.
- `malformed-type-angle`, `malformed-type-comma`, `unknown-source-type`,
  `unknown-map-value-type`: the same `local=values` line with status 1.
  The protocol expected an unclaimed route (status 2, no output); the
  route now claims the program and the plan refuses it.

Each forgery still fails closed on the field it forges. The protocol now
names these lines, and its status-2 branch, which no mode reaches any
more, is deleted. The value type owner arrived in `8a56b31e4`; the change
in route claiming was not bisected.
