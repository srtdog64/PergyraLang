# General-route Log flushes stdout like native · 2026-12-19 KST

## Defect

Reported 2026-12-16: a program that Logs and also triggers a runtime
warning on stderr printed its lines in a different order on the self-host
general route than on native, with stdout and stderr in one pipe or file.
The stdout text was the same; only the order differed.

Native `pgy_log_string` (`src/runtime/pgy_runtime_lib_core_exports.h`,
`src/runtime/pgy_runtime_scalar_std_inline.h`) calls `fflush(stdout)` after
the line. The general emitter's String line functions did not:
`pgy_log_line_string` on C
(`direct_mir_scalar_cfg_program_c_log_string_owner.pgy`) and
`@pgy.log.line.string` on LLVM (`direct_mir_llvm_log_line_owner.pgy`).

Reproduced on the base (native `pgy` and driver built from `199a433cd`
compiler code), program `Log("first"); Log(7); Log(true);
Log(IntentActiveName(1)); Log("second");`, each binary run as
`exe 2>&1 | cat`:

| Leg | Output (lines joined by `\|`) |
|---|---|
| native C, native LLVM, default C | `first\|<warning>\|7\|true\|\|second` |
| general C, general LLVM, default LLVM | `<warning>\|first\|7\|true\|\|second` |

`<warning>` is `[pgy][intent] active_entry_by_index: invalid index 1 (count=0)`.

## Native's Log contract is narrower than "every Log flushes"

Native flushes only after a String Log (and `LogBanner`, which calls
`pgy_log_string`). `pgy_log_int`, `pgy_log_long`, `pgy_log_float`,
`pgy_log_double` and `pgy_log_bool` call `printf` and nothing else. The
native row above shows it: `7` and `true` were logged before the warning
but are written after it, when the next String Log flushes. Flushing every
Log on the general route would move those two lines ahead of the warning
and open a new difference from native. So only the String line functions
flush; the Int, Long, Float, Double and Bool Log operations are unchanged.

## Change

- C: `pgy_log_line_string` calls `fflush(stdout)` after the line.
- LLVM: `@pgy.log.line.string` calls `fflush(NULL)` after the line, and the
  same definition carries `declare i32 @fflush(ptr)`. The module has no
  portable name for the stdout stream (on Windows `stdout` is a macro over a
  runtime call), so it flushes every output stream. That flushes more than
  native does only when the program also holds another output `FILE` open.
- The default C route (the self-host AST emitter) is unchanged. Programs
  that can warn on stderr include `pgy_runtime.h`, whose `pgy_log_string`
  already flushes; the base run above shows default C in native's order.

## Gate

`tests/self_hosted/parity/direct_mir/direct_mir_general_route_log_stderr_order_owner.sh`
runs two programs, one outside any Intent and one with a single active
Intent (`IntentActiveName(1)`, the reported case), on six legs: native C,
native LLVM, general C and LLVM from the driver's MIR
(`--mir-json-backend=c|llvm`), and the public default C and LLVM routes.
Every binary runs with stdout and stderr in one file; native C must write
the expected order and every other leg the same bytes. Added to
`scripts/ci_push_linux_steps.sh` after the defer gate.

## Runs

WSL Ubuntu 24.04, gcc 13.3.0, clang 18. Base: native `pgy` and installed
driver with the compiler code of `199a433cd`. New: native `pgy` and
`make self-host-compiler` from `885dbca38`.

| Gate | Base | New |
|---|---|---|
| `direct_mir_general_route_log_stderr_order_owner.sh` | FAIL: general C writes all three warnings first | PASS, 7 s (17 s under load) |
| `direct_mir_general_route_defer_owner.sh` | | PASS, 21 s |
| `direct_mir_general_route_collection_value_owner.sh` | | PASS, 59 s |
| `direct_mir_general_route_floating_value_owner.sh` | | PASS, 21 s |
| `direct_mir_record_field_array_abi_owner.sh` | | PASS, 9 s |
| `direct_mir_mutable_declaration_owner.sh` (links the LLVM artifact without the runtime) | | PASS, 2 s |
| `default_route_native_runtime_parity_owner.sh` | | PASS, 15 s |
| `direct_mir_general_emitter_coverage_owner.sh` | | PASS, 7 s |
| `runtime_panic_leg_owner.sh`, `entrypoint_exit_status_leg_owner.sh` | | PASS, 4 s and 7 s |
| `self_hosted_component_contract_smoke.sh`, `self_hosted_component_checker_smoke.sh` | | PASS |
| `one_mir_string_builtin_program_projection.sh` | FAIL: `source MIR identity changed` | FAIL, the same line |

