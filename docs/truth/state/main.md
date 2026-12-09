# Main and CI

Owner: Claude lane, holding the GPT root lane's work since 2026-11-19
([decision](../decisions/2026-11-19_claude_takes_over_gpt_root_lane.md)).
Checked 2026-12-10 KST against `origin/main` and GitHub Actions.

| Item | Observed value |
|---|---|
| Last fully green published revision | `535f7d1c8374eda7c25bf8ca6ef9803049b9ac2a`: four per-lookup allocations removed from the DRV-2 consumer (DRV-2 memory round 2) and its record. All 34 push jobs passed, including codegen bootstrap, self-host bootstrap, native oracle, fixed-point join and Rocq. [CI 48271663390](https://github.com/srtdog64/PergyraLang/actions/runs/48271663390) |
| Runs since | None. Before it, `2ea719b44` (round 1, [48249011313](https://github.com/srtdog64/PergyraLang/actions/runs/48249011313)) and `ccbd03707` passed all 34 jobs |
| This landing | General route: `for` over `Array<record>` and same-named locals (`9dce4b38d`); LocalRefs for the expr1 lane (`1213d96b0`, `299533af6`) and for match payload bindings (`009c874b3`); the expr1 lane allocated only where a routine carries it (`f2fbd4d75`); a fresh type String for each match binding, which removes a refusal `009c874b3` added to the canonical program (`101942109`). [Local integration runs](../evidence/2026-12-09_general_route_record_walks_and_binding_local_refs.md). Its CI result is recorded here with the next landing. |
| Scheduled platform matrix | A `Platform full` dispatch on `fab843984` passed all 18 jobs, the Windows core job included ([run 48003080181](https://github.com/srtdog64/PergyraLang/actions/runs/48003080181)). It had failed every week from 2026-11-16; the [repair record](../evidence/2026-12-08_destructure_route_and_platform_full_repairs.md) lists the causes |
| Main checkout | `D:/PergyraLang` |
| Current V1 blocker | [Fixed DRV-2 and remaining generality](blocker.md) |
| Remaining V1 work | [Work list](../../agent_work_directives/v1_remaining_work_2026-12-05.md) |
| Gates and measurements | [Gate results](gates.md) · [Run measurements](measurements.md) |

Previous state is retained in Git. Unrelated untracked work is preserved.
