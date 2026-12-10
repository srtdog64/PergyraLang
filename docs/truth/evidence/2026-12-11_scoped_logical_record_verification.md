# Scoped logical-record verification

Observed in Ubuntu-C-WSL on December 10–11, 2026 KST. The benchmark
compares two release installed drivers from
`8f2bf758c0688adddf94dd676481fbb68ae0428a`.
The candidate includes the six tracked source and test changes for this patch.
Both executables were checked in isolated copies. The other working-tree
changes are outside this comparison.

- Scoped [decision](../decisions/2026-12-10_scoped_reuse_before_sot_closure.md) and
  [work directive](../../agent_work_directives/scoped_scan_reuse_2026-12-10.md).
- Fixed DRV-2 MIR is 376,606,235 bytes, SHA-256
  `c5cfa16b7bf9b8185b49bc464aaf4aa9b9c7ea37389ff9f3bf863ddd351f29a6`.
- Candidate source patch SHA-256
  `61626d075c49b2b37cae80ef04f5384f79834847a1302cad407812db860e90b4`.
- Release driver SHA-256 before
  `256881baff1c5560776997f4673c2e3359fe3fa6200fa641e987859f57e8463c`,
  after `35a7f4cfdc15fce98e11e727b5543d0b9f28dcbee92762155367857600090803`.
- Every measured driver run used a 14 GiB address-space limit and 1,800 s.
  The run directory is `/root/pgy-scoped-reuse-20261210.pgnFLv` in WSL.

## Verification on fixed DRV-2

The [slice 4 record](2026-12-10_scoped_reuse_slice_4.md#what-stays-open)
records the previous timeout when logical-record replay was connected to
`--verify-reuse`. An instrumented build on the current fixed input recorded
1,555,865 logical-record readiness reads, 1,257,989 name lookups and
634,569 hits. The sampled full replay averaged 3.01 ms over 32 calls and
contained 699 records and 5,441 fields.

The logical-record owner now takes the driver verification switch.
Both hit and miss answers are checked against an independent name scan.
A positive read or explicit readiness check replays the full record
proof. It checks that the ordered row witnesses cover all declaration and
syntax IDs strictly once, that every indexed name resolves to its own
row, and that a field dependency resolves to an earlier record. The
digest, field validation, nested identity cells and physical ABI checks
still run. A negative read publishes no record row.

| Candidate with verification | Wall time | User time (s) | Peak RSS (KiB) |
| --- | ---: | ---: | ---: |
| C | 18:17.76 | 1089.51 | 3,147,688 |
| LLVM | 18:14.77 | 1086.58 | 3,146,936 |

Both reach the existing `Clone(source_c)` refusal in
`CompileSourceToC` (`stage=builtin-call node=3 row=142659`, exit 1).
Their diagnostics match the ordinary base run byte for byte. The base
driver's public `--verify-reuse` did not replay logical-record readiness,
so that run covered a smaller set of checks.

## Ordinary mode

The timed comparisons below ran sequentially on CPU 0 with the same
working directory and inputs. W1 reads
`src/self_hosted/compiler/driver/driver_rung2_main.pgy` via
`--emit-mir-json-verified`. W2 reads the fixed MIR via `--mir-json`.
DRV-2 uses `--mir-json-backend=c|llvm`.

| Run | Wall before → after (s) | User before → after (s) | Peak RSS before → after (KiB) |
| --- | ---: | ---: | ---: |
| W1 | 44.21 → 44.21 | 39.13 → 40.11 | 5,464,068 → 5,464,032 |
| W2, before then after | 70.71 → 73.99 | 64.37 → 67.74 | 6,426,808 → 6,427,088 |
| W2, after then before | 73.16 → 76.60 | 66.78 → 66.15 | 6,427,088 → 6,426,728 |
| DRV-2 C, paired means | 27.30 → 29.22 | 24.98 → 25.30 | 2,967,852 → 2,967,576 |
| DRV-2 LLVM, single pair | 28.83 → 27.38 | 25.02 → 26.13 | 2,967,288 → 2,967,384 |

The C row reports the maximum RSS of two runs per driver. W1 and W2
outputs match byte for byte. The SHA-256 matches are
`cc36de89839bbe98aef4674ac9e482a0c76068d09f93a75df153d0fd5c136645`
for MIR and `fd7043209f23eb795aed18d4c2532127e76f16663d5c0b02accbead8c05b043c`
for C. Ordinary DRV-2 diagnostics also match.

The two uninstrumented W2 comparisons measured an increase of 3.28 and
3.44 s with similar peak RSS. With the built-in stage trace enabled a
third pair measured 71.77 → 72.14 s wall, 65.08 → 65.59 s user, and
6,427,476 → 6,427,288 KiB. The reverse pair with line-buffered timestamps
measured 72.78 → 70.47 s wall, 65.98 → 64.04 s user, and
6,427,608 → 6,427,484 KiB. In that pair MIR-to-AST took 13.03 → 11.11 s,
and round-trip semantic verification took 25.23 → 24.76 s.
Both traces confirm W2 ran through AST reconstruction. The logical-record
replay changed here runs on the direct MIR route. These comparisons
leave ordinary-mode speed unresolved.

## Local checks

- Release installed-driver build and native C emission from
  `driver_bootstrap_main.pgy` completed. The native emission took 16:22.50
  and peaked at 2,523,948 KiB.
- The logical-record receipt gate passed on C and LLVM, including its
  stale receipt, changed field, invalid row order, missing name index and
  2,048-query controls.
- The sealed-member and source-MIR verification gates passed, including
  divergence rejection and artifact parity.
- The component contract gate passed, including 2,716 line-cap checks.

The candidate remains local. Full bootstrap convergence, the program
sweep, and the required CI run remain pending for this patch.
