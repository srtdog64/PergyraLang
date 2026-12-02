# Main and CI

Owner: Claude lane, holding the GPT root lane's work since 2026-11-19
([decision](../decisions/2026-11-19_claude_takes_over_gpt_root_lane.md)).
Checked 2026-12-03 KST against `origin/main` and GitHub Actions.

| Item | Observed value |
|---|---|
| Last fully green published main | `585213e7a3014b3424b5efba2228a9df2f326a19`. All 34 jobs passed, including the bootstrap, installed driver, native oracle, fixed-point join and Rocq. [CI 46900320260](https://github.com/srtdog64/PergyraLang/actions/runs/46900320260) |
| Main checkout | `D:/PergyraLang`, recording the nested record Array mutation and indexed-assignment candidate [validation](../evidence/2026-12-03_indexed_array_assignment.md) |
| Latest published compiler change | The rejection checks borrow the sealed CFG graph. [Oracle and installed-driver run](../evidence/2026-12-02_graph_verification_borrow.md) |
| Current V1 blocker | [Fixed DRV-2 and remaining generality](blocker.md) |
| Gates and measurements | [Gate results](gates.md) · [Run measurements](measurements.md) |

The recent integrated baselines are recorded in the
[compensation, Slot and inout loan run](../evidence/2026-11-30_compensation_slot_loan_integrated.md)
and [parser and loop run](../evidence/2026-11-30_parser_and_loops_integrated.md).
Previous state is retained in Git. Unrelated untracked work is preserved.
