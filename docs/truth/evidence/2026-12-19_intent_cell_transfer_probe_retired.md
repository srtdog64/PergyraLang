# Unwired Intent cell transfer probe retired

Base `199a433cd`, Linux tree `/root/sess-cellxfer` (WSL, Ubuntu-C-WSL).
Native `pgy` SHA-256
`60ba450499b5af280da16db3544670262babba3359b3e75b9db0806bdeeef0b6`.
Self-host driver SHA-256
`d20d79aefe5132475d3a1af85a35405cad5442a8fdcb084d55d3842e9da45774`,
with its `pgy-self-driver.machine-layer-manifest.json` sidecar. About
twelve sessions shared the host; the load average was 9 to 13, so the
times below are not cost measurements.

## Reproduction on the base

No Makefile target, workflow or push step ran
`tests/self_hosted/parity/intent/intent_cell_transfer.py`. On the base it
stops at its first step:

```
$ python3 tests/self_hosted/parity/intent/intent_cell_transfer.py --native bin/pgy --driver bin/pgy-self-driver
subprocess.TimeoutExpired: Command '['bin/pgy', '--native-pipeline', '--emit-c', 'tests/self_hosted/parity/fixture/intent_cell_transfer_probe.pgy', '-o', '.tmp/self_hosted/intent_cell_transfer/run.by8l3j9h/intent-cell-transfer-probe.c']' timed out after 60 seconds
rc=1 elapsed=61s
```

The refusals seen on 2026-12-10 (undefined
`DirectMirScalarProgramExprLogicalRecordArrayPopulatedLiteral`, unknown
`MirIntentStepPlacementBinding` members, `let` reassignment) no longer
occur; `947b3d11c` and `aeb467054` edited the probe after them. Run alone
with no limit, the same emit printed `0 error(s), 20 warning(s)` and
wrote 35,588,957 bytes of C in 9:12 wall time, 514.46 s user time and
1,404,028 KiB peak RSS. The harness allows 60 s.

A scratch copy of the harness, given that C file through
`--seed-codegen` and no 60 s limit, printed `46 checks PASS` in 54 s.
The scratch copy is not in the tree.

## Where each probe check is run by a required gate

| probe check | required gate |
|---|---|
| copy-in and writeback through the placed slot, C and LLVM | `direct_mir_subject_clone_owner.sh` (push steps) runs `direct_mir_intent_state_writeback.pgy` on the general C and LLVM backends under ASan and LSan against native; `intent_program_execution_owner.sh` runs placed steps on native, public C, public LLVM and direct C against native LLVM and fixed lines |
| no pointer replacement: a later participant change leaves the slot alone | the writeback fixture runs `worker.Run("later", true)` after the Intent and prints `worker!!!` for the participant and `worker!!` for the slot |
| slot choice among two subject slots, other slot untouched | added to `direct_mir_subject_clone_owner.sh`: `header_success_placement_exact.pgy` and `header_success_placement_unique.pgy` |
| altered placement facts refused before emission | `intent_program_mir_refusal_owner.sh` refuses `zone-field-drift`, `zone-slot-drift`, crossed bindings and binder identity mutations with no artifact on both backends |
| Array Subject state refused by the transfer | not reachable from source: the general route refuses `intent_cell_transfer_owned_state.pgy` earlier (below) |

The probe edited the placement binding in memory after the MIR lowering
owner built it, and rebuilt the logical record fact field by field. It
also passed `header_success_observed.pgy`, which the general route
refuses at routine admission, so its PASS did not mean that the program
compiled.

## Route observations on the base

| program | native C, LLVM | public C | public LLVM | direct C, LLVM |
|---|---|---|---|---|
| `header_success_placement_exact.pgy` | `true 1 50 1` | `true 1 50 1` | `true 1 50 1` | emitted |
| `header_success_placement_unique.pgy` | `true 1 50 1` | `true 1 50 1` | `true 1 50 1` | emitted |
| `header_success_observed.pgy` | `completion 1 true 1 1` | same | refused | refused |
| `intent_cell_transfer_owned_state.pgy` | `true` | `true` | refused | refused |

The observed refusal is `direct MIR scalar CFG program routine admission
stage is invalid: stage=intent_check ordinal=3 block=-1 row=15
source=Complete`. The owned-state refusal is `direct MIR identity cell
declaration inventory is invalid`. Both are self-host generality gaps on
LLVM and direct C; this change does not touch them.

Swapping the two `HeaderZone` field rows (name and source id) in the
placement-exact MIR made direct C print `true 1 10 1`, against native's
`true 1 50 1`, so the subject clone gate's native comparison sees a
change in the slot under the placement.

## Gates on the change

| command | result | time |
|---|---|---|
| `python3 tests/repo/gate_script_reachability_smoke.py` | PASS, `scripts=944 target-reachable=878 manual=66 undeclared=0 stale=0 dual=0` | 3 s |
| `bash tests/registry/language_keyword_registry_smoke.sh` | PASS | 10 s |
| `bash tests/self_hosted/parity/direct_mir/direct_mir_subject_clone_owner.sh` | PASS; both placement fixtures print `true 1 50 1` on native, general C and general LLVM | 42 s |
| `bash tests/self_hosted/parity/intent/intent_program_execution_owner.sh` | PASS, 44 legs | 54 s |
| `bash tests/self_hosted/parity/intent/intent_program_mir_refusal_owner.sh` | PASS, 95 refusal checks | 323 s |
