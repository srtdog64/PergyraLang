# General route: loops that never fall through

Observed 2026-11-29 KST on main `c0b91e0c1` plus this change, in WSL
`Ubuntu-C-WSL` tree `/root/nf`. Drivers (test profile): `drv-nf4` for the
change, `/root/ts4-drv-rv` (main `c0b91e0c1`) as the baseline. Results are
kept in `/root/nf-results/`.

## What was wrong

The general MIR-consuming emitters (default LLVM, `--mir-json-backend=c` and
`llvm`) refused two loop shapes native admits, recorded at the end of
[the loop flow carriage evidence](2026-11-28_selfhost_loop_flow_carriage.md):

- a `while true` (or `loop`) left only by `return`, with nothing after it:

      CODEGEN ERROR: direct MIR scalar terminal return is invalid: routine=1 block=6 row=-1 expected=Int ... exhaustive_code=3

  The self-host MIR keeps the header's branch on the literal `true` and its
  edge to the block after the loop. That block is empty, so the terminal
  return check found a reachable block with no return;
- a literal range whose body always returns:

      CODEGEN ERROR: direct MIR scalar CFG range instruction/CFG join is invalid

  The body never reaches the next iteration, so the header has no backedge,
  and the range join required one.

The self-host MIR already carried each loop's flags (8 here: RETURN without
FALLTHROUGH), but nothing tied a `while` row to a CFG block. A range row is
found through its iteration local; a `while` header branch carries only its
condition. So the flags could not decide which block's exit edge is never
taken. The missing fact was the loop's place in the CFG, part of the loop
identity that rule 2 of the
[flow-state closure decision](../decisions/2026-11-29_flow_state_rows_close_by_scope.md)
already has the MIR carry. No consumer here needs loop states, effect masks
or universe rows, so `semantic.loop_flow_summary` does not reopen under that
decision's condition.

Corpus: the two refusal lines occur in the baseline logs
(`/root/sweep/int3_*`) only for other shapes: default C 0 terminal-return /
1 range-join, default LLVM 12 / 2 (Option and enum match fallthroughs, one
String carrier, and two native-refused for-each loops whose body always
breaks). Nine self-host loop rows in the sweep list never fall through, in two
programs that stop earlier on both drivers (`node_projection_probe` exceeds
the 120 s compile limit on default LLVM; `positive_static_if_unreachable_break`
is refused at a spawn and a `Future<Int>` local). Probes: 7 programs (both
shapes, `loop`, nested in `if`, methods, `continue`, inner loops, a Void
routine next to them) are refused on all three general legs by the baseline;
default C, which goes through the MIR to AST round trip, already ran them.

## Change

- Producer: the while and for lowering owners attach the loop statement as
  the source statement of the header's `branch`, and every self-host loop
  flow row now writes `"header_block"`, the routine block holding that
  branch (-1 when there is none). mir_lower reads it into the routine fact
  index (`loop_flow_summary_header_blocks`); a native row has none and reads
  -1. A present but non-integer value is refused.
- `direct_mir_scalar_cfg_loop_exit_claim_owner.pgy` (new): for each row
  without FALLTHROUGH it checks the header block (its last instruction is a
  branch with both edges), then that a `while` header tests the literal
  `true` or that a range header is the range fact's. Native gives these flags
  only to a `while true` or a literal range with iterations, so any other
  header ends in `loop exit claim is not held: loop=N check=...`.
- The routine admission folds each checked header into a jump to its body
  (no condition, no exit edge) when its one test cannot fail: always for
  `while true`, and for a range built without a backedge. The block after the
  loop then keeps only its break edges; with none live, the existing
  unreachable-block proof finds it dead and the terminal return check admits
  it with no return (`abort()` in C, `unreachable` in LLVM).
- Range join: a header without a backedge is admitted only when the carried
  flags say the range never falls through and its start and bound are
  literals with the start below the bound (`DirectMirCfgSingleNodeLiteral`
  now returns "" for a graph that is not one literal node; the start read
  keeps its Die). Such flags on a non-literal or empty range are refused. A
  range fact may then have no backedge, but never a collection walk, whose
  String-release check walks the backedges; the plan's range shape check
  expects the folded header.
- Break and next-iteration reachability are not re-derived from the CFG. The
  flow calculus decides them more finely (`if false { break; }` or
  `if false { continue; }` is dead to it, live in the CFG), so break edges
  stay, a range header with a backedge keeps its test, and the terminal
  return check judges the block after the loop by the edges that remain. An
  earlier draft did re-derive breaks by CFG reachability; it refused
  `p_void_dead_break` (a Void routine with `if false { break; }` in
  `while true`), which the baseline runs equal to native. The cost of not
  re-deriving: a forged row that marks a `while true` with a live break, or a
  literal range with a backedge, as never falling through is not refused.
  The fold does not apply to the break or the backedge, so the program keeps
  them and prints native's output; a missing return after such a loop is
  still refused.

## Results

