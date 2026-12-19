# Four-leg backend fuzz with sanitized C · 2026-12-19 KST

`fuzz_backend_parity_generator_parity.sh` on top of `08797a87c`. CI runs it
only in the `ci-linux` job of the weekly `Platform full` workflow: three
fixed seeds of 12 cases and one seed of 12 taken from the run number, 48
cases a week.

## Before

Every compile in the gate went through the default route, the installed
self-host driver: the generator on C and LLVM, then each generated case on
C and LLVM. The native pipeline never ran, so the gate compared default C
with default LLVM only. No leg ran under a sanitizer.

The generator renders one of nine fixed program templates with two
parameters (1 to 17 and 1 to 9): at most 1,377 distinct programs.

## Change

- Each case now runs on four legs, native C, native LLVM, default C and
  default LLVM, and every leg must exit 0 with the stdout and stderr of
  native C.
- On Linux, the C that native and default C emit (`--emit-c`) is built
  with gcc `-fsanitize=address,undefined -fno-sanitize-recover=undefined`
  and the emitted-C flags `-fwrapv -fno-strict-aliasing`, and must exit 0
  with the stdout of native C. `PGY_FUZZ_SANITIZE=0` turns this off and the
  PASS line says so; other systems default to off because MinGW ships no
  libasan.
- Leak detection stays off. On every template both C routes leak the
  intermediate String of `Log(Concat("..", ToString(n)))`: native the
  `ToString` result, default C the `Concat` result. LeakSanitizer also drops
  buffered stdout when it reports, so an output comparison under it fails
  for that reason alone.

## Runs

gcc 13.3.0 in WSL Ubuntu 24.04, native `pgy` and the slice-1 test driver
(`/root/sweep/driver_g4`, `08797a87c` plus the
[readiness-28 change](2026-12-19_readiness28_release_paths.md)).

| Seeds | Cases each | Result | Wall time each |
|---|---:|---|---:|
| 1, 42, 1001 (CI matrix), 2026 (campaign default) | 12 | all pass | 21 to 23 s |
| 7, 8, 9, 10, 11 | 60 | all pass | 91 to 95 s |

Three wrapped compilers check that the gate fails where it should:

| Fault | Where the gate stops |
|---|---|
| Native LLVM compiles the case with one more `Log` line | `generated case 0 native-llvm stdout` parity FAIL |
| Default emitted C writes one byte past a 1-byte heap block | `default-c failed under ASan+UBSan`, `store to address … with insufficient space` |
| Default emitted C shifts an `int` by 40 | `default-c failed under ASan+UBSan`, `shift exponent 40 is too large` |

## What it does not cover

The cases are still the nine templates; a larger count or a rotated seed
mostly repeats them. Ownership shapes (Array or String arguments, moves,
`inout`, record fields, early returns in loops) need a generator that
combines statements and expressions. The LLVM legs run without a
sanitizer.
