#!/usr/bin/env bash
# Test both non-escaping reads and a copied value whose source must stay live.
set -euo pipefail
cd "$(dirname "$0")/../.."
source tests/ownership/string_release_controls.bash
pgy="${PGY_BIN:-$PWD/bin/pgy}"
mkdir -p .tmp
work="$(mktemp -d .tmp/temporary-string.XXXXXX)"
flags=(-O0 -g -pthread -fwrapv -fno-strict-aliasing -fno-omit-frame-pointer
       -fsanitize=address,undefined -fno-sanitize-recover=undefined -Isrc -Isrc/runtime)
clang "${flags[@]}" -DPGY_LLVM_ENABLED -c src/runtime/pgy_runtime_lib.c -o "$work/runtime.o"
printf '42\n320\nrev 320\n' >"$work/operands.expected"
printf 'ok!\n' >"$work/reader.expected"
printf 'bc\nabc\n' >"$work/match.expected"
export ASAN_OPTIONS=detect_leaks=1:halt_on_error=1
export LSAN_OPTIONS=use_stacks=0:use_registers=0:exitcode=86
printf 'NESTED PASS iterations=1000\n' >"$work/nested.expected"
printf 'first\n77\n' >"$work/local-indexed.expected"
printf 'first\n77\n' >"$work/inout-indexed.expected"
printf 'first\nvalue0\nvalue1\nvalue2\n' >"$work/loop-carried.expected"
printf 'ok' >"$work/local-branches.expected"
for backend in c llvm; do
    suffix=c
    runtime=()
    forward=pgy_u_Forward
    if [[ "$backend" = llvm ]]; then
        suffix=ll
        runtime=("$work/runtime.o")
        forward=Forward
    fi
    for case in operands reader match nested local-indexed inout-indexed loop-carried local-branches; do
        input="$work/$case.$suffix"
        fixture=tests/ownership/temporary_string.pgy
        host=()
        if [[ "$case" = reader ]]; then
            fixture=tests/ownership/temporary_string_reader.pgy
        elif [[ "$case" = nested ]]; then
            fixture=tests/ownership/nested_string_result.pgy
        elif [[ "$case" = local-indexed ]]; then
            fixture=tests/self_hosted/parity/fixture/loop_local_collection_cleanup_indexed_clone.pgy
        elif [[ "$case" = inout-indexed ]]; then
            fixture=tests/cases/inout_formal_element_store/constructor_argument_then_set_copied_valid.pgy
        elif [[ "$case" = loop-carried ]]; then
            fixture=tests/ownership/loop_carried_record_string.pgy
        elif [[ "$case" = local-branches ]]; then
            fixture=tests/ownership/local_string_branches.pgy
        elif [[ "$case" = match ]]; then
            fixture=tests/ownership/temporary_string_result.pgy
            host=(-DFORWARD="$forward" -DFORWARD_SCALAR="${forward}Scalar"
                  tests/ownership/temporary_string_forward.c)
        fi
        "$pgy" "$fixture" --native-pipeline "--backend=$backend" "--emit-$backend" -o "$input"
        if [[ "$backend" = llvm ]]; then
            # Clang adds ASan attributes to C functions, but not to supplied IR.
            opt -passes=forceattrs,verify -force-attribute=sanitize_address \
                -S "$input" -o "$work/$case.asan.ll"
            input="$work/$case.asan.ll"
        fi
        clang "${flags[@]}" "$input" "${host[@]}" "${runtime[@]}" -lm -o "$work/$case-$backend"
        timeout 15 "$work/$case-$backend" >"$work/$case-$backend.out"
        cmp "$work/$case.expected" "$work/$case-$backend.out"
        if [[ "$case" == nested ]]; then
            check_string_release_controls "$input" "$backend" "$work/$case" leaves
        fi
    done
done
echo "[temporary-string] native C and LLVM output + ASan/UBSan/LSan PASS ($work)"