- New gate `tests/self_hosted/parity/mir/mir_never_fallthrough_loop_owner.sh`
  (self-host gates shard, after the loop flow carriage gate), fixture
  `tests/self_hosted/fixtures/mir_never_fallthrough_loops.pgy`. Each
  never-falling-through row has flags 8 and names a header block ending in a
  branch. Default LLVM and `--mir-json-backend=c` (ASan) and `llvm` print
  native's output. Six forged rows are refused on both backends, each with
  its own message: a non-literal while condition marked 8
  (`check=while_condition`), a non-literal range bound marked 0 (range join),
  the header block absent or naming the entry block (`check=header`), a
  `while true` marked 9 (terminal return) and a literal range marked 9
  (range join). Three missing-return loops stay refused on default LLVM.
  PASS on `drv-nf4`; FAIL on `ts4-drv-rv` ("default LLVM route refused the
  fixture", range join).
- Probes on `drv-nf4`: the 7 probe programs, `p_void_loop`,
  `p_void_dead_break`, `p_main_loop` and the carriage gate's
  never-falling-through fixture run equal to native on default LLVM, default
  C and both MIR backends. The two refusal lines over the 7 probes, that
  fixture and the gate's fixture, three general legs each
  (`/root/nf-results/probes-cnt*.txt`): baseline 9 terminal-return and 18
  range-join, change 0 and 0.
- Forged rows the route does not apply, by hand: `BreakOut` (live break) and
  `SumFour` (literal range with a backedge) marked 0 are admitted on
  `--mir-json-backend=c` and print native's output.
- Census of self-host MIR loop rows over the sweep list (`drv-nf4`): 968
  rows in 509 programs (flags: for 1 x113; while 1 x692, 9 x154, 8 x8,
  0 x1); one row has no header block, the dead-code loop of
  `control_navigation_dead_ancestor_valid` (flags 1). Against native oracle
  MIR the (kind, flags) rows agree in all 704 routines both have; 30
  self-host routines have no native row.
- Sweep of 2,746 programs (`drv-nf4` against `int3_*`):
  - default C: 1,428 / 592 / 8 / 72 on both; no row changed;
  - default LLVM: 984 / 1,044 / 0 / 25 to 983 / 1,045 / 0 / 25. The one
    changed row, `formal_string_store_landing_map_array_set_valid` (equal to
    refused), is the revert in `c0b91e0c1`: `ts4-drv-rv` refuses it too
    ("owned local lent to a ref formal is released while an inout argument
    of the same call may hold its Strings");
  - the two refusal lines: default C 0 / 1, default LLVM 12 / 2, the same
    programs as the baseline; no `loop exit claim` refusal.
- Related gates on `drv-nf4`: loop flow carriage, missing return flow,
  general-route collection iteration, nested iteration continue scope,
  for-each String borrow refusal, slot release flow, slot borrow escape,
  default C parameter for-each, C array literal element store and the four
  cleanup release cases pass, and so do `make
  self-host-mir-resource-flow-identity-test-smoke`,
  `self-host-mir-loop-flow-summary-test-smoke` (native rows, which have no
  header block, through the mir_lower tool),
  `self-host-mir-receiver-carriage-admission-test-smoke`,
  `slot-contract-test-smoke` and `runtime-panic-codegen-test-smoke`
  (`/root/nf-results/post_build_nf4.txt`).
  `one_mir_nested_iteration_binding_scope_owner.sh` fails the same way on
  both drivers: its `missing-type` mutation expects `range inventory is
  invalid` and gets `range iteration facts are invalid` from `ts4-drv-rv`
  too.
- Static gates: component contract (line caps, after folding two owners
  under their caps), language registry (inventory regenerated for the new
  fixture), SoT edge and adequacy, gate reachability: PASS.
- Codegen bootstrap at the change: gen2 == gen3 (126,994 lines; the
  baseline seed was 126,956). Native oracle C emission of the driver source:
  rc 0, with the same 27 warning lines as at `c0b91e0c1`.
- With `drv-nf4` installed as `bin/pgy-self-driver` (SHA-256 prefix
  `098a031e38735698`, the baseline `d3ead7b30e3dd63a`):
  `make self-host-driver-bootstrap-full-test-smoke` PASS (integrated
  MIR-consumer fixpoint gen2 == gen3, 222,375 lines),
  `make self-host-domain-runtime-zone-sync-test-smoke` PASS,
  `make self-host-preparation-contract-test-smoke` PASS (run with
  `bin/pgy.exe` removed and `PGY_ALLOW_MISSING_COQ=1`).

## Still refused next to these shapes

Native admits both; the general route refuses them on default LLVM and both
MIR backends, on the same two lines, with the baseline and the change alike
(probes in `/root/nf-results/probes/`):

- `p_gap_range_n`: a range with a non-literal bound whose body always
  returns, then `return -1`. Its flags are 9 (the bound may be empty), so the
  range join still wants a backedge. Admitting it needs an Int range without
  a backedge to keep its header test, and the plan's shape check to accept
  that form; a collection walk must still have a backedge.
- `p_gap_dead_break_int`: `while true` with `if false { break; }` in an Int
  routine. The header is folded, but the dead break keeps the block after the
  loop reachable in the CFG, so the terminal return check wants a return. The
  unreachable-block proof would need to drop the dead edge of a branch on a
  literal condition, as the flow calculus does.
