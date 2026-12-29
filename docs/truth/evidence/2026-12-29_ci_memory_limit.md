# CI memory limit and the element copy · 2026-12-29 KST

Two changes. A second AI passed the element copy. The memory fix landed at
the user's word before its reviewer gave a verdict. The exchanges are in
[routine build memory](../../agent_work_directives/review_routine_build_memory_2026-12-29.md) and
[element copy](../../agent_work_directives/review_native_element_copy_2026-12-29.md).

## Why CI failed on `5406afddc`

[CI](https://github.com/srtdog64/PergyraLang/actions/runs/52343997797)
passed every Linux and Windows job except
[`self-host-fixed-point-join-linux`](https://github.com/srtdog64/PergyraLang/actions/runs/52343997797/job/161931582715).
That job runs each stage under a 14 GiB address space limit, and the natively
built driver ran out of it while it wrote its own MIR (`full_mir_oracle`).

Since `eb39e3821` the native compiler copies a record that is given to a call
beside a changed part of itself. Five functions of the MIR builder did that
once per lowered statement, so every table of the routine was copied each
time. One of them, `SelfMirRoutineAttachLastAbiTypeName`, held 4,407 MB of the
copies. The functions now assign the changed part and return the routine.

| Stage | Before | After | Limit |
|---|---:|---:|---:|
| `full_mir_oracle`, peak KB | 17,667,272 | 12,500,972 | 14,680,064 |
| `full_mir_seed`, peak KB | | 9,222,764 | 14,680,064 |

The local battery had passed the same stage because it ran without the limit.
The join job sets `PGY_SELFHOST_FULL_MIR_BULKHEAD=1`, and a local run has to
set it too. With it, the full driver bootstrap reaches `gen2 == gen3` at
635,829 lines in 5,105 s.

## The element copy

The native compiler gave an element of an `Array<String>` to a call without a
copy, and a later set, pop or drop freed it while the result was in use.
[Rule](../decisions/2026-12-29_element_given_to_a_call_is_copied.md). The
reviewer found a program the first candidate `8d69eea89` still got wrong. The
same cause had two more forms, and `a93fc7356` fixes all three.

| Generated programs | Fixed: right / wrong / refused | Main: right / wrong / refused |
|---|---|---|
| Result kinds and getter shapes, 224 | 202 / 0 / 22 | 38 / 104 / 82 |
| Place of the store and kind of change, 224 | 220 / 0 / 4 | 143 / 53 / 28 |
| Control flow around the call, 26 | 24 / 0 / 2 | 11 / 9 / 6 |
| Element that also leaves another way, 48 | 26 / 0 / 22 | 26 / 0 / 22 |

Right means the expected output on C under ASan and on LLVM. No program that
main compiled correctly is refused now.

Over the repository, 7,473 programs that import no compiler source have the
same verdict and MIR as on main, apart from the new cases and four programs
the exchange names. Of 137 programs that import compiler sources, main admits
98 and so does the change. It copies 2, 12 or 60 more texts there, out of
about 2,200 to 4,300 copies.

## Local run on the two changes together

`cdd2fef64` holds both. The full driver bootstrap under CI's limit reaches
`gen2 == gen3` at 635,829 lines, with `full_mir_oracle` at 12,502,032 KB. The
four Linux push shards ran at the same time on one machine:

| Shard | Steps passed | Seconds |
|---|---:|---:|
| self-host | 7 of 7 | 1,264 |
| preparation | 12 of 12 | 597 |
| core | 149 of 150 | 2,275 |
| self-host gates | 69 of 70 | 2,464 |

Two steps hit their time limits. Alone they pass:
`direct_mir_owned_string_reachable_proof.sh` in 286 s of 300 s, and
`effect_builtin_normalized_owner.sh` in 159 s of 240 s. Timed side by side
with main, the compile in each takes the same time (387 s against 389 s, and
210 s against 212 s). The Platform driver shard and the 2,746-program sweep
were not run again for these two changes.

## The rest of the run on `f8981f20c`

[CI after the merge](2026-12-29_ci_after_the_merge.md) was written before
these finished.

- The full driver bootstrap passes at `gen2 == gen3`, without the memory
  limit. Zone sync passes.
- The preparation contract failed on the three missing registry rows, which
  `1345d2e8e` adds.
- `ci-linux` failed on one native test that includes `openssl/evp.h`, which
  this machine does not have.
- The driver compiles its own source on C in 168 s at 11.9 GB and on LLVM in
  185 s at 10.8 GB.
- Sweep of 2,746 programs against `acf012fd0`:

| Route | Equal to native | Refused | Other | Extra | Refused by both |
|---|---:|---:|---:|---:|---:|
| Default C | 1,693 | 332 | 3 | 58 | 660 |
| Default LLVM | 1,652 | 373 | 3 | 47 | 671 |
