# Cleanup in repeated aggregate processing

Measured on 2026-11-28 KST using the same Ubuntu-C-WSL host and
[pinned binaries as the large-array run](2026-11-28_ownership_cleanup_large_array_overlap.md).
Native C and LLVM used the native pipeline. The installed self-host driver
published verified MIR and emitted C or LLVM from it. Clang 18.1.3 built
the outputs at `-O2` for timing.

## Inputs and controls

Every program emits an independently checked checksum. In the scoped
variant, the same builder and read-only scorer run inside a batch function
that returns an `Int`. In the wide variant, the caller builds the aggregate
and calls the scorer inside the loop. The snapshot control clones the
whole `Array<String>` immediately before the same read-only scorer. The
reuse variant initializes one fixed-length `Array<Int>` and replaces each
element in place before scoring each batch.

| Shape | Batches | Contents per batch |
| --- | ---: | --- |
| `Array<String>` | 16 | 32,768 owned strings of 96 or 112 bytes |
| Two collection fields | 16 | 32,768 integers and 32,768 owned strings |
| Nested record | 16 | The same contents, with the integers inside a child record |
| `Array<Row>` | 16 | 131,072 records with two `Int` fields |
| Fixed `Array<Int>` buffer | 64 | 262,144 integers |

The timed pairs passed ASan, UBSan and leak checks. Two runs alternated
execution order for 15 and 17 pairs on fixed logical CPUs. The table
reports the range of paired medians. Peak live heap counts application
allocations after allocator calls, including glibc rounding.

## Installed self-host results

| Source change | Peak live heap | Time reduction, C | Time reduction, LLVM |
| --- | ---: | ---: | ---: |
| Two collection fields, wide to scoped | 8,142,832 → 4,071,424 bytes | 13.2–15.2% | 15.3–17.6% |
| Nested record, wide to scoped | 8,142,832 → 4,071,424 bytes | 15.9–17.0% | 13.4–15.1% |
| Fixed `Array<Int>`, wide to scoped | 2,105,312 → 1,052,656 bytes | 10.9–20.1% | 5.2–9.5% |
| Fixed `Array<Int>`, scoped to reuse | 1,052,656 bytes both ways | 53.7–57.9% | 73.1–80.8% |
| `Array<String>`, clone to direct read | About 7.51 → 3.75 MiB | 48.1–49.9% | 76.9–77.1% |

The record pairs had equal allocation and real release counts. Reuse
reduced the final buffer releases from 64 to one. The direct-string-read
variant ran the same read-only scorer and released 524,304 allocations.
The clone variant released 1,048,608.

## Excluded timings

- The self-host wide `Array<String>` leaked 55,541,760 bytes on each
  backend. The scoped version passed. Both native variants passed and
  used a peak of 3,936,272 bytes.
- The native clone variant leaked 118,489,088 bytes per backend. Native
  runs of the two records also leaked in both scopes. The native
  fixed-length buffer retained its final 1 MiB allocation in the reuse
  case and leaked the 64 batches in the rebuild cases.
- `Array<Row>` leaked 16 MiB on each route and backend for both scopes.
  All cases emitted code and matched the checksum before leak checking.

The fixtures, allocator counts, leak summaries and raw timing pairs are
in `.tmp/ownership-aggregates-HTytjn/report.json` on the measurement host.
