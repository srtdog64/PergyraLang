# Input read failure reasons · 2026-12-19 KST

Runs behind the commits that make the installed driver say how an input
file failed to read. Base: `199a433cd`. Open question:
[typed read for compiler input files](../decisions/2026-12-19_open_typed_read_for_compiler_artifacts.md).

## Before

gcc 13.3.0 in WSL Ubuntu 24.04, base driver `/root/sweep/driver_g4`
(`aad91369c` compiler code), `PGY_IO_ALLOW_ABSOLUTE` unset.

| Input to `--mir-json-backend=c` | Exit | Output |
|---|---:|---|
| tree-relative valid MIR | 0 | C |
| same file, `sub/../` in the path | 0 | C |
| absolute path outside the working directory | 1 | `MIR-LOWER ERROR: empty or unreadable MIR-JSON file: <path>` |
| absolute path inside the working directory | 1 | same line |
| missing file | 1 | same line |
| empty file | 1 | same line |
| directory | 139 | SIGSEGV in `pgy_readfile` (gdb) |

`PGY_IO_ALLOW_ABSOLUTE=1` admits both absolute rows. The machine manifest
reader on the same driver:

| Command | Exit | Output |
|---|---:|---|
| `--canonicalize-mir-json X --machine-manifest-json <missing>` | 0 | the same MIR as with the real manifest |
| `--mir-json X --machine-manifest-json <missing>` | 1 | `MIR C machine declaration is invalid` |
| `--emit-machine-manifest-verified <missing>` | 1 | `installed machine declaration artifact is invalid` |

A program that reads a directory, built on the default C route of the same
driver, exits 139. The seed emits the same `pgy_readfile` into user
programs. Native C prints `directory exists: true` and length 0. A
directory opens there and seeks to 9223372036854775807; the canonical
runtime stops at its 64 MiB cap, and the seed helper called
`malloc(sz + 1)`, got NULL and stored through it.

## After

Native `pgy` at `08797a87c` (no native source changed up to `199a433cd`),
installed driver built from this change by
`tests/self_hosted/parity/driver/self_host_compiler_build.sh` with the new
codegen seed.

| Input | Exit | Line |
|---|---:|---|
| absolute path outside the working directory | 1 | `MIR-LOWER ERROR: MIR-JSON file read failed: the path does not open under the runtime file policy: <path>` |
| same, `PGY_IO_ALLOW_ABSOLUTE=1` | 0 | C equal to the tree-relative run |
| missing file | 1 | `… the path does not open under the runtime file policy: <path>` |
| empty file | 1 | `MIR-LOWER ERROR: MIR-JSON file read failed: the file opens but reads no text: <path>` |
| directory | 1 | `… the file opens but reads no text: <path>` |
| `--canonicalize-mir-json X --machine-manifest-json <missing>` | 1 | `machine manifest read failed: the path does not open under the runtime file policy: <path>` |
| same with an empty manifest | 1 | `machine manifest read failed: the file opens but reads no text: <path>` |
| `--emit-machine-manifest-verified <missing>` | 1 | the manifest not-open line |
| public launcher, driver installed without its manifest | 1 | the manifest not-open line (was `source C machine declaration is invalid`) |
| directory read program, default C and native C | 0 | both print `directory exists: true`, length 0 |

The mir_lower tool built by `tests/self_hosted/mir_lower_tool_build.sh`
(503 s) prints the new lines for the absolute, missing and empty rows. That
build ran before the new driver existed, so its `pgy_readfile` is still the
old one and it still exits 139 on a directory.

## Gates

| Gate | Driver | Result | Time |
|---|---|---|---:|
| `tests/self_hosted/parity/codegen/codegen_bootstrap.sh` | | gen2 == gen3 (133,714 lines), samples, lexer, parser, semantic, 14 tools and mir_lower match the oracle; exit 1 at the last step, below | 1940 s |
| `tests/self_hosted/parity/driver/self_host_compiler_build.sh` | new seed | pass | 416 s |
| `tests/self_hosted/parity/driver/driver_input_read_failure_owner.sh` | base | fail at the absolute row, as intended | 0 s |
| same | new | pass | 1 s |
| `tests/self_hosted/parity/public_route/public_device_slot_machine_manifest_installed_self_host_owner.sh` | new | pass | 1 s |
| `tests/self_hosted/parity/public_route/public_machine_manifest_installed_self_host_owner.sh` | new | pass | 0 s |
| `tests/self_hosted/parity/driver/installed_driver_cli_mode_owner.sh` | new | pass | 101 s |
| `tests/self_hosted/parity/driver/driver_source_c_execution_action_gate.sh` | new | pass | 1 s |
| `tests/self_hosted/gates/self_hosted_component_contract_smoke.sh` | | pass, `machine_layer_declaration_consumer.pgy` at its 260-line cap | 15 s |
| `--mir-json-backend=c /root/lst-drv2/fixed.mir.json` (376,606,076 bytes), `PGY_IO_ALLOW_ABSOLUTE=1`, through `/root/heavy.sh` | base | reads the file, then `CODEGEN ERROR: direct MIR scalar CFG verified plan identity is invalid: program_readiness=26 failed=program-extension`, exit 1, RSS 3,472,348 KiB | 759 s |
| same | new | stopped after 3 min to free the heavy slot for integration, not finished | |
| `PGY_SELFHOST_DRIVER_FULL_FIXPOINT=1 tests/self_hosted/parity/driver/driver_bootstrap.sh` through `/root/heavy.sh` | new seed | integrated MIR-consumer fixpoint gen2 == gen3 (242,786 lines), peak RSS 7,817,232 KiB | 1830 s |

The codegen bootstrap's last step compiles the fuzz generator that
`199a433cd` changed. gen2 stops with `CODEGEN ERROR: for-each collection
type fact is outside the bounded graph subset`. The gen2 builds in two
other trees, neither with this change (`a0d4be9a1` and `08797a87c`), stop
with the same line on the same AST, so main fails this step without this
change.

The fixpoint's gen2 driver reads the driver's own 388,020,651-byte MIR
through `--mir-json` with the new reader, so the FileExists split adds no
size limit on that route. The new-driver DRV-2 row is not needed for that.

Not run: `tests/concept_semantics/identity_cell_receiver_execution.py`
and the two scripts that share its probe. Their edit only renames the read
failure phrase they check is absent.
