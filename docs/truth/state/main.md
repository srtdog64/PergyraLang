# Main and CI

Owner: Claude lane, holding the GPT root lane's work since 2026-11-19
([decision](../decisions/2026-11-19_claude_takes_over_gpt_root_lane.md)).
Checked 2026-12-26 01:03 KST against published main and actual GitHub Actions.

| Item | Observed value |
|---|---|
| Last fully green published revision | `e25cd5552dc6fe3a739b8f1b1779b21202bc2553` (external six-algorithm addition after PR #10); all 35 actual push jobs passed, including allocated macOS and final fixed-point join. [CI 51798719484](https://github.com/srtdog64/PergyraLang/actions/runs/51798719484). |
| Current checked published main | `39c81a47a3f05fe37df479a2452c0c37f253808d` (tree `c105fe5d6b41f5a0d9c079555535b753a9cab7eb`), a second external six-algorithm test-only addition. [CI 51810126013](https://github.com/srtdog64/PergyraLang/actions/runs/51810126013) in progress; registry 40 + 1 contract not yet hosted-verified. |
| PR #10 verified integration | PR head `e3c193a582d40c722b47482a297b21fb44eea1c5` and synthetic merge `0fd646b82ce4e73ef4f7fa01bf73ac09a5742c47`, same tested tree as historical published PR #10 merge `cce152559`; all 35 PR jobs passed, including calibrated LSan 28 + 1. [PR CI 51788167928](https://github.com/srtdog64/PergyraLang/actions/runs/51788167928). |
| Runs since last green | Current `39c81a47` push [51810126013](https://github.com/srtdog64/PergyraLang/actions/runs/51810126013) in progress. Historical `ceb96d72` push: 33 non-macOS success, macOS capacity cancelled; `cce152559` push: 28 success, 7 cancelled (capacity and superseded concurrency), no code-failure diagnosis from cancellation. |
| 12/25 integration history and remaining measured risks | [Verified combination](../evidence/2026-12-25_verified_combination.md). |
| Scheduled platform matrix | Historical: `Platform full` schedule on `8abd6e5f1`, all 18 jobs passed ([run 50666251470](https://github.com/srtdog64/PergyraLang/actions/runs/50666251470)). |
| Working checkout | `D:/PergyraLang`, branch `main`, at `39c81a47`, clean; all 40 registered source/stdout pins match local bytes and all prior 34 registry rows are byte-exact. The original 28 sources were backed up and verified byte-identical before PR #10 fast-forward. |
| Current V1 blocker | [Blocker](blocker.md): exact one-SHA closure, compiler-scale LLVM, ownership/general emitter parity. |
| Remaining V1 work | [Work list](../../agent_work_directives/v1_remaining_work_2026-12-05.md) |
| Gates and measurements | [Gate results](gates.md) · [Run measurements](measurements.md) |

Previous state is retained in Git. Historical successful PR and push runs
and pending current main push CI are separate evidence; runner capacity
cancellation is not a green check.
