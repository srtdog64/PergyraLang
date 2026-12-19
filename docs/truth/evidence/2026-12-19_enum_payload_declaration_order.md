# Enum payloads that name a later struct · 2026-12-19 KST

Native semantic checker change `8236ecfc2` on top of `199a433cd`, branch
`worktree-agent-ae95203a485c43bbc`.

## Before

The checker's first pass registered top-level declarations in source order.
An enum registered its variant constructors in the same step and read each
payload type from the type-resolution metadata, so a payload naming a struct
declared after the enum found no symbol and the constructor took an Unknown
parameter.

```pergyra
enum Move { Credit(Entry), Hold }
struct Entry { amount: Int }
```

| Program | Native C | Native LLVM |
|---|---|---|
| `match` binding `Credit(e) => e.amount` | refused: `Match binding type fact capture failed`, `Undefined symbol 'e'` | same |
| `Credit(5)` for `Credit(Entry)` | checker admits, cc fails | checker admits, compiles and runs |
| `enum Move { Credit(Nope), Hold }` | checker admits, cc: `unknown type name 'Nope'` | checker admits, LLVM: `type 'Nope' is not registered` |
| caller before `func Make() -> Entry` before `struct Entry` | refused: `Slot escape analysis failed closed` | same |
| enum payload naming an enum declared later | refused | refused |

The same programs with the struct declared first ran.

## Change

- Pass 1 registers every nominal name first: aliases, classes, enums,
  abilities and domain declarations, from the program and the imports
  appended to it. The placeholders that read type metadata (functions,
  events, enum variants, externs, intents) follow in source order.
  Owner: `type_checker_program.c`; the enum step is split into
  `program_predeclare_enum_type` and `program_predeclare_enum_variants` in
  `type_checker_program_predeclare.c`.
- A payload that still has no type when the enum is checked is refused at
  the payload, `PGY_SEM_UNKNOWN_TYPE`:
  `Enum 'Move' variant 'Credit' has a payload of unknown type 'Nope'.`
  The check also walks generic arguments and tuple elements; only the
  generic case (`Array<Nope>`) was run. Owner: `type_checker_enum_decl.c`.
- `nominal_layout_order/after_use_main.pgy` declares `enum Move` before
  `struct Entry`.

## Runs

gcc 13.3.0 in WSL Ubuntu 24.04, tree `/root/sess-enumfwd`. The base binary is
the native `pgy` built from `08797a87c`; no native source outside
`src/self_hosted` changed between it and `199a433cd`.

| Gate | Result | Wall time |
|---|---|---:|
| `make CC=gcc -j4 test-semantic` | 3411 passed, 0 failed | 74 s |
| same, checker reverted to `199a433cd`, new test kept | 3407 passed, 4 failed (all three programs of the new test) | |
| `PGY_NATIVE_BOUNDARY_BACKENDS="c llvm" make native-nominal-layout-order-test-smoke` | PASS, c and llvm, 8 by-value cycle refusals | 26 s |
| base `pgy` on the moved fixture | refused at 44:21, `Match binding type fact capture failed` | |
| `render_language_keyword_registry.py --check` with the smoke's arguments | rc 0, no inventory change | 6 s |
| `tests/repo/semantic_tu_size_smoke.sh`, `tests/repo/test_inc_size_smoke.sh` | rc 0 | 3 s, 30 s |
| `/root/heavy.sh env PGY_SELFHOST_CODEGEN_SEED_GATES=deferred make CC=gcc -j4 self-host-compiler` | rc 0, DRV-2 installed | 1009 s |

After the change, on native C and LLVM:

| Program | Result |
|---|---|
| `match` binding on the later struct | prints 5 |
| caller before the function before the struct | prints 5 |
| enum payload naming a later enum | prints 9 |
| `Credit(5)` for `Credit(Entry)` | refused by the checker: `Boundary value argument type mismatch in 'Main' calling 'Credit': expected 'Entry', got 'Int'` |
| `Credit(Nope)`, `Batch(Array<Nope>)` | refused at the payload, 2:12 and 2:11 |

Corpus comparison, `--test-native-mir-json-oracle` over the `.pgy` files
under `tests/` and `examples/`, base against new, comparing exit code, MIR
JSON and stderr, 120 s limit per program, four programs at a time on a box
with load average 10 to 16:

| | Programs |
|---|---:|
| `.pgy` files | 5,062 |
| timed out on both binaries, not compared | 63 |
| compared, same exit code, MIR JSON and stderr | 4,998 |
| changed: `nominal_layout_order/after_use_main.pgy`, refused then 0 | 1 |

Four programs timed out on one binary only. Rerun one at a time with a 900 s
limit, each gave the same exit code and output on both (93 to 123 s each):
`enum_validation_receipt_reuse.pgy`, `hashmap_normalized_fact.pgy`,
`mir_collection_binding_type_scalar_probe.pgy` (exit 0) and
`owned_array_string_move_sealed_flow_probe.pgy` (exit 1). They are counted in
the 4,998.

## Default route

Installed self-host driver `/root/sweep/driver_g4` (`08797a87c` plus the
[readiness-28 change](2026-12-19_readiness28_release_paths.md)); the
self-host checker matches payloads by type name, so declaration order does
not change its answer.

| Program | Default C | Default LLVM |
|---|---|---|
| `match` binding on the later struct | prints 5 | prints 5 |
| same with the struct first | prints 5 | prints 5 |
| `Credit(5)` for `Credit(Entry)` | refused by the self-host checker | same |
| `Credit(Nope)` | `CODEGEN ERROR: unsupported C ABI value type` | `CODEGEN ERROR` (scalar CFG match binding, payload type) |
| struct field of undeclared type | `CODEGEN ERROR: unsupported C ABI value type` | compiles and runs |
| payload naming an enum, either order | prints 9 | `CODEGEN ERROR: a payload-enum formal type has no storage recipe` |

## Open

- The self-host checker does not refuse an undeclared type in an enum
  payload, struct field or parameter; the backends refuse it or, for a
  struct field on default LLVM, run it.
- An alias to a struct as a payload (`type Amount = Entry`,
  `Credit(Amount)`) is refused at the match binding in either order, on
  base and new: alias metadata reaches a nominal only after the
  type-resolution worklist (`metadata_type_ref_with_alias_stack`).
- `Credit(Array<Entry>)` and `Credit(Option<Entry>)` now pass the checker
  with the struct declared later, then fail in the backend the same way
  they fail with the struct first: C `unknown type name 'PgyArray_Entry'`,
  LLVM `array literal element type is unresolved`.
- The boundary mismatch diagnostic for `Credit(5)` has location 0:0.
- An event with a struct parameter named `e` fails in cc with
  `redefinition of parameter 'e'` on native C, in either order.

Not run: `ci-push-linux`, gen2 == gen3 (the change is native only), the 63
corpus programs that timed out on both binaries.
