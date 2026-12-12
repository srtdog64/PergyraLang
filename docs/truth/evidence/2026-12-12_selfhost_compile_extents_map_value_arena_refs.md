# Installed driver compiling the compiler: proven extents, a map value query and arena references

Observed on 2026-12-12 KST in WSL `Ubuntu-C-WSL` (16 CPUs). Rounds 8, 10
and 11 of the self-host compile work land together on main `acaeaf623`.
Round 9 was measured and dropped.

| Driver | Tree | SHA-256 |
|---|---|---|
| Base | main `acaeaf623` | `aa9180772352e2b202f0f561027e55915802014a138bfcb9aae803c1c901cf74` |
| Round 8 | `66cc0aae9` | `97b785ada9e0468da358b788fce35230993187ae27e408d09e01114cab8eb098` |
| Rounds 8 + 10 | round 10 before its owner move | `e991772befc650008d878c7c1c77ca3f6c5201dffecabed80743a4f00238c7cf` |
| Rounds 8 + 10 + 11 | the same before the owner move | `53c26f6fe1d7eec10b009c3e2136617bec16332b83818e524d7cffd9033c415d` |
| Rounds 8 + 10 + 11 | `33aa4950b`, as landed | `9a35a0022a16d9728680954a0a3a90a0957f0b5285f6d79c8104ccf9c122e4bc` |

The sweep and most gates below ran on `53c26f6f…`; time, memory and the
owner-move checks ran on the landed source.

W1 compiles the `ccbd03707` tree's driver source to MIR. W2 compiles a new
fixed MIR to C: `fca13cfa…` (373,884,940 bytes), the base driver's W1
output. The round 7 input `59a16573…` is refused by the base driver
(`MIR intent phase carrier names an unknown phase`), so rows from here on
are not comparable with earlier W2 rows. Every driver wrote MIR `fca13cfa…`
in W1 and C `d9104689…` in W2.

## Round 8: proven extents

Five readers on the MIR-to-C path measured a string whose length their
caller already held: `CodegenTypeGlobalIndexInsertFirst`,
`MirProgramDeclarationIndexCursorAtEnd`, `MirObjectArrayBounds`,
`MirDeclarationMethodContractRequiredOptionalString` and
`MirProgramEnumVariantArrayCursorAtEnd`. On round 7's input an
`LD_PRELOAD` census counted 69,946 `strlen` calls of 1 MiB or more over
467.19 GB in W2; 209 calls over 14.60 GB remained after the change. Each
reader now takes the extent of its caller and reads through the window form
of the same read (`StringWindowSubstring`, `JsonSkipWhitespaceWithin`,
`MirObjectArrayBoundsAtBounds`, `StringWindowSubEquals`).

The window reads answer as the old reads do whenever the extent is the
string's length. A probe ran both field readers on 20 documents for 7 fields
and every `(start, end)` from -1 to past the end, with escaped keys,
invalid escapes, keys cut by `end` and malformed objects: 81,942 cases, no
difference. Both drivers ran `--mir-json` and `--mir-json-backend=c` on ten
key variants of the `IntentOutcomeBinding` object of
`llvm_intent_value_argument_abi.pgy`: exit status, stdout, stderr and output
were equal for every variant and mode.

