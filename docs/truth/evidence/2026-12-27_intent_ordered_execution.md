# Ordered Intent participants and calls, 2026-12-27 KST

## Verification boundary

The isolated Windows candidate extends [the guard and identity change](2026-12-27_intent_step_guard_and_participants.md)
at `aabf1304b32ebfc24d4c9317f9085864c5c63fa3` on main
`1680b0b9894de986e7c636822232603fe5e2c0a2`. The source snapshot used to
build the driver has Git tree `eddc7ddcb074d5e29b19f7b6c42332a2af077c82`.
Only the `src` subtree is compared to this snapshot.

The [raid](../../../examples/game_economy_demo/domains/raid/intents/clear_raid.pgy)
pays out through two Zone receivers in one step. The [lifecycle](../../language/34_intent_oriented_paradigm.md#L155)
and native observations determine the check and compensation order.
The candidate preserves participant and occurrence identity first, then
uses the same verified schedule for both targets.

- The parser records each unbound call in order. A result binding still needs
  exactly one call. Singleton clauses and duplicate bindings remain checked.
  The [semantic checker](../../../src/self_hosted/semantic/ast_intent_boundary_predicate_admission_owner.pgy)
  checks every member call and compensation using the expression graph and
  the Intent environment before publishing MIR. Child purposes use their
  own signature and cycle checks.
- [DIR](../../../src/self_hosted/dir/intent_action_occurrence_owner.pgy)
  resolves each declaration and receiver. The ordered step rows carry the
  original node IDs. [MIR validation](../../../src/self_hosted/mir_lower/intent_step_action_owner.pgy)
  checks each call, placement and authority against declaration identities.
  A Zone method uses its own receiver independently of the placement Zone.
- The [shared schedule](../../../src/self_hosted/compiler/intent_participant_schedule_owner.pgy)
  validates placement, authorization, invocation, restoration and writeback.
  The [CFG builder](../../../src/self_hosted/compiler/direct_mir/scalar_cfg/direct_mir_scalar_cfg_intent_routine_owner.pgy)
  owns phase order and inverse compensation order. C and LLVM project
  those operations. The unary C projection cannot represent ordered
  occurrences and defers to this shared path. No fixture, program name,
  declaration count or graph size selects the implementation.
- A read-only alias list stays borrowed during membership checks. Return
  type text retained in a call graph and authority strings retained in
  the plan are copied at the storage boundary. These copies can disappear
  when the graph stores stable declaration references with a proven lifetime
  through the final projection. No safety check was removed.

## Windows evidence

The native launcher built with `make -j1 LLVM_ENABLED=1 compiler` emitted
C for `src/self_hosted/compiler/driver/driver_bootstrap_main.pgy` using
`--native-pipeline --emit-c`. GCC built the driver with the test profile.
Its machine manifest round-tripped byte-for-byte. The gates selected the
new executable via `PGY_SELF_DRIVER_BIN`.

- [Execution](../../../tests/self_hosted/parity/intent/intent_program_execution_owner.sh)
  passed 60 comparisons on 15 programs. Public C and LLVM, direct MIR C and
  native C matched native LLVM and the explicit observations. The [relay](../../../tests/self_hosted/parity/fixture/intent_step_schedule.pgy)
  permutes three participants, two authorities and repeated calls. Actor
  and slot values agree at 134 and 423 on success, 139 and 42 after a
  failed precondition, 134759 and 4236 after a failed guard. The
  [payout](../../../tests/self_hosted/parity/fixture/intent_zone_receiver_schedule.pgy)
  leaves the unrelated Purse slot at 80 after both success and compensation.
- [Refusal](../../../tests/self_hosted/parity/intent/intent_program_mir_refusal_owner.sh)
  passed five admitted baselines on C and LLVM and 119 refusal checks.
  The separate source checks include bound calls in either order, wrong
  arity, unknown method, and Bool instead of Int in the second call or
  compensation. They require diagnostic facts and no published artifact.
  Altered MIR includes duplicate or crossed identities, action order,
  a role on the wrong type and an unauthorized slot.
- Both gates passed with the test and release driver builds. The Zone
  authority transition gate also passed on the release driver, including
  three no-artifact refusals. The DIR participant probe passed on native
  C and LLVM. The parser preparation and registry smoke checks passed.
- The release driver passed the default diagnostic position gate with eight
  imported spans, 78 invalid inputs, five native surface boundaries and
  three native-only statements. The repeated calls in `intent_decl_overlay`
  now parse. It still lacks a unique JourneyZone placement and reports
  `intent_signature_invalid` on the expedition declaration at line 41.

| Local driver | SHA-256 |
|---|---|
| GCC test | `fe3226d99e25eac2bb3e018d54c20a494d13e55f6daaba94a8b9a33e1d9bf150` |
| GCC release | `ea5cc26e873590c06d10e09bc9698fa4e0365d3f40596be67db9cdaee8a703e8` |

## Open boundaries

The two public backend requests for each complete game still fail without
an executable. The economy demo compares `Gold` to `Int` in the Purse
declaration at `domains/guild/subjects/adventurer.pgy:8`. A three-line
reproducer using `type Credit = Int` and `amount >= 0` on a Credit
parameter also fails. The Int control passes. The tavern reports
`SemanticAstInitializerTypeFacts` without a span. The first seven imports
of its main file with an empty entry point independently expose an
implicit member call arity error in `Adventurer.StateLabel`.

The ordered plan still requires an addressable participant. A constructor
passed inline as a participant fails on both targets. The Windows GCC test
profile hit stack exhaustion on the name-reuse control and three typed
fixtures, also observed on the prior driver. The release build at default
stack size passed that control and emitted verified MIR for all three.
This evidence covers a native-built self-host driver. The bootstrap fixed
point and required CI on the integrated commit remain unverified.

## Follow-up on fresh Subject participants

The previous observations describe `27983868f08fd616d69a73bead2deaa2cfc38e12`.
The following slice was tested from source subtree
`8ecbe2affe239bcfd8d6694be4e669aeee60ea4d`. A named participant and a
fresh constructor must both retain their identity for a synchronous call.

Before this change, passing the third Runner as a constructor directly to
Relay ran on native C. Native LLVM required addressable storage. Both
self-host backends refused the constructor node. The [new fixture](../../../tests/self_hosted/parity/fixture/intent_fresh_participant.pgy)
passes two constructors in one call. Each input is evaluated once, in
order (11 then 22). The result is true and the two slots retain 14 and 27.

The native LLVM call boundary reuses the [existing constructor proof](../../../src/codegen/codegen_subject_argument_policy.c).
Only a proved fresh Subject may obtain new function-frame storage here.
Existing addresses are preserved. The ordered binding still decides the
ABI of every value parameter. The [common identity checker](../../../src/self_hosted/compiler/direct_mir/direct_mir_identity_cell_call_owner.pgy)
joins the Subject state layout, the single consuming call and its exact
operand ordinal before the usual parameter and lifetime checks. Both
backends use the existing frame storage. A graph with both actuals
redirected to one constructor fails without an artifact. The test proves
refusal of that graph, without assuming which validator must run first.

The [invocation graph builder](../../../src/self_hosted/compiler/intent_call_graph_owner.pgy)
now owns the ordered calls separately from predicate expressions.
The clause expression file measures 136 lines against the existing 175
line limit in the scalar program TSV. No size limit or diagnostic gate
was relaxed.

Both main and the independent PR #26 overlay passed the 16-program
execution gate (64 comparisons) and the MIR refusal gate (six admitted
baselines, 121 refusal checks). The PR head was
`1789b3bde2e320867f4b15a573d4769d42b13b3b`. Its overlay had source
subtree `0683d8a725af87cd4fe8cfbdfeae42d55591f5e9`. The existing String
return receipts in the LLVM dispatcher remain intact. Each tree had a
fresh LLVM-enabled native build, a new complete driver C emission with
33 warnings and no errors, and a release GCC build.

On the PR overlay, the full diagnostic position, Zone authority, private
module binding, imported authority, participant pointer and enum value
ABI, DIR participant, keyword and parser preparation checks passed. The
native operator gate passed 56 runtime comparisons and 26 diagnostic
refusals. Public C and LLVM and both native targets also matched the relay
oracle when the third Runner was constructed inline. For the fresh,
schedule, Zone receiver, participant and guard examples, LLVM IR from
the source and from reimported MIR was byte-identical and assembled with
`llvm-as`.

Both complete games ran on both native targets in isolated working
directories. The respective C and LLVM standard outputs were identical
after CRLF normalization (2,544 bytes for economy and 69,037 for tavern).
The economy ended with supply and holdings of 791 and the tavern save
files were byte-identical. The public driver still reports the separate
alias and initializer failures above on both targets. The local release
tests establish neither bootstrap equality nor hosted CI completion.
