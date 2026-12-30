# Main and CI

GPT owns main ([decision](../decisions/2026-12-29_gpt_continues_the_remaining_work.md)). Checked 2026-12-31 KST.

## Current checkpoint (2026-12-31 02:50 KST)

- Published/local-tracking `main`: `b63acc44513fbd4007a65cc2986982fbd9d2646b`; sole remote branch. The [push CI](https://github.com/srtdog64/PergyraLang/actions/runs/52545337798) is terminal, 31 success / 5 failure / 1 skipped.
- Last fully green push CI: [run 52458953217](https://github.com/srtdog64/PergyraLang/actions/runs/52458953217) on `15d4987d742f8f4c5ecb977f4f212b50f7a33887`, 37/37. Later [Fuzz rotation](https://github.com/srtdog64/PergyraLang/actions/runs/52632150417) on b63 is not full push CI.
- Local sole `main` before this state-only update: `84295792b04c43d309182ef93739c6b0093d3589`, tree `1d66781ef493af97696377599409849ec6644718`; twelve commits ahead, zero behind, tracked clean. No new remote push.
- Local corrections: [C declarations](../../agent_work_directives/review_c_forward_declaration_2026-12-30.md), [LLVM intent symbols](../../agent_work_directives/review_llvm_intent_symbol_2026-12-30.md), [generated keyword inventory](../../agent_work_directives/review_keyword_inventory_regeneration_2026-12-30.md), lexer fixture expectations, [slice cast syntax](../../agent_work_directives/review_native_slice_cast_range_2026-12-31.md), [shared Slice/runtime rows](../../agent_work_directives/review_native_slice_runtime_inventory_2026-12-31.md), [checked Now return](../../agent_work_directives/review_native_checked_now_return_2026-12-31.md).
- Source parser corrections: [requires lists and logistics AST](../../agent_work_directives/review_selfhost_requires_list_logistics_2026-12-31.md), [unused classifier removal](../../agent_work_directives/review_remove_unused_intent_classifier_2026-12-31.md), [immutable record shorthand](../../agent_work_directives/review_selfhost_immutable_record_shorthand_2026-12-31.md). Both source seeds match native AST for the 198 manifest rows and 13 ordinary/async examples; 12/13 domain examples match, with zone vessel still unsupported. No installed-driver or semantic authority closure implied.
- Exact local gate results and incomplete installed-driver check: [gates](gates.md). No full CI or same-commit V1 closure. No known-red push.
- SoT remains 67 CLOSED / 11 BRIDGE / 2 ACTIVE (80). No row closed by these changes.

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
