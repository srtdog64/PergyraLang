# Cell Clone ownership and the fixed DRV-2 Intent boundary

Observed on 2026-12-11 KST in Ubuntu-C-WSL. The clean integration source
was `7a955eb9b2910194d6e15a648390cda62ae30923`. Earlier focused probes
used the isolated source copy with the corresponding changes applied.
Logs are under `/root/pgy-final-ownership-20261211.i04U9w`.

## Executed gates

- The release installed-driver build and its bounded source C smoke passed.
  The driver SHA-256 was
  `36f15014d57fabe9c36e86391a18c8f00eb24700f309b7af22eee49d0a36125e`.
- The installed-driver cell Clone gate passed C and LLVM with leak checking
  enabled. Native stdout matched in the subject case, including a field
  overwrite and owned String returns from both exits, and in the zone
  case, including Some, None and a routine exit before reading the copied
  payload. The temporary-source and unproved aggregate-return cases
  refused before artifact publication. Copied bytes in a replaced field
  are reclaimed at frame exit. A returned String has an independent
  release recipe in the caller.
- The logical-record gate passed on both native targets after moving the
  physical ABI check to its existing owner. A real name miss remained
  absent. Verified stale receipts, an emptied index, a changed field and
  invalid declaration order stopped with their respective diagnostics.
- The component gate passed its source caps and generator checks. The
  general-match LocalRef gate passed four programs on four legs and six
  refusal controls. The legacy Option-local gate passed C/LLVM parity and
  its identity/type controls on the preceding release build.
- The Intent cell probe executed 46 checks on `cbb27c031`. It was built
  with the Pergyra codegen seed. Both native and self-host MIR producers
  fed both target projections. Plain cells preserved slot identity and
  String-bearing cells stopped before emission.

## Unchanged fixed input

The input SHA-256 was verified before and after execution:
`c5cfa16b7bf9b8185b49bc464aaf4aa9b9c7ea37389ff9f3bf863ddd351f29a6`.
Each backend ran under the established 14 GiB address-space limit and
1,800 s timeout. A separate local bootstrap used CPU during this run.

| Backend | Exit | Wall | User | Peak RSS (KiB) |
|---|---:|---:|---:|---:|
| C | 1 | 33.32 s | 29.64 s | 2,992,816 |
| LLVM | 1 | 39.58 s | 35.44 s | 2,992,568 |

Both stopped at `stage=local_refs ordinal=8890 source=CompilePergyraCArtifact`.
Both passed the earlier zone Clone and legacy Option checkpoints. The
compile refuses before full GraphPlan sealing, so the replay provides no
execution or lifetime evidence for the 15 remaining Intent routines.

The scratch `integration/.tmp/fixed-intent-admission/outcome-general.pgy`
keeps a single named Bool action outcome, its true and false continuations
and a read of both cells. Native C prints `true`, `false`, `2`, `2`.
Both general targets stop at `stage=local_refs` in `RunOne` on this small
input. Use it to verify the action-result binding before the fixed replay.

## Reached owners

The fixed input has 15 exclusive Intents with 25 `on` rows. Two steps,
one each in `CompilePergyraCArtifact` and `CompilePergyraProgram`, bind
a Bool action outcome. In both, the `IntentOutcomeBinding` and
`IntentEval(on)` carry the same result. The ordinary LocalRef producer
accepts definitions and phis, and has no definition for this pair.

The existing `MirIntentRoutinePlanFromOwners` admits each typed binding
and its action, placement, predicate, and cleanup order. Two placements
join declared identity cells. The other 23 require mixed-zone slot
layouts, as recorded in the [placement census](2026-12-11_fixed_drv2_zone_clone_and_option_local.md).
Use the existing routine plan to publish one action-result identity and
consume it through the general CFG's call, condition and cleanup paths.
The selected actor's owned state needs a move, a proved borrow, or an
independent copy at placement and writeback. The scalar transfer guard
requires this evidence for rich state. Test successful and false action
outcomes, their observable writeback, cleanup order, and absence of
artifacts when the binding or placement is missing. Apply the same
contract to the remaining mixed zones and replay both targets.
