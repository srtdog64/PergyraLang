# Main and CI

Owner: Claude ([decision](../decisions/2027-01-01_claude_takes_the_remaining_work_back.md)).
Checked 2027-01-01 KST.

| Revision | Evidence |
|---|---|
| Main | Native releases local number Arrays by the evidence of each value, and the natively built driver stays under its memory limit again. [Cause and checks](../evidence/2027-01-01_native_number_array_release.md). CI result: [push history](https://github.com/srtdog64/PergyraLang/actions/workflows/ci.yml?query=branch%3Amain+event%3Apush). |
| Red push before it | `98330e036`, [36 of 37 jobs green](https://github.com/srtdog64/PergyraLang/actions/runs/53110360960). The natively built driver exceeded its 14 GiB limit in the fixed-point job. The push made native return an Array that a parameter holds, give a stored value the type of its place, and take type declarations in any order. [What was wrong, and the checks](../evidence/2027-01-01_returned_arrays_and_stored_values.md). |
| Last fully green push | `f60de4477`, [37 of 37 jobs](https://github.com/srtdog64/PergyraLang/actions/runs/53094797553), macOS included. A method changes its receiver only through `inout self`, and two arguments of one call no longer share storage. [Causes and checks](../evidence/2027-01-01_receivers_and_shared_arguments.md). |
| Green push before it | `084cdb4a9`, [37 of 37 jobs](https://github.com/srtdog64/PergyraLang/actions/runs/53041116806), macOS included. The driver compiles its own source again. [Causes and checks](../evidence/2027-01-01_main_builds_itself_again.md). |
| Red push before that | `3f742bbf2`, 89 commits of parser, diagnostic and proof work. [CI failed](https://github.com/srtdog64/PergyraLang/actions/runs/52970446954) in the Linux toolchain job, so nine jobs were skipped. |
| Green push of 2026-12-29 | `15d4987d7`, [37 of 37 jobs](https://github.com/srtdog64/PergyraLang/actions/runs/52458953217). |
| CI memory limit and the element copy | `8664bf3ce` to `cdd2fef64`. [Causes and checks](../evidence/2026-12-29_ci_memory_limit.md). |
| CI fixes after the merge | `1345d2e8e` to `b178c2bd2`. [Causes and checks](../evidence/2026-12-29_ci_after_the_merge.md). |
| Merge of every open line | `f8981f20c` joins PRs 21, 25 and 26, the shared checkout's local work, and the storage and release fixes. [Record](../evidence/2026-12-28_one_main_from_four_lines.md). |
| Main before the merge | `f19f4637d` ([run](https://github.com/srtdog64/PergyraLang/actions/runs/52179275160)). [Record](../evidence/2026-12-27_growth_after_record.md). |

`main` is the only branch, locally and on the remote. The macOS jobs count in
the green verdict again since 2027-01-01.

The default routes refuse three expression forms that native runs: tuple
values, lambda expressions and `reflect`. The refusal names the form and its
line. An earlier lambda rewrite for single program shapes was left out, and
its commits stay under the local tag `archive/2026-12-28/readiness26`.

SoT registry: 80 authorities, 67 CLOSED, 11 BRIDGE, 2 ACTIVE.

[Current blocker](blocker.md) · [Gates](gates.md) · [Measurements](measurements.md) ·
[Remaining V1 work](../../agent_work_directives/v1_remaining_work_2026-12-05.md)
