# Measurements

Owner: Claude lane (GPT root lane's work since 2026-11-19).
Checked 2026-12-08 KST. Each run records its own source and executable.

## Fixed DRV-2

The canonical input is 363,248,436 bytes, SHA-256
`ab7d3d61e1493616590a98420a181e35cd20f61bf50d04ef9d7a3ce677c4d991`. Every
run keeps a 14 GiB address-space limit and 1,800 s per target.

| Driver | Target | Wall time | Peak RSS (KiB) | Outcome |
|---|---|---:|---:|---|
| `27d478f43` | C | 24:40.34 | 10,350,144 | Exit 1 at collection ownership transition 7564 |
| `50565ee43` | C | 1:11.23 | 10,350,240 | Exit 1 at 7564, same diagnostic |
| `50565ee43` | LLVM | 1:11.71 | 10,349,984 | Exit 1 at 7564, same diagnostic |

[Run](../evidence/2026-12-08_drv2_consumer_repeated_work.md). No target
reached final lifetime verification or emission, and none published an
artifact. `13d31d6e1` removed two repeated operations, so wall time is far
from its limit. Address space peaks at 9.9 GiB of 14 GiB at the stop, and
the stages after 7564 have never run on this input: memory is the next
limit. Earlier stops on this input were 7377 (22:45,
[run](../evidence/2026-12-04_drv2_named_return_and_bool_literal.md)), 6150,
4954 (894 s) and 4439.

The 1438 stop of
[2026-11-18](../../audits/selfhost_full_mir_independent_refusal_census_2026-11-18.md)
was on a different, 418,865,243-byte input and is not comparable.

## Default-route parity

2026-12-08 sweep of the 2,746-program corpus on `f0dcea695`
([run](../evidence/2026-12-08_destructure_route_and_platform_full_repairs.md)).
The columns cover the 2,028 programs the 2026-11-24 native rows admit.

| Target | Runtime equal | Refused by self-host | Other output | Admitted though native refuses |
|---|---:|---:|---:|---:|
| Default C | 1,484 | 541 | 3 | 73 |
| Default LLVM | 1,071 | 957 | 0 | 42 |

- The new LLVM row in the last column, `array_destructure.pgy`, is a stale
  native row: the current native compiler admits it with the same output.
- `direct_mir_*` sources: 733 files, 67,590 lines.
- The [2026-12-06 sweep](../evidence/2026-12-06_record_sharing_guard_and_review_repairs.md) had 1,468 and 1,065 equal.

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
