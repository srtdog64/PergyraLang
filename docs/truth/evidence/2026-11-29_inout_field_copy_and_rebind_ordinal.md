# Inout field extraction copied; the S2 member-rebind block removed

Observed 2026-11-29 KST on main `6ec590e20` (compiler source equal to
`95c002c21`) plus this change, in WSL `Ubuntu-C-WSL` trees `/root/uf`
(native build, drivers, gates, census, sweep) and `/root/uf-boot` (codegen
bootstrap of the change). Baseline driver: a copy of `/root/ts4-drv-int2`
(test profile, `-O0`), the integrated driver of `95c002c21`. Change driver:
test profile from this source.

## What was wrong

The general C and LLVM emitters released a field moved out of an `inout`
formal into a local that still held it when the callee returned. The
caller's record kept naming that storage: a later read was a
heap-use-after-free, a second call a double free. Native and the default-C
round trip never release such a local and ran these programs clean.
Falsifiers, all ASan errors with the baseline driver on
`--mir-json-backend=c|llvm` and on the default LLVM route: the recorded one
(take, restore, take again, read in the caller); one extraction read; a
field two members down; one taken on every pass of a loop; one taken through
`let alias = pair`; one of two fields left unrestored; the same callee called
twice (double free).

Both front ends publish such an extraction as a live `member-move` row.
Native's consumer releases nothing without a privacy proof; the direct MIR
collection flow read "live, unknown elements" as owning the descriptor, also
when the root was an inout formal. Decision 2026-10-23 admits taking an inout
field only with an exact fresh replacement before a releasing `own` hand-off,
and keeps any other extraction, or one through a local alias of the inout
value, refused unless an independent copy proves it safe. Of its two answers
the copy keeps the front-end positive
`collection_field_lifetime/member_formal_restore_positive` and the programs
native runs admitted; refusing would refuse them.

S2: the owned-local lifetime owner blocked the right operand of every
non-definition operation as a local row, but a member rebind and an
identity-cell store keep the member ordinal there. A rebind of member k in
any routine blocked program-wide local row k (Main's first locals), whose
records leaked (32 bytes per backend for `direct_mir_inout_member_restore`).
The block hid the release above (S2 alone double-freed
`member_formal_restore_positive` on LLVM) and the lent-beside-inout refusal
(S2 alone refused
`function_param_flow_summary/ref_loan_stored_into_inout_output_landed_valid`
on LLVM).

## Changes

- Fact owner, self-host front end:
  `src/self_hosted/semantic/ast_collection/ast_collection_inout_field_copy_owner.pgy`.
  The collection ownership verdict names the initializer of every member
  move whose root storage is an inout formal's (the formal, or a local
  initialized from it, a member path of it or another such local), whose
  local is still live at the routine's exits and which the routine only
  reads. `ast_body_collection_ownership_stage_owner.pgy` runs the analysis
  once more with a compiler Clone planned at each and refuses
  (`collection_inout_field_copy`) if any is still named. The row becomes
  `clone` with owned elements; MIR carries the Clone site; both general
  routes copy it and release the copy.
  - Not copied: a restored extraction; a field taken from a record the
    routine owns; a local the routine grows in place (a collection receipt
    names it) or gives to a record constructor. The last two are the
    canonical compiler's pattern (move the fields out, grow them, rebuild
    the record). A first version copied those too, which added a deep copy
    of whole DIR and expression-row arrays on every append.
