# Array releases judged by shared storage · 2026-12-22 KST

The fixed DRV-2 input (`9d809a10…`) stopped at readiness 28 (Array storage
release) on both general targets. A scratch census logged 33 refused sites:
29 record arguments passed to a retiring formal and 4 fields moved out of
an `inout` record. The release owner followed one name through its uses and
accepted a record only when it was a single-use fresh literal. This change
replaces that walk with one judgement on what shares the storage. Tree:
WSL `/root/d26`, `8d9ae4692` on `0ccae4179`.
[Directive](../../agent_work_directives/drv2_array_storage_release_2026-12-19.md)

## Change

- `direct_mir_storage_share_graph_owner.pgy` (new) keeps the classes of
  values that may hold one backing, with their fields and elements.
- `direct_mir_storage_share_program_owner.pgy` (new) decides which types
  carry storage and in which order routines are read: callees first, the
  members of a call cycle together.
- `direct_mir_storage_share_routine_owner.pgy` (new) reads one routine once
  and gives each expression kind its effect. A kind it does not know makes
  its operands and its result unknown.
- `direct_mir_storage_release_judgement_owner.pgy` (new) answers for one
  release. The freed backings must be known and distinct, nothing that may
  name them is read later on any path, no element or payload leads to them,
  and a formal that leads there is `own`, a record moved in by value, or an
  `inout` record whose field was given `[]` before the release.
- `direct_mir_array_storage_release_lifetime_owner.pgy` keeps its entry
  points and calls the judgement. Its binding, member, escape and
  propagation walks are deleted, and so is the fresh-aggregate rule of
  `direct_mir_array_storage_aggregate_argument_owner.pgy`.

An empty Array literal has no backing on either backend. The first version
of the rule refused 68 sites of the fixed input: it treated the Clone of an
empty literal as unknown storage, and a `Result` without a named error type
as an unknown carrier. Both are now read as what they are.

## Expectations that changed

- Both programs of `direct_mir_aggregate_storage_retirement_owner.sh` were
  refused and are safe: the caller never reads the record after the call.
  They import the AST-arena owner, and a program that does so is still
  refused later, by the owned-local lifetime. The gate now runs both shapes
  on a small record.
- `public_array_drop.sh` refused two forged MIR inputs that free nothing
  twice and read nothing freed: an unread holder of the record, and an
  operand read before the release in the same statement. Both now run. Two
  unsafe inputs join the refusals: a holder read after the release, and one
  Array forged into both freed fields.

## Cost

A record handed to a releasing routine leaves its caller's scope-exit
cleanup whole. The Arrays the callee does not free leak, once per call. So
does the record on a path that never reaches the call. The HEAD driver
refuses these programs at readiness 28.

## Fixed DRV-2

14 GiB address-space limit, 1,800 s per process, one run each, C and LLVM
side by side, nothing else running.

| Driver | Target | Wall time | User time | Peak RSS (KiB) | Outcome |
|---|---|---:|---:|---:|---|
| `51401d60` (`8d9ae4692`) | C | 1:57.57 | 112.02 | 4,174,620 | Owned-local lifetime, cell Clone loan |
| `51401d60` (`8d9ae4692`) | LLVM | 1:57.01 | 111.36 | 4,174,280 | Owned-local lifetime, cell Clone loan |

An instrumented driver that logs and goes on counts 0 refused releases on
the input, 446,556 value nodes and 390,224 sharing edges, and spends about
4 s in the whole readiness-28 check. The walks it replaces took about 28 s
([release paths](2026-12-19_readiness28_release_paths.md)). The new driver
goes further than the [previous pair](2026-12-22_kept_record_string_results.md#fixed-drv-2),
so the totals of the two do not compare.

## Next refusals

A scratch driver with a drafted cell Clone rule and a drafted rule for
replacing an `own` formal logged the refusals of the owned-local lifetime
and went on. It reached these on the C target, in this order:

- 16 results that take storage another owner already holds. Three are the
  AST graph rows and termination facts; 13 are routines that copy a scalar
  program fact into itself to seal it.
- 1 returned record without a complete retirement proof
  (`MirExpressionGraphSequenceAppendParserBridge`).
- 183 collection field writes: 75 without an exclusive returned owner, 70
  with a competing use, 38 without a grounded owner. Twenty routines own
  them, and four own 72: `SelfMirIntentExecutionPlanAppend`,
  `SelfMirAppendCfg`, `SelfMirCfgAddInstruction`, `SelfMirAppendRoutine`.
- 1 local lent to a `ref` formal while the result may hold it, 1 member
  path mutation of shared storage, and 2 `inout` field replacements.
- An `Array<String>` return handoff without an exclusive exit recipe,
  where the scratch driver stopped. Refusals behind it are not counted.

The cell Clone loans come first and are not in the list: the drafted rule
admits all of them.

The same probes found a defect that is older than this change and is not
fixed by it. When storage is built into a record and that record is handed
to an `own` formal, pushed into an `inout` Array or stored in one, the
general route still frees the storage at the exit of the routine that built
it, on C and LLVM. A driver of 2026-12-10 does the same.

## Gates

- `direct_mir_aggregate_storage_retirement_owner.sh`: 11 programs run under
  ASan on C and LLVM, 8 of them with leak detection. 13 unsafe programs are
  refused at readiness 28 with the published file left as it was. Among
  them: a field read after the release, a copy of the record kept past it,
  a second release, a release repeated by a loop, a record taken out of an
  Array, a callee that reads another argument sharing the storage, and an
  `inout` field still named by a local or by another field.
- `public_array_drop.sh`: all stages pass. Seven issued and two forged MIR
  inputs run, and nine unsafe ones are refused.
- Sixteen more scratch programs hide the freed storage in an Option, a
  class, a Slice, another record's field, an `inout` record or Array, a loop
  local, a `for` binding or a callee's result. Fourteen are refused at
  readiness 28. The two safe ones run on C and LLVM with no ASan error. A
  HashMap holding records, an Array of records as an `own` formal and a call
  inside `defer` stop at other refusals and do not reach this rule.

## Integration

Battery on `8d9ae4692`, the CI shards side by side, each in its own tree. This
machine has no Rocq (`PGY_ALLOW_MISSING_COQ=1`) and no OpenSSL headers.

- Passed: codegen bootstrap gen2 == gen3, driver bootstrap gen2 == gen3
  (247,718 lines), domain runtime zone sync, the preparation contract, the
  seed step targets, the self-host shard (16 steps), the Platform driver
  shard on C and LLVM, and the ownership, runtime, scalar widening and
  record field Array ABI gates run next to them. The two changed gates also
  passed under `-std=gnu2x`.
- Three core steps (5, 48 and 51 of 118) and one gates step (7 of 53) failed
  in the battery. Step 5 saw `/usr/bin/wslpath` on the PATH and read the
  tree as a Windows path. The other three hit their own time limits (60 s,
  300 s and the step limit) with ten jobs running. The bootstrap policy
  corpus looked for its seed driver in a tree that does not build one. Each
  of the five passed when run alone on the same commit.
- Sweep of 2,746 programs against the `dccc2b0a4` driver: C 2,033
  native-admitted, 1,551 equal, 3 wrong, 93 refused on both; LLVM 1,298
  equal, 354 refused on both. No program changed.
- Platform `ci-linux` stopped at step 5, the `wslpath` step above, and at
  `slot_security.o`, which needs the OpenSSL headers.
