# Large-array cleanup and overlapping buffers

Measured on 2026-11-28 KST in Ubuntu-C-WSL on an AMD Ryzen 7 5700X.
The native binary came from `695a28193b0949e5dbfcb1a3ae45f19bbe5b8318`
and had SHA-256 `cebe9cf32e521c59e379c4314d3a09bd08ffd23b0a32b87158f279540e74d768`.
The installed self-host release driver had SHA-256
`d94571bf56ed3eef492b82933a23fb4e8be9717a8f63ce6861affd962df0d63c`.
Its provenance is in the [ownership-at-copy run](2026-11-28_collection_clone_definition_ownership.md).

## Source comparison

Both programs build the same arrays and print a checksum of their first and
last elements. One repeats a 262,144-element `Array<Int>` 64 times. The other
repeats a 4,194,304-element array 16 times. The logical buffer sizes are
1 MiB and 16 MiB. In the inline loop the only source difference is an
`ArrayDrop(values)` after the last read.

Self-host source-to-MIR publication and general MIR emission admitted both
loop variants on C and LLVM. The outputs agreed with the expected checksums
and passed ASan, UBSan and leak checks. The allocation and actual release
call counts agreed within each pair. Both policies used the same peak live
heap. The checksum did not validate reclamation on the native compiler.
Native C and LLVM omitted all 64 or all 16 releases in the automatic runs,
and leak checks reported 64 MiB or 256 MiB respectively. This held for
inline and returned arrays. The native manual controls passed the leak
check. The leaking pairs were excluded from timing.

## Release placement experiment

The installed driver refused the manual source when the array was returned
from a builder. Its MIR publication reported unproved release provenance.
The unchanged automatic C and LLVM artifacts build the next array before
releasing the previous binding. The early-release control moves just the
release before the builder call in those generated artifacts. The builder
takes only scalars and produces fresh storage. The two artifacts at each
size produced the same checksum, passed the sanitizer checks and made the
same allocation, resize and release calls.

Clang 18.1.3 compiled the generated code at `-O2`. Two batches alternated
execution order for 11 and 17 pairs on fixed logical CPUs. The table gives
the range of paired overhead medians across those batches. Other WSL jobs
were active during measurement. Peaks are the live usable heap after
allocator calls, including glibc rounding. The counter samples application
allocations and does not observe intermediate storage inside `realloc`.

| Buffer | Source automatic vs manual, C | Source automatic vs manual, LLVM | Late vs early, C | Late vs early, LLVM | Early → late live heap bytes |
| --- | ---: | ---: | ---: | ---: | ---: |
| 1 MiB | +4.1% to +15.7% | +2.9% to +4.1% | +14.7% to +32.9% | +18.8% to +28.6% | 1,052,656 → 2,105,312 |
| 16 MiB | −2.2% to +2.3% | +4.9% to +6.1% | +29.9% to +44.3% | +40.7% to +52.5% | 16,781,296 → 33,562,592 |

At 16 MiB the peak RSS was about 18 MiB early and 34 MiB late in both
backends. In seven additional pairs, median minor page faults were about
8,279 early and 16,471 late. The source and placement comparisons measure
buffer lifetime. Executed `Clone` and optional flag costs are modeled in
the [ownership cost contract](../../semantics/27_ownership_clean.md#executed-clones-and-drop-flags).

The fixtures, generated-code diff, preflight results and paired samples
are in `.tmp/ownership-large-gtQgFv/report.json` on the measurement host.