- Last consumer, direct MIR (both general routes):
  `direct_mir_scalar_program_owned_collection_definition_owner.pgy` refuses
  a live member move rooted at an inout formal, read directly or through its
  materialized local ("field moved out of an inout formal is still in its
  local at the exit"), instead of releasing it. Native MIR still carries
  that row and is now refused on `--mir-json-backend`. The cleanup fact
  gate's forged uncopied member alias is refused by this guard before the
  older alias guard; that gate now expects this message.
- S2: `owned_local_lifetime_owner.pgy` skips the right operand of a member
  rebind and of an identity-cell store when it blocks local rows (the held
  patch). `owned_local_call_carriage_owner.pgy`: a released local lent to a
  ref formal beside an inout argument is still refused when that argument
  leaves the routine (a formal of the caller, a transferred local, any other
  operand); when every such argument is a value local of the calling routine
  the lent local is withheld (left unreleased), which is what the block did
  for `ref_loan_stored_into_inout_output_landed_valid`.
- Gates, self-host gates shard of `scripts/ci_push_linux_steps.sh`:
  `tests/self_hosted/parity/ownership/inout_field_copy_owner.sh` (fixtures
  `tests/self_hosted/fixtures/inout_field_copy/`) and the cleanup release
  cause `rebind-member-ordinal`.

## Results

Falsifiers through `--mir-json-backend=c|llvm` (ASan; LLVM IR at `-O0`;
LeakSanitizer with stack and register roots off), bytes leaked, baseline ->
change. Every run printed the native output; native and the default-C round
trip ran each one clean with both drivers.

| Program | Baseline | Change |
|---|---|---|
| recorded falsifier (take, restore, take again, read) | use-after-free | clean, 0 |
| one extraction read; two members down; per loop pass; through `let alias = pair` | use-after-free | clean, 0 |
| one of two fields restored | use-after-free | clean, 0 |
| the callee called twice | double free | clean, 0 |
| `member_formal_restore_positive` | clean, 0 (record blocked) | clean, 0 |
| restore only | clean, 32 | clean, 0 |
| `direct_mir_inout_member_restore` (S2) | clean, 32 | clean, 0 |
| `ref_loan_stored_into_inout_output_landed_valid` | clean, 34 | clean, 34 |
| by-value root (open by-value record cause) | clean, 32 | clean, 32 |
| `own` root, local root, grown `var` alias | clean, 0 | clean, 0 |

Default routes (`bin/pgy --emit-c|--emit-llvm`): `direct_mir_inout_member_restore`
LLVM 32 -> 0 bytes, C 32 -> 32 (default C sends it through the MIR -> AST
round trip, which releases nothing; open cause of 2026-11-28).
`member_formal_restore_positive` default C 32 -> 73: the round trip now
makes the copy and, as for every allocation there, does not release it.

Gates with the change driver: `inout_field_copy_owner.sh` PASS (5 copied,
2 neighbours, native MIR refused on both routes); with the baseline driver
it fails at its first fixture that differs: `restored_released` (41 bytes
leaked on C, the S2 block), and with the first commit's fixture names at
`taken_again_kept` (heap-use-after-free on C).
`selfhost_cleanup_release_owner.sh rebind-member-ordinal` PASS (3 released,
2 kept); baseline FAIL (`inout_member_restore_released`: 64 bytes leaked on
C). Existing gates PASS:
the four other cleanup release causes, `direct_mir_inout_member_restore_owner.sh`,
`direct_mir_array_string_cleanup_fact_owner.sh` (120 s; one earlier run under
load 26 stopped at its own 120 s native compile of
`scalar_local_declaration_identity_probe.pgy`), `selfhost_compiler_clone_carriage_owner.sh`,
`make self-host-collection-inout-effect-test-smoke` (1,000 s).

Canonical compiler: the DRV-2 MIR of the baseline driver
(`--pressure-owned-full-fixpoint`, 3,748 s, 4.4 GiB peak) has seven live
member moves rooted at an inout formal, all of the grow-and-rebuild kind
(`SelfDirGraphInventoryAppendNode` 2, `...AppendEdge` 3,
`DirectMirScalarCfgProgramAppendIntLiteralExpression` 2). Probes importing
those owners: the first version copied them (5 Clone sites in the DIR
probe); the change's MIR of both probes is byte-identical to the baseline's.
Over the sweep list and the 868 lifetime fixtures (3,614 programs), the
baseline driver's MIR holds one inout member move live at exit,
`member_formal_restore_positive`.

Sweep of 2,746 programs against `/root/sweep/int2_*.tsv`: C 0 changed rows
(1,419 equal, 88 admitted, 1,239 refused); LLVM 1 changed row, gained:
`function_param_flow_summary/formal_string_store_landing_map_array_set_valid`
refused -> equal (its lent `source` is withheld beside two local inout
outputs; ASan clean, 26 bytes leaked).

Leak census, method of 2026-11-28 (the sweep list plus the 868 lifetime
fixtures, 3,614 programs; default self-host legs; ASan without leak
detection, then LeakSanitizer with stack and register roots off), baseline
-> change:

| Leg | Admitted | Leaking | ASan error | Leak -> clean | Leak smaller | Leak larger | New leak | New error |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| `sc` (default C) | 1,831 -> 1,831 | 1,073 -> 1,073 | 10 -> 10 | 0 | 0 | 1 | 0 | 0 |
| `sl` (default LLVM) | 1,244 -> 1,245 | 398 -> 395 | 4 -> 4 | 4 | 6 | 0 | 0 | 0 |

The ASan errors are the same programs on both drivers (integer-overflow and
divide panics, two deep recursions, one run timeout). Larger: the
`member_formal_restore_positive` copy on the default-C round trip (above).
Leak to clean on LLVM: `backend_compare/ref_formal_value_argument`,
`array_field_detach_partial_branch_own_invalid`,
`collection_field_lifetime/exclusive_inout_alias_restore_positive`,
`focus_recovery_manual_writeback_control`; smaller on LLVM: six programs
(for example `aggregate_owned_statement_store_adapter_positive` 37 -> 5).
Gained on LLVM: `formal_string_store_landing_map_array_set_valid`.

Other checks on the change (the bootstrap tree differs from the final one
only by a comment in the direct MIR consumer, which is outside the
bootstrap's sources): codegen bootstrap in a fresh tree, rc 0 (1,809 s),
gen2 == gen3 (126,933 lines; the baseline's is 126,805), SELF-HOSTING OK;
native oracle emission of the driver source rc 0 (549 s); component
contract (line caps, generator
drift), language keyword registry with the regenerated word inventory, SoT
edge and adequacy (Rocq skip declared), gate reachability PASS.
