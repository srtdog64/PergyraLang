# Native owned String results need an allocation · 2026-12-19 KST

Lane: Claude, one of the 2026-12-19 batch sessions, on top of `199a433cd`.
The [2026-12-17 field path record](2026-12-17_string_result_field_paths.md)
found that native frees a static `""` read out of a record field in an
Option payload, and frees a lent Option payload twice. This record covers
the fix in the native owned String result owner.

## Cause

`collection_owned_string_source_current` (in
`collection_ownership_fact_owned_string_candidate.c`) published a routine's
String result as owned when its source was zero. Source zero only says the
String borrows no `Array<String>` element and, for an Option proof, no
input. A literal, a formal, a local that holds a formal, a record field and
a call that hands its argument back all have source zero. Two routes took
zero for an allocation:

- The Option payload branch. `TokenFactAt` (field `value` of a payload
  whose constructor stores `""`) and `LentFactAt` (`Some(text)`) were
  published owned. The caller pushed the result into an owning
  `Array<String>` with no copy, and the drop at exit freed the literal
  (SEGV in `pgy_array_drop_owned_String`) or the caller's String a second
  time.
- The parameter flow shortcut for a plain user call. `Id(text)`,
  `Id("lit")` and a callee returning its formal or `"x"` passed the same
  way, with no Option involved.

## Change

- `indexed_string_option_roles.c` exposes the sealed producer returns of an
  Option proof: their count and the `Some` payload of each (`NULL` for
  `None`).
- The Option branch now also requires every `Some` payload to be a call or
  a String `+` that the same owner proves owned, and at least one such
  payload.
- The flow shortcut is deleted. A plain user call result is owned only
  through the callee's own receipt, an explicit allocator result lane or
  the declared callable type.
- When the proof fails the candidate is withdrawn, as a borrowed payload
  already was, and the caller keeps its existing copy path. Nothing new is
  refused. `PGY_DEBUG_OWNED_STRING_RESULTS` now also prints a line for each
  withdrawn receipt.

Precision lost: a record field payload that really is owned (every
constructor stores a fresh `Substring`) is no longer an owned result; the
caller copies it and the original leaks. The fix takes that over a double
free. The compiler has this shape, for example
`MirProgramSealedMemberUniqueString` returns
`Some(UnwrapOption(read).value)` of a `JsonStringRead`. Proving such a
field owned needs the per (routine, field) path provenance that the
self-host verifier has since `a68e7127f`; native has no such owner yet.

## Reproduction

Native built from `199a433cd` (`make CC=gcc pgy`, WSL), output compiled
with gcc and clang `-fsanitize=address`. Fifteen scratch programs, each
pushing its results into an owning `Array<String>`; the same program fails
the same way on C and LLVM:

| Build | Programs with a memory error |
|---|---|
| `199a433cd` | 10. Double free of a lent formal: `Some(text)` (the given `LentFactAt`), `Some(t)` after `let t = text`, `Some(Id(text))`, the `value` field of `Some(TokenRead(text, 1))`, plain `Id(text)`. SEGV on a literal: the given `TokenFactAt`, `Some("lit")`, `Some(Lit())` where `Lit` returns `"x"`, plain `Id("lit")`, a callee returning its formal or `"x"` |
| Option check only | 4, all through the flow shortcut: `Some(Id(text))`, `Id(text)`, `Id("lit")` and the formal-or-literal callee |
| Option check and shortcut deleted | 0 |

Five programs are clean on every build: all-`Substring` payloads, an
all-`Substring` record field, a permanent literal array element, a String
built in a loop, and a record field read with no Option
(`ReadTok(text, i).value`, one constructor storing `""`). Two more pass on
base and on the fix: an `own` formal that takes the lent result, and an
owned payload whose routine also takes a `ref` Array.

## Native compile of the compiler

Native `199a433cd` (SHA-256 `59a5da00…`) and the fix (`d7ee33cc…`), each
emitting C for `src/self_hosted/codegen/main.pgy` and
`src/self_hosted/compiler/driver/driver_bootstrap_main.pgy` under
`prlimit --as=15032385536` in a heavy slot. The machine ran other
sessions' builds at the same time (load 10 to 20), so wall times only
show that nothing grew out of range.

| Source | Build | Result | Wall | User | Peak RSS (KiB) |
|---|---|---|---:|---:|---:|
| codegen | `199a433cd` | 0 errors, 19 warnings | 10:07.70 | 574.46 s | 1,502,816 |
| codegen | fix | 0 errors, 19 warnings | 10:22.75 | 564.43 s | 1,501,640 |
| driver | `199a433cd` | 0 errors, 29 warnings | 35:14.27 | 1964.27 s | 2,599,612 |
| driver | fix | 0 errors, 29 warnings | 27:03.64 | 1457.34 s | 2,600,360 |

The codegen C and the driver C each differ in 20 lines, in the same 13
routines, all of which lost their owned result: a literal return that the
owner had rewritten to `StringConcat(lit, "")` is now the literal itself.
Among them are
`CompilerSymbolCListRuntimeSuffix` (returns `"int"`, `"string"` or
`CompilerSymbolCMangledTypeName(element_type)`), `JsonObjectStringField`,
`ParamTypeOf` and `MirMachineContactKindAt`. No call site changed: none of
their callers moves the result into an owning `Array<String>`, so no copy
was added and nothing that was freed before is freed now.

