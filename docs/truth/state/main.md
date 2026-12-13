# Main and CI

Owner: Claude lane, holding the GPT root lane's work since 2026-11-19
([decision](../decisions/2026-11-19_claude_takes_over_gpt_root_lane.md)).
Checked 2026-12-13 KST against `origin/main` and GitHub Actions.

| Item | Observed value |
|---|---|
| Last fully green published revision | `3e6b21d3f2705bea17c1f25443ff3a9d715eb307`: the four parallel optimization lanes, round 12 and four integration fixes, 104 commits above `a2a5165df` ([lanes](../evidence/2026-12-13_selfhost_compile_parallel_lanes.md), [timing](../evidence/2026-12-13_selfhost_compile_integrated_timing.md)). All 34 push jobs passed with none skipped, including codegen bootstrap, self-host bootstrap, native oracle, fixed-point join and Rocq. [CI 49068065977](https://github.com/srtdog64/PergyraLang/actions/runs/49068065977) |
| Runs since | None |
| Local candidate | `0bb3d060e` on branch `list-ge`: routine-local `List<Int>` and `List<String>` values on the general route. `make ci-push-linux` all, both bootstrap fixpoints and the sweep passed locally ([record](../evidence/2026-12-13_list_general_emitter.md)); pushed together with this record, CI not yet observed |
| Scheduled platform matrix | A `Platform full` dispatch on `fab843984` passed all 18 jobs, the Windows core job included ([run 48003080181](https://github.com/srtdog64/PergyraLang/actions/runs/48003080181)). It had failed every week from 2026-11-16; the [repair record](../evidence/2026-12-08_destructure_route_and_platform_full_repairs.md) lists the causes |
| Working checkout | `C:/Users/user/pgy-wt/sa-opt`, branch `list-ge` |
| Current V1 blocker | [Fixed DRV-2 and remaining generality](blocker.md) |
| Remaining V1 work | [Work list](../../agent_work_directives/v1_remaining_work_2026-12-05.md) |
| Gates and measurements | [Gate results](gates.md) · [Run measurements](measurements.md) |

Previous state is retained in Git. Unrelated untracked work is preserved.
