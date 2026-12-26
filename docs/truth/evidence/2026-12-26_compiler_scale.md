# Compiler-scale emission · 2026-12-26 KST

On `fe1169f82`, all three verified MIR files produced C and LLVM. The
one-process source C and LLVM requests for the current DRV-2 entrypoint
both ran out of address space. Separating those results matters when
deciding which part of the compiler to change.

## Inputs and limits

We used the [review environment](2026-12-26_ownership_review.md#reproduction)
and the release driver published for `9b3375d6a`. Only tests changed
between that revision and `fe1169f82`. The [frozen input](../decisions/2026-12-17_fixed_drv2_input_owned_string_paths.md)
matched the required length and full SHA-256 before replay. We kept it
unchanged. The two root hashes identify source files in the current tree.

| Input | Identity |
|---|---|
| Fixed DRV-2 | `9d809a103efffbf6c3227fe0a1671e5be73a0a02893a51b58c93a8c01c5cf183`, 377,264,796 bytes |
| Current [DRV-2 root](../../../src/self_hosted/compiler/driver/driver_rung2_main.pgy) | `dae71bb477c545ded203d6bfdf56976004152aea3891d48ef40cb82499b5325c` |
| Current [installed composition root](../../../src/self_hosted/compiler/driver/driver_bootstrap_main.pgy) | `cf6ab9a57e666b20e26a1013033167c542b0b86fdd3f444a985f7c2164a9da15` |

Each compiler process had a 14 GiB address-space limit and 1,800 seconds.
GNU time recorded wall time and peak resident memory. Some processes
overlapped, so the timings describe this run only. We did not use
a reduced input, regenerate the fixed file or change admission.

## Emitted artifacts

Each command in this table exited 0. GCC 13.3 accepted the three C files
with `-fsyntax-only`. It warned about discarded `const` qualifiers on
map keys three times in the frozen output and four times in each current
output. LLVM 18.1.3 accepted each IR file with `opt -passes=verify -disable-output`.

| Command | Wall seconds | Peak RSS KiB | Output bytes | SHA-256 |
|---|---:|---:|---:|---|
| Fixed MIR to C | 66.77 | 5,293,672 | 30,808,523 | `8ed703c0fa27a636c9be08872d074b4fa0a5ddd3d1f954c84856dcb13b0bac43` |
| Fixed MIR to LLVM | 74.68 | 7,243,644 | 92,620,243 | `eb749222b670e0cef67681d8910c81cae91327ced503a07096d73e7a64680f71` |
| DRV-2 source to MIR file | 39.62 | 6,377,336 | 432,158,412 | `3efd36c73bc4e9a8b01ac96f9f9d8e78722eca923ec739f4ded4808125edb0f4` |
| Current DRV-2 MIR to C | 47.35 | 6,748,256 | 35,768,028 | `e913b222f8b7b04701eac0295e93a199122aac7961f6e38cf641c6fa91cb97e8` |
| Current DRV-2 MIR to LLVM | 52.63 | 9,040,192 | 108,832,586 | `efa3f5ce6407bee7ca3f4e11ed0f6452df4cf3d8ba8827bb0658c9f95212b0ff` |
| Installed source to MIR file | 93.60 | 6,368,292 | 430,382,902 | `1fa9f757840bbaac21421b5a9c9d01399c7df6e1efe462505e0f2e8c240bc03c` |
| Installed MIR to C | 52.25 | 6,739,328 | 35,816,977 | `8bfcd2d9af7c3b2cfbdddcc50ef4cba67b7aab9847184e8d667c248b87d5b0bf` |
| Installed MIR to LLVM | 56.28 | 9,008,080 | 108,974,984 | `4846b62e02c2a7b5a2cf24f12986d40d23a8a9177703372ec5ce12f2fe9c06e5` |

The [hosted seed artifact](https://github.com/srtdog64/PergyraLang/actions/runs/51866616316/artifacts/17882395670)
for `9b3375d6a` contains `driver_source.mir.json`, `driver_gen2.c` and
`driver_gen3.c`. Their lengths and SHA-256 match the installed MIR and
C rows above. The fixed-point receipt also names the same C hash twice.

## Executable drivers

We built drivers from the two installed-root outputs without replacing
the installed binaries. Each build used the same input and address-space
limit. The table times the C build or the LLVM object step. The hashes
identify the linked drivers.

| Build | Wall seconds | Peak RSS KiB | Executable bytes | Executable SHA-256 |
|---|---:|---:|---:|---|
| GCC test profile | 57.06 | 1,954,908 | 14,697,240 | `23b1c4a2590566213f8d7494dcb272aa4753659f38a71259ae274d68476126c5` |
| LLVM `llc -O0` | 242.80 | 817,520 | 97,225,632 | `3a783baf8119f58b1075016d466be8cd1d2fa13a9a65507f4117d54291a87fec` |

The initial `-O0` link command pointed to the wrong runtime directory.
Pointing GCC at the plain `native-runtime.o` produced by the Stage 1 gate
linked the same object in 0.50 seconds. The separate default
`llc` command on the same verified IR hit `timeout 1800` (exit 124).
GNU time reported 1,879.48 wall seconds and 910,156 KiB peak RSS.
The object file was empty. We did not link it or count the `-O0` result
as a pass for default `llc`.

Each linked driver verified the native machine manifest byte for byte.
For the [original copy](../../../tests/cases/inout_formal_element_store/constructor_argument_then_set_copied_valid.pgy)
it reproduced the release driver's verified MIR and both raw backend
artifacts byte for byte. With the matching manifest beside each executable,
we ran the [Stage 1 and compile-only gates](2026-12-26_ownership_review.md#reproduction)
with `--driver` set to that executable in fresh work directories. Each
driver passed eight Stage 1 cases (125 command results, 15 self-host
LSan executions, 33 rejected changes to the evidence) and three negative
cases (21 compile-only results). These checks cover the selected programs.
We did not check a full-source fixed point with the LLVM-built driver.

To reproduce the builds, run the emission steps below and the Stage 1
gate in the linked review first. Use its plain runtime object and the
same time and address-space limits. The final command is the separate
default LLVM object build that timed out here.

```bash
set -eu
ulimit -v 14680064
out=.tmp/scale
export PGY_SELFHOST_CC_PROFILE=test
source tests/self_hosted/parity/emitted_c_runtime_header_owner.sh
pgy_selfhost_select_emitted_c_compile_profile
timeout --kill-after=5s 1800 gcc -x c -std=c11 "${PGY_SELFHOST_EMITTED_C_COMPILE_FLAGS[@]}" \
    "$out/bootstrap.c" -Isrc -Isrc/runtime -pthread -lm -o "$out/bootstrap-c.exe"
timeout --kill-after=5s 1800 llc -O0 -filetype=obj -relocation-model=pic \
    "$out/bootstrap.ll" -o "$out/bootstrap-llvm-o0.o"
timeout --kill-after=5s 1800 gcc -no-pie "$out/bootstrap-llvm-o0.o" \
    .tmp/review-formal-element-copy-stage1/native-runtime.o -pthread -lm \
    -o "$out/bootstrap-llvm-o0.exe"
timeout --kill-after=5s 1800 llc -filetype=obj -relocation-model=pic \
    "$out/bootstrap.ll" -o "$out/bootstrap-llvm.o"
```

## Direct source requests

On the current DRV-2 root, the source C request failed at generated
`driver.c:292` and source LLVM at `driver.c:521`. Both reported
`class=oom reason=allocation failed` and exited 134 (SIGABRT).
Neither published an artifact. Peak RSS was 13,820,480 and 13,859,820 KiB
respectively. Wall times of 217.92 and 368.83 seconds include WSL crash
handling. This does not establish the cause of the older [exit 137](2026-12-25_verified_combination.md#open-scale-and-timing).

The DRV-2 stdout MIR request succeeded in 41.19 seconds at 8,630,844 KiB.
It wrote the file's exact bytes followed by one LF. Both MIR production
and backend emission can therefore finish separately. The in-process
routes also carry current-source facts. The runs do not identify which
allocations overlap or prove that changing serialization alone will help.

The installed root uses the [pressure-observed request](../../../src/self_hosted/compiler/driver/driver_source_mir_execution_owner.pgy).
Its unobserved source LLVM request is a deliberate [negative control](../../../tests/self_hosted/parity/driver/installed_driver_cli_mode_owner.sh).
The direct failures above concern the distinct DRV-2 entrypoint.

## Node projection

We repeated [case 2373](2026-12-25_verified_combination.md#open-scale-and-timing)
with a 30-second limit on each process. The [probe](../../../tests/cases/raw_view_ownership/node_projection_probe.pgy)
matched the pinned source SHA-256. The release driver produced its
21,945,344-byte MIR once in 1.113 seconds. The two raw requests used
that file. Both output hashes have the same prefixes as the earlier
120-second results.

| Backend | Emission seconds | Bytes | SHA-256 |
|---|---:|---:|---|
| C | 1.887 | 2,268,056 | `1cc11997e05c057cf9dd6188aa7199cb0cac47b68177152c8f1ef969eb4016cc` |
| LLVM | 1.985 | 5,134,038 | `2161a7eb6c48a110e7d627e8945c0fc619efd91a77cd0d0872f8a1de759d2ca4` |

Native C emission reported nine unreachable-statement warnings.
With no argument, all three executables read `Args()[0]` on an empty
array. Each produced empty stdout, an out-of-bounds diagnostic on stderr
and status −6 in Python. The locations in stderr differed. We also ran
each executable with a path to the first node of the first nonempty
`expr0_graph` in the [original case](../../../tests/cases/inout_formal_element_store/constructor_argument_then_set_copied_valid.pgy)'s
verified MIR. All printed `true` followed by a newline, produced no
stderr and exited 0. We used compact JSON in the original key order
(218 bytes, SHA-256 `d43d80bb89c23bba6274a97d6568ea8d3e02c392757d624cb1c1a7ae6ea60ed4`).
This single local run leaves the corpus-wide timing comparison open.

## Reproduction

Start with the matching driver, machine manifest and a fresh output
directory. Run in a subshell to keep the limit local. Set `FROZEN` to
the verified 377,264,796-byte file inside the checkout. The last two
commands that invoke the driver reproduce the observed failures. Each
must leave its output path absent.

```bash
set -eu
ulimit -v 14680064
driver=bin/pgy-self-driver
root=src/self_hosted/compiler/driver
source_path="$root/driver_rung2_main.pgy"
installed="$root/driver_bootstrap_main.pgy"
out=.tmp/scale
mkdir -p .tmp
mkdir "$out"
test "$(stat -c%s "$FROZEN")" = 377264796
echo "9d809a103efffbf6c3227fe0a1671e5be73a0a02893a51b58c93a8c01c5cf183  $FROZEN" | sha256sum -c -
measure_emission() { /usr/bin/time -v timeout --kill-after=5s 1800 "$driver" "$@"; }
measure_emission --emit-mir-json-verified "$source_path" -o "$out/split.mir.json"
measure_emission --emit-mir-json-verified "$installed" --pressure-owned-full-fixpoint -o "$out/bootstrap.mir.json"
for input in "$FROZEN" "$out/split.mir.json" "$out/bootstrap.mir.json"
do
    prefix="$out/$(basename "$input" .mir.json)"
    measure_emission --mir-json-backend=c "$input" -o "$prefix.c"
    measure_emission --mir-json-backend=llvm "$input" -o "$prefix.ll"
    gcc -std=c11 -Isrc -Isrc/runtime -pthread -fsyntax-only "$prefix.c"
    opt -passes=verify -disable-output "$prefix.ll"
done
measure_emission --emit-mir-json-verified "$source_path" > "$out/payload.out"
c_status=0
llvm_status=0
measure_emission --emit-c-artifact-verified "$source_path" "$out/current.c" || c_status=$?
measure_emission --emit-source-llvm-ir-verified "$source_path" -o "$out/current.ll" || llvm_status=$?
printf 'C exit %s, LLVM exit %s\n' "$c_status" "$llvm_status"
test "$c_status" = 134
test "$llvm_status" = 134
test ! -e "$out/current.c"
test ! -e "$out/current.ll"
```
