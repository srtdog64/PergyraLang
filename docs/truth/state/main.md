# Main and CI

Owner: Claude lane, holding the GPT root lane's work since 2026-11-19
([decision](../decisions/2026-11-19_claude_takes_over_gpt_root_lane.md)).
Checked 2026-12-17 KST against `origin/main` and GitHub Actions.

| Item | Observed value |
|---|---|
| Last fully green published revision | `f76734bb2`: Intent programs on the general MIR emitter with their per-shape routes deleted, and lent String result formals ([record](../evidence/2026-12-16_intent_route_deletion.md)). All 34 push jobs passed with none skipped. [CI 49817499052](https://github.com/srtdog64/PergyraLang/actions/runs/49817499052) |
| Runs since | None before this landing |
| Local candidate | `7516195fe` to `4060f50bf` and their records, pushed together: returned String exits and `for` binding loans ([record](../evidence/2026-12-16_returned_string_exits_and_for_binding_loans.md)); the general route admitting the stress positives default C admits, and constructor input copies ([record](../evidence/2026-12-17_general_route_stress_admission.md)); returned view loans, vacant copies on the round trip, and the route envelope deleted and restored ([record](../evidence/2026-12-17_returned_views_vacant_copies_and_envelope_revert.md)) |
| Scheduled platform matrix | A `Platform full` dispatch on `451511dbb` passed all 18 jobs ([run 49455238825](https://github.com/srtdog64/PergyraLang/actions/runs/49455238825)). The run before it, on `23ac5bfa9`, failed the size gate and the List shadow gate ([49218719404](https://github.com/srtdog64/PergyraLang/actions/runs/49218719404)) |
| Working checkout | `D:/PergyraLang`, branch `main` |
| Current V1 blocker | [Fixed DRV-2 and remaining generality](blocker.md) |
| Remaining V1 work | [Work list](../../agent_work_directives/v1_remaining_work_2026-12-05.md) |
| Gates and measurements | [Gate results](gates.md) · [Run measurements](measurements.md) |

Previous state is retained in Git. Unrelated untracked work is preserved.
