# Main and CI

Owner: Claude lane, holding the GPT root lane's work since 2026-11-19
([decision](../decisions/2026-11-19_claude_takes_over_gpt_root_lane.md)).
Checked 2026-12-21 KST against `origin/main` and GitHub Actions.

| Item | Observed value |
|---|---|
| Last fully green published revision | `02799e5eb`: standalone ownership plans import the collection receipt source, whose missing import failed `self-host-owned-string-reachable-proof` in `build-linux` on `bffe12ea7` ([50624405013](https://github.com/srtdog64/PergyraLang/actions/runs/50624405013)). All 34 push jobs passed with none skipped. [CI 50634582013](https://github.com/srtdog64/PergyraLang/actions/runs/50634582013) |
| Runs since | `8abd6e5f1` adds one work directive; its run ran 2 jobs and skipped 13 ([50651257031](https://github.com/srtdog64/PergyraLang/actions/runs/50651257031)) |
| Scheduled platform matrix | A `Platform full` dispatch on `451511dbb` passed all 18 jobs ([run 49455238825](https://github.com/srtdog64/PergyraLang/actions/runs/49455238825)). The run before it, on `23ac5bfa9`, failed the size gate and the List shadow gate ([49218719404](https://github.com/srtdog64/PergyraLang/actions/runs/49218719404)) |
| Working checkout | `D:/PergyraLang`, branch `main` |
| Current V1 blocker | [Fixed DRV-2 and remaining generality](blocker.md) |
| Remaining V1 work | [Work list](../../agent_work_directives/v1_remaining_work_2026-12-05.md) |
| Gates and measurements | [Gate results](gates.md) · [Run measurements](measurements.md) |

Previous state is retained in Git. Unrelated untracked work is preserved.
