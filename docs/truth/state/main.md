# Main and CI

Owner: Claude lane, holding the GPT root lane's work since 2026-11-19
([decision](../decisions/2026-11-19_claude_takes_over_gpt_root_lane.md)).
Checked 2026-12-15 KST against `origin/main` and GitHub Actions.

| Item | Observed value |
|---|---|
| Last fully green published revision | `29515aa75` and its five commits on `6d6d5d884`: the general route releases Array<Int> Clones and records lent to readers, the ownership cleanup stress gate joins push CI, and records whose readers observe an Array<String> field, walk a field or read a String field are released ([record](../evidence/2026-12-15_observed_record_and_clone_release.md)). All 34 push jobs passed with none skipped, including codegen bootstrap, self-host bootstrap, native oracle, fixed-point join and Rocq. [CI 49496291113](https://github.com/srtdog64/PergyraLang/actions/runs/49496291113) |
| Runs since | `b0eb09d99` adds a read-only audit of the default C record hand-off leak (docs only) |
| Local candidate | None |
| Scheduled platform matrix | A `Platform full` dispatch on `451511dbb` passed all 18 jobs ([run 49455238825](https://github.com/srtdog64/PergyraLang/actions/runs/49455238825)). The run before it, on `23ac5bfa9`, failed the size gate and the List shadow gate ([49218719404](https://github.com/srtdog64/PergyraLang/actions/runs/49218719404)) |
| Working checkout | `C:/Users/user/pgy-wt/uw`, branch `user-rocq-sr` |
| Current V1 blocker | [Fixed DRV-2 and remaining generality](blocker.md) |
| Remaining V1 work | [Work list](../../agent_work_directives/v1_remaining_work_2026-12-05.md) |
| Gates and measurements | [Gate results](gates.md) · [Run measurements](measurements.md) |

Previous state is retained in Git. Unrelated untracked work is preserved.
