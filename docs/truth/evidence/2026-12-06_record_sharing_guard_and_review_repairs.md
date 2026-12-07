# Record sharing guard and review repairs

Observed on 2026-12-05 and 2026-12-06 KST in Ubuntu-C-WSL. The repair was
made on `a4aa10215` and rebased without conflict on `de91327b6` for
landing.
All drivers below are test-profile drivers built with
`self_host_compiler_build.sh` and the gen2 seed from this tree's codegen
bootstrap. Sanitizer runs use ASan; a leak size is LeakSanitizer's summary.

## Default LLVM fail-open from `9d52ba73f`

The int9 sweep admitted 18 `*_invalid` programs from
`tests/cases/function_param_flow_summary` on default LLVM, all refused by
native. It also gave other output for
`array_push_loan_past_owner_landed_valid`. The int8 sweep refused all 19.

- Drivers built at `585213e7a` and `9d52ba73f` show the change. The first
  refuses all 19 with `direct MIR logical record LLVM field type is
  invalid`, and the direct C route gives the C form of the same message.
  The second admits all 19. That commit added the layout for a record
  with an `Array<record>` field. The earlier refusal was a missing layout,
  not an ownership check.
- The self-host front end admits all 19 on both routes. Their verified
  MIR has no Clone site, and the `call_handoff` row of every routine has
  no class, because no record formal gets one. Default C (the round trip)
  already admitted the 19 at `d9d6685fb` (int8 rows), in the class the
  [lost-refusal census](../../audits/lost_refusal_census_2026-11-28.md)
  recorded.
- On the head driver three of them fail under ASan on LLVM:
  `default_aggregate_move_branch_use_invalid` and
  `inout_member_lent_result_wrong_restore_invalid` free twice, and
  `array_push_loan_past_owner_landed_valid` reads a freed String and
  prints other output. Their default C binaries leak 16, 16 and 68 bytes
  and have no memory error.

The direct MIR sharing guard now refuses these three on default LLVM and
on direct C and LLVM:

| Program | Refusal |
|---|---|
| `default_aggregate_move_branch_use_invalid` | `record storage input is released after a callee may have grown it through its by-value formal` |
| `inout_member_lent_result_wrong_restore_invalid` | `member rebind stores a formal member's returned backing at another path` |
| `array_push_loan_past_owner_landed_valid` | `owned local lent to a ref formal is released while the call result that may hold its storage leaves the routine` |

The 24 rows that became equal on LLVM between int8 and int9 still compile
on the guard driver. Their ASan runs have no memory error, and their
leaks are unchanged. Default C still admits the three programs.

The first form of the third rule checked every result type that is not
plain. In the full sweep it also refused
`option_none_ref_loan_returned_landed_valid` on default LLVM, which was
equal to native at int9. There `Keep` returns `None()` or a `Pair` whose
Array the return boundary copies, and `fresh_returns` cannot prove a
wrapped copy fresh. `eb47220ab` limits the rule to results with a release
recipe, records, and record Arrays. A loan carried inside an Option or
Result result is not checked, as before. That stays an open gap, because
closing it needs a larger return-provenance walk. The guard gate now runs
this program as a seventh neighbour. On default LLVM under ASan its output
equals native, and it leaks 24 B / 1. The first-form driver fails the gate
on it.

### Still admitted: the front-end record-formal hand-off gap

These 16 native-refused programs remain admitted on default C and
default LLVM. None has a memory error under ASan. Leaks on the head
driver with default LSan options (the guard driver admits the same 16):

| Program | Default C | Default LLVM |
|---|---|---|
| `array_descriptor_uncopyable_kept_then_read_invalid` | none | none |
| `array_handoff_same_return_value_uncopyable_invalid` | 112 B / 2 | 152 B / 2 |
| `borrowed_owner_loan_grown_by_value_clone_invalid` | 4 B / 1 | 28 B / 2 |
| `by_value_getter_lend_inout_passed_invalid` | 35 B / 2 | 35 B / 2 |
| `by_value_getter_lend_inout_then_returned_invalid` | 35 B / 2 | 59 B / 3 |
| `by_value_getter_lend_shared_result_returned_invalid` | 147 B / 4 | 211 B / 5 |
| `enum_payload_constructor_ref_field_uncopyable_owner_changed_invalid` | 112 B / 2 | 156 B / 3 |
| `formal_store_landing_struct_output_shallow_invalid` | 163 B / 3 | 24 B / 1 |
| `loan_owner_assigned_after_loan_invalid` | 16 B / 1 | 16 B / 1 |
| `loan_owner_assigned_from_its_own_loan_invalid` | 16 B / 1 | 16 B / 1 |
| `loan_owner_assigned_in_loop_before_loan_invalid` | 16 B / 1 | 16 B / 1 |
| `loan_owner_constructor_copy_returned_invalid` | 16 B / 1 | 24 B / 1 |
| `option_none_ref_uncopyable_loan_returned_invalid` | 35 B / 2 | 35 B / 2 |
| `output_field_store_of_ref_formal_by_value_clone_invalid` | 144 B / 2 | 24 B / 1 |
| `ref_constructor_uncopyable_field_moved_to_own_invalid` | 96 B / 1 | none |
| `ref_default_constructor_result_loan_uncopyable_invalid` | 96 B / 1 | none |

