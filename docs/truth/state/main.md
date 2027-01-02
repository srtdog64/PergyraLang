# Main and CI

Owner: Claude ([decision](../decisions/2027-01-01_claude_takes_the_remaining_work_back.md)).
Checked 2027-01-02 KST.

| Revision | Evidence |
|---|---|
| Main | Native releases Arrays with what they hold, the fields of objects, and `Option`, `Result` and enum values, and hands a value over at its last use. The owner's game leaves nothing. [Changes and checks](../evidence/2027-01-02_native_part_object_and_tag_release.md). CI result: [push history](https://github.com/srtdog64/PergyraLang/actions/workflows/ci.yml?query=branch%3Amain+event%3Apush). |
| Last fully green push | `be40ba9fb`, [37 of 37 jobs](https://github.com/srtdog64/PergyraLang/actions/runs/53212689996), macOS included. Native releases texts, records and values without a name by the evidence of each one. [Changes and checks](../evidence/2027-01-02_native_text_and_record_release.md). |
| Green push before it | `6cb761edb`, [37 of 37 jobs](https://github.com/srtdog64/PergyraLang/actions/runs/53144546061), macOS included. Native releases local number Arrays by the evidence of each value. [Cause and checks](../evidence/2027-01-01_native_number_array_release.md). |
| Red push before that | `98330e036`, [36 of 37 jobs green](https://github.com/srtdog64/PergyraLang/actions/runs/53110360960). The natively built driver exceeded its 14 GiB limit in the fixed-point job. The push made native return an Array that a parameter holds, give a stored value the type of its place, and take type declarations in any order. [What was wrong, and the checks](../evidence/2027-01-01_returned_arrays_and_stored_values.md). |
| Green push before that | `f60de4477`, [37 of 37 jobs](https://github.com/srtdog64/PergyraLang/actions/runs/53094797553), macOS included. A method changes its receiver only through `inout self`, and two arguments of one call no longer share storage. [Causes and checks](../evidence/2027-01-01_receivers_and_shared_arguments.md). |
| Red push of 89 commits | `3f742bbf2`, parser, diagnostic and proof work. [CI failed](https://github.com/srtdog64/PergyraLang/actions/runs/52970446954) in the Linux toolchain job, so nine jobs were skipped. |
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
