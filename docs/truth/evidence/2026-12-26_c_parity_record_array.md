# Two C executions and record-array cleanup · 2026-12-26 KST

We compared `2b4932f2a0cd8a4bffa0c00c69078f2308c2fd00` with C fix
`2eb2f20b890ebc91614434d5496cc93ed142e471` and cleanup fix
`2150c54c5ddff6ba15ea5aadb4611ae3bb0cc946`. All changed compiler
and test files matched the isolated Linux snapshot. The test driver
came from the native-built code generator and Clang at -O0. The full
bootstrap, installed-driver results and remote CI need separate evidence.

## Default C executions

| Source | Previous C | Candidate C and native C/LLVM |
|---|---|---|
| [Party role](../../../tests/cases/backend_compare/party_role_bind/main.pgy) | Printed `0`, exit 0 | Printed `1`, exit 0 |
| [Intent receiver](../../../tests/cases/function_param_flow_summary/receiver_of_intent_action_waits_valid.pgy) | No output, exit 139 | Printed `[]`, exit 0 |

Both inputs took the unclaimed C route. The [declaration projection](../../../src/self_hosted/mir_lower/decl_lower.pgy)
lost the shared initializer in the MIR to AST step. It now reads the
indexed field for that declaration. The [constructor](../../../src/self_hosted/codegen/emission/expr_semantic_struct_call_emit_owner.pgy)
uses typed Int, Bool and String literal defaults only when an argument
is omitted. A supplied value wins. An unsupported omitted default fails
with its field identity. The second example reached a Clone with a null
String field. [Concat](../../../src/self_hosted/codegen/runtime_abi/string_runtime_owner.pgy)
now treats either null operand as empty like the native runtime. The
receiver writeback code did not change.

The [runtime gate](../../../tests/self_hosted/parity/direct_mir/default_route_native_runtime_parity_owner.sh)
failed on the previous party output. The C fix passed four required C
executions, eight required dual-backend executions, sixteen equality
or refusal checks and the unsupported-initializer refusal. Both original
inputs ran again after the cleanup change. Default LLVM refused the party
at `definition-projection` for Speaker and the receiver at
`graph-root-mapping` for AST_LET_DECL before and after the change.

## Why s05 leaked

[RunRound](../../../tests/cases/ownership_cleanup_stress/programs/s05_record_array.pgy)
starts with an empty array. Each direct constructor creates an independent
String and Int array. The old plan did not establish a uniform element
recipe across indexed writes and a value call to Pick. In the admitted
graph the local had no release mode. The old set simply overwrote the
descriptor, and the exits retained the entire array.

| Lost over 300 rounds, per route | Bytes | Allocations |
|---|---:|---:|
| Replaced names and three-Int buffers | 4,500 | 600 |
| Remaining names and Int buffers | 28,350 | 3,900 |
| Outer buffers | 115,200 | 300 |
| Total before | 148,050 | 4,800 |
| Total after | 0 | 0 |

The [proof in the lifetime plan](../../../src/self_hosted/compiler/owned_local_record_array_owner.pgy)
checks the empty definition, all field origins and all reads. Pick
returns a scalar. Its iteration only compares text, tests the flag and
walks the Int array. The local iteration cannot reach a later write.
Transfer, an extra owner or an unproved use withholds this permission.
The checked set evaluates the index and replacement once, checks bounds,
retires the old fields and stores the replacement. The same recipe visits
the remaining elements and frees the backing buffer at exit.

Both default artifacts matched their verified MIR projections byte for
byte. All four executions printed `98100`, exited 0 and met a zero leak
limit. The [record array gate](../../../tests/self_hosted/parity/direct_mir/direct_mir_record_field_array_abi_owner.sh)
also passed a set without any indexed read and an early return. Two
separate controls read a borrowed input after replacement and a field
returned through a call. Their outputs matched native. They retain 235
bytes in seven allocations and 219 bytes in five, respectively, on each
backend. Those controls measure the limits of the proof and are outside
the 19-program stress count.

## Reproduction

On Linux, use the repository's installed compiler pair for the release
check. For the local measurements the candidate executable replaced
`PGY_SELF_DRIVER_BIN`. The first stress run reached s16 at the five-minute
limit. The complete repeat reused the native dev runtime object for the
oracle. The four emitted legs still used the judge's own sanitizer builds.
All 92 program/route rows matched the [baseline](../../../tests/cases/ownership_cleanup_stress/baseline.tsv).
Only the four s05 rows changed from the previous baseline.

```sh
set -eu
export PGY_BIN="$PWD/bin/pgy" PGY_SELF_DRIVER_BIN="$PWD/bin/pgy-self-driver"
export PGY_SELFHOST_CC=clang
p=tests/self_hosted/parity
bash "$p/direct_mir/default_route_native_runtime_parity_owner.sh"
bash "$p/direct_mir/direct_mir_record_field_array_abi_owner.sh"
bash "$p/ownership/ownership_cleanup_stress_owner.sh"
bash tests/self_hosted/gates/self_hosted_component_contract_smoke.sh
bash tests/registry/language_keyword_registry_smoke.sh
```

Both static gates passed. The C builds still report existing warnings
about labels before declarations. SHA-256 values for the local run follow.

| Input or output | SHA-256 |
|---|---|
| Native | `f8d8b5536da4dae1acdc03f1880a8520315a8edfd33e9e5b5ce14f1f189ffa5b` |
| Previous installed driver | `5be18e613ec547ea091da39b58d7d1a0916c41e9139cd892fec3f45b7327cbfe` |
| Cleanup candidate | `4662b49d6a8ff26c4b368fe2e1a3ecca907dfa1dec23953ab1a47a4fd01132c3` |
| s05 C | `8c6ddbac58d4e1676ca15766d933d12d4a4b92863c8a20fa6945a9f57bcc9e9f` |
| s05 LLVM | `c628317a8e610459976cddb7ae14d750458eef56758abfdf85d4e845c84c1f60` |
| Stress verdict TSV | `de19a74a02226579bf124fefb9f12ed28ecbfea87e5f4862c99e8780a561092b` |
