# Main and CI

Owner: Claude lane, holding the GPT root lane's work since 2026-11-19
([decision](../decisions/2026-11-19_claude_takes_over_gpt_root_lane.md)).
Checked 2026-12-20 KST against `origin/main` and GitHub Actions.

| Item | Observed value |
|---|---|
| Last fully green published revision | `0baa5e15f`: the fuzz generator binds composed digest lists to locals, so the codegen bootstrap builds it on the default C route after the composed ownership fuzz ([record](../evidence/2026-12-19_composed_ownership_fuzz.md)). All 34 push jobs passed with none skipped. [CI 50481550873](https://github.com/srtdog64/PergyraLang/actions/runs/50481550873) |
| Runs since | `5672c3b43` and `75a3777ed` each failed one step, the language-word inventory drift in `build-linux` ([50502977996](https://github.com/srtdog64/PergyraLang/actions/runs/50502977996), [50512384721](https://github.com/srtdog64/PergyraLang/actions/runs/50512384721)); the other 33 jobs passed. `14f7674b6` renders the inventory; its run ran 2 jobs and skipped 13. The [twelve-session integration](../evidence/2026-12-20_twelve_session_integration.md) `f13eeea8a` failed one `build-linux` step ([50536360324](https://github.com/srtdog64/PergyraLang/actions/runs/50536360324)): the ubuntu-26.04 runner's gcc compiles in C23 by default, which has no `ATOMIC_VAR_INIT`, and one gate builds emitted C with that default. The runtime now initializes its atomics directly; the 33 other jobs, including both bootstrap jobs, passed |
| Scheduled platform matrix | A `Platform full` dispatch on `451511dbb` passed all 18 jobs ([run 49455238825](https://github.com/srtdog64/PergyraLang/actions/runs/49455238825)). The run before it, on `23ac5bfa9`, failed the size gate and the List shadow gate ([49218719404](https://github.com/srtdog64/PergyraLang/actions/runs/49218719404)) |
| Working checkout | `D:/PergyraLang`, branch `main` |
| Current V1 blocker | [Fixed DRV-2 and remaining generality](blocker.md) |
| Remaining V1 work | [Work list](../../agent_work_directives/v1_remaining_work_2026-12-05.md) |
| Gates and measurements | [Gate results](gates.md) · [Run measurements](measurements.md) |

Previous state is retained in Git. Unrelated untracked work is preserved.
