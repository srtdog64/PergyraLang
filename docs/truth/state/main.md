# Main and CI

Owner: Claude lane, holding the GPT root lane's work since 2026-11-19
([decision](../decisions/2026-11-19_claude_takes_over_gpt_root_lane.md)).
Checked 2026-12-11 KST against `origin/main` and GitHub Actions.

| Item | Observed value |
|---|---|
| Last fully green published revision | `55c0699e50e08f27d91c4e577d62100ab1af3867`: scoped reuse slices 1 to 3 (`2eab27894` to `34a326da5`) and their record ([run](../evidence/2026-12-10_scoped_reuse_slices_1_to_3.md)). All 34 push jobs passed, including codegen bootstrap, self-host bootstrap, native oracle, fixed-point join and Rocq. [CI 48503897821](https://github.com/srtdog64/PergyraLang/actions/runs/48503897821) |
| Runs since | None |
| Local candidate | `sa-scan-reuse` compiler code at `99e84d55320795343e78e26b74316648be165adf`. Release installer, Clone cleanup, and the full driver fixed-point join passed. The fixed DRV-2 replay is open at Intent LocalRefs. [Run](../evidence/2026-12-11_clone_caller_and_native_oracle.md) |
| Scheduled platform matrix | A `Platform full` dispatch on `fab843984` passed all 18 jobs, the Windows core job included ([run 48003080181](https://github.com/srtdog64/PergyraLang/actions/runs/48003080181)). It had failed every week from 2026-11-16; the [repair record](../evidence/2026-12-08_destructure_route_and_platform_full_repairs.md) lists the causes |
| Working checkout | `D:/PergyraLang`, branch `sa-scan-reuse` |
| Current V1 blocker | [Fixed DRV-2 and remaining generality](blocker.md) |
| Remaining V1 work | [Work list](../../agent_work_directives/v1_remaining_work_2026-12-05.md) |
| Gates and measurements | [Gate results](gates.md) · [Run measurements](measurements.md) |

Previous state is retained in Git. Unrelated untracked work is preserved.
