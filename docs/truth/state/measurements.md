# Measurements

Owner: Claude lane (GPT root lane's work since 2026-11-19).
Checked 2026-12-07 KST. Each run records its own source and executable.

## Fixed DRV-2

The canonical input is 363,248,436 bytes, SHA-256
`ab7d3d61e1493616590a98420a181e35cd20f61bf50d04ef9d7a3ce677c4d991`. Every
run keeps a 14 GiB address-space limit and 1,800 s per target.

| Driver | Target | Wall time | Peak RSS (KiB) | Outcome |
|---|---|---:|---:|---|
| `ec79208ba` | C | 22:45.75 | 10,210,260 | Exit 1 at collection ownership transition 7377 |
| `ec79208ba` | LLVM | 22:47.13 | 10,210,292 | Exit 1 at collection ownership transition 7377 |

[Run](../evidence/2026-12-04_drv2_named_return_and_bool_literal.md). Both
targets refused before final lifetime verification and emission, and
neither published an artifact. The preceding stops on this input were 6150
([run](../evidence/2026-12-04_drv2_owned_record_array_replay.md)), 4954
([run](../evidence/2026-12-03_drv2_inout_loop_reentry_replay.md)) and 4439
([run](../evidence/2026-12-03_drv2_returned_clone_replay.md)). Wall time
rose from 894 s at the 4954 stop to 1,366 s, and peak RSS from 8.1 GiB to
9.7 GiB.

The 1438 stop of
[2026-11-18](../../audits/selfhost_full_mir_independent_refusal_census_2026-11-18.md)
was on a different, 418,865,243-byte input and is not comparable.

The head driver (`a4aa10215` and later) has not been run on the input.

## Default-route parity

2026-12-06 sweep of the 2,746-program corpus on `b5725bdbf`
([run](../evidence/2026-12-06_record_sharing_guard_and_review_repairs.md)).
It differs from the [census](../evidence/2026-12-05_v1_distance_census.md)
only in three programs now refused on default LLVM. The columns cover the
2,028 programs the native oracle admits.

| Target | Runtime equal | Refused by self-host | Other output | Admitted though native refuses |
|---|---:|---:|---:|---:|
| Default C | 1,468 | 552 | 8 | 72 |
| Default LLVM | 1,065 | 963 | 0 | 41 |

- 399 of the refusals are front-end receipts, the same programs on both
  targets. Back-end refusals: 153 on default C, 563 on default LLVM.
- `direct_mir_*` sources: 729 files, 67,043 lines.
- The [2026-11-30 sweep](../evidence/2026-11-30_parser_and_loops_integrated.md) had 1,443 and 1,033 equal.

## Corpus re-baseline

On 2026-12-05 the corpus list was rebuilt from `git ls-files` at
`b06b11a85` (`examples/`, `tests/cases/`, and the codegen and MIR-lowering
fixture directories): 2,754 programs, 8 more than the 2026-11-24 list. The
native LLVM oracle built from `6d64455d5` admits 2,035 and refuses 719. A
second pass refused two admitted examples: a failed link deletes the shared
runtime object and breaks the links beside it on a cold cache. The five
examples the 2026-11-24 rows refuse head that list and fit the same cause.
Three `qubit` examples print different output on each run. The sweeps above
still use the 2026-11-24 rows; the next baseline uses `native_v2.tsv`.
