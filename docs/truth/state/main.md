# Main and CI

Owner: Claude lane, holding the GPT root lane's work since 2026-11-19
([decision](../decisions/2026-11-19_claude_takes_over_gpt_root_lane.md)).
Checked 2026-12-19 KST against `origin/main` and GitHub Actions.

| Item | Observed value |
|---|---|
| Last fully green published revision | `08797a87c`: member-path copy permutations on both direct routes. All 34 push jobs passed with none skipped. [CI 50430996612](https://github.com/srtdog64/PergyraLang/actions/runs/50430996612) |
| Runs since | Not yet observed for this landing |
| This landing | Readiness-28 release paths ([record](../evidence/2026-12-19_readiness28_release_paths.md)) and the four-leg backend fuzz ([record](../evidence/2026-12-19_four_leg_backend_fuzz.md)), after their [local integration](gates.md) |
| Scheduled platform matrix | A `Platform full` dispatch on `451511dbb` passed all 18 jobs ([run 49455238825](https://github.com/srtdog64/PergyraLang/actions/runs/49455238825)). The run before it, on `23ac5bfa9`, failed the size gate and the List shadow gate ([49218719404](https://github.com/srtdog64/PergyraLang/actions/runs/49218719404)) |
| Working checkout | `D:/PergyraLang`, branch `main` |
| Current V1 blocker | [Fixed DRV-2 and remaining generality](blocker.md) |
| Remaining V1 work | [Work list](../../agent_work_directives/v1_remaining_work_2026-12-05.md) |
| Gates and measurements | [Gate results](gates.md) · [Run measurements](measurements.md) |

Previous state is retained in Git. Unrelated untracked work is preserved.
