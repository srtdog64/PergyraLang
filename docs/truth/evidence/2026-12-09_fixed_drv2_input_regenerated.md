# Fixed DRV-2 input regenerated at `ccbd03707`

Observed on 2026-12-09 KST in Ubuntu-C-WSL, following the
[decision](../decisions/2026-12-09_fixed_drv2_input_regenerated.md) to
regenerate the input. The tree is `ccbd037075cb3ace9a7d73721ad2911af9022822`.
Each run used the 14 GiB address-space limit (`prlimit --as=15032385536`) and
1,800 s (`timeout`). `/usr/bin/time -v` gave the times and peak RSS, and a
1 s sampler read `VmRSS` from `/proc`. The machine has 16 cores. Another
lane's timing runs (W1 and W2, about 10 minutes) overlapped these runs and
the load average was 1.45 at the start, so the wall times are loaded. User
time and peak RSS are the comparable numbers.

## Inputs

| Item | SHA-256 |
|---|---|
| Installed driver `bin/pgy-self-driver`, release profile, built by `make` from the compiler sources of `dc32f795d` (the same as `ccbd03707`) | `b83b651ad5838dee7e3541103522b1d3b886b1f08e0e5fbb69179adff195e982` |
| `bin/pgy` | `838c13fd38a7ed4660c82aac08e38d1481219d98fb92b3ab0bee4261f2f9bf43` |
| `src/self_hosted/compiler/driver/driver_rung2_main.pgy` | `dae71bb477c545ded203d6bfdf56976004152aea3891d48ef40cb82499b5325c` |

The root source file is unchanged since 2026-11-30; the modules it imports
are not.

## The new input

    bin/pgy-self-driver --emit-mir-json-verified \
        src/self_hosted/compiler/driver/driver_rung2_main.pgy \
        -o .tmp/drv2-regen-ccbd03707/canonical.mir.json

Exit 0. The file is 375,653,097 bytes, SHA-256
`c235d08561a7cea40e4f233b9a7e44a55337b5fe3c700e0c4ba120e91362aed3`. The
old input was 363,248,436 bytes (`ab7d3d61…`).

## Runs

| Run | Command | Exit | Wall | User | System | Peak RSS (KiB) |
|---|---|---:|---:|---:|---:|---:|
| W1, producer | above | 0 | 1:07.92 | 60.44 s | 7.06 s | 5,544,020 |
| W2 on the new input | `--mir-json IN --observe-mir-consumer-stages -o w2.c` | 0 | 1:44.41 | 96.64 s | 7.86 s | 7,588,192 |
| DRV-2, C | `--mir-json-backend=c IN --observe-mir-consumer-stages -o drv2.c` | 1 | 1:31.96 | 79.10 s | 12.73 s | 11,195,864 |
| DRV-2, LLVM | `--mir-json-backend=llvm IN --observe-mir-consumer-stages -o drv2.ll` | 1 | 1:29.22 | 75.97 s | 13.07 s | 11,195,812 |

W2 wrote 28,046,952 bytes of C. The ratio rows in
[measurements](../state/measurements.md) still time W2 on its own input
(`59a16573…`); this row is not one of them.

Both DRV-2 targets stop at the same place:

    CODEGEN ERROR: direct MIR scalar CFG program routine admission stage is
    invalid: stage=collection_ownership_transition ordinal=7689 block=-1 row=-1 source=

Stage markers in order: input, projection, scalar route, graph plan, then
the refusal. On the old input the last stop was routine 7564
([run](2026-12-08_drv2_consumer_repeated_work.md)). The two inputs differ,
so 7689 and 7564 are not compared.

## Memory over time, DRV-2 C

| Time (s) | 11 | 22 | 32 | 42 | 53 | 63 | 73 | 83 | 90 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| RSS (MiB) | 971 | 1,247 | 1,675 | 2,449 | 3,407 | 5,303 | 7,547 | 9,587 | 10,910 |

RSS rose 1.3 GiB in the last 7 s before the stop at routine 7689.
The routines after 7689 and the later stages (clone-site check, partition,
extension preparation, seal, lifetime verification and emission) have not
run. Peak RSS is 10.7 GiB of the 14 GiB address-space limit.

The run did not show which data holds the peak; a heap breakdown comes
next.