Round 8 was held on 2026-12-09 for +400 KiB of file-backed RSS (the
executable's own text mapping). On this base the live heap peak is equal and
VmHWM differs within noise (Memory below).

## Round 9: dropped

A map from loop-header local to assigned local in `SelfMirLoopAssignedLocal`
gave no time (W1 routine lowering totals 2.2 to 2.6 s) and kept one
`HashMap` per loop header: live peak +1.4 MiB, VmHWM +1.5 MiB. Driver C
never frees a `HashMap` local (181 `pgy_map_new_int`, no free).

## Round 10: a map value query that renders no refusal

`SemanticAstMapPayloadLentBacking` asked whether each formal is a
`HashMap<_, String>` through `SemanticHashMapCallSignatureFrom("MapGet", …)`.
For every formal that is not such a map, that builds and keeps a
`builtin_arg_type_mismatch` refusal text. At the W1 peak these texts held
about 52 MiB (W2 about 55 MiB). The new `SemanticHashMapValueTypeOpt` reads
the value type from the same shape check (`SemanticHashMapTypeRefusal`),
and `SemanticHashMapTypeError` renders its text from that check.
`SemanticBuiltinSignatureContractReady`, run at driver readiness, now
requires the query to agree with the `MapGet` signature on ten type names
(String, Int and Float keys, `Unknown` arguments, one argument, `Array`,
scalars and the empty name). Returning the key type, or refusing only an
unstable key, each fail that contract.

The shape check, its refusal text, the value type query and the contextual
`MapNew` error moved to `hashmap_type_admission_owner.pgy`.
`builtin_signature_owner.pgy` would have had 625 lines against its cap of
600; it has 591. No cap is raised.

## Round 11: the typed AST arena by reference

A CPU sample of the round 10 driver (`ITIMER_PROF`, call stacks) found
13.2% of W1 samples and 8.6% of W2 samples on `rep movs`: structures passed
by value. 8.0% and 5.2% were one 432-byte copy: `AstArena`, which 23
readers of `typed_ast_arena_owner.pgy` (`TypedAstArenaParentId`,
`TypedAstArenaNodeKind`, `TypedAstArenaAtomText`, …) took by value, and
gcc copied into each inlined call, once per parent step of every walk.
21 of them now take `ref arena: AstArena`. All 741 call sites pass a path
(`artifact.arena`, `arena`, `input.artifact.arena`), so none changed. The
uncalled `ChildAt` and `AtomText` stay by value: the self-host checker
refuses `ChildAt` passing `arena.children` of a reference to the by-value
`ChildAtFromEdges` (`borrow_boundary_escape`). In the driver binary the
432-byte copy sites fell from 1,668 to 385 and the file from 8,640,088 to
8,574,616 bytes.

The next copies are `AstTreeArtifact` (776 bytes): 546 by-value parameters
in 260 files, about 2% of W1 samples. They are not changed here.

## Time

Two passes per driver on an idle machine (load 1.0 to 1.1 after the first
run), under `/root/heavy.sh`: pass 1 in the order rounds 8 + 10 + 11,
8 + 10, 8, base; pass 2 in the reverse order. Every run wrote MIR
`fca13cfa…` and C `d9104689…`. Seconds, wall / CPU (user + system):

| Driver | W1 pass 1 | W1 pass 2 | W1 mean | W2 pass 1 | W2 pass 2 | W2 mean |
|---|---:|---:|---:|---:|---:|---:|
| Base | 49.27 / 51.44 | 58.64 / 62.17 | 53.95 / 56.80 | 89.68 / 95.04 | 108.96 / 113.39 | 99.32 / 104.22 |
| Round 8 | 52.35 / 55.14 | 67.75 / 71.93 | 60.05 / 63.54 | 77.35 / 81.57 | 70.55 / 73.88 | 73.95 / 77.72 |
| Rounds 8 + 10 | 48.00 / 50.21 | 60.37 / 64.02 | 54.19 / 57.11 | 69.51 / 73.54 | 72.21 / 75.58 | 70.86 / 74.56 |
| Rounds 8 + 10 + 11 | 40.25 / 42.24 | 49.74 / 50.51 | 45.00 / 46.38 | 59.61 / 61.64 | 69.07 / 72.53 | 64.34 / 67.09 |

Every driver ran slower in pass 2; the base W1 differs by 19% between its
own two runs. From base to the landed driver W1 falls 16.6% in wall time
and W2 35.2%. By stage (pass 1, CPU seconds), the landed driver against
base: W1 `driver verify` 36.30 to 28.71, of which `collection-ownership`
24.48 to 19.57; W2 `consumer:mir-to-ast` 17.51 to 7.88,
`consumer:expression-graph` 8.65 to 4.57, `consumer:codegen-view` 6.29 to
2.30, `consumer:input` 10.31 to 7.42 and `collection-ownership` 23.60 to
17.36.

Round 8 alone measured slower on W1 in both passes, in
`collection-ownership`, a stage that reads no MIR text. Three more W1 pairs
of base and round 8, alternating which ran first, gave base 57.01, 54.13
and 55.33 s wall (CPU 58.04, 57.12, 58.52) and round 8 56.45, 52.31 and
51.77 s (CPU 58.02, 55.00, 55.15): round 8 is 3.6% lower in wall time and
3.2% in CPU there. Both wrote MIR `fca13cfa…` in every run.

## Memory

An `LD_PRELOAD` heap census with ASLR off (`setarch -R`): live `malloc`
peak, allocation count and VmHWM at exit, KiB.

| Driver | W1 live peak | W1 allocations | W1 VmHWM | W2 live peak | W2 allocations | W2 VmHWM |
|---|---:|---:|---:|---:|---:|---:|
| Base | 4,688,124 | 195,279,849 | 5,438,072 | 5,455,493 | 194,361,798 | 6,391,956 |
| Round 8 | 4,688,124 | 195,279,848 | 5,438,152 | 5,455,484 | 194,361,627 | 6,391,900 |
| Rounds 8 + 10 | 4,623,280 | 194,688,178 | 5,369,156 | 5,390,634 | 193,769,957 | 6,322,884 |
| Rounds 8 + 10 + 11 | 4,623,278 | 194,688,179 | 5,369,008 | 5,390,634 | 193,769,958 | 6,322,884 |

Round 8's W1 VmHWM is 80 KiB higher, all of it file-backed (6,656 to
6,736 KiB; anonymous memory 5,431,416 KiB in both): the executable's own
pages, as on 2026-12-09. Over the five timed W1 pairs its maximum RSS is
66 KiB above base on average (lower in the first two pairs, higher in the
three that followed). Round 10 lowers the live
peak by 64,844 KiB in W1 and 64,850 KiB in W2, VmHWM by 68,996 and
69,016 KiB, and makes 591,670 fewer allocations in each. Round 11 adds one
allocation and moves the live peak by at most 2 KiB.