### Five LLVM rows lost in the range

These went from equal in int8 to refused in int9. The guard does not
change them; each is still refused by an existing `Array<String>` check:

| Program | Refusal |
|---|---|
| `array_handoff_error_return_after_append_valid` | `Array<String> return handoff is ambiguous` |
| `direct_member_default_mutable_root_valid` | `Array<String> return handoff has no exclusive exit recipe` |
| `direct_member_default_owned_elements_valid` | `Array<String> return handoff has no exclusive exit recipe` |
| `ref_loan_stored_into_inout_output_landed_valid` | `owned local lent to a ref formal is released while an inout argument of the same call may hold its Strings` |
| `string_local_pushed_into_field_array_landed_valid` | `Array<String> returned storage is missing its handoff` |

The first four were still admitted at `9d52ba73f`, and the fifth was
already refused at `585213e7a`.

## Registered aggregate retirement (`29089db8c`)

The caller rule needs a fresh aggregate in which the callee retires every
Array. No registered aggregate routine does that:

| Record | Arrays | Retired |
|---|---|---|
| `SelfMirRoutineBuild` | 101 | 55 |
| `SemanticAstBodyTypeBundle` | 146 | 48 |
| `AstTreeArtifact` | 30 | 8 or 12 |

So no program can run the emitted release. With the head driver, three
programs are refused on C and LLVM at storage release lifetime admission
(`program_readiness=28`): one that only imports the AST-arena owners,
one that passes a produced aggregate, and one that passes a fresh
aggregate. The `07c28508d` driver refuses them earlier, at builtin
admission. The admission advances only the DRV-2 transition stage.
Transition 7377 is therefore transition progress, not admission. The
fixed input must still refuse at its `artifact_lower_owner.pgy` callers
during final verification.

## Owner caps

The four caps raised in the range are back to their earlier values: 421,
30, 435 and 264. The inout call effects moved out of the
`Array<String>` parameter mutation policy into their own owner (cap
235). The other three files were folded.

## Copy-landed fixtures

The 15 fixtures from `bff2588a2` compile and run on native and on default
C with their declared output and exit status. Default LLVM runs 11 of
them. It refuses four because the self-host front end lands none of the
Clones that native lands:
- `exclusive_copy_landing_call_crossed`, `_same_field` and
  `_whole_result` at the `Array<String>` sharing guard;
- `exclusive_inout_repeat_shared_alias` at the return hand-off check.

LeakSanitizer is on (`use_stacks=0`), and every run leaks except the two
panics:

| Program | Default C | Default LLVM |
|---|---|---|
| `exclusive_branch_loop_return_landed_positive` | 106 B / 7 | 32 B / 1 |
| `exclusive_copy_landing_call_crossed_landed_positive` | 94 B / 6 | refused |
| `exclusive_copy_landing_same_field_landed_positive` | 127 B / 7 | refused |
| `exclusive_copy_landing_whole_result_landed_positive` | 92 B / 5 | refused |
| `exclusive_inout_repeat_shared_alias_landed_positive` | 106 B / 7 | refused |
| `exclusive_nested_copy_grown_read_landed_positive` | 88 B / 4 | 52 B / 3 |
| `exclusive_nested_copy_prefix_read_landed_positive` | 88 B / 4 | 52 B / 3 |
| `exclusive_return_after_growth_landed_positive` | 106 B / 7 | 32 B / 1 |
| `exclusive_return_loop_after_growth_landed_positive` | 72 B / 6 | 32 B / 1 |
| `exclusive_scalar_set_holder_growth_landed_positive` | 110 B / 7 | 70 B / 5 |
| `indexed_string_fresh_borrowed_element_landed_positive` | 41 B / 2 | 41 B / 2 |
| `owned_element_literal_escape_landed_positive` | 3 B / 1 | 3 B / 1 |
| `owned_element_push_escape_landed_positive` | 3 B / 1 | 3 B / 1 |
| `map_payload_clone_string_positive` | 284 B / 6 | none |
| `exclusive_scalar_set_holder_positive` | 142 B / 8 | 68 B / 4 |

