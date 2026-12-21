# Main and CI

Owner: Claude lane, holding the GPT root lane's work since 2026-11-19
([decision](../decisions/2026-11-19_claude_takes_over_gpt_root_lane.md)).
Checked 2026-12-21 KST against `origin/main` and GitHub Actions.

| Item | Observed value |
|---|---|
| Last fully green published revision | `ad3f34029`: the [owned-birth rebind](../evidence/2026-12-20_owned_birth_rebind.md), the descriptor-read probes in the shared probe build, the owned-collection gate in the push shard and the compiler artifact decision. All 34 push jobs passed with none skipped. [CI 50691319356](https://github.com/srtdog64/PergyraLang/actions/runs/50691319356) |
| Runs since | none |
| Scheduled platform matrix | The `Platform full` schedule on `8abd6e5f1` passed all 18 jobs ([run 50666251470](https://github.com/srtdog64/PergyraLang/actions/runs/50666251470)) |
| Working checkout | `D:/PergyraLang`, branch `main` |
| Current V1 blocker | [Fixed DRV-2 and remaining generality](blocker.md) |
| Remaining V1 work | [Work list](../../agent_work_directives/v1_remaining_work_2026-12-05.md) |
| Gates and measurements | [Gate results](gates.md) · [Run measurements](measurements.md) |

Previous state is retained in Git. Unrelated untracked work is preserved.
