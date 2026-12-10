# Scoped reuse, slice 4

Observed on 2026-12-10 KST in Ubuntu-C-WSL (16 cores), for the
[scoped reuse directive](../../agent_work_directives/scoped_scan_reuse_2026-12-10.md)
under its [decision](../decisions/2026-12-10_scoped_reuse_before_sot_closure.md).
Base: `34a326da5` and its record `55c0699e5`. Each DRV-2, W1 and W2 run
used the 14 GiB address-space limit (`prlimit --as=15032385536`) and
1,800 s; `/usr/bin/time -v` gave times and peak RSS.

## Commit

`f54450204` seals three facts at birth: routine signatures, identity cells
and the routine instance inventory. The owner that builds each fact checks
it once and keeps the digest that check proved. A read compares that digest
with the fact's own; a fact without a seal, or rebuilt under another
digest, is checked in full as before. Under `--verify-reuse` every read of
a sealed fact repeats the full check and stops the compile on a
difference. Before, the signature check ran for every routine on every
route step, the inventory compared every pair of names on each of its seven
reads, and the identity cells repeated their check 145K times on the fixed
input.

The logical record fact builder pushes into local columns, and its
validation receipt checks the finished fact once instead of replaying the
whole fact and copying every column on each appended record.

## Fixed DRV-2 (input `c5cfa16b…`)

Release drivers, alternating with the `34a326da5` driver. Both stop at
`stage=collection_ownership_transition ordinal=7703` with the same stdout
on C and LLVM.

| Driver | C user, run 1 / 2 | LLVM user | Peak RSS (KiB), C |
|---|---:|---:|---:|
| `34a326da5` | 37.08 / 35.41 s | 40.45 s | 2,842,712 |
| `f54450204` | 29.01 / 29.20 s | 29.21 s | 2,663,384 |
| `f54450204 --verify-reuse` | 48.09 s | | |

The base under `--verify-reuse` took 50.35 s, with the same stdout.

## W1 and W2 on the DRV-2 source

| Run | `34a326da5`, user run 1 / 2 | `f54450204`, user run 1 / 2 |
|---|---:|---:|
| W1 source to MIR | 50.55 / 53.11 s | 48.79 / 50.51 s |
| W2 MIR to C | 90.73 / 93.59 s | 88.97 / 88.26 s |

Same outputs; peak RSS within 0.01%.

## Gates of the change

`sealed_member_read_verification_owner.sh` gains three probe modes. For
each fact it rebuilds the fact with content its full check refuses and
keeps the seal. With verification off the read still answers ready, and
the copy without the seal is refused. With verification on the read
stops.

## What stays open

The logical record receipt keeps its own `verification_replay` flag.
Moving it onto `--verify-reuse` made every readiness read replay the whole
fact, and the fixed DRV-2 run under `--verify-reuse` passed 1,800 s.
Slice 4's last step, one switch for every owner, is therefore not done for
this owner.

## Validation of `f54450204`

Native build, codegen bootstrap gen2 == gen3 (130,864 lines), driver
build (test profile), then in parallel:

- `ci-push-linux` all 156 steps (4,655 s), both sanitizer jobs, the
  runtime and scalar widening smokes, and the full driver bootstrap: the
  integrated MIR-consumer fixpoint gen2 == gen3 (233,701 lines, 1,484 s).
- The native oracle emission (826,604 lines, 780 s) and the 2,746-program
  sweep: C 1,531 equal, 494 refused, 3 other output, 74 admitted though
  native refuses; LLVM 1,091, 937, 0 and 42. No program changed class
  against the `34a326da5` run.
- DRV-2 C and LLVM with the test-profile driver stop at 7703 (C 343 s and
  LLVM 338 s user under the parallel load, 2,666,244 and 2,666,168 KiB).

The language word inventory needed no change. Total 7,197 s.
