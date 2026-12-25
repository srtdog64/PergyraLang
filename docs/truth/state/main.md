# Main and CI

Owner: Claude lane, holding the GPT root lane's work since 2026-11-19
([decision](../decisions/2026-11-19_claude_takes_over_gpt_root_lane.md)).
Checked 2026-12-25 KST against published main and actual GitHub Actions.

| Item | Observed value |
|---|---|
| Last fully green published revision | `01ad360a9be95ee9226da2f7e0010d2e6c2f6ba3` (PR #8 merge); all 34 push jobs passed, none skipped. [CI 51757201087](https://github.com/srtdog64/PergyraLang/actions/runs/51757201087). |
| Current checked published main | `cce152559ae394598c354edc63bfaea356298315` (tree `0e8ca094fb763554632168de5ccfdb65d18ce705`), PR #10 merged. [Main CI 51795148961](https://github.com/srtdog64/PergyraLang/actions/runs/51795148961) pending at this check; do not mark it green. |
| PR #10 verified integration | PR head `e3c193a582d40c722b47482a297b21fb44eea1c5` and synthetic merge `0fd646b82ce4e73ef4f7fa01bf73ac09a5742c47`, same tested tree as published main; all 35 PR jobs passed, including calibrated LSan 28 + 1. [PR CI 51788167928](https://github.com/srtdog64/PergyraLang/actions/runs/51788167928). |
| Runs since last green | PR #9 main `ceb96d72a9fa78e96e6eb7fe9fe0362a4499ea2b`: 33 non-macOS successes, macOS capacity cancellation; overall failure, not a code failure. [CI 51766895675](https://github.com/srtdog64/PergyraLang/actions/runs/51766895675). PR #10 main push pending above. |
| 12/25 integration history and remaining measured risks | [Verified combination](../evidence/2026-12-25_verified_combination.md). |
| Scheduled platform matrix | Historical: `Platform full` schedule on `8abd6e5f1`, all 18 jobs passed ([run 50666251470](https://github.com/srtdog64/PergyraLang/actions/runs/50666251470)). |
| Working checkout | `D:/PergyraLang`, branch `main`, fast-forwarded to `cce152559`, clean; 28 original algorithm sources checked byte-identical to registered tracked sources and backed up before the move. |
| Current V1 blocker | [Blocker](blocker.md): exact one-SHA closure, compiler-scale LLVM, ownership/general emitter parity. |
| Remaining V1 work | [Work list](../../agent_work_directives/v1_remaining_work_2026-12-05.md) |
| Gates and measurements | [Gate results](gates.md) · [Run measurements](measurements.md) |

Previous state is retained in Git. A successful PR run and a pending main
push run are separate evidence; runner capacity cancellation is not a green
check.
