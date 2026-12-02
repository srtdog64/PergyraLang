# Work-buffer reuse across pipeline stages

Measured on 2026-11-28 KST in Ubuntu-C-WSL on an AMD Ryzen 7 5700X. The
[installed release driver](2026-11-28_collection_clone_definition_ownership.md)
had SHA-256 `d94571bf56ed3eef492b82933a23fb4e8be9717a8f63ce6861affd962df0d63c`.
It published verified MIR and emitted C and LLVM from it. Clang 18.1.3
compiled the emitted programs and the C controls at `-O2`.

Each stage fills a 64 MiB `Array<Int>` and reads the same sampled checksum.
The last two stages in the recovery case need two simultaneously live
buffers. The rejected candidate supplies the index used to read the last
committed buffer. Substituting the candidate for the committed buffer at
that read changed the checksum from 54,739,100 to 54,739,101 on both targets.

C controls allocate per stage, allocate a single arena for the entire
batch, or reuse manually reserved storage. The two Pergyra variants
allocate per stage or explicitly reuse storage using `inout` and
`ArraySet`. Both Pergyra variants use automatic retirement. Initial
Pergyra construction grows the array with `ArrayPush`. The C controls
reserve the known size on allocation.

## Timing and live heap

Ratios give C baseline time divided by Pergyra reuse time. They are ranges
of paired medians across the two batches and both emitted targets. Each
batch shuffled execution order and ran on a fixed logical CPU for five
or seven repetitions. Other WSL jobs were active.

| Workload | Per-stage C | Batch arena C | Reused C |
| --- | ---: | ---: | ---: |
| One stage | 0.753–0.951 | 0.772–0.899 | 0.866–0.989 |
| Ten stages | 2.685–2.973 | 2.596–3.275 | 0.590–0.761 |
| Ten stages with rollback | 1.932–2.123 | 2.118–2.331 | 0.785–0.884 |

For ten normal stages, Pergyra reuse reduced allocation and release
calls from ten to one each and resize calls from 220 to 22. Peak live
heap was about 64 MiB for either Pergyra variant and for per-stage or
reused C. The batch arena used about 640 MiB. Recovery required about
128 MiB for both Pergyra variants, per-stage C and reused C. These are
live usable heap bytes measured at allocator calls, including rounding.
The separate peak RSS and minor page fault counts are in the raw record.

All 28 workload and implementation pairs produced the expected result,
passed ASan, UBSan and leak checks, and left zero live heap in the
allocation counter. This includes the recovery commit branch. Timing
covered the one-stage, ten-stage and rollback workloads.

## Inferred reuse

The minimal `items = Refill(items)` fixture moves the parameter to a local,
updates it and returns that local. A companion fixture uses the original
after the call. The native copy report recorded zero copies for the move
and one copy for the continued read. The installed driver published MIR
for both. Both emitters then refused with
`owned array result has no fresh or transferred storage owner`.

The [result recipe](../../../src/self_hosted/compiler/owned_storage_result_recipe_owner.pgy)
recognizes a direct parameter return. The fixture returns that storage
through a local, and neither routine has a collection ownership fact in
the emitted MIR. A passing inferred-reuse follow-up requires one transferred
owner and zero copies in the first fixture, and independently owned
buffers printing `1` and `2` in the second. Both targets must retire the
resulting owners and keep refusing a missing ownership fact. The measured
speedups above come from explicit reuse. They establish a target for this
case, with tuned C reuse still faster.

The sources, generated outputs, run commands and measurements are archived
locally under `.agents/references/benchmarks/ownership-reuse-pipeline-2026-11-28/`.
The reference PDF is archived under `.agents/references/papers/perceus-pldi21.pdf`.
[Perceus, PLDI 2021](https://www.microsoft.com/en-us/research/wp-content/uploads/2021/06/perceus-pldi21.pdf)
