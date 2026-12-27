# Intent step guards and participant identity, 2026-12-27 KST

## Scope

The Windows candidate starts at `1680b0b9894de986e7c636822232603fe5e2c0a2`.
The tree before adding this record was `b4644ee7c2addd1e4e1341e682e19496f6bd81cb`.
The [tavern](../../../examples/dnd_tavern_campaign/intents/campaign_intents.pgy)
checks affinity after toasting. The [raid](../../../examples/game_economy_demo/domains/raid/intents/clear_raid.pgy)
names several actors and a separate zone. The tests isolate those contracts
without changing either game.

[Intent lifecycle](../../language/34_intent_oriented_paradigm.md#L155)
orders the action before guard, expect and post. Predicates must be Bool
(line 203). The [native checker](../../../src/semantic/type_checker/type_checker_intent_step_sequence.c#L377)
checks the guard before introducing the current result. These are distinct
orders. A guard can observe the updated actor but cannot refer to the
current action result. The self-host semantic checker enforces both type
and scope. The [common CFG](../../../src/self_hosted/compiler/direct_mir/scalar_cfg/direct_mir_scalar_cfg_intent_routine_owner.pgy)
takes the guard occurrence from the verified phase plan after the call,
writeback and any child verdict. It uses the same typed graph check and
failure blocks as expect and post. The C and LLVM emitters are unchanged.

The [native participant rule](../../../src/semantic/type_checker/type_checker_intent_participants.c#L44)
requires each who entry to name a subject. The self-host DIR producer and
validator now read the resolved declaration index for each alias. A zone
can supply the placement through using. It cannot occupy a who entry.
The parser checks explicit singleton clauses before assignment, including
the two transfer spellings. Step defaults can still be overridden.

## Windows observations

The native launcher came from `make -j1 LLVM_ENABLED=1 compiler`.
It emitted C for `src/self_hosted/compiler/driver/driver_bootstrap_main.pgy`
with `--native-pipeline --emit-c` (0 errors, 33 warnings). GCC compiled
this oracle with the emitted-C test profile. The machine manifest round
trip was byte-identical. Tests selected this driver with `PGY_SELF_DRIVER_BIN`.

| Artifact | SHA-256 |
|---|---|
| Native launcher | `85f74dd4b075c1b061f66f9b301b70faee4f58ff2ad21c0596cf1fea824b65f5` |
| Oracle executable | `8bb9be437f65e01a9a3bf504b948b658f74ef3f53f628ee7acded2e1c97ef242` |
| Guard stdout after CR removal | `eb0715b818237a54fb686f3b58141df9c7033293b0c35634bea0d9114d878ae0` |

- [Execution](../../../tests/self_hosted/parity/intent/intent_program_execution_owner.sh)
  passed 48 comparisons for 12 programs. The [guard fixture](../../../tests/self_hosted/parity/fixture/intent_guard_order.pgy)
  matched the expected output on native C and LLVM, public C and LLVM,
  and direct MIR C. Each visit raised affinity exactly once. The four
  results were success, `guard:toast`, `expect:toast` and `post:toast`.
- [Refusal](../../../tests/self_hosted/parity/intent/intent_program_mir_refusal_owner.sh)
  admitted four MIR baselines on both backends and passed 101 refusal
  checks. Duplicate guard failed phase cardinality. A non-Bool graph
  and the expect result transplanted into guard failed at `intent_check`.
  Each backend returned 1 without publishing an artifact.
- [Participant and source checks](../../../tests/self_hosted/parity/intent/intent_step_participants.py)
  covered explicit, reordered, inferred, default and overridden aliases.
  Eight duplicate spellings reported the second clause location. Three
  zone-as-actor inputs, a numeric guard and early use of the result were
  refused by verified MIR production, both source emitters and native C
  and LLVM. The DIR participant probe passed on native C and LLVM.
- The parser preparation and language keyword registry gates passed.

## Remaining boundaries

The two-actor test observes both placements on native C and LLVM. The
general emitter still refuses that execution after preserving ordered MIR
aliases. It needs one resolved placement per actor and ordered writeback.
Repeated actions need an ordered occurrence list through the parser,
semantic transitions, DIR and MIR, including outcome and compensation
semantics. Neither guard was relaxed.

Public `--backend=c` and `--backend=llvm` with `--opt=dev` on both game
entry points returned 1 with `surface_not_covered` and no executable.
The first unsupported occurrence is the second on clause in
`domains/raid/intents/clear_raid.pgy:52:9` for game_economy_demo and
`intents/campaign_intents.pgy:12:9` for dnd_tavern_campaign.

The default C route can still use the AST projection. Bootstrap fixed
point, installed-driver receipts and remote CI remain unverified.
