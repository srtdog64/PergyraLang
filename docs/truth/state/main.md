# Main and CI

Owner: Claude lane, holding the GPT root lane's work since 2026-11-19
([decision](../decisions/2026-11-19_claude_takes_over_gpt_root_lane.md)).
Checked 2026-12-09 KST against `origin/main` and GitHub Actions.

| Item | Observed value |
|---|---|
| Last fully green published revision | `2ea719b4457d9a1923213d0686e81b130d3db23c`: the builtin signature table seeded once and dominance from immediate dominators (DRV-2 memory round 1). All 34 push jobs passed, including codegen bootstrap, self-host bootstrap, native oracle, fixed-point join and Rocq. [CI 48249011313](https://github.com/srtdog64/PergyraLang/actions/runs/48249011313) |
| Runs since | None. Before it, `ccbd03707` and `ba1d847be` (the DRV-2 lane's round 7, [48229117424](https://github.com/srtdog64/PergyraLang/actions/runs/48229117424)) passed all 34 jobs; the docs-only `b1600a60f` and `0f3daa5b8` ran 2 jobs and skipped 13 |
| This landing | DRV-2 memory round 2: four per-lookup allocations removed (`e5aebda2a`), with its [local integration run](../evidence/2026-12-09_drv2_per_lookup_allocations.md). Its CI result is recorded here with the next landing. |
| Scheduled platform matrix | A `Platform full` dispatch on `fab843984` passed all 18 jobs, the Windows core job included ([run 48003080181](https://github.com/srtdog64/PergyraLang/actions/runs/48003080181)). It had failed every week from 2026-11-16; the [repair record](../evidence/2026-12-08_destructure_route_and_platform_full_repairs.md) lists the causes |
| Main checkout | `D:/PergyraLang` |
| Current V1 blocker | [Fixed DRV-2 and remaining generality](blocker.md) |
| Remaining V1 work | [Work list](../../agent_work_directives/v1_remaining_work_2026-12-05.md) |
| Gates and measurements | [Gate results](gates.md) · [Run measurements](measurements.md) |

Previous state is retained in Git. Unrelated untracked work is preserved.
