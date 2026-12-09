# Main and CI

Owner: Claude lane, holding the GPT root lane's work since 2026-11-19
([decision](../decisions/2026-11-19_claude_takes_over_gpt_root_lane.md)).
Checked 2026-12-10 KST against `origin/main` and GitHub Actions.

| Item | Observed value |
|---|---|
| Last fully green published revision | `a1608bfb31aca94b4772a5ec45f3e74f90330adf`: general route `for` over `Array<record>` and same-named locals, LocalRefs for the expr1 lane and for match payload bindings, the expr1 lane allocated only where a routine carries it, a fresh type String for each match binding, and their record ([run](../evidence/2026-12-09_general_route_record_walks_and_binding_local_refs.md)). All 34 push jobs passed, including codegen bootstrap, self-host bootstrap, native oracle, fixed-point join and Rocq. [CI 48407657770](https://github.com/srtdog64/PergyraLang/actions/runs/48407657770) |
| Runs since | None. Before it, `535f7d1c8` (DRV-2 memory round 2, [48271663390](https://github.com/srtdog64/PergyraLang/actions/runs/48271663390)) and `2ea719b44` passed all 34 jobs |
| This landing | The fixed DRV-2 input regenerated at `a1608bfb3` with the expr1 and match LocalRefs ([decision](../decisions/2026-12-10_fixed_drv2_input_carries_local_refs.md), [run](../evidence/2026-12-10_fixed_drv2_input_regenerated_at_a1608bfb3.md)). Documents only. Its CI result is recorded here with the next landing. |
| Scheduled platform matrix | A `Platform full` dispatch on `fab843984` passed all 18 jobs, the Windows core job included ([run 48003080181](https://github.com/srtdog64/PergyraLang/actions/runs/48003080181)). It had failed every week from 2026-11-16; the [repair record](../evidence/2026-12-08_destructure_route_and_platform_full_repairs.md) lists the causes |
| Main checkout | `D:/PergyraLang` |
| Current V1 blocker | [Fixed DRV-2 and remaining generality](blocker.md) |
| Remaining V1 work | [Work list](../../agent_work_directives/v1_remaining_work_2026-12-05.md) |
| Gates and measurements | [Gate results](gates.md) · [Run measurements](measurements.md) |

Previous state is retained in Git. Unrelated untracked work is preserved.
