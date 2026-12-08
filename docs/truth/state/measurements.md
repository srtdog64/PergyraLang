# Measurements

Owner: Claude lane (GPT root lane's work since 2026-11-19).
Checked 2026-12-09 KST. Each run records its own source and executable.

## Fixed DRV-2

The canonical input is 363,248,436 bytes, SHA-256
`ab7d3d61e1493616590a98420a181e35cd20f61bf50d04ef9d7a3ce677c4d991`. Every
run keeps a 14 GiB address-space limit and 1,800 s per target.

| Driver | Target | Wall time | Peak RSS (KiB) | Outcome |
|---|---|---:|---:|---|
| `27d478f43` | C | 24:40.34 | 10,350,144 | Exit 1 at collection ownership transition 7564 |
| `27d478f43` + change | C / LLVM | 1:11.23 / 1:11.71 | 10,350,240 / 10,349,984 | Exit 1 at 7564, same diagnostic |
| `2b8e240e5` | C / LLVM | 0:10.76 / 0:12.53 | 453,600 / 453,668 | Exit 1 at input: 228 retired Clone site lists; `fab843984` prints the same 229 lines |

[Run](../evidence/2026-12-08_drv2_consumer_repeated_work.md). The change
(`b94395a51`, `2b8e240e5`) removed two repeated operations. Address space
peaks at 9.9 GiB of 14 GiB at 7564 and the later stages never ran: memory is
the next limit. Since `13f7deb6e` the driver refuses this input while
reading it, so the next fixed input is
[OPEN](../decisions/2026-12-08_open_fixed_drv2_input_after_clone_calls.md).
Earlier stops: 7377 ([22:45](../evidence/2026-12-04_drv2_named_return_and_bool_literal.md)),
6150, 4954 (894 s), 4439; the 1438 stop of [2026-11-18](../../audits/selfhost_full_mir_independent_refusal_census_2026-11-18.md)
was on a different, 418,865,243-byte input.

## Default-route parity

2,746-program sweep on `f88f8ba41` ([run](../evidence/2026-12-08_list_loans_integration_and_member_path_copies.md)).
Columns cover the 2,028 programs the 2026-11-24 native rows admit.

| Target | Runtime equal | Refused by self-host | Other output | Admitted though native refuses |
|---|---:|---:|---:|---:|
| Default C | 1,501 | 524 | 3 | 73 |
| Default LLVM | 1,071 | 957 | 0 | 42 |

`array_destructure.pgy` (LLVM, last column) is a stale native row.
`direct_mir_*` sources: 734 files, 67,704 lines.

## Self-host compile

Installed driver compiling the compiler, one same-session pair per row: same MIR and C, peak RSS within 0.9% (rounds [2](../evidence/2026-12-08_selfhost_compile_repeated_work.md), [3](../evidence/2026-12-08_selfhost_call_identity_index.md), [4 and 5](../evidence/2026-12-09_selfhost_sealed_lookups_and_subtree_ranges.md), [6](../evidence/2026-12-09_selfhost_collection_scan_reuse.md)).
Ratio: (W1 + W2 + clang on the emitted C) / clang by wall time, new driver; clang 18.1.3 on that C, -O2 108.96 s, -O0 18.15 s (round 3). Load moves the ratio between rows more than a round does: round 5's driver gave 3.12 in its own session and 2.85 in round 6's. V1 target: 1.1 at -O2.

| Change | W1: source to MIR | W2: MIR to C | Ratio, -O2 / -O0 |
|---|---:|---:|---:|
| `e70595142` → `cc703bbb3` | 2:05.03 → 1:35.03 | 3:23.11 → 2:41.74 | 3.36 / 15.15 |
| `6e67ed3ba` → `179a14de5` | 1:40.54 → 1:49.05 | 3:08.69 → 2:14.14 | 3.23 / 14.40 |
| `179a14de5` → `8611badb4` | 1:49.05 → 1:44.53 | 2:14.14 → 2:06.62 | 3.12 / 13.74 |
| `8611badb4` → `58bcc68b9` | 1:26.30 → 1:24.38 | 1:55.48 → 1:52.35 | 2.81 / 11.84 |

## Corpus re-baseline

On 2026-12-05 the list was rebuilt from `git ls-files` at `b06b11a85`:
2,754 programs, 8 more than 2026-11-24. The native LLVM oracle from
`6d64455d5` admits 2,035 and refuses 719. A failed link deletes the shared
runtime object and breaks the links beside it on a cold cache; the five
examples the 2026-11-24 rows refuse fit that cause. Three `qubit` examples
vary per run. The sweeps above use the 2026-11-24 rows; next: `native_v2.tsv`.
