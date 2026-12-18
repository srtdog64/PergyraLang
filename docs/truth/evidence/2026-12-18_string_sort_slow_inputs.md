# String ArraySort against slow-sort adversarial inputs · 2026-12-18 KST

User request: handle tczajka/slow-sort (standard-library sorts going
quadratic on 100 MB inputs with long common prefixes) in Pergyra too.
Work is on top of `d3442084f`, uncommitted.

## Before

Pergyra's `ArraySort` of `Array<String>` used the C library's `qsort` with
a `strcmp` comparator in three definitions:

- `src/runtime/pgy_runtime_array_sort_inline.h` (`pgy_array_sort_String`,
  emitted C);
- `src/runtime/pgy_runtime_lib_array_map_exports.h` (LLVM-linked symbol);
- the self-host C emitter's `CollectionRuntimeCStringSortBlock`
  (`pgy_as_sort`).

On this host (Ubuntu 24.04, glibc 2.39, whose qsort is a mergesort) a 4 MB
slow-sort libstdc++-pattern file sorted with the old runtime in 0.064 s and
a libc++-pattern file in 0.061 s. The published attack targets libstdc++,
libc++ and Rust sorts and did not reproduce on glibc here; the runtime
still depended on the C library's sort algorithm and rescanned a shared
prefix through strcmp on every comparison.

## Change

`src/runtime/pgy_runtime_string_sort_core.h` holds an in-place 3-way radix
quicksort with common-prefix skipping: no allocation, no C library sort,
recursion only into the two smaller partitions so the depth is O(log n),
and the byte order is strcmp's (unsigned chars, shorter prefix first). Both
runtime definitions call it; the self-host emitter emits the same algorithm
as `pgy_as_sort_range`.

`tests/runtime/string_sort_runtime_smoke.sh` (new; Makefile target
`string-sort-runtime-test-smoke`; push CI core step after
`string_array_sort_c_owner.sh`) checks strcmp-order equivalence (200 random
rounds with bytes 1..255, fixed edges with 0x80/0xff and prefixes) and two
slow-sort shapes: a bulk of one-byte strings beside two identical
1,000,000-byte strings, and 5,000 strings sharing a 1,024-byte prefix. Each
must sort in under 5 CPU seconds.

## Run

- The new sort sorted the same 4 MB libstdc++ and libc++ pattern files in
  0.007 s and 0.005 s, both ordered.
- `tests/runtime/string_sort_runtime_smoke.sh`: PASS.
- `tests/self_hosted/parity/codegen/string_array_sort_c_owner.sh` on the
  rebuilt native compiler and self-host driver: PASS (native C, native LLVM,
  default C, default C under ASan). The emitted default C now carries
  `pgy_as_sort_range`; the String sort no longer calls qsort or strcmp.
- `tests/repo/gate_script_reachability_smoke.py`: PASS (undeclared=0).

## Limits

- The old runtime did not show the published slowdown on this Linux host
  (glibc mergesort); the run demonstrates the new order and adversarial
  shapes on Pergyra's own implementation, not a repaired Linux regression.
  No Windows qsort measurement was made.
- ArraySort of Array<String> still has no general-route LLVM row; this
  change does not touch that route.
