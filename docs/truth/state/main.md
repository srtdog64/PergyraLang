# Main and CI

Owner: Claude lane, holding the GPT root lane's work since 2026-11-19
([decision](../decisions/2026-11-19_claude_takes_over_gpt_root_lane.md)).
Checked 2026-12-03 KST against `origin/main` and GitHub Actions.

| Item | Observed value |
|---|---|
| Published main and last fully green compiler revision | `5e3567fecfa7117f2e6c8bc1f2b7eadfa84acc16`. All 34 jobs passed, including the bootstrap, installed driver, native oracle, fixed-point join and Rocq. [CI 47085967569](https://github.com/srtdog64/PergyraLang/actions/runs/47085967569) |
| Main checkout | `D:/PergyraLang`. Compiler revision `cd817b303` passed the focused and installed CLI checks. Fixed-input C and LLVM now reach the aggregate backing rule. [Replay](../evidence/2026-12-03_drv2_inout_loop_reentry_replay.md) |
| Previous push | `ae5d643f0`. The returned-array sanitizer checks passed. Linux `build-linux` reported stale generated inventory. [CI 47076185648](https://github.com/srtdog64/PergyraLang/actions/runs/47076185648) |
| Verified compiler change | Return of a record holding a cloned array preserves its retirement owner. [Installed-driver checks](../evidence/2026-12-03_returned_clone_ownership_gates.md) |
| Current V1 blocker | [Fixed DRV-2 and remaining generality](blocker.md) |
| Gates and measurements | [Gate results](gates.md) · [Run measurements](measurements.md) |

The recent integrated baselines are recorded in the
[compensation, Slot and inout loan run](../evidence/2026-11-30_compensation_slot_loan_integrated.md)
and [parser and loop run](../evidence/2026-11-30_parser_and_loops_integrated.md).
Previous state is retained in Git. Unrelated untracked work is preserved.
