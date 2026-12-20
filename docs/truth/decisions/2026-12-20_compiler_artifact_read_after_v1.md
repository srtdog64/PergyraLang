# The compiler reads its own input files through one typed read, after V1

Status: ACCEPTED on 2026-12-20. Answers the
[2026-12-19 OPEN question](2026-12-19_open_typed_read_for_compiler_artifacts.md).

Decided by the user. The user chose "V1은 C, 이후 A" and then asked which
option is better in the long run. The Claude lane answered A: it gives
one path rule and every failure reason, and C keeps two path rules with
fewer reasons.

## Rule

- The final shape is option A. The compiler's input owners (the MIR-JSON
  reader, the machine manifest reader) read through a compiler-internal
  builtin that returns `Result<String, IoError>`. It has one runtime entry
  and one path rule, and only those owners may call it.
- It reports a policy refusal, an open failure, a size refusal and an
  empty file as separate `IoError` values.
- It reads the fixed DRV-2 input and the driver's own MIR. Its size rule
  is set for compiler artifacts. `TryReadFile` keeps the 64 MiB
  `PGY_RUNTIME_MAX_FILE_BYTES` cap.
- The codegen seed's own `pgy_readfile` path rule (absolute paths behind
  `PGY_IO_ALLOW_ABSOLUTE`, `..` accepted, `PGY_IO_ROOT` not read) is
  deleted when A lands. The launcher makes the manifest path absolute
  before the read.

## Timing

- V1 keeps option C, the `FileExists` split that landed on 2026-12-19.
- Work on A starts after V1. It is not a V1 obligation: V1 excludes new
  language words, and A touches both front ends, both backends, the
  codegen seed, a caller registry row and a gate.

## Known gap until A lands

The compiler cannot report a policy refusal apart from an open failure,
and a natively built reader reads a file over 64 MiB as no text. The
reasons it does report are in
[2026-12-19_input_read_failure_reasons.md](../evidence/2026-12-19_input_read_failure_reasons.md).