The `one_mir` gate fails the same way on the base binaries; this change does
not touch MIR production.

A String-only program (`Log("alpha"); Log(2); Log(s)` with `s` a fresh
concatenation) compiles without warnings under `gcc -Wall -Wextra` on the
general C leg, and its LLVM artifact links with `clang -x ir` alone (no
runtime object).

`make CC=gcc self-host-codegen-bootstrap-test-smoke` through `/root/heavy.sh`
(2,022 s): `fixpoint ok: gen2 == gen3 (133696 lines)`, then the breadth
steps (samples, lexer, parser, tools, mir_lower) matched the oracle-built
tool, and the step that has gen2 compile
`src/self_hosted/fuzz/backend_parity_generator/main.pgy` failed with
`CODEGEN ERROR: for-each collection type fact is outside the bounded graph
subset`, so make exited 2. That failure is inherited from the base: the
generator was last changed in `199a433cd`, this branch changes no source
under `src/self_hosted/codegen`, `parser`, `lib` or `fuzz`, and the gen1
and gen2 C hold neither changed owner. The codegen tool does not reach the
general emitter. The driver fixed point (`self-host-driver-bootstrap-test-smoke`)
was not run.

## Cost of the flush

A program logs 100,000 lines in a loop, either a fresh String
(`Log("line " + ToString(i))`) or one literal. Each binary ran 7 times with
stdout to a file and 7 times into a pipe, base and new interleaved, on a
box shared with other jobs (load average 6 to 14). Medians in ms:

| Program | Leg | Base file | Base pipe | New file | New pipe |
|---|---|---:|---:|---:|---:|
| fresh | native C | 285 | 383 | | |
| fresh | native LLVM | 294 | 408 | | |
| fresh | general C (`-O2`) | 39 | 52 | 234 | 197 |
| fresh | general LLVM (`-O2`) | 37 | 51 | 287 | 234 |
| fresh | default LLVM | 44 | 38 | 261 | 341 |
| fresh | default C | 37 | 70 | 52 | 47 |
| literal | native C | 208 | 242 | | |
| literal | native LLVM | 231 | 233 | | |
| literal | general C (`-O2`) | 29 | 36 | 292 | 274 |
| literal | general LLVM (`-O2`) | 25 | 25 | 227 | 228 |
| literal | default LLVM | 20 | 17 | 245 | 233 |
| literal | default C | 15 | 13 | 13 | 13 |

The general C binary made 266 `write` calls before and 100,000 after
(`strace -c`). The added cost is one `write` per String Log line, about
2 to 2.7 us here, and puts the general and default LLVM legs at native's
cost. Default C does not change: a program without `pgy_runtime.h` uses
the self-host AST emitter's own `pgy_log`, which does not flush (see open
items).

The compiler's own runs do not change. The installed driver is built by the
self-host codegen tool (`self_host_compiler_build.sh`), whose Log comes from
`program_emit.pgy` or `pgy_runtime.h`, not from the general emitter.

## Open items found on the way

- General LLVM `Print` does not flush stdout; native `pgy_print` does. With
  the fix above a later String Log flushes it, but a warning between a
  `Print` and the next String Log still comes first on general and default
  LLVM. Program: `Print("p1\n"); Log(IntentActiveName(2)); Print("p2\n");
  Log(5); Log(IntentActiveName(3)); Log("end");`. The LLVM Print
  definition is in
  `direct_mir_scalar_program_llvm_builtin_materialization_owner.pgy`; a
  fix there needs the `fflush` declaration moved to one place
  (`direct_mir_scalar_cfg_llvm_foreign_declaration_owner.pgy`) so the
  module does not declare it twice.
- The same program does not compile on general C: `redefinition of
  'pgy_print'`. The artifact includes `pgy_runtime.h` (the program calls
  `IntentActiveName`) and still defines its own `pgy_print`: the
  `runtime_header_owns_print` flag in
  `direct_mir_scalar_cfg_program_c_artifact_emission_owner.pgy` is false
  for this program although the header is included.
- Default C (the self-host AST emitter's `StringRuntimeCStringLogBlock` in
  `string_runtime_owner.pgy`, used when `pgy_runtime.h` is not included)
  drops every trailing line break and writes one:
  `let s: String = "a" + "\n\n"; Log(s);` writes `a` and one line break on
  default C; native and both general legs write `a` and then an empty line. It
  also does not flush; no stderr writer reaches such a program today.
