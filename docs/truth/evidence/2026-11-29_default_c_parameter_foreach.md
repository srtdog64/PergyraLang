# Default C: for-each over an Array parameter

Observed 2026-11-29 KST on main `6ec590e20` plus this change, in WSL
`Ubuntu-C-WSL` tree `/root/ts4`. Drivers (test profile): `ts4-drv-pf1` for
the change, `ts4-drv-int2` (compiler source of `95c002c21`, equal to main's)
as the baseline.

## What was wrong

The default C route sends many programs back through source text: mir_lower
rebuilds each loop header from MIR and the AST C emitter compiles it. For a
for-each (`expr0 == expr1`), mir_lower took the iterable's type from the
routine's source locals only. A formal parameter is not a source local, so a
parameter iterable had no type. The header fell through to the range form
`for v in values..values`. The reparsed AST then required a range-end
occurrence (lane 2) that the MIR occurrence order does not carry, and the
admission refused the program:

    CODEGEN ERROR: MIR expression occurrence admission failed order=3 node=8 lane=2 sequence=true

A scratch-instrumented driver showed the order's next entry was the
following statement's lane 0 row. Every passing mode fails the same way
(`own`, default and `ref`), while a local Array walks fine. Default LLVM
uses the general route and was not affected. Nine sweep programs hit this,
all native-admitted (`for_in_match_classify`, `for_in_double_option_match`,
`for_in_result_dispatch`, `for_match_inner_if`, `for_v_match_v_shadow`,
`match_arms_with_local_for`, `match_case_for_loop_dispatch`,
`nested_for_in_match`, `option_chain_pipeline_for`).

## Change

- New `src/self_hosted/mir_lower/iteration_iterable_type_owner.pgy`. A source
  local keeps its routine-local type. Otherwise the iterable is the loop
  instruction's expr0 graph root. When that root is a leaf named by the
  iterable and bound as a formal parameter, its type comes from the routine
  `params` row whose `source_syntax_id` is the leaf's binding identity
  (`MirCollectionOwnershipParameterType`). Anything else stays unresolved
  and is refused as before.
- The loop header builder (`structured_condition_emission_owner.pgy`) and the
  loop flow summary projection check (`routine_lower.pgy`) both read the
  iterable type through it.
- New gate `tests/self_hosted/parity/mir/default_c_parameter_foreach_owner.sh`
  (self-host gates shard). It runs own, by-value and ref Array parameter
  walks plus a local walk (`foreach_array_parameter.pgy`) and the corpus
  program `for_in_match_classify` on default C, and requires the output of
  native C.

## Results

- The gate PASSes on `ts4-drv-pf1` and FAILs on `ts4-drv-int2` ("default C
  refused parameters").
- Sweep of 2,746 programs:
  - default C: 1,419 to 1,427 equal to native, 601 to 593 refused; no row
    lost, the other columns unchanged;
  - default LLVM: unchanged (983 / 1,045 / 0 / 25).
- The MIR input route (`--mir-json-backend=c`) uses the general emitter and
  already ran the probe on both drivers. A MIR forged with the iterable
  leaf's binding identity pointing at no parameter is refused there by the
  leaf-alias admission.
- Static gates pass: component contract, language registry (inventory
  regenerated for the new fixture), SoT edge and adequacy, and gate
  reachability. The native oracle emission of the driver source returns rc 0.
