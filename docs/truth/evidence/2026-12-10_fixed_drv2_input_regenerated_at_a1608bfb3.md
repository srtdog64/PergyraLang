# Fixed DRV-2 input regenerated at `a1608bfb3`

Observed on 2026-12-10 KST in Ubuntu-C-WSL (16 cores), following the
[decision](../decisions/2026-12-10_fixed_drv2_input_carries_local_refs.md)
to regenerate the input. The tree is main
`a1608bfb31aca94b4772a5ec45f3e74f90330adf` with no source change. Each run
used the 14 GiB address-space limit (`prlimit --as=15032385536`) and
1,800 s (`timeout`); `/usr/bin/time -v` gave the times and peak RSS. Load
average was 1.0, from these runs alone.

## Inputs

| Item | SHA-256 |
|---|---|
| Release driver, built by `tests/self_hosted/parity/driver/self_host_compiler_build.sh` (default profile) from the tree | `3ac451b75bf312056bf0d0bb8add660181c48eb95c15dad04a7166a0d38a118b` |
| `bin/pgy` | `838c13fd38a7ed4660c82aac08e38d1481219d98fb92b3ab0bee4261f2f9bf43` |
| `src/self_hosted/compiler/driver/driver_rung2_main.pgy` | `dae71bb477c545ded203d6bfdf56976004152aea3891d48ef40cb82499b5325c` |

## The new input

    DRIVER --emit-mir-json-verified \
        src/self_hosted/compiler/driver/driver_rung2_main.pgy \
        -o .tmp/drv2-regen-a1608bfb3/canonical.mir.json

Exit 0. The file is 376,606,235 bytes, SHA-256
`c5cfa16b7bf9b8185b49bc464aaf4aa9b9c7ea37389ff9f3bf863ddd351f29a6`. 82 rows
carry `expr1_local_refs` and 6 LocalRefs have the form
`match:<case InstructionId>:<payload ordinal>`. The old input was
375,653,097 bytes (`c235d085…`) and had neither.

Two other drivers built from the same compiler source (`101942109`) gave the
same bytes: a release driver and the test-profile driver of the
[integration run](2026-12-09_general_route_record_walks_and_binding_local_refs.md).

## Runs

| Run | Command | Exit | Wall | User | System | Peak RSS (KiB) |
|---|---|---:|---:|---:|---:|---:|
| W1, producer | above | 0 | 0:58.22 | 53.00 s | 6.66 s | 5,446,636 |
| DRV-2, C | `--mir-json-backend=c IN --observe-mir-consumer-stages` | 1 | 1:05.55 | 63.84 s | 3.63 s | 3,273,852 |
| DRV-2, LLVM | `--mir-json-backend=llvm IN --observe-mir-consumer-stages` | 1 | 1:09.94 | 64.10 s | 3.62 s | 3,273,692 |

Stage markers in order: input, projection, scalar route, graph plan, then
the refusal. Both targets stop at the same place:

    CODEGEN ERROR: direct MIR scalar CFG program routine admission stage is
    invalid: stage=collection_ownership_transition ordinal=7703 block=-1 row=-1 source=

Ordinal 0 is the entry point, so 7703 is MIR routine 7702,
`DirectMirScalarProgramAppendExpression` (263 blocks). The old input stopped
at the same routine as ordinal 7689. The two inputs differ, so the numbers
are not compared.
