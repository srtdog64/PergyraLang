# Main and CI

Owner: Claude lane, holding the GPT root lane's work since 2026-11-19
([decision](../decisions/2026-11-19_claude_takes_over_gpt_root_lane.md)).
Checked 2026-12-03 KST against `origin/main` and GitHub Actions.

| Item | Observed value |
|---|---|
| Last fully green published main checked before the retirement change | `6e4f31cf576f6a01487aacb39488bcbd37ca51d7`. All 34 jobs passed, including the bootstrap, installed driver, native oracle, fixed-point join and Rocq. [CI 46937947406](https://github.com/srtdog64/PergyraLang/actions/runs/46937947406) |
| Main checkout | `D:/PergyraLang`. The generated language-word inventory was refreshed for the published compiler revision. |
| Latest observed CI failure | The scalar Array retirement revision `26396797a` reached seed-side `gen2 == gen3`. Its Intent binder probe still used the old signature constructor. [Run and local repair](../evidence/2026-12-03_inout_field_retirement.md) |
| Compiler change under integration | Assignment-time field retirement with a proved private inout state. [Installed-driver replay](../evidence/2026-12-03_inout_field_retirement.md) |
| Current V1 blocker | [Fixed DRV-2 and remaining generality](blocker.md) |
| Gates and measurements | [Gate results](gates.md) · [Run measurements](measurements.md) |

The recent integrated baselines are recorded in the
[compensation, Slot and inout loan run](../evidence/2026-11-30_compensation_slot_loan_integrated.md)
and [parser and loop run](../evidence/2026-11-30_parser_and_loops_integrated.md).
Previous state is retained in Git. Unrelated untracked work is preserved.
