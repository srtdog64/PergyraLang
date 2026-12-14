# DRV-2 String results · replay and receipt census, 2026-12-13 KST

## Inputs and execution boundary

Read-only compiler checkout `acaeaf623f36e69199c894003ed907396c4dda23`,
branch `sa-scan-reuse`. The public main observed here was
`a2a5165dfc1a4eb1375ff876dbb501c5adcce6fe`. I used the existing Linux
[landed driver for 33aa4950b](https://github.com/srtdog64/PergyraLang/blob/a2a5165dfc1a4eb1375ff876dbb501c5adcce6fe/docs/truth/evidence/2026-12-12_selfhost_compile_extents_map_value_arena_refs.md)
and its manifest in a private directory on Ubuntu-C-WSL. I checked the
binary's SHA-256 before replay. The runtime, fixture, mutation script,
`src/self_hosted/lib` and general compiler directory have no diff between
the checkout and that main. No compiler sources were changed.

| Input | SHA-256 |
|---|---|
| Driver | `9a35a0022a16d9728680954a0a3a90a0957f0b5285f6d79c8104ccf9c122e4bc` |
| Machine-layer manifest | `44872a80153f54b29a207a5b96abd746ef289b0ebbfdc4220bdfd28c8789b4f2` |
| [Immutable DRV-2 MIR](../decisions/2026-12-12_fixed_drv2_intent_clause_mir.md) | `3233381ac76a7476e3142131084d5984f399497cd53310705eef1df509d50593` |
| [Composition script](../../../tests/self_hosted/parity/direct_mir/direct_mir_owned_string_result_composition.sh) | `7188ec9b18721fdb03e64be895434177250f32d9c5e491a1460c92f0741dfbfa` |

I ran the [fixed commands](2026-12-12_collection_field_cleanup.md) in
the fixed source root with a fresh output directory, C then LLVM, 14 GiB
and 1,800 seconds per process. The 376,606,076-byte MIR was unchanged.

| General target | Wall s | User s | Peak KiB | Exit | Diagnostic | Output |
|---|---:|---:|---:|---:|---|---|
| C | 73.24 | 69.40 | 3,783,960 | 1 | `program_readiness=26` | absent |
| LLVM | 67.87 | 64.31 | 3,784,144 | 1 | `program_readiness=26` | absent |

These runs expose the first refusal only. The site breakdown below
joins an earlier diagnostic trace to the same fixed input. I did not
regenerate that trace or run the full current compiler source, full
composition script, public CLI, native oracle, bootstrap or CI here.

## The small positive and the counterexample

I used the direct producer and general MIR consumers independently so
the first failing positive could not hide a later mutation. The producer
emitted all seven positive fixture MIR files. Both targets ran `minimal`,
`unused_tail`, `reordered`, `long_chain`, `local_alias` and `shared_callee`
with exit 0, exact output `owned-string-result-composition-ready` and
empty sanitizer diagnostics. The producer refused the two source controls
for a borrowed result and a cycle with `borrow_boundary_escape` and
preserved the previous MIR.

| Direct MIR input | Observed on both targets |
|---|---|
| [indexed_loop](../../../tests/self_hosted/fixtures/direct_mir_owned_string_result_composition_indexed_loop.pgy) | Expected to run. Refused at 26, prior artifact preserved. The call passes an indexed element through `Owned0` to `JsonStringLiteral`. |
| `wrong-source` | Refused at `collection_ownership_transition`, prior artifact preserved. |
| `wrong-target`, `missing-target` | Refused at `graph-root-mapping`, prior artifact preserved. |
| `recursive-target` | Refused at 26, prior artifact preserved. |
| `borrowed-branch` | Expected refusal at 26. Both consumers emitted an artifact and replaced the sentinel. Each executable leaked one 16-byte allocation and exited 23 under LSan. |

The last mutation replaces only the second return in the shared callee
with a literal and recomputes the expression digest. The caller still
pushes both results with owned receipts and drops the array. In the
emitted C and LLVM, both calls are copied with `pgy_concat` before storage.
The true branch returns the original buffer from `TextBuilderFinish`.
LSan attributes the lost allocation to `pgy_text_builder_new` on both
targets. This is a mutated external MIR case. The clean source control
did not leak. These runs do not measure a leak in the fixed compiler.

| Produced MIR | SHA-256 |
|---|---|
| `indexed_loop` | `a29ccec976caf3e506880233be9265bc5b46f3421b6d36fe2562a93d2b3fd8b9` |
| `shared_callee` | `240596664881ddda519ead700e3003e87f3381735ab16daf4e5494f915ae21f0` |
| `borrowed-branch` | `ef2b5c5a01a4c8a73efe058f87b0e4d7836b12461e08769a0b4895995bfb4b30` |

For reproduction, use the pinned composition script's seven producer
cases and its Python mutation block (lines 89–206 at this revision).
Keep the fixture-relative imports. Run each projection independently,
using a fresh output or a unique sentinel. The following Bash commands
reproduce the small inputs from a repository root with the installed
driver and its adjacent manifest. Keep failed outputs out of execution.

```bash
set -eu
driver=${PGY_SELF_DRIVER_BIN:?}
mkdir -p .tmp
work=$(mktemp -d .tmp/string-results.XXXXXX)
gate=tests/self_hosted/parity/direct_mir/direct_mir_owned_string_result_composition.sh
stem=tests/self_hosted/fixtures/direct_mir_owned_string_result_composition
for name in minimal unused_tail reordered long_chain local_alias shared_callee indexed_loop
do
    timeout 45 "$driver" --emit-mir-json-verified "${stem}_$name.pgy" -o "$work/$name.mir.json"
done
sed -n '89,206p' "$gate" > "$work/mutate.py"
python3 "$work/mutate.py" "$work"
for name in shared_callee indexed_loop wrong-source wrong-target missing-target recursive-target borrowed-branch
do
    for target in c llvm
    do
        output="$work/$name.$target"
        printf 'preserved:%s\n' "$name" > "$output"
        status=0
        timeout 45 "$driver" "--mir-json-backend=$target" "$work/$name.mir.json" \
            -o "$output" > "$output.log" 2>&1 || status=$?
        printf '%s %s exit=%s\n' "$name" "$target" "$status"
        if ((status != 0))
        then
            cat "$output.log"
            cmp "$output" <(printf 'preserved:%s\n' "$name")
        fi
    done
done
printf 'Evidence directory %s\n' "$work"
```

The following Bash commands continue the observation in the same shell.
They run only outputs emitted by the two pinned cases. The mutation must
eventually be refused. Its preserved sentinel must never reach Clang.
The commands report exit codes for comparison with the table above.

```bash
flags=(-O0 -g -fno-omit-frame-pointer -fsanitize=address,undefined
       -fwrapv -fno-strict-aliasing -Isrc -Isrc/runtime -pthread)
clang "${flags[@]}" -DPGY_LLVM_ENABLED -c src/runtime/pgy_runtime_lib.c -o "$work/runtime.o"
for name in shared_callee borrowed-branch
do
    for target in c llvm
    do
        output="$work/$name.$target"
        if cmp -s "$output" <(printf 'preserved:%s\n' "$name")
        then
            printf '%s preserved, no execution\n' "$output"
            continue
        fi
        if [[ "$target" == c ]]
        then
            clang "${flags[@]}" -x c -std=c11 "$output" -lm -o "$output.exe"
        else
            clang "${flags[@]}" -x ir "$output" -x none "$work/runtime.o" -lm -o "$output.exe"
        fi
        status=0
        ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 LSAN_OPTIONS=exitcode=23 \
            timeout 45 "$output.exe" > "$output.run" 2> "$output.san" || status=$?
        printf '%s runtime exit=%s\n' "$output" "$status"
        cat "$output.run" "$output.san"
    done
done
```

Clang 18.1.3 warnings covered labels before declarations in C11,
deprecated `ATOMIC_VAR_INIT` and the overridden LLVM target triple.

## Instruction receipt census

I joined the [previous diagnostic run](2026-12-12_collection_field_cleanup.md)
to the immutable MIR. Its scratch `post10-c.log` SHA-256 is
`be66900264259119d3b18a613a68dbae795ab757fabcd4feb78add5fa3d09937`.
The same first predicate and totals were recorded in the
[integrated replay](2026-12-12_opaque_zone_call_carriage.md).

For each reported caller and callee, I checked the direct call at the
push value root through its argument chain and the target syntax ID.
All 26 caller/callee pairs matched the trace multiplicities, with 38
distinct caller/instruction pairs, 24 callers and 16 callees. Those
callees contain 85 return instructions. This count excludes transitive
callees and counts each routine once. The input contains no
`function_param_flow_summaries` field.

| Raw instruction receipt | Local, live | Local, handed-off | Value-result formal | Total |
|---|---:|---:|---:|---:|
| `owned-string-push` | 13 | 0 | 2 | 15 |
| `shallow-mutation` | 11 | 11 | 0 | 22 |
| null | 1 | 0 | 0 | 1 |

The numbers below select frozen input rows only. Caller and callee
are routine `source_syntax_id` values. Instructions are local `stmt`
IDs. The operation numbers are from the scratch trace in matching order.
The receipt column uses O for `owned-string-push`, S for `shallow-mutation`.
Disposition refers to the receiver. The two formal rows have a parameter
LocalRef. The null row has `declaration:183554:0` and its binding fact
has unknown origin and unknown element ownership. No row here grants a
release or identifies a final GraphPlan effect by itself.

| Caller | Callee | Instruction | Trace operation | Receipt | Receiver |
|---:|---:|---|---|---|---|
| 23446 | 23422 | 61 | 6750 | S | live |
| 35762 | 26054 | 35 | 10307 | S | handed-off |
| 44415 | 44415 | 119 | 12861 | S | live |
| 65936 | 65660 | 53 | 19493 | O | value-result |
| 122980 | 121855 | 54 | 36045 | S | live |
| 124326 | 121944 | 32 | 36527 | S | live |
| 136131 | 129115 | 27, 28, 29 | 40747, 40748, 40749 | S | live |
| 139026 | 129115 | 123 | 41998 | S | live |
| 140872 | 129115 | 20 | 42667 | O | value-result |
| 144598 | 105974 | 52 | 43999 | S | handed-off |
| 147938 | 9247 | 6 | 45144 | O | live |
| 152248 | 129115 | 240, 241 | 47347, 47348 | S | live |
| 154666 | 154467 | 270, 304, 351 | 48311, 48368, 48443 | S | handed-off |
| 178025 | 177984 | 26 | 53095 | S | live |
| 178190 | 129115 | 46, 48, 49, 50, 51 | 53174, 53176, 53177, 53178, 53179 | S | handed-off |
| 181097 | 180651 | 42 | 54164 | O | live |
| 181097 | 180800 | 43 | 54165 | O | live |
| 181097 | 180330 | 45 | 54167 | O | live |
| 183538 | 183450 | 43 | 55182 | null | live |
| 186375 | 9247 | 25, 26, 27 | 56429, 56433, 56434 | O | live |
| 186413 | 9247 | 9 | 56448 | O | live |
| 186463 | 9247 | 16, 17 | 56462, 56467 | O | live |
| 186617 | 9247 | 5 | 56507 | O | live |
| 186632 | 9247 | 16 | 56519 | O | live |
| 186753 | 9247 | 49 | 56591 | O | live |
| 260856 | 260785 | 24 | 80627 | S | handed-off |

The ten calls to `JsonStringLiteral` (9247) name the exact source
in their receipts. Five other owned pushes carry source zero.
`MirObjectStringFactAtBounds` (129115) reaches both receiver modes.
`SelfMirDeclarationRawReturnType` (154467) feeds three handed-off
receivers. `SemanticExpressionGraphScalarTypeName` (44415) has 51
return instructions, including a recursive return at 118, and a
self-call at push 119. For `chunks` in caller 183538, statement 43
has no receipt. Definition 26, push 46 and final return 59 use the
same local in the surrounding lifetime.
