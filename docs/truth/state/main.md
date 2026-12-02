# Main and CI

Owner: Claude lane, holding the GPT root lane's work since 2026-11-19
([decision](../decisions/2026-11-19_claude_takes_over_gpt_root_lane.md)).
Checked 2026-12-02 KST at the integration base.

| Item | Observed value |
|---|---|
| Last fully green published main | `e422b41c0aeb1b46f24961fe14358fdae201b96a`, all 34 jobs including bootstrap, installed driver, native oracle, fixed-point join and Rocq passed in [CI 46859220427](https://github.com/srtdog64/PergyraLang/actions/runs/46859220427) |
| Main checkout | `D:/PergyraLang`; graph verification is checked against the exit-retirement integration base `bf3dece63` |
| Latest executable change under verification | The sealed CFG graph is borrowed during rejection checks ([oracle and installed-driver run](../evidence/2026-12-02_graph_verification_borrow.md)) |
| Current V1 blocker | [Fixed DRV-2 and remaining generality](blocker.md) |
| Gates and measurements | [Gate results](gates.md) · [Run measurements](measurements.md) |

The recent integrated baselines are recorded in the
[compensation, Slot and inout loan run](../evidence/2026-11-30_compensation_slot_loan_integrated.md)
and [parser and loop run](../evidence/2026-11-30_parser_and_loops_integrated.md).
Previous state is retained in Git. Unrelated untracked work is preserved.
