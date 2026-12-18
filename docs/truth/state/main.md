# Main and CI

Owner: Claude lane, holding the GPT root lane's work since 2026-11-19
([decision](../decisions/2026-11-19_claude_takes_over_gpt_root_lane.md)).
Checked 2026-12-17 KST against `origin/main` and GitHub Actions.

| Item | Observed value |
|---|---|
| Last fully green published revision | `8e23100d7`: returned String exits, `for` binding loans, the general route's stress admission, constructor input copies, returned view loans, vacant copies and the route envelope revert ([record](../evidence/2026-12-17_returned_views_vacant_copies_and_envelope_revert.md)). All 34 push jobs passed with none skipped. [CI 49959141818](https://github.com/srtdog64/PergyraLang/actions/runs/49959141818) |
| Runs since | None before this landing |
| Local candidate | `a68e7127f` and `d3442084f` with their records: owned String results through Option payload and record field paths, the `Some` payload type on the general route, and the regenerated fixed DRV-2 input ([record](../evidence/2026-12-17_string_result_field_paths.md)) |
| Scheduled platform matrix | A `Platform full` dispatch on `451511dbb` passed all 18 jobs ([run 49455238825](https://github.com/srtdog64/PergyraLang/actions/runs/49455238825)). The run before it, on `23ac5bfa9`, failed the size gate and the List shadow gate ([49218719404](https://github.com/srtdog64/PergyraLang/actions/runs/49218719404)) |
| Working checkout | `D:/PergyraLang`, branch `main` |
| Current V1 blocker | [Fixed DRV-2 and remaining generality](blocker.md) |
| Remaining V1 work | [Work list](../../agent_work_directives/v1_remaining_work_2026-12-05.md) |
| Gates and measurements | [Gate results](gates.md) · [Run measurements](measurements.md) |

Previous state is retained in Git. Unrelated untracked work is preserved.
