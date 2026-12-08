# Main and CI

Owner: Claude lane, holding the GPT root lane's work since 2026-11-19
([decision](../decisions/2026-11-19_claude_takes_over_gpt_root_lane.md)).
Checked 2026-12-09 KST against `origin/main` and GitHub Actions.

| Item | Observed value |
|---|---|
| Last fully green published revision | `626b0a45182c9e83093db0cde507ab95ad85adb1`: the semantic query reuse and its compile timings. All 34 push jobs passed, including codegen bootstrap, self-host bootstrap, native oracle, fixed-point join and Rocq. [CI 48052044760](https://github.com/srtdog64/PergyraLang/actions/runs/48052044760) |
| Runs since | `adf3a0fa7` (the List loan landing): 6 jobs cancelled when the next push started ([48081263032](https://github.com/srtdog64/PergyraLang/actions/runs/48081263032)). `6e67ed3ba` ([48089183471](https://github.com/srtdog64/PergyraLang/actions/runs/48089183471)), `13b2d5a18` ([48123818604](https://github.com/srtdog64/PergyraLang/actions/runs/48123818604)) and `72e59b7a1` ([48156982544](https://github.com/srtdog64/PergyraLang/actions/runs/48156982544)) failed one job, `build-linux-self-host-contracts`, at the slice copy gate; the [cause](../evidence/2026-12-09_typing_member_alias_moves_and_copy_chain.md) is fixed in this landing |
| This landing | Typing, member alias moves, copy-chain Clones, growth through a copy definition, the self-host `Array<String>` sort and the slice copy gate. They passed the [local integration run](../evidence/2026-12-09_typing_member_alias_moves_and_copy_chain.md). Their CI result is recorded here with the next landing. |
| Scheduled platform matrix | A `Platform full` dispatch on `fab843984` passed all 18 jobs, the Windows core job included ([run 48003080181](https://github.com/srtdog64/PergyraLang/actions/runs/48003080181)). It had failed every week from 2026-11-16; the [repair record](../evidence/2026-12-08_destructure_route_and_platform_full_repairs.md) lists the causes |
| Main checkout | `D:/PergyraLang` |
| Current V1 blocker | [Fixed DRV-2 and remaining generality](blocker.md) |
| Remaining V1 work | [Work list](../../agent_work_directives/v1_remaining_work_2026-12-05.md) |
| Gates and measurements | [Gate results](gates.md) · [Run measurements](measurements.md) |

Previous state is retained in Git. Unrelated untracked work is preserved.
