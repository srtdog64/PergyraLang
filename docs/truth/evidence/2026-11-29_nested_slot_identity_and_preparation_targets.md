# Nested slot claim identity and two red preparation targets

Observed 2026-11-29 KST on `6ec590e20` plus this change, in WSL
`Ubuntu-C-WSL` tree `/root/nr` (a clone of `/root/ts4`). Baselines: the
native compiler built from `6ec590e20` (compiler source equal to
`95c002c21`) and the installed test-profile driver `/root/ts4-drv-int2`.
Other lanes kept the box at a load average of 6 to 27 throughout, so the
times below are wall times under that load.

## 1. Native RIR refused a slot claimed in a nested block

Falsifier: a `Slot<Int>` claimed, used and released in a `while` body, in a
program where another function claims a slot at function scope. Native C
and LLVM stopped with `RIR flow enrichment failed: RIR resource fact has no
matching ResourceFlow stable identity: name=fresh`. The same refusal came
from a claim in an `if` block, in a method's loop and from a `SecureSlot`
let in a loop. A `DeviceSlot`, `QubitSlot` or `Future` local in the same
position compiled, and so did each function alone.

Cause: the general let path records a tracked handle's declaration identity
in the function's `ResourceFlowUniverse` when the binding is declared
(`resource_flow_universe_record_declaration`). The `Slot`/`SecureSlot`
declaration paths did not: the claim let
(`type_checker_ownership_let_slot_claim.c`), the slot-typed let, the two
destructured claims and the `with` alias. Such a binding got a row only when
a branch snapshot or the function seal saw it in scope; one retired with its
block before either had none. HIR marks the program as carrying
resource-flow facts when any routine has a row, and RIR then attaches
identities for every routine. With no other slot routine the check never
ran; with one it refused the nested claim. The RIR check is unchanged.

Change: the five slot declaration sites record the declaration like the
general let path.

Gates (new native against the `6ec590e20` native):
- `test_rir`: a slot claimed in a loop body gets its identity next to another
  routine's rows; the same fact with a declaration no row names is still
  refused with `no matching ResourceFlow stable identity`. 46 passed; the
  same test file built against the `6ec590e20` sources fails the first.
- `make rir-resource-flow-identity-test-smoke` (push core shard) also
  compiles and runs `tests/cases/rir_resource_flow/nested_slot_claims.pgy`
  (loop body, branch, method loop, `SecureSlot` let, function-scope slot) on
  native C and LLVM: both print `13 3 7 0 21 4`. PASS; the baseline native
  fails it (`native c refused nested slot claims`).
- `slot_release_paths_ok.pgy` takes the loop-body claim back from
  `slot_release_loop_claim_ok.pgy`; `slot_release_flow_owner.sh` (push
  self-host gates shard) expects `1 2 0 3 4 5 8 3 17` on native C/LLVM and
  default C. PASS; the baseline native fails it (`native-c refused
  slot_release_paths_ok`).

## 2. `self-host-diagnostic-catalog-parity-test-smoke`

Runs in `self_host_parity.yml` (manual or a `v*` tag) through
`self-host-preparation-exhaustive-parity-test-smoke`. The Pergyra catalog
checker exited 1 while the call-site lint it is compared with exited 0:
`PGY_SEM_IMMUTABLE_BINDING_WRITE` (added in `8a56b31e4`, 2026-11-10) had no
entry in `docs/tooling/72_diagnostic_codes.md`, and the retired
`PGY_SEM_SUBJECT_IDENTITY_SHADOWED` (removed from the header in
`1994c7867`, 2026-09-28) kept a code heading. The built checker reports
`missing 1, orphans 1` on the `6ec590e20` header and docs and none on this
change's.

Change: the code is documented; the retired advisory keeps its note under a
plain heading. The expected JSON counts were the stale part: 73 codes and 73
entries clean, 74 and 73 with the drift fixture. `make` of the target:
PASS in 50 s. It now also runs in the push self-host gates shard.

## 3. `self-host-semantic-selfcheck-test-smoke`

Same workflow and aggregate. The runner stops at its first refusal. A scan
of all 1,963 program targets with a native-C build of the checker (8 at a
time) found 35 refusals of sources native admits:

