# Main and CI

Owner: Claude lane, holding the GPT root lane's work since 2026-11-19
([decision](../decisions/2026-11-19_claude_takes_over_gpt_root_lane.md)).
Checked 2026-12-08 KST against `origin/main` and GitHub Actions.

| Item | Observed value |
|---|---|
| Last fully green published revision | `27d478f433d62111c2cc7e1cf2d46b4c9960d66e`: the record storage sharing guard and the review repairs on top of `de91327b6`. All 34 push jobs passed, including codegen bootstrap, self-host bootstrap, native oracle, fixed-point join and Rocq. [CI 47738466173](https://github.com/srtdog64/PergyraLang/actions/runs/47738466173) |
| This landing | The general-route destructure rows, the round-trip copy repair of the full driver self-compile, and the Platform full repairs. They passed the [local integration run](../evidence/2026-12-08_destructure_route_and_platform_full_repairs.md). Their CI result is recorded here with the next landing. |
| Scheduled platform matrix | `Platform full` has failed every week since 2026-11-16, and its Windows core job has not completed since 2026-09-14. On `de91327b6` ([run 47708028955](https://github.com/srtdog64/PergyraLang/actions/runs/47708028955)) five jobs failed. A dispatch on this branch's earlier head ([run 47871121322](https://github.com/srtdog64/PergyraLang/actions/runs/47871121322)) left the driver shards, two harness steps, the macOS runner wait and the Windows 60-minute limit; the [run record](../evidence/2026-12-08_destructure_route_and_platform_full_repairs.md) lists the repairs |
| Main checkout | `D:/PergyraLang` |
| Current V1 blocker | [Fixed DRV-2 and remaining generality](blocker.md) |
| Remaining V1 work | [Work list](../../agent_work_directives/v1_remaining_work_2026-12-05.md) |
| Gates and measurements | [Gate results](gates.md) · [Run measurements](measurements.md) |

Previous state is retained in Git. Unrelated untracked work is preserved.
