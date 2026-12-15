# Main and CI

Owner: Claude lane, holding the GPT root lane's work since 2026-11-19
([decision](../decisions/2026-11-19_claude_takes_over_gpt_root_lane.md)).
Checked 2026-12-15 KST against `origin/main` and GitHub Actions.

| Item | Observed value |
|---|---|
| Last fully green published revision | `451511dbbbccb54067a3d32a84e316defcad770a` and its ten commits on `6d8c281d2`: the String result release proof, the push CI and `Platform full` repairs, the DRV-2 List and Set emission checks, the machine layer probe and the M:N executor gate ([record](../evidence/2026-12-15_main_ci_repair_and_rocq_string_return_landing.md)). All 34 push jobs passed with none skipped, including codegen bootstrap, self-host bootstrap, native oracle, fixed-point join and Rocq. [CI 49455199565](https://github.com/srtdog64/PergyraLang/actions/runs/49455199565) |
| Runs since | None |
| Local candidate | `own-cleanup` on `6d6d5d884`: `506896d3c` releases Array<Int> Clones and records lent to readers on the general route, and `ecd654de0` adds the ownership cleanup stress gate to push CI. The integration on `44561d82a`, the same code on `451511dbb`, passed ([record](../evidence/2026-12-15_observed_record_and_clone_release.md)) |
| Scheduled platform matrix | A `Platform full` dispatch on `451511dbb` passed all 18 jobs ([run 49455238825](https://github.com/srtdog64/PergyraLang/actions/runs/49455238825)). The run before it, on `23ac5bfa9`, failed the size gate and the List shadow gate ([49218719404](https://github.com/srtdog64/PergyraLang/actions/runs/49218719404)) |
| Working checkout | `C:/Users/user/pgy-wt/uw`, branch `user-rocq-sr` |
| Current V1 blocker | [Fixed DRV-2 and remaining generality](blocker.md) |
| Remaining V1 work | [Work list](../../agent_work_directives/v1_remaining_work_2026-12-05.md) |
| Gates and measurements | [Gate results](gates.md) · [Run measurements](measurements.md) |

Previous state is retained in Git. Unrelated untracked work is preserved.
