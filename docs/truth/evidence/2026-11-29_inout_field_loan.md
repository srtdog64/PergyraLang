# An inout field taken into a local is a loan; S2 held open

Observed 2026-11-29 KST in WSL `Ubuntu-C-WSL`: `/root/ir` (branch tip:
codegen bootstrap, driver, gates, CI targets, sweeps), `/root/ir2` (the
three CI targets at `92738ca7d`; the compiler's own MIR), `/root/ir3` and
`/root/ir4` (scratch drivers). Drivers, test profile (`-O0`):

- base: `/root/ts4-drv-int3`, the source of `92738ca7d` (the reverted
  commits in it);
- reverted: `/root/ts4-drv-rv`, and one built from `6a570c9f6` (same
  compiler source as `c0b91e0c1`);
- tip: built from this commit's source with the tip's own gen2 seed.

## Why CI went red

An instrumented driver of `92738ca7d` printed the inout field copies and the
MIR row it refused. The copy owner of `5729cb96f` selected six locals of
two routines: `node_texts`, `target_names` and `call_return_types`, taken
from `analysis.expression_surfaces.expression_graph` through `let graph`,
in `SemanticAstIterationSyntheticGraphRootsAttach` (syntax 68276) and in
`SemanticAstMatchMaterializationFactsAttach` (68443). Each is a member move
with unknown elements, so its pushes issued no collection receipt, and
none is a constructor input: they reach
`SemanticExpressionGraphArenaFromTopologyWithIdentities`, a function whose
formals keep them in the arena the routine writes back. Neither exclusion
of the copy owner saw them.

With the Clone landed, the call hand-off owner handed each copy off at that
call, and the call's unknown effect left its elements unknown. The refused
row was `origin=clone ownership=unknown disposition=handed-off` for
`node_texts` (binding 68321). The MIR collection ownership state table
admits a clone only with owned elements. A 20-line program of that shape
is refused the same way by the base driver and admitted by the reverted
one. An explicit `Clone` written in the source and handed to a keeping
function gives the same row and is refused by the reverted driver too.

At `92738ca7d` (`/root/ir2`, base driver installed): zone sync FAIL (723 s),
preparation contract FAIL (226 s, routine syntax 47546 in the probe), full
driver bootstrap FAIL (3,458 s, syntax 54719), each with that refusal.

## The contract

The coordinator, from a review the user endorsed, ruled out copying the
take and exempting the compiler's pattern. One rule covers the release
side: a callee releases nothing it was handed. Direct MIR already applied
it to by-value formals
(`DirectMirScalarProgramArrayStringByValueFormalStorage`) and excluded
inout and ref formals, so a take of an inout field, directly or through
`let alias = formal`, was a live local the callee released while the
caller's record still named it. The rule now covers inout and ref formals
too, including a formal the routine writes, which is read through the
local it is materialized into
(`DirectMirScalarProgramArrayStringHandedFormalStorage`). A take is a loan
of the caller's storage; a write-back (`pair.value = first`, or a record
rebuilt from the local and stored into the formal) puts the same storage
back; decision 2026-10-23 stays the only release path (an exact fresh
replacement, then an `own` hand-off). Nothing is copied, nothing is
exempted, and the compiler's routines are loans written back.

The store side (what a callee stores into, or keeps from, storage it was
handed) has no self-host owner, and S2 depends on it:
[OPEN decision](../decisions/2026-11-29_open_stores_into_handed_storage.md).
S2 stays reverted.

## Results

Programs through verified MIR and `--mir-json-backend=c|llvm`, ASan (LLVM
at `-O0`), LeakSanitizer with stack and register roots off; C and LLVM
agree in every row.

| Program | Reverted driver | Tip driver |
|---|---|---|
| take read once; two members down; per loop pass; through `let alias = pair` | use-after-free | clean, 0 B |
| callee called twice | double free | clean, 0 B |
| take, restore, take again | use-after-free | clean, 32 B (S2 block) |
| take restored | clean, 41 B | clean, 41 B (S2 block) |
| field of a routine-owned record | clean, 0 B | clean, 0 B |
| take-grow-write-back through a keeping function (gate's two `*_rebuilt_kept`) | refused: storage another holder still has | equal, 82 / 35 B (S2 block, 2026-11-15 hand-off) |
| take handed to a keeping function, record released locally | refused, same guard | clean, 0 B |
| callee keeps a ref loan's String in an inout output (no Clone) | refused: lent beside inout | refused, same |
| callee pushes `""` into the caller's field, directly or into a loan | SEGV at the caller's release | SEGV, same |

The last two rows are the store side; they fail the same way before and
after.

The compiler's own codegen program, from the tip and the reverted drivers:
verified MIR byte-identical (sha1 `9f0bcbc7`, 4,767 routines, 1,239
collection ownership rows, 5 clone rows and 63 Clone sites on both) and
source C artifact byte-identical (sha1 `dce23229`). The change adds no
Clone and does not move the compiler's fixed point.

On the tip (`/root/ir`):

- codegen bootstrap gen2 == gen3 (126,956 lines, 1,543 s); driver build
  205 s; native oracle C emission of the driver source rc 0 (468 s);
- static gates PASS: component contract and caps, language registry (the
  inventory regenerated: nine words' use counts follow the new fixtures),
  SoT edge (`CLOSED=65 BRIDGE=12 ACTIVE=2`) and adequacy, gate
  reachability (898 scripts, undeclared 0);
- `make self-host-driver-bootstrap-full-test-smoke` PASS: integrated
  MIR-consumer fixpoint gen2 == gen3 (222,265 lines, 2,114 s; the reverted
  tree has 222,255);
- `make self-host-domain-runtime-zone-sync-test-smoke` PASS (2,153 s);
- `make self-host-preparation-contract-test-smoke` PASS (2,319 s), the
  driver also installed as `bin/pgy-self-driver.exe` beside the
  `bin/pgy.exe` that `make pgy` leaves, and `PGY_ALLOW_MISSING_COQ=1` (no
  Rocq in this WSL);
- `inout_field_loan_owner.sh` PASS (10 programs and the native MIR of a
  live take). Base driver: FAIL at its first program (the take lands a
  Clone). Reverted driver: FAIL (`called_twice_released` double free on C);
- the four other cleanup release causes and
  `direct_mir_array_string_cleanup_fact_owner.sh` PASS.

Sweep of the 2,746 programs, default route, rows against native's
(`/root/ir-results/sweep/tip_*.tsv`):

- against the reverted driver (`rv_*`): no row changes on C or LLVM;
- against `int3_*` (the integrated driver with both reverted commits): C
  unchanged; LLVM loses one equal row,
  `function_param_flow_summary/formal_string_store_landing_map_array_set_valid`,
  which 8e08acfee admitted by withholding a lent local's release. The
  reverted driver refuses it too. It is the one row the reverted commits
  moved, and it returns with S2 (OPEN).

S2 variants on the tip's source (scratch drivers): S2's ordinal fix alone
refuses `ref_loan_stored_into_inout_output_landed_valid` on LLVM (one equal
row lost); with 8e08acfee's withheld release,
`formal_string_store_landing_map_array_set_valid` is admitted on LLVM (one
row gained, as int3 had it). C rows do not move. With either variant the
take-grow-write-back shape that pushes `""` frees the literal at Main's
exit; with owned pushes it runs clean and LeakSanitizer-clean.
