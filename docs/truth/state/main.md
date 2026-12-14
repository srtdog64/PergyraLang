# Main and CI

Owner: Claude lane, holding the GPT root lane's work since 2026-11-19
([decision](../decisions/2026-11-19_claude_takes_over_gpt_root_lane.md)).
Checked 2026-12-15 KST against `origin/main` and GitHub Actions.

| Item | Observed value |
|---|---|
| Last fully green published revision | `0576ad4dbc4809c991d22ee0f313fc1d36b24bf4`: `Set`, `Queue` and collection literals on the general route (`923ac04d7`, `5836e91ae`, `4717da2c0`) and their records ([Set](../evidence/2026-12-14_set_general_emitter.md), [Queue and literals](../evidence/2026-12-14_queue_and_literal_general_emitter.md)). All 34 push jobs passed with none skipped, including codegen bootstrap, self-host bootstrap, native oracle, fixed-point join and Rocq. [CI 49153622759](https://github.com/srtdog64/PergyraLang/actions/runs/49153622759) |
| Runs since | `23ac5bfa9` changes docs only; its push ran the 2 docs jobs and skipped 13 ([CI 49163736975](https://github.com/srtdog64/PergyraLang/actions/runs/49163736975)) |
| Local candidate | `2fdbac3ab` through `b1be49bae`: floating values, List/Set/Queue release, copy landing, C argument order, enum-error Results, defer and related slices, with their [integration record](../evidence/2026-12-14_floating_collection_release_copy_landing_integration.md). Local results are in [gates](gates.md) |
| Scheduled platform matrix | A `Platform full` dispatch on `fab843984` passed all 18 jobs, the Windows core job included ([run 48003080181](https://github.com/srtdog64/PergyraLang/actions/runs/48003080181)). It had failed every week from 2026-11-16; the [repair record](../evidence/2026-12-08_destructure_route_and_platform_full_repairs.md) lists the causes |
| Working checkout | `C:/Users/user/pgy-wt/sa-opt`, branch `float-ge-sq` |
| Current V1 blocker | [Fixed DRV-2 and remaining generality](blocker.md) |
| Remaining V1 work | [Work list](../../agent_work_directives/v1_remaining_work_2026-12-05.md) |
| Gates and measurements | [Gate results](gates.md) · [Run measurements](measurements.md) |

Previous state is retained in Git. Unrelated untracked work is preserved.
