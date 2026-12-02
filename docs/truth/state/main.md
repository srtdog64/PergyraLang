# Main and CI

Owner: Claude lane, holding the GPT root lane's work since 2026-11-19
([decision](../decisions/2026-11-19_claude_takes_over_gpt_root_lane.md)).
Checked 2026-12-02 KST at the integration base.

| Item | Observed value |
|---|---|
| Last fully green published main | `12d02e1002048c6e59232e9b48578d7afc7cd888`, all 34 jobs including bootstrap, installed driver, native oracle, fixed-point join and Rocq passed in [CI 46823673613](https://github.com/srtdog64/PergyraLang/actions/runs/46823673613) |
| Main checkout | `D:/PergyraLang`; local and remote main agreed at the integration base |
| Latest executable change under verification | Exact record member identity and storage-preserving scalar writes ([focused run](../evidence/2026-12-02_record_member_binding_and_lifetime.md)) |
| Current V1 blocker | [Fixed DRV-2 and remaining generality](blocker.md) |
| Gates and measurements | [Gate results](gates.md) · [Run measurements](measurements.md) |

The recent integrated baselines are recorded in the
[compensation, Slot and inout loan run](../evidence/2026-11-30_compensation_slot_loan_integrated.md)
and [parser and loop run](../evidence/2026-11-30_parser_and_loops_integrated.md).
Previous state is retained in Git. Unrelated untracked work is preserved.
