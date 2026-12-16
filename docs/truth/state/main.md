# Main and CI

Owner: Claude lane, holding the GPT root lane's work since 2026-11-19
([decision](../decisions/2026-11-19_claude_takes_over_gpt_root_lane.md)).
Checked 2026-12-16 KST against `origin/main` and GitHub Actions.

| Item | Observed value |
|---|---|
| Last fully green published revision | `d5ed9448f`: the String result provenance table, Allocator formal text and mixed result copies ([record](../evidence/2026-12-16_string_result_provenance_and_allocator_text.md)). All 34 push jobs passed with none skipped, including codegen bootstrap, self-host bootstrap, native oracle, fixed-point join and Rocq. [CI 49743050576](https://github.com/srtdog64/PergyraLang/actions/runs/49743050576) |
| Runs since | None before this landing |
| Local candidate | `1044616f7` to `415747ba2` and their records, pushed together: Intent programs on the general MIR emitter with their per-shape routes deleted ([record](../evidence/2026-12-16_intent_route_deletion.md)), and lent String result formals mapped through each call ([record](../evidence/2026-12-16_lent_string_result_formals.md)) |
| Scheduled platform matrix | A `Platform full` dispatch on `451511dbb` passed all 18 jobs ([run 49455238825](https://github.com/srtdog64/PergyraLang/actions/runs/49455238825)). The run before it, on `23ac5bfa9`, failed the size gate and the List shadow gate ([49218719404](https://github.com/srtdog64/PergyraLang/actions/runs/49218719404)) |
| Working checkout | `D:/PergyraLang`, branch `main` |
| Current V1 blocker | [Fixed DRV-2 and remaining generality](blocker.md) |
| Remaining V1 work | [Work list](../../agent_work_directives/v1_remaining_work_2026-12-05.md) |
| Gates and measurements | [Gate results](gates.md) · [Run measurements](measurements.md) |

Previous state is retained in Git. Unrelated untracked work is preserved.
