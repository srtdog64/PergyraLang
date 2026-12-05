# Main and CI

Owner: Claude lane, holding the GPT root lane's work since 2026-11-19
([decision](../decisions/2026-11-19_claude_takes_over_gpt_root_lane.md)).
Checked 2026-12-05 KST against `origin/main` and GitHub Actions.

| Item | Observed value |
|---|---|
| Last fully green published revision | `a4aa10215e379dbb657b7f51c6a7728171cc4f89`. All 34 jobs passed, including bootstrap, installed driver, native oracle, fixed-point join and Rocq. [CI 47353543383](https://github.com/srtdog64/PergyraLang/actions/runs/47353543383) |
| Published on top of it | The `diagnostic.catalog` closure (`6d64455d5`), the V1 distance census and the V1 work list. They passed the [local integration run](../evidence/2026-12-05_diagnostic_catalog_integrated.md). Their CI result is recorded here with the next landing. |
| Red run in the 2026-12-04 range | `7746f308a93e2e8aa5485dc2a979131d3dc75ed7` failed `self-host-native-oracle-linux` and `build-linux-self-host-contracts` ([CI 47334111533](https://github.com/srtdog64/PergyraLang/actions/runs/47334111533)). The next commit, `a4aa10215`, is green. |
| Main checkout | `D:/PergyraLang` |
| Current V1 blocker | [Fixed DRV-2 and remaining generality](blocker.md) |
| Remaining V1 work | [Work list](../../agent_work_directives/v1_remaining_work_2026-12-05.md) |
| Gates and measurements | [Gate results](gates.md) · [Run measurements](measurements.md) |

Previous state is retained in Git. Unrelated untracked work is preserved.
