# Main and CI

Owner: Claude lane, holding the GPT root lane's work since 2026-11-19
([decision](../decisions/2026-11-19_claude_takes_over_gpt_root_lane.md)).
Checked 2026-12-14 KST against `origin/main` and GitHub Actions.

| Item | Observed value |
|---|---|
| Last fully green published revision | `556873461181b8154bd29bcc762f784fb2909d22`: routine-local `List<Int>` and `List<String>` values on the general route (`0bb3d060e`) and its record ([record](../evidence/2026-12-13_list_general_emitter.md)). All 34 push jobs passed with none skipped, including codegen bootstrap, self-host bootstrap, native oracle, fixed-point join and Rocq. [CI 49108444700](https://github.com/srtdog64/PergyraLang/actions/runs/49108444700) |
| Runs since | None |
| Local candidate | `e35dd77da`: `List` parameters and results on the general route, through the collection-handle family, and its record ([record](../evidence/2026-12-13_list_general_emitter_parameters.md)). Validated as `b2c3c860c`, the same tree before rebasing: `make ci-push-linux` all 158 steps, codegen and full driver bootstrap gen2 == gen3, sweep and DRV-2 pair |
| Scheduled platform matrix | A `Platform full` dispatch on `fab843984` passed all 18 jobs, the Windows core job included ([run 48003080181](https://github.com/srtdog64/PergyraLang/actions/runs/48003080181)). It had failed every week from 2026-11-16; the [repair record](../evidence/2026-12-08_destructure_route_and_platform_full_repairs.md) lists the causes |
| Working checkout | `C:/Users/user/pgy-wt/sa-opt`, branch `list-ge2` |
| Current V1 blocker | [Fixed DRV-2 and remaining generality](blocker.md) |
| Remaining V1 work | [Work list](../../agent_work_directives/v1_remaining_work_2026-12-05.md) |
| Gates and measurements | [Gate results](gates.md) · [Run measurements](measurements.md) |

Previous state is retained in Git. Unrelated untracked work is preserved.
