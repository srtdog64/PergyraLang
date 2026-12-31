# Native C external value-result ABI, 2026-12-31

Local implementation `eb175cd1970270f47599bf5069f65e82e7f7587b`,
base `55b0b0d278471d270fd567e4e593d24f869686bc`. No remote publication.

- [Extern declarations](../../../src/codegen/c/transpiler_extern.c) now
  match existing value-result call carriage. The typed callable declarator
  owns the additional pointer level for an inout function value. No cast
  or change to the ownership admission rules is introduced.
- [Regression gate](../../../tests/backend/extern_callback_abi_smoke.sh)
  adds independent linked C controls for Long, record and function-valued
  output. The pre-existing incompatible signature, readonly callback and
  callback return refusals remain.

## Actual local evidence (Windows UCRT64, native C only)

Exact-archive C-only base executable SHA-256
`d4ecc4a7b7aefa28e698daef66d6bacd0daf1c7225d38a2f2315bfaff4f47f51`.
Its original complete make receipt was not retained. Native candidate uses
987 unchanged base objects plus the recompiled extern declaration unit;
compile and link exited 0. Candidate SHA-256
`3ed1c60e78245f05aff33653aeab918a183594c461c15938e2088c6b69b74f57`.

| Input | Base | Candidate |
| --- | --- | --- |
| Long output | PGY 0 errors, generated C rejected by GCC | 4294967297 |
| Record output | PGY 0 errors, generated C rejected by GCC | 17 |
| Function output | C emission exits 1 | 17 |

The native C subset of the extended gate passed 5/5: linked width control
17, linked combined inout output 4294967297/17/1/1/17, and all three prior
negative cases exit 1 without an artifact. GCC strict incompatible-pointer
and integer-conversion diagnostics were enabled; positive executions were
exit 0 and had no stderr in the gate subset. Bash syntax and git diff
checks passed. Logs are retained in the local scratch directory
`.tmp/dot-enum-dec31-0725/extern-abi/` (base, candidate, gate-c-subset).

## Remaining boundary

The complete C/LLVM gate, installed self-host parity, full bootstrap and
remote CI were not executed on this revision. No SoT row is newly closed;
no full V1 or LLVM result is claimed. Cross-package enum name resolution,
payload enum formatting and indirect-call ownership precision are separate
open work. Do not publish before required validation.
