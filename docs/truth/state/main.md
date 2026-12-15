# Main and CI

Owner: Claude lane, holding the GPT root lane's work since 2026-11-19
([decision](../decisions/2026-11-19_claude_takes_over_gpt_root_lane.md)).
Checked 2026-12-16 KST against `origin/main` and GitHub Actions.

| Item | Observed value |
|---|---|
| Last fully green published revision | `532064481`: a claimed default C program compiles through the general MIR dispatch, and programs with declarations stay on the round trip while the general emitter refuses 41 of them ([record](../evidence/2026-12-15_default_c_declaring_program_claim_census.md)). All 34 push jobs passed with none skipped, including codegen bootstrap, self-host bootstrap, native oracle, fixed-point join and Rocq. [CI 49543671669](https://github.com/srtdog64/PergyraLang/actions/runs/49543671669) |
| Runs since | None |
| Local candidate | Branch `g13-s2`: member restores into by-value formals and nested paths ([record](../evidence/2026-12-15_value_formal_member_restore.md)) |
| Scheduled platform matrix | A `Platform full` dispatch on `451511dbb` passed all 18 jobs ([run 49455238825](https://github.com/srtdog64/PergyraLang/actions/runs/49455238825)). The run before it, on `23ac5bfa9`, failed the size gate and the List shadow gate ([49218719404](https://github.com/srtdog64/PergyraLang/actions/runs/49218719404)) |
| Working checkout | `C:/Users/user/pgy-wt/uw`, branch `g13-s2` |
| Current V1 blocker | [Fixed DRV-2 and remaining generality](blocker.md) |
| Remaining V1 work | [Work list](../../agent_work_directives/v1_remaining_work_2026-12-05.md) |
| Gates and measurements | [Gate results](gates.md) · [Run measurements](measurements.md) |

Previous state is retained in Git. Unrelated untracked work is preserved.