| Cause | Rows | Change |
|---|---|---|
| a file calls a function it does not import | 12, and 1 found once its first refusal was gone | import the declaring owner (the range set owner gets it through the range fact owner it imports) |
| two owners call each other; the import back would be circular | 6 | the importing owner is the check head in `completeness_ledger_owner.pgy`, as for the existing mutual clusters |
| a `//` comment inside a multi-line expression was read as names | 5 | `CheckUndefinedIdentifiers` skips comments |
| `match`: pattern names were undefined in arm bodies, and the statement after the closing brace was swallowed | 2 | `CheckBody` checks each arm as a body with its pattern names in scope |
| `MapKeys(m)` typed `Array<Unknown>` against a declared `Array<K>` | 8 | `MapKeys(m)` types as `Array<K>` for `m: HashMap<K, V>`, `Unknown` otherwise |
| the self-host parser took any source spelling `__imported__` for an imported module | 1 | `ParserSourceIsImported` reads the suffix `ParserReadImportedSource` appends |
| an owner nothing imports calls a function that no longer exists | 1 | deleted, as the [2026-11-12 decision](../decisions/2026-11-12_unadopted_split_copy_owners_are_deleted.md) deleted the split copy owners added the same day (2026-10-16) |

The first refusal, `CodegenExpressionTypeFromGraph` in
`expr_semantic_slice_call_emit_owner.pgy`, dates from `5524b138f`
(2026-09-18), which added the call without the import.

Semantic parity gets four fixtures: `bad_match_arm_undefined` (an undefined
name in an arm; the old checker answered `Status: ok`, native refuses with
`PGY_SEM_UNDEFINED_SYMBOL`) and three valid programs the old checker
refused (`valid_match_arm_binding`, `valid_comment_in_expression`,
`valid_map_keys_let`).

After the change the same scan accepts all 1,962 targets (one fewer: the
deleted owner). Three rows first hit the scan's own 120 s limit at a load
average near 30 and were accepted when rerun alone (44 to 52 s). A native
LLVM build of the checker accepts the 66 rows of the earlier refusals and
every `match`/`MapKeys` user; the default-route C build compiles and
accepts `driver_source_c_request_owner.pgy` and `decl_dispatch_owner.pgy`.

Time: the baseline scan's checks summed to 17,859 s at 8 in parallel
(median 2.6 s, slowest 106 s). Run alone, the slowest checks took 24 to
52 s, under the runner's 60 s per-file limit but not far from it. The
target checks every file on C and again on LLVM, one at a time, so it
stays out of push CI.

## Checks on this change

- Native build; codegen bootstrap gen2 == gen3 (126,837 lines, 2,225 s);
  the test-profile driver `/root/nr-results/drv-nr` built in 198 s. Native
  oracle emission of the driver source rc 0 (784,236 lines, 1,268 s).
- Component contract and owner caps (one blank line folded in
  `ast_collection_exclusive_value_restoration_owner.pgy`, which the new
  import took to 601 of 600), language registry (inventory regenerated for
  the new fixtures), SoT edge (79 authorities, 145 carriers, CLOSED=65
  BRIDGE=12 ACTIVE=2) and adequacy, gate reachability (895 scripts): PASS.
- With `drv-nr` installed: the slot release and catalog gates, the safe
  divisor and Int divide owners, the C array literal store smoke, both
  region owners, the MIR loop-flow carriage owner and the four cleanup
  release owners; through make `rir-resource-flow-identity`,
  `dir-resource-flow-identity`, `self-host-diagnostic-catalog-parity`,
  `slot-contract`, `runtime-panic-codegen`, `self-host-semantic-parity`
  (122 fixtures, C and LLVM, 669 s), `self-host-parser-parity` (198 sources,
  C and LLVM), `loop-flow-summary`, `layered-diagnostics-contract`,
  `diagnostics-json`, `cfg-body-dataflow`,
  `self-host-mir-resource-flow-identity`: PASS.
- `make test-all` suites (own build directories): all PASS, `test-rir`
  46 passed, `test-mir` 758 passed, `test-hir` 58 passed. The first run
  stopped in `test-mir` only because its separate bin directory held no
  driver; with the installed driver visible `test-mir` and the rest pass.
- Default-route sweeps of the 2,746 programs with `drv-nr` against
  `/root/sweep/int2_{c,l}.tsv`: no changed row on C or LLVM.
- Native sweeps, `6ec590e20` native against this change: C changed 2 rows,
  LLVM 7. Each was rerun alone: the qubit examples seed `rand` from
  `time(NULL)` and `positive_parallel_single_join.pgy` prints in task order,
  so one binary's output varies between runs; the three LLVM rows that
  failed to link and the one that newly compiled had lost a shared runtime
  object to a parallel sweep job (`no such file or directory:
  ...pgy_runtime_cache_v2_...o`) and compile and run equal with both
  compilers alone. No row changed because of this change.
- `make self-host-semantic-selfcheck-test-smoke`, one run per backend in
  parallel with `drv-nr` installed: C (checker built on the default route)
  accepted all 1,962 sources in 6,607 s, LLVM (native build) in 7,031 s.
  The slowest single file took about 42 s on C and 47 s on LLVM, under the
  60 s limit.
