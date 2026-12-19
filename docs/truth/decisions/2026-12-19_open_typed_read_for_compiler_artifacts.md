# OPEN 2026-12-19: a typed read for the compiler's own large input files

Asked by: the input read failure lane. Waiting for the user.

## The question

The compiler's MIR-JSON reader cannot say whether a failed read was a path
the runtime file policy refused, a file that did not open, or a file too
large to read. `TryReadFile` returns that reason as `Result<String,
IoError>`, but it cannot read the compiler's own MIR. Which read should
the compiler's input owners use?

## Why TryReadFile does not fit

- `TryReadFile` calls `pgy_try_read_file_result`
  (`src/runtime/pgy_runtime_io_qubit_inline.h`), which refuses a file
  larger than `PGY_RUNTIME_MAX_FILE_BYTES` (64 MiB) with `TooLarge`.
- The installed driver is built by the codegen seed. Its `ReadFile` is the
  seed's own `pgy_readfile`
  (`src/self_hosted/codegen/runtime_abi/host_io_runtime_owner.pgy`), which
  has no size cap and its own path rule: an absolute path needs
  `PGY_IO_ALLOW_ABSOLUTE=1`, a `..` component is accepted and
  `PGY_IO_ROOT` is not read. The canonical runtime refuses `..` and reads
  `PGY_IO_ROOT`.
- The fixed DRV-2 input is 376,606,076 bytes, and the driver bootstrap
  reads the driver's own MIR (`--mir-json`) through the same reader. With
  `TryReadFile` both would stop at `TooLarge`.
- The public launcher names the machine manifest from `argv[0]`
  (`src/compiler/self_host/self_host_driver.c`), so that path may carry
  `..`. A move of the manifest read to the canonical runtime has to make
  that path absolute first.

## What landed meanwhile

The MIR-JSON reader and the machine manifest reader ask `FileExists`, under
the same file rule as their `ReadFile`, before they read. They report a
path that does not open apart from a file that opens but reads no text.
They cannot report a policy refusal apart from an open failure, and a
natively built reader still reads a file over 64 MiB as no text. Evidence:
[2026-12-19_input_read_failure_reasons.md](../evidence/2026-12-19_input_read_failure_reasons.md).

## Options

| | A. Compiler artifact read | B. One cap for both | C. Keep the FileExists split |
|---|---|---|---|
| What it is | a compiler-internal builtin returning `Result<String, IoError>`, one runtime entry and one path rule, callable only from the compiler's input owners | the seed's `ReadFile` and the canonical runtime share one cap | what landed |
| Reasons reported | policy refusal, open failure, size, empty | as A, through `TryReadFile` | does not open, or reads no text |
| DRV-2 and bootstrap input | read | refused at 64 MiB unless the canonical cap rises, which the cap rules forbid | read |
| Cost | a new builtin: native and self-host front ends, both backends, the codegen seed, a caller registry row and a gate; V1 lists new language words as out of scope | one constant, but either a raised cap or a refused DRV-2 | none |
| Path rule | one | one | two, as today |

## Recommendation

C for V1. A after V1, if the user admits a compiler-internal builtin. A
also removes the seed's second path rule.
