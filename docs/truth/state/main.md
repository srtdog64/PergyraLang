# Main and CI

Owner: Claude lane, holding the GPT root lane's work since 2026-11-19
([decision](../decisions/2026-11-19_claude_takes_over_gpt_root_lane.md)).
Checked 2026-12-15 KST against `origin/main` and GitHub Actions.

| Item | Observed value |
|---|---|
| Last fully green published revision | `0576ad4dbc4809c991d22ee0f313fc1d36b24bf4`: `Set`, `Queue` and collection literals on the general route (`923ac04d7`, `5836e91ae`, `4717da2c0`) and their records ([Set](../evidence/2026-12-14_set_general_emitter.md), [Queue and literals](../evidence/2026-12-14_queue_and_literal_general_emitter.md)). All 34 push jobs passed with none skipped, including codegen bootstrap, self-host bootstrap, native oracle, fixed-point join and Rocq. [CI 49153622759](https://github.com/srtdog64/PergyraLang/actions/runs/49153622759) |
| Runs since | `23ac5bfa9` changes docs only ([CI 49163736975](https://github.com/srtdog64/PergyraLang/actions/runs/49163736975)). `6d8c281d2` lands the floating, release, copy and defer slices ([record](../evidence/2026-12-14_floating_collection_release_copy_landing_integration.md)); its push failed the seed-side step of `self-host-bootstrap-linux` and macOS got no runner ([CI 49389520131](https://github.com/srtdog64/PergyraLang/actions/runs/49389520131)) |
| Local candidate | `26ad82ce1` through `35e84b4e1`: the String result release proof, the repairs for push CI and `Platform full`, the DRV-2 gate's List and Set emission checks, the machine layer probe and the M:N executor gate ([record](../evidence/2026-12-15_main_ci_repair_and_rocq_string_return_landing.md)). Local results are in [gates](gates.md) |
| Scheduled platform matrix | The last green run is on `fab843984` ([run 48003080181](https://github.com/srtdog64/PergyraLang/actions/runs/48003080181)). The run on `23ac5bfa9` ([49218719404](https://github.com/srtdog64/PergyraLang/actions/runs/49218719404)) failed the size gate and the List shadow gate; the [record](../evidence/2026-12-15_main_ci_repair_and_rocq_string_return_landing.md#why-platform-full-was-red) gives the fixes |
| Working checkout | `C:/Users/user/pgy-wt/uw`, branch `user-rocq-sr` |
| Current V1 blocker | [Fixed DRV-2 and remaining generality](blocker.md) |
| Remaining V1 work | [Work list](../../agent_work_directives/v1_remaining_work_2026-12-05.md) |
| Gates and measurements | [Gate results](gates.md) · [Run measurements](measurements.md) |

Previous state is retained in Git. Unrelated untracked work is preserved.
