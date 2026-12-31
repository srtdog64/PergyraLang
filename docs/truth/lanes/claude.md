# Claude lane

- **Since 2027-01-01: everything that is left.** By the user's
  [decision](../decisions/2027-01-01_claude_takes_the_remaining_work_back.md)
  Claude integrates and pushes `main`, keeps CI green, implements the rest
  and edits every `state/` file. Edits are validated in WSL trees and land in
  `D:\PergyraLang` on `main`.
- **2026-12-29 to 2027-01-01: inactive.** GPT held the work
  ([decision](../decisions/2026-12-29_gpt_continues_the_remaining_work.md)).
- **2026-11-19 to 2026-12-29: also the GPT root lane's work.** By the user's
  [decision](../decisions/2026-11-19_claude_takes_over_gpt_root_lane.md)
  Claude continues the self-compile memory and MIR lifetime plan and edits
  main's `state/` files. Edits land in `D:\PergyraLang` on `main`; WSL
  validation tree `/root/ts2` (`/root/mg-main` is the GPT lane's copy).
- **Since 2026-12-29:** a change is reviewed by another AI before it is pushed
  ([decision](../decisions/2026-12-29_one_main_and_review_by_another_ai.md)).
- **2026-11-10 to 2026-11-17: root lane.** By the user's
  [decision](../decisions/2026-11-10_root_lane_taken_over_all_work_lands_on_main.md)
  Claude holds main, the bootstrap, the installed driver and required CI,
  and edits `state/main.md`, `state/blocker.md` and `state/gates.md`. Work
  branch `ci/all-green` in worktree `C:\Users\user\pgy-wt\ci-win`.
- **2026-10-24 to 2026-11-10: inactive.** By the user's decision the GPT root lane
  does all further work; the branch and its open items are in the
  [handoff](../../agent_work_directives/native_checker_handoff_claude_to_gpt_2026-10-24.md).
- **2026-10-18 to 2026-10-24:** holds the main-line work the GPT root lane held, by
  the user's request: native checker admission of the canonical program,
  then bootstrap, installed driver and required CI green
  ([decision](../decisions/2026-10-18_native_checker_in_v1.md)).
- **Where:** WSL trees under `/root/rw`, in the distro `Ubuntu-C-WSL`. The
  branch and build copies of October 2026 are gone or unused.
- **Must not touch:** Codex worktrees, `bin/pgy.exe`,
  `bin/pgy-self-driver.exe`.
- **Edits in `docs/truth/`:** this file, `decisions/`, `evidence/`,
  [state/native_checker.md](../state/native_checker.md) and, since
  2026-11-19, `state/main.md`, `state/blocker.md`, `state/gates.md`.
- **Earlier:** P0 v16 lane, handed to GPT on 2026-10-16
  (`docs/agent_work_directives/p0_v16_handoff_claude_to_gpt_2026-10-16.md`).
