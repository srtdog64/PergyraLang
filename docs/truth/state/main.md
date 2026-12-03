# Main and CI

Owner: Claude lane, holding the GPT root lane's work since 2026-11-19
([decision](../decisions/2026-11-19_claude_takes_over_gpt_root_lane.md)).
Checked 2026-12-03 KST against `origin/main` and GitHub Actions.

| Item | Observed value |
|---|---|
| Last fully green published baseline checked | `f8b1a55d5906d483429eb8f9d783528967be923d`. All 34 jobs passed, including the bootstrap, installed driver, native oracle, fixed-point join and Rocq. [CI 46985351404](https://github.com/srtdog64/PergyraLang/actions/runs/46985351404) |
| Main checkout | `D:/PergyraLang`. The language-word projection passed on the next candidate. |
| Latest observed CI failure | The scalar Array retirement revision `26396797a` reached seed-side `gen2 == gen3`. Its Intent binder probe still used the old signature constructor. [Run and local repair](../evidence/2026-12-03_inout_field_retirement.md) |
| Compiler change under integration | Scalar Array pop and exact inout forwarding inside a condition. [Installed-driver checks](../evidence/2026-12-03_scalar_array_pop_guarded_retirement.md) |
| Current V1 blocker | [Fixed DRV-2 and remaining generality](blocker.md) |
| Gates and measurements | [Gate results](gates.md) · [Run measurements](measurements.md) |

The recent integrated baselines are recorded in the
[compensation, Slot and inout loan run](../evidence/2026-11-30_compensation_slot_loan_integrated.md)
and [parser and loop run](../evidence/2026-11-30_parser_and_loops_integrated.md).
Previous state is retained in Git. Unrelated untracked work is preserved.
