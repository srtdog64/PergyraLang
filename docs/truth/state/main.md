# Main and CI

GPT owns main ([decision](../decisions/2026-12-29_gpt_continues_the_remaining_work.md)). Checked 2026-12-29 KST.

| Revision | Evidence |
|---|---|
| CI memory limit and the element copy | `8664bf3ce` to `cdd2fef64`. The element copy passed review; `8664bf3ce` landed before its verdict. [Causes and checks](../evidence/2026-12-29_ci_memory_limit.md). CI result: [push history](https://github.com/srtdog64/PergyraLang/actions/workflows/ci.yml?query=branch%3Amain+event%3Apush). |
| CI fixes after the merge | `1345d2e8e` to `b178c2bd2`. [Causes and checks](../evidence/2026-12-29_ci_after_the_merge.md). On `5406afddc` [one Linux job failed](https://github.com/srtdog64/PergyraLang/actions/runs/52343997797/job/161931582715), out of memory. |
| Merge of every open line | `f8981f20c` joins PRs 21, 25 and 26, the shared checkout's local work, and the storage and release fixes. [Record](../evidence/2026-12-28_one_main_from_four_lines.md). Published as `5612d0b18`, where [CI failed](https://github.com/srtdog64/PergyraLang/actions/runs/52325935250) in five jobs. |
| Main before the merge | `f19f4637d` ([run](https://github.com/srtdog64/PergyraLang/actions/runs/52179275160)). [Record](../evidence/2026-12-27_growth_after_record.md). |
| PR 26 before the merge | `975bc73d4`. Each head it published had failing jobs. [Receipts](../evidence/2026-12-28_pr26_ci_receipts.md). |

macOS is left out of the green verdict until 2026-12-31, because the hosted
runners have no free quota. Its jobs stay in the workflow and count again
from 2027-01-01.

Lambda expressions are still refused by the default routes. The branch
`dot/verified-readiness26-sot-252r2` had a rewrite for single program shapes.
It was left out, and its commits stay under the local tag
`archive/2026-12-28/readiness26`.

[Current blocker](blocker.md) · [Gates](gates.md) · [Measurements](measurements.md) ·
[Remaining V1 work](../../agent_work_directives/v1_remaining_work_2026-12-05.md)
