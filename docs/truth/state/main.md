# Main and CI

Owner: Claude lane, holding the GPT root lane's work since 2026-11-19
([decision](../decisions/2026-11-19_claude_takes_over_gpt_root_lane.md)).
Checked 2026-12-07 KST against `origin/main` and GitHub Actions.

| Item | Observed value |
|---|---|
| Last fully green published revision | `de91327b602c8df3a1debcf1fb0b2d644466f647`: the `diagnostic.catalog` closure, the V1 distance census, the V1 work list and their integration record. All 34 jobs passed, including bootstrap, installed driver, native oracle, fixed-point join and Rocq. [CI 47555482572](https://github.com/srtdog64/PergyraLang/actions/runs/47555482572) |
| Published on top of it | The record storage sharing guard and the review repairs (work list L2). They passed the [local integration run](../evidence/2026-12-06_record_sharing_guard_and_review_repairs.md). Their CI result is recorded here with the next landing. |
| Scheduled platform matrix | `Platform full` has failed every week since 2026-11-16. On `de91327b6` ([run 47708028955](https://github.com/srtdog64/PergyraLang/actions/runs/47708028955)) five jobs failed: driver rung2 `valid_array_builtins` on Linux, macOS and Windows, and the function-parameter flow, example, include-size, fuzz parity and campaign targets |
| Main checkout | `D:/PergyraLang` |
| Current V1 blocker | [Fixed DRV-2 and remaining generality](blocker.md) |
| Remaining V1 work | [Work list](../../agent_work_directives/v1_remaining_work_2026-12-05.md) |
| Gates and measurements | [Gate results](gates.md) · [Run measurements](measurements.md) |

Previous state is retained in Git. Unrelated untracked work is preserved.
