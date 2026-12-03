# Main and CI

Owner: Claude lane, holding the GPT root lane's work since 2026-11-19
([decision](../decisions/2026-11-19_claude_takes_over_gpt_root_lane.md)).
Checked 2026-12-03 KST against `origin/main` and GitHub Actions.

| Item | Observed value |
|---|---|
| Published main and last fully green compiler revision | `d15aad5e83b73421921ba22bfd6d8cc6896b19c7`. All 34 jobs passed, including bootstrap, installed driver, native oracle, fixed-point join and Rocq. [Run receipt](../evidence/2026-12-03_drv2_loop_writeback_published_ci.md) |
| Main checkout | `D:/PergyraLang`. Private aggregate storage retirement and typed record member paths are committed and pushed for CI verification. The published compiler's fixed-input C and LLVM reached the aggregate backing rule. [Replay](../evidence/2026-12-03_drv2_inout_loop_reentry_replay.md) |
| Previous fully green revision | `5e3567fecfa7117f2e6c8bc1f2b7eadfa84acc16`. [CI 47085967569](https://github.com/srtdog64/PergyraLang/actions/runs/47085967569) |
| Verified compiler change | Re-entered arrays carry the exact owned String effect through `inout` and retire the previous generation. [Installed C and LLVM](../evidence/2026-12-03_inout_loop_reentry_gates.md) |
| Current V1 blocker | [Fixed DRV-2 and remaining generality](blocker.md) |
| Gates and measurements | [Gate results](gates.md) · [Run measurements](measurements.md) |

The recent integrated baselines are recorded in the
[compensation, Slot and inout loan run](../evidence/2026-11-30_compensation_slot_loan_integrated.md)
and [parser and loop run](../evidence/2026-11-30_parser_and_loops_integrated.md).
Previous state is retained in Git. Unrelated untracked work is preserved.