## Compile ratio

clang 18.1.3 compiled the emitted C `d9104689…` (232,258 lines) with
`-x c -std=c11 -fwrapv -fno-strict-aliasing -I src -I src/runtime -pthread -w`,
three times per level in the same session: -O2 129.42, 119.08 and 114.44 s
wall (mean 120.98; CPU mean 121.65), -O0 16.70, 18.01 and 14.21 s (mean
16.31; CPU 15.61). (W1 + W2 + clang) / clang, wall time, CPU in
parentheses:

| Driver | -O2 | -O0 |
|---|---:|---:|
| Base | 2.27 (2.32) | 10.40 (11.32) |
| Round 8 | 2.11 (2.16) | 9.22 (10.05) |
| Rounds 8 + 10 | 2.03 (2.08) | 8.67 (9.44) |
| Rounds 8 + 10 + 11 | 1.90 (1.93) | 7.70 (8.27) |

The C is not round 7's (`765d3bcd…`, -O2 92.24 s), so these ratios do not
continue the earlier rows. The V1 target is 1.1 at -O2.

## Gates

On the landed source: `make self-host-compiler` (959 s); the component
contract (owner line caps and generator drift; `builtin_signature_owner.pgy`
591 of 600 lines); `hashmap_signature_fact_owner.sh` (18 controls);
`builtin_signature_registry_owner_parity.sh` (C and LLVM); gen0 native
`codegen/main.pgy`, 0 errors. All passed.

Default-route sweep of 2,746 programs, base against `53c26f6f…`, as
equal / refused / other output / admitted though native refuses: C
1,532 / 493 / 3 / 74 and LLVM 1,103 / 925 / 0 / 42 for both drivers. No
program differs in compile status, `CODEGEN ERROR`, run status or output
hash.

On the source of `53c26f6f…`, all passed: gen0 native `lexer`, `parser`,
`semantic` and `mir_lower` mains;
`own_argument_after_returning_branch`, `member_alias_write_moves_formal`,
`element_release_loan_refusal`, `collection_copy_landing_execution`,
`selfhost_compiler_clone_carriage`, `borrow_boundary_class`,
`shared_storage_copy_landing` and `record_storage_sharing_guard`;
`self-host-semantic-query-reuse-test-smoke` (154 runs),
`self-host-collection-constructor-field-input-test-smoke`,
`self-host-collection-aggregate-release-source-test-smoke` (80 cases per
backend), `foreach-string-borrow-refusal-test-smoke`,
`inout-call-string-loan-refusal-test-smoke`,
`unknown-string-store-copy-test-smoke`,
`inout-formal-element-store-copy-test-smoke` and
`native-unsafe-negative-refusal-test-smoke`;
`self-host-codegen-bootstrap-test-smoke` with `LLVM_ENABLED=1`
(gen2 == gen3, 130,885 lines) and `self-host-driver-bootstrap-full-test-smoke`
(gen2 == gen3, 237,527 lines).

gen0 native `lsp/main.pgy` is refused at 336:9, "A String use has no
current retention classification", on the landed source and on base
`acaeaf623` alike. These rounds do not change it.

`make ci-push-linux` on the landed source (prebuilt driver `9a35a002…`):
155 of 157 steps passed. The two others fail on this machine for reasons
outside these rounds:

- Step 5, `self-host-replacement-frontier-installed-test-smoke`:
  `one_mir_struct_argument_projection.sh` got an empty repository root,
  because `wslpath -w` prints nothing in this WSL setup, so the native MIR's
  absolute `source_module_path` was not stripped ("declaration source
  module path escapes repository"). The base `acaeaf623` driver fails the
  same way. With a `wslpath` that returns POSIX paths unchanged, as on the
  Linux runner, the whole target passed.
- Step 106, `self-host-preparation-contract-test-smoke`: this machine has no
  pinned `rocq`, so `sot_authority_adequacy_smoke.sh` refused. Rerun with
  the declared skip `PGY_ALLOW_MISSING_COQ=1`, the whole target passed
  (750 s). CI checks the Rocq model.
