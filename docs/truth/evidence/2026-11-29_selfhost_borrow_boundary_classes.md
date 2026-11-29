# Self-host borrow_boundary_escape classes

Observed 2026-11-29 KST on `c0b91e0c1` (compiler source equal to
`6a570c9f6`) plus this change, in WSL `Ubuntu-C-WSL` trees `/root/bb`
(native, bootstrap, make targets) and `/root/bb2` (driver builds), since
deleted; logs, tables and `drv_fix9` kept in `/root/bb-results`. Drivers
(test profile, `-O0`): `drv_fix9` for the change, `/root/ts4-drv-rv` as the
baseline.

## Why

On both default routes the self-host collection ownership checker refused
118 corpus programs native admits, all with `borrow_boundary_escape`
("a readonly borrowed sequence cannot cross a value, owning, copy-out or
return boundary"); `/root/ts4-drv-rv` refuses all 118 at the front end.
The diagnostic's `boundary` fact names the rule that refused.

## Native evidence

Native C and LLVM (LLVM at `-O0`, every definition instrumented) of all
118 under AddressSanitizer, leak detection off: 236 runs, every output
equal to the plain native run, no memory error. No class is a use after
free native admits; each is a self-host over-refusal or a copy native
lands (the native C of the `_landed_` programs carries the copy, e.g.
`StringConcat(rows[0], "")` for a landed String element).

## Classes, rules and owners

| boundary at baseline | n | rule (owner) | now |
|---|---|---|---|
| `owned_element_escape` | 20 | A String element of releasable storage kept past its Array (a constructor, return, literal, field or element store, slot or builtin store, `Ok`/`Err`) is copied where it crosses: a compiler Clone lands at the String expression (decision 2026-10-22 string crossing). A builtin `Clone` of the element reads it in place. An `inout` or `ref` formal argument and an Option payload (`Some`, where native refuses: "no current permanent-literal source proof") stay refused. (`ast_collection_owned_element_escape_event_owner.pgy`) A String local or a pushed value that is a builtin Clone or a selected compiler Clone carries no loan (`ast_collection_indexed_string_borrow_owner.pgy`, `..._store_owner.pgy`). | 19 out of the code; `string_element_clone_returned_valid` stops at `unproved_formal_element_use_entry` |
| `indexed_string_use_after_element_release`, `..._loop_...` | 6 | An element release reaches a loan's read only along a path: not out of a block that ends in a function exit, not into another branch of one `if`/`match` unless a loop inside the loan's scope carries it round, and not into the loop's next pass from a block that ends in a `break` of that loop. One release site is followed, in a `release_paths` row beside the unchanged `release_sites` (`..._state_owner.pgy`); a second release or a drop reaches every read. (new `ast_collection_indexed_string_borrow_release_path_owner.pgy`, read by `ast_collection_indexed_string_borrow_owner.pgy` and `..._element_release_owner.pgy`; drops in `..._retirement_owner.pgy`) A first build kept the path in `release_sites` itself, and its call-completion check then refused the codegen tool's own source (codegen bootstrap gen0, `indexed_string_use_after_element_release`). | 3 out; `string_released_in_returning_branch_valid` stops at `owned_argument_storage_not_live` |
| `unproved_exclusive_member_mutation`, `unproved_exclusive_sink_entry` | 43 | The next analysis (decisions 2026-10-20 and 2026-10-21 rule 3): a copy of a place into a holder the fixed point cannot follow is recorded as a copy site; a copy site the plan lands a Clone at, when Clone copies the place whole, is a fresh value in the exclusive-value analysis run again (at most four analyses; landings only grow; the first analysis's mutating formals and growth sites stay, since a landed copy only removes sharing). (`ast_collection_exclusive_value_classification_owner.pgy`, `..._fact_build_owner.pgy`, new `ast_collection_exclusive_next_analysis_owner.pgy`, run by `ast_collection_ownership_verdict_owner.pgy`; the focus exclusion loop moved unchanged to `ast_collection_focus_recovery_admission_owner.pgy` to keep the verdict under its cap) A first build ran the analysis again for every landed copy site, also copies into a local or `let` alias the first analysis follows: that admitted four more programs, but the codegen tool it built refused the driver source (DRV-2, `aggregate_release_incomplete`, `proof: alias_assignment_restoration`) and `make self-host-driver-bootstrap-full-test-smoke` failed, so only copies the first analysis could not follow run again. | 10 out |
| `map_string_borrow_source_unproved` | 4 | A `Clone` of a String-valued map is a fresh backing for its `MapGet` loans (decision 2026-10-24 map Clone is deep). (`ast_collection_map_payload_backing_owner.pgy`) | 1 out (`map_clone_deep`) |

### Tried and dropped: routines with a `defer`

The four `defer_*_valid` programs are refused because the statement growth
check needs one ordered surface range, which a routine with a `defer` lacks.
A rule that grew a local no copy fact names in such a routine, plus an
`ArrayDrop` in the defer counted as a release at every exit, admitted all
four, but the sweep showed it also admitted five programs native refuses:
`defer_array_drop_{after_rebinding_call,reader_then_keep,return_binding,return_keep}_invalid`
and `defer_own_handoff_cleanup_kept_invalid` (native: "A defer cleanup
releases Array 'rows' when the routine exits: its storage was moved,
handed off or kept by a call after the defer"). The self-host has no such
defer cleanup rule, so the growth stays refused there until one exists.
The first build also landed a copy in `Some(rows[0])`, which native refuses
(`array_result_owned_element_option_some_invalid`); the Option payload is
refused again. Both are falsifiers in the gate.

## Kept refused, with the missing fact

85 programs, the same on C and LLVM; native reads no freed memory in any.

| boundary | n | missing fact |
|---|---|---|
| `unproved_exclusive_member_mutation` | 28 | 4 in a routine with a `defer` (above). 3 copy into a local the first analysis follows, a `let` of a field (`local_copy_changed_then_moved`, `local_let_alias_source_grown`) or of a call result that returns a by-value argument (`by_value_lend_two_owners_second_changed`), and then change the source: landing that copy needs the second analysis on a followed copy, which the alias restoration proof of the aggregate release plan does not yet accept on the driver source (above); the first build admitted these. 2 pass a by-value Array to a call that keeps it in its result and grow it after (`unit_enum_constant_constructor_moves`, `borrowed_inout_array_kept_in_result`); the first build's second analysis only moved them on to an `ArrayPush` and an `exclusive_root_shared` refusal. The rest copy into the grown holder through an Option wrap, an Array literal element, a match payload, a push into an Array, a constructor field another field shares, a call result handed through an `own` or `inout` formal, or a zone slot path: the fixed point records no copy site there, so no landing makes the holder fresh. |
| `unproved_formal_element_use_entry` | 8 | A callee's element of a formal leaves (returned, kept in an `inout` output, or copied by `Clone` into its result): the formal-effect summary marks it unproved, and the call site has no callee-side landing fact. |
| `ArrayPush` | 6 | A moved argument used again: the call keeps it (a Slice view, an intent step's store) or an owned push follows a borrowed one. The moved-argument copy (`SemanticAstCollectionExclusiveLandMovedArgument`) lands only for a Grow formal, not Keep. |
| `owned_string_drop` | 6 | A plain push of a fresh String result (`ToString(Bool)`, a call that returns an owned or static String, an Option payload) leaves the Array borrowed; no owned-result fact reaches the push. |
| `aggregate_release_source_unproved` | 6 | An owned push through a member carrier chain of a formal (`state.names.values`): the aggregate release plan has no source proof for the chain. |
| `unproved_exclusive_sink_entry` | 5 | 4: the landing is a map Clone, which direct MIR does not copy (S5c slice 3). 1 (`local_copy_source_inout_grown`): a followed local copy whose source an `inout` call grows, as in the member mutation row. |
| `indexed_string_use_after_deep_drop` | 4 | A loan through `"" + text`, an identity call or an `inout` output: the borrow source policy keeps the loan where native's result is fresh. |
| `owned_argument_without_owned_provenance` | 4 | `[""]` (static Strings) handed to an `inout` formal whose callee sets owned elements; native lands the literal as owned. |
| `ArrayPushOwnedString` | 3 | A borrowed push before an owned push into one Array: the owned store landing plan lands only pushes after an owned seed. |
| `aggregate_release_incomplete` | 3 | Alias and finalize proofs of a returned aggregate (`proof: alias_call`, `finalize_aliases`). |
| `readonly_aggregate_capture` | 3 | A `Clone` of a `ref` aggregate counts as a capture; the capture site has no type fact to see the record Clone copies whole (one has a map field, which direct MIR does not copy). |
| `map_string_borrow_source_unproved` | 3 | A map a call returns has no backing fact. |
| `unproved_inout_copy_entry`, `exclusive_root_shared` | 3 | Inout copy entry and shared root proofs of the argument boundary owner. |
| `owned_argument_storage_not_live` | 1 | An `own` release in a returning branch: the first retiring site of a binding is one site, not followed along paths. |
| `indexed_string_*_after_element_release` | 2 | A one-pass literal range (`0..1`), and a foreach binding pushed before the source is set (native lands an owned push). |

## Admitted here, refused at code generation

Not `borrow_boundary_escape` any more, and not counted as running:

- 9 String-element landings on both routes: direct MIR has no value type
  plan for `List`, `Queue`, `Set`, `Result`, `Slot` or `DeviceSlot`
  (7; the `DeviceSlot` one fails on LLVM at the machine-layer projection),
  and refuses an indexed assignment (`destination[0] = ...`) and a
  `SetAdd` expression.
- On LLVM only, 11 more: 10 record landings of the next analysis ("verified
  plan identity is invalid: program_readiness=0", the landed initializer's
  record clone row, S5c slice 2) and `map_clone_deep` (a builtin map Clone).
  Default C runs each equal to native, and its C artifact is clean under
  ASan.

## Results

- The 118, both default routes: `borrow_boundary_escape` 118 -> 85 on C
  and on LLVM (the same 85). Of the 33 that left: default C runs 24 equal
  to native and refuses 9 at code generation; default LLVM runs 13 equal
  and refuses 20 at code generation. None prints a different output. The
  24 default-C artifacts (`--emit-c`) run under ASan with native's output
  and no error, as do the verified-MIR C and LLVM artifacts of the gate's
  samples.
- New gate `tests/self_hosted/parity/ownership/borrow_boundary_class_owner.sh`
  (self-host gates shard of `scripts/ci_push_linux_steps.sh`): 8 programs
  equal to native on default C and LLVM and under ASan through verified
  MIR (C and LLVM at `-O0`), 4 next-analysis and map Clone programs on
  default C with the default C artifact under ASan, and 9 programs refused
  on both default routes with `borrow_boundary_escape`: six fixtures in
  `tests/self_hosted/fixtures/borrow_boundary/` (an element read after its
  Array's drop; a release in a falling-through branch; a release in a
  returning branch followed by a reaching one; a release in one branch of
  an `if` inside a loop; an element lent to a `ref` formal the callee
  returns; a release before a `break` read after the loop, which native
  admits and ASan reports as a heap-use-after-free) and the three
  native-refused falsifiers above. PASS on `drv_fix9`; FAIL on
  `/root/ts4-drv-rv` at its first admitted program.
- Sweep of the 2,746 programs (`/root/bb-results/fx9_{c,l}.tsv`) against
  `/root/sweep/int3_{c,l}.tsv`: C equal 1428 -> 1452 (24 refused ->
  equal, nothing else changed); LLVM equal 984 -> 996 (13 refused ->
  equal, and `formal_string_store_landing_map_array_set_valid` equal ->
  refused, which `/root/ts4-drv-rv` refuses too: the reverted lane). Native
  refuses and default runs: 72 C and 25 LLVM, unchanged; wrong output 8 C,
  unchanged.
- Branch tip checks in `/root/bb` (source `c0b91e0c1` plus this change):
  native build unchanged (no native source changed); codegen bootstrap
  rc 0, gen2 == gen3 (127166 lines), SELF-HOSTING OK; native oracle
  emission of the driver source rc 0; component contract (line caps, two new owners pinned),
  language registry (inventory regenerated for the new fixtures), SoT edge
  and adequacy, gate reachability all pass.
- Installed driver `drv_fix9` as `bin/pgy-self-driver`:
  `make self-host-driver-bootstrap-full-test-smoke` rc 0 (integrated
  MIR-consumer fixpoint, gen2 == gen3, 222474 lines);
  `make self-host-domain-runtime-zone-sync-test-smoke` rc 0;
  `make self-host-preparation-contract-test-smoke` rc 0 (with the
  `bin/pgy.exe` that `make pgy` leaves removed and
  `PGY_ALLOW_MISSING_COQ=1`).