## Gates

New `tests/ownership/owned_string_result_borrowed_payload_smoke.sh`
(`make owned-string-result-borrowed-payload-test-smoke`, push CI after
`unknown-string-store-copy-test-smoke`) compiles nine inline programs
natively on C and LLVM and runs them under ASan. Seven must run clean with
the leak check off and print a fixed line: the two given programs, a lent
local, `Some(Id(text))`, a lent record field, literal payloads, and
`Id(text)`, `Id("lit")` and a formal-or-literal callee with no Option. The
two owned controls run with LSan on, so a copy of an owned result would
show up as a leak.

| Gate | `199a433cd` | Fix |
|---|---|---|
| new gate | FAIL, 14 checks (the seven programs on both backends), 17 s | PASS, 8 s at load 2 |
| `string_clone_release_smoke.sh` | | PASS, 232 s |
| `native_unsafe_negative_refusal_smoke.sh` | | PASS (39 refusals, 17 admissions, 8 copy landings), 6 s |
| `string_result_control_ownership_smoke.sh` | | PASS, 19 s |
| `unknown_string_store_copy_smoke.sh` | | PASS, 15 s |
| `inout_formal_element_store_copy_smoke.sh` | | PASS, 12 s |
| `foreach_string_borrow_refusal_smoke.sh` | | PASS, 19 s |
| `inout_call_string_loan_refusal_smoke.sh` | | PASS, 16 s |
| `region_call_temporary_smoke.sh` | | PASS, 8 s |
| `aggregate_storage_transfer_smoke.sh` | | PASS, 28 s |
| `loop_local_collection_cleanup_smoke.sh` | | PASS, 15 s |
| `array_member_mutation_smoke.sh` | | PASS, 11 s |
| `memory_string_safety_smoke.sh` | | PASS, 1 s |
| `text_builder_diagnostic_isolation_smoke.sh` | PASS | PASS, 21 s |
| `make test-semantic` | | 3404 passed, 0 failed |
| `make test-transpile` | | 1035 passed, 0 failed |
| `make function-param-flow-summary-test-smoke` (plain run, then `PGY_VERIFY_FLOW_CURRENCY_MEMO=1 PGY_VERIFY_FLOW_WORKLIST=1`) | verify run FAIL at load 15: the 30 s limit of the bridge check | same FAIL at load 15 twice; PASS, both runs, 302 s at load 9 |

The bridge check (`expression_graph_parser_bridge_owner.pgy` to MIR JSON)
took, at load 16, 38.73 and 32.29 s on `199a433cd` and 42.86 and 28.85 s
on the fix in verify mode, and 10 to 12 s without it. A scratch copy of
the gate with that limit at 120 s, deleted afterwards, passed all ten
verify-mode sections on both builds (fix 220 s, base 202 s, load 20). The
committed gate keeps 30 s and passed unchanged once the load fell to 9.

With the copied self-host driver `/root/sweep/driver_g4` (not built from
this tree) as `PGY_SELF_DRIVER_BIN`, four gates fail the same way on both
builds. With the driver built from the fix tree (below) three of them
pass on the fix: `string_window_builtins_smoke.sh`,
`memory_safety_failclosed_smoke.sh` and `text_builder_owner_smoke.sh`.
The fourth, `hashmap_owned_string_provenance_smoke.sh`, is native only
and fails on `199a433cd` too: native admits
`tests/concept_semantics/hashmap/map_keys_shallow_push.pgy`, which the
gate expects to be refused, and the admitted program runs clean under
ASan on both builds. The gate is in no CI step list. The two Rocq gates
(`ownership_cleanup_smoke.sh`, `ownership_teardown_redteam_smoke.sh`) did
not run: WSL has no Rocq.

`PGY_SELFHOST_CODEGEN_SEED_GATES=deferred make CC=gcc self-host-compiler`
with the fix as `bin/pgy`, in a heavy slot: exit 0 in 1463 s, peak RSS
4,117,152 KiB; it compiled the codegen tool natively (gen0) and installed
the Pergyra-built DRV-2 `bin/pgy-self-driver` with its machine-layer
manifest. No self-host source changed, so no gen2 == gen3 run was needed
for this change.

Repository checks on the fix tree: gate script reachability (945 scripts,
0 undeclared), gate subject declaration, semantic TU size (all under 600)
and production header size pass. `collection_ownership_fact_owned_string_candidate.c`
counts 490 (base 474), `collection_ownership_fact_owned_string_results.c`
472 (base 465), `indexed_string_option_roles.c` 355 (base 328).

## Left open

- Native precision for an owned record field payload (above).
- `function_param_flow_string_result_independent_replay` still reads flow
  source zero as independent for a private shallow String push. A shallow
  push frees nothing, so it cannot double free; it was not probed further.
- `hashmap_owned_string_provenance_smoke.sh` fails on `199a433cd` as well
  (above).
