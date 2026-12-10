# Main and CI

Owner: Claude lane, holding the GPT root lane's work since 2026-11-19
([decision](../decisions/2026-11-19_claude_takes_over_gpt_root_lane.md)).
Checked 2026-12-10 KST against `origin/main` and GitHub Actions.

| Item | Observed value |
|---|---|
| Last fully green published revision | `a1608bfb31aca94b4772a5ec45f3e74f90330adf`: general route `for` over `Array<record>` and same-named locals, LocalRefs for the expr1 lane and for match payload bindings, the expr1 lane allocated only where a routine carries it, a fresh type String for each match binding, and their record ([run](../evidence/2026-12-09_general_route_record_walks_and_binding_local_refs.md)). All 34 push jobs passed, including codegen bootstrap, self-host bootstrap, native oracle, fixed-point join and Rocq. [CI 48407657770](https://github.com/srtdog64/PergyraLang/actions/runs/48407657770) |
| Runs since | `a03ef86f4` (the fixed DRV-2 input regenerated at `a1608bfb3`, documents only): the 2 jobs that run for documents passed and the other 13 were skipped ([48424921735](https://github.com/srtdog64/PergyraLang/actions/runs/48424921735)) |
| This landing | Scoped reuse slices 1 to 3 (`2eab27894` to `34a326da5`): fixed DRV-2 C user time 68 s to 36 s, peak RSS 3.27 to 2.84 GB, same stop and stdout ([decision](../decisions/2026-12-10_scoped_reuse_before_sot_closure.md), [run](../evidence/2026-12-10_scoped_reuse_slices_1_to_3.md)). Its CI result is recorded here with the next landing. |
| Scheduled platform matrix | A `Platform full` dispatch on `fab843984` passed all 18 jobs, the Windows core job included ([run 48003080181](https://github.com/srtdog64/PergyraLang/actions/runs/48003080181)). It had failed every week from 2026-11-16; the [repair record](../evidence/2026-12-08_destructure_route_and_platform_full_repairs.md) lists the causes |
| Main checkout | `D:/PergyraLang` |
| Current V1 blocker | [Fixed DRV-2 and remaining generality](blocker.md) |
| Remaining V1 work | [Work list](../../agent_work_directives/v1_remaining_work_2026-12-05.md) |
| Gates and measurements | [Gate results](gates.md) · [Run measurements](measurements.md) |

Previous state is retained in Git. Unrelated untracked work is preserved.
