# Scoped reuse, slices 1 to 3

Observed on 2026-12-10 KST in Ubuntu-C-WSL (16 cores), for the
[scoped reuse directive](../../agent_work_directives/scoped_scan_reuse_2026-12-10.md)
under its [decision](../decisions/2026-12-10_scoped_reuse_before_sot_closure.md).
Base: main `a03ef86f4` (`a1608bfb3` compiler source). Each DRV-2 and W1 run
used the 14 GiB address-space limit (`prlimit --as=15032385536`) and
1,800 s; `/usr/bin/time -v` gave times and peak RSS.

## Commits

| Commit | Change |
|---|---|
| `1a1792b8d` | The decision and the directive |
| `2eab27894`, `cbcd95d61` | Slice 1: route admission builds each routine's fact index once for the three Array ABI scans (34,434 builds for 8,905 routines before) |
| `e5cf80ce6` | Slice 2: routine and instruction member readers jump over `blocks` and the expression graphs with bounds sealed at admission; `--mir-json-backend=c\|llvm ... --verify-reuse` checks every jump |
| `773271455` | Slice 3, DRV-2 and W2 rows: call lookups by syntax id, logical record rows by a name index, dominating values per local, alias resolved once per ABI layout lookup |
| `a546e9493` | Fix for `e5cf80ce6`: the CLI request carries the backend flags as `Bool` values. The native compiler refused the struct payload bound by a match case, so the native oracle emission of the driver failed (found by the validation of `773271455`) |
| `34a326da5` | Slice 3, W1 rows: struct and Option layout rows by a name index, loop body assignments by subtree range, one length per hashed String; `--emit-mir-json-verified SRC --verify-reuse -o OUT` |

## Fixed DRV-2 (input `c5cfa16b…`)

Release drivers built by `tests/self_hosted/parity/driver/self_host_compiler_build.sh`,
alternating on a quiet machine (load 1.0). Every run stops at
`stage=collection_ownership_transition ordinal=7703`; the slice 3 and final
drivers' stdout is byte-identical to the base's on both targets.

| Driver | C user, run 1 / 2 | LLVM user | Peak RSS (KiB), C |
|---|---:|---:|---:|
| `a1608bfb3` | 68.40 / 68.18 s | 68.16 s | 3,273,024 / 3,273,336 |
| `773271455` | 34.48 / 36.27 s | 36.09 s | 2,843,768 / 2,843,832 |
| `34a326da5` | 36.13 / 33.93 s | 35.53 s | 2,842,776 / 2,842,776 |

User time falls 49% and peak RSS 13%. Earlier in the same session slice 1
alone gave 60.29 / 57.84 s and 2,799,304 KiB, and slices 1 and 2 gave
44.81 / 44.96 s and 2,843,768 KiB: the sealed bounds of slice 2 hold about
43 MB, which slice 1's release of route admission indexes more than pays.

## W1 on the DRV-2 source

`--emit-mir-json-verified src/self_hosted/compiler/driver/driver_rung2_main.pgy`,
alternating:

| Driver | User, run 1 / 2 | Peak RSS (KiB), run 1 / 2 |
|---|---:|---:|
| `773271455` | 63.78 / 60.17 s | 5,461,436 / 5,461,420 |
| `34a326da5` | 48.36 / 48.24 s | 5,461,228 / 5,461,504 |
| `34a326da5 --verify-reuse` | 63.35 s | 5,462,076 |

All five outputs are byte-identical (`ffb2e41f…`). A first version kept
one subtree end per arena node and raised peak RSS by about 1.6 MB; the
landed one checks the pre-order once and walks to each loop body's end.

## Gates of the change

- `source_mir_reuse_verification_owner.sh` (new, push CI): the name index
  answers like the scan on C and LLVM for unique, duplicate, other-kind and
  missing names; an emptied index misses `B` when verification is off and
  stops with "MIR name row index differs from the row scan for B" when it
  is on; a read against a family of another size stops; five programs give
  identical MIR with and without `--verify-reuse`.
- `logical_record_validation_receipt_owner.sh` and
  `sealed_member_read_verification_owner.sh` pass on the final driver.
- The native oracle emission of the final tree passed (826,525 lines).

## Validation of `773271455`

Codegen bootstrap gen2 == gen3 (130,789 lines), driver build, `ci-push-linux`
all 155 steps, both sanitizer jobs, the 2,746-program sweep (the counts of
`101942109`: C 1,531 equal, 494 refused; LLVM 1,091 and 937; no program
changed class against the slice 1 run), DRV-2 C and LLVM at 7703. The native oracle emission failed with 6 errors, fixed by `a546e9493`;
the full driver bootstrap was not run.

## Validation of `34a326da5`

Native build, codegen bootstrap gen2 == gen3 (130,864 lines), driver
build (test profile), then in parallel:

- `ci-push-linux` all 156 steps (5,468 s), both sanitizer jobs, the
  runtime and scalar widening smokes, and the full driver bootstrap: the
  integrated MIR-consumer fixpoint gen2 == gen3 (233,672 lines, 1,906 s).
- The native oracle emission (826,525 lines, 985 s) and the 2,746-program
  sweep: C 1,531 equal, 494 refused, 3 other output, 74 admitted though
  native refuses; LLVM 1,091, 937, 0 and 42. These are the counts of
  `773271455`.
- DRV-2 C and LLVM with the test-profile driver stop at 7703 (C 458 s and
  LLVM 463 s user under the parallel load, 2,844,904 and 2,845,624 KiB);
  the release numbers are in the table above.

The language word inventory needed no change. Total 8,614 s.
