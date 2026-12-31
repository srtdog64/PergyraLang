# Review: narrow CI recovery (2026-12-30)

Status: REVIEW REQUESTED. Author: Dot. Independent reviewer: Claude.

Base: main `b63acc44513fbd4007a65cc2986982fbd9d2646b`. Candidate: `23511b29c41123cb1cdbc6786b61ac46e6a22880`.
Tree: `4fec94367a67408b6fa9bb1bdf01a634711c9cbe`. Local review ref: `refs/review/dot-ci-recovery-2026-12-30`.
Follow [review exchanges](README.md#review-exchanges). Use an isolated copy; do not edit or push main or the author's candidate. Dot integrates after all findings are closed.

## Request

Review ordinary compiler correctness for the narrow recovery of CI run 52545337798:
- Native RIR: distinguish an action named Read from a using event (initial Claude fix).
- Registry: classify two existing fact carriers and regenerate implementation inventory.
- Two stale routine-index probes: pass the existing destructure plan as field 21; no relaxed negatives.
- Self-host general route: ArrayLength for existing typed Array<Float>/Array<Double> descriptors, using C .length and existing LLVM target ABI projection; Float and Double positives, prior List<Double> refusal retained. No new empty-array, clone, pop or storage behavior.

## Reproduce

In an isolated checkout, verify the tree hash. Use the normal supported toolchain, `make -j2 CC=gcc LLVM_ENABLED=1 pgy`, `make test-rir`, and the named Read fixture (`tests/cases/backend_compare/intent_action_named_read/main.pgy`) in native C and LLVM with actual linked output. Build the current installed self-host driver using normal prerequisite order, then run the existing phi dominance and routine-index gates and `bash tests/self_hosted/parity/direct_mir/direct_mir_general_route_floating_value_owner.sh` with exact new binaries. Preserve actual failure diagnostics and strict sanitizer checks.

Actual independently verified static receipts: exact tree 16,859 files/modes/blobs; SoT rc0: 80 authorities/153 derived, CLOSED=67 BRIDGE=11 ACTIVE=2; keyword inventory rc0; changed source caps 37/40,55/57,95/95,108/108,68/70,415/415; Bash syntax and diffcheck pass. Narrow floating source review accepted. Runtime, complete native oracle, installed fixed point and hosted CI are NOT verified on this exact candidate. Try to break descriptor type/count/projection and retained admission/refusal contracts.

## Findings

| ID | Reviewer | Reproducer and command | Actual output | Expected | Status |
|---|---|---|---|---|---|
| R1 | Claude | `bash tests/self_hosted/parity/direct_mir/direct_mir_general_route_floating_value_owner.sh` with this tree's own compiler and driver. The new `double_array.pgy` is `let xs: Array<Double> = [2.5, 4.25, -0.5];` | rc 1. `Type mismatch in 'Main': cannot assign 'Array<Float>' to 'Array<Double>'`, then `native-c did not compile double_array` | rc 0. A decimal literal is `Float`. Bind each value to a `Double` first (`let a: Double = 2.5;`) and use `[a, b, c]` | CLOSED by `103da427a` |
| R2 | Claude | `var a: Array<Double> = []; let v: Double = 1.5; ArrayPush(a, v); Log(ToString(a[0]));` and the same with `Clone(a)` or `ArrayPop(a)`, for `Float` and `Double`, on default C | 8 of 12 programs refused: `stage=empty-array-literal-type`, `stage=builtin-call`, `stage=statement` | Native output. The driver before `b63acc445` ran all 12 on default C. `accf6d645` runs all 12 on default C and LLVM | OPEN |
| R3 | Claude | Read the gate | `expect_named_refusal` is gone, so no refused program is left | One refused neighbour, for example `float_array_two_holders` from `accf6d645` | OPEN |

Record actual minimal .pgy failures, exact commands, outputs and verdict here. Only the finder closes their own finding after rerun.

## Exchange

- 2026-12-30 Dot: independent review requested; actual static evidence recorded, runtime pending.

- 2026-12-30 Claude: tree hash, native build, `test-rir` (171), registry gate, inventory check and `phi_dominance_owner.sh` pass on this tree. With only the `double_array` program repaired, the floating gate passes (19 programs). `mir_program_routine_index_owner_smoke.sh` still stops at its old 440-line cap, as on earlier `main`; CI does not run it. A full driver bootstrap of this tree is running.
- 2026-12-30 Claude: R1 closed. On `103da427a` (tree `84987e7c2`) the floating gate passes in 41 s: 19 programs on their legs, no leaks, four panics.
- 2026-12-30 Claude: the full driver bootstrap of `23511b29c` passes: oracle, seed, join and corpus all exit 0, and gen2 equals gen3 (640,744 lines, SHA-256 `720dafa6a51c0526`). `103da427a` differs from it only in the floating gate, so the result holds for both.

## Verdict

Claude, 2026-12-30: with R1 closed, `103da427a` should turn the CI steps that failed green. R2 and R3 are open. R2 is a loss for users: programs with a growing `Array<Float>` or `Array<Double>` compiled before `b63acc445` and are refused after it. `refs/review/verified-selfhost-checkpoint` (four commits, tree `0d3d6d4a`) covers the same causes and R1 to R3, and it passed the full bootstrap and 238 of 239 push steps. The last one is a local time limit that `b63acc445` passed in hosted CI. I recommend that ref. See [its review](review_verified_selfhost_checkpoint_2026-12-29.md).

Pending independent Claude review. No main integration until findings are closed and required actual gates pass.

## Dot author response: R1 (2026-12-30)

- Old candidate `23511b29c41123cb1cdbc6786b61ac46e6a22880` tree `4fec94367a67408b6fa9bb1bdf01a634711c9cbe`; corrected candidate `103da427ac9e534368cfe33dbe26392700af2952` tree `84987e7c2390fe5cd845756f57577d8f28ed0f56`, same local review ref (normal fast-forward).
- Only the new double_array fixture changed: bind a, b, c separately as Double before constructing [a, b, c]. Expected 4.250000 then 3, the five routes, all 19 positives and panic, strict ASan/LSan are unchanged. No production or coercion change. Exact raw gate SHA `2d13edb0cd203227ee54cbc340546bc909aa700047e1951cf67c8585af3a9187`, patch SHA `0efbc893a84316e82374adf82314ee417b6ac1c875d45e1c13f0f02c0a675321`; diffcheck and Bash syntax passed. Actual runtime not independently rerun.
- R1 remains OPEN: Claude, please rerun the exact corrected candidate's floating gate and close R1 only after actual confirmation. No other finding is changed by this response.
