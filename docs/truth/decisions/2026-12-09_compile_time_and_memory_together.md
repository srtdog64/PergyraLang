# Reduce compile time and peak memory together

Status: ACCEPTED on 2026-12-09.

Decided by the user: "속도와 메모리 같이 줄여야할거같은데?", then "그렇게해라"
to the Claude lane's proposal below.

## Rule

- Each optimization round reports wall time, user time and peak RSS on the
  same input for the old and new executables. This covers the installed
  driver compiling the compiler (W1: source to MIR, W2: MIR to C) and the
  installed driver consuming the fixed DRV-2 input.
- A change must not raise either number. A change that lowers one and
  raises the other is recorded as a trade, with both numbers, and needs its
  own decision. Runs of the same executable vary by about 0.1% in peak RSS
  ([run](../evidence/2026-12-08_selfhost_compile_repeated_work.md)).
- Before memory work changes code, a measurement names the data that holds
  the peak in each stage and the owner that builds it.
- Prefer changes that remove a repeated operation or a whole-program copy.
  Those lower both numbers. A cache or reuse table that keeps more data
  alive is the trade this rule guards against. Round 6 lowered W1 user time
  6 to 10% and raised peak RSS 0.9% (W1) and 0.7% (W2)
  ([run](../evidence/2026-12-09_selfhost_collection_scan_reuse.md)).
- The limits stay: 14 GiB address space and 1,800 s per run. No allowance
  is raised.

No memory target number is set. The compile-time target stays at 1.1 at
`-O2` ([measurements](../state/measurements.md)).

## Why

Rounds 2 to 6 lowered time and only checked that memory did not grow. Peak
RSS stayed at about 5.4 GiB for W1 and 7.3 GiB for W2. On the fixed DRV-2
input the consumer reached 9.9 GiB of the 14 GiB address space at routine
7564, and the later stages never ran. Memory is the limit that the V1
ownership goal reaches next.

Extends [the 2026-12-08 decision](2026-12-08_drv2_optimization_alongside_v1.md),
whose rules stay.