The `rows[1]` forms of the two nested-copy fixtures stop at the index
check with status 134 on native, default C and default LLVM. They have
no ASan error. An aliasing bug would print the grown value instead.

`focus_recovery_root_read_clone` is outside the 15. Default LLVM refuses
it at the `Array<String>` sharing guard.

None of the three negatives re-diagnosed in `bff2588a2` can reach its
original sink check (`unproved_exclusive_sink_entry`):
- **`borrow_formal_alias_unknown_read` and `generic_default_borrowed_return`.**
  The 2026-11-08 binding rule refuses any local alias of a ref formal
  (`new_binding`) first.
  - Their default-mode forms pass the self-host analysis (`body_ok=true`).
    Native refuses them as use after move, and both direct backends
    refuse them at the sharing guard.
- **`exclusive_alias_read_shared_root`.** I tried three variants: a caller
  that hands its value over without rebinding, an uncalled routine, and
  a root read in place of the copy. They are refused at
  `aggregate_release_source_unproved`, `aggregate_release_incomplete`
  and `aggregate_release_element_borrow`.
  - Controls without the hazard are refused at the same rules, so those
    rules mask the sink check.
  - Native admits every variant.

## Leak checks

The record Array literal gate and the shared-storage copy-landing gate
now run with LeakSanitizer on. The open leaks are listed:
- record Array whose element record owns storage: 172 B / 3, on C and
  LLVM;
- source shared through a phi: 32 B / 2, on C and LLVM;
- round-trip default C member Clone: 48 B / 2.

## Validation

The source under test is the tree of `b5725bdbf`, the seven repair
commits on `de91327b6`. Two of their messages were corrected after the
run; the tree is the same. After the run only this file and the state
files changed.

- **Driver.** Test-profile build, sha256 prefix `67025a2ac10b6640`,
  installed with its machine-layer manifest.
- **Codegen bootstrap.** gen2 == gen3 (128207 lines, 1685 s).
- **Static gates.** All pass:
  - component contract (owner caps and generator drift);
  - language keyword registry;
  - SoT authority edge and registry gate (CLOSED=67, BRIDGE=11, ACTIVE=2);
  - SoT adequacy;
  - gate reachability (909 scripts, 0 undeclared).
- **Lane gates.** All 25 pass on the new driver, the five fix-first gates
  among them:
  - the record sharing guard (seven neighbours);
  - the aggregate retirement gate;
  - the copy-landing execution gate;
  - the record Array literal gate;
  - the shared-storage copy-landing gate.

  Twelve make targets pass as well, among them
  `self-host-collection-inout-effect-test-smoke`, which needs make for its
  probe directory.
- **Falsifiers.** These ran on the drivers built before the rebase.
  - The record sharing guard fails on the `a4aa10215` driver, which
    admits `default_aggregate_move_branch_use_invalid`.
  - It also fails on the first-form driver, which refuses the Option
    neighbour.
  - The aggregate retirement and copy-landing gates fail on the
    `07c28508d` driver.
- **Self-compile targets.** All pass:
  - `self-host-domain-runtime-zone-sync-test-smoke` (1139 s);
  - `self-host-preparation-contract-test-smoke` (852 s);
  - `self-host-driver-bootstrap-full-test-smoke`, whose integrated
    MIR-consumer fixpoint gives gen2 == gen3 (229400 lines, 2224 s).
- **Oracle.** `oracle_emit.sh` passes, in its own bootstrap directory:
  810003 lines of native oracle C.
- **Sweep.** 2,746 programs on default C and LLVM, compared with int9 (the
  base before the repair):
  - default C has no changed row (1468 equal);
  - default LLVM changes only the three guarded programs, from admitted to
    refused (1065 equal);
  - no row that was equal to native is lost.

An earlier run on the first-form tip failed the three targets for two
reasons in the test harness:
- the installed driver had no machine-layer manifest beside it
  (`source C machine declaration is invalid`);
- the oracle emission and the full bootstrap shared one bootstrap
  directory at the same time (`missing receipt input`).

The later runs fixed both.
