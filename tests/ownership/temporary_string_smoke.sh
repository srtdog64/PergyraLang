#!/usr/bin/env bash
# Test both non-escaping reads and a copied value whose source must stay live.
set -euo pipefail
cd "$(dirname "$0")/../.."
pgy="${PGY_BIN:-$PWD/bin/pgy}"
mkdir -p .tmp
work="$(mktemp -d .tmp/temporary-string.XXXXXX)"
flags=(-O0 -g -pthread -fwrapv -fno-strict-aliasing -fno-omit-frame-pointer
       -fsanitize=address,undefined -fno-sanitize-recover=undefined -Isrc -Isrc/runtime)
clang "${flags[@]}" -DPGY_LLVM_ENABLED -c src/runtime/pgy_runtime_lib.c -o "$work/runtime.o"
printf '42\n320\nrev 320\n' >"$work/operands.expected"
printf 'bc\nabc\n' >"$work/match.expected"
export ASAN_OPTIONS=detect_leaks=1:halt_on_error=1
export LSAN_OPTIONS=use_stacks=0:use_registers=0:exitcode=86
printf 'NESTED PASS iterations=1000\n' >"$work/nested.expected"
for backend in c llvm; do
    suffix=c
    runtime=()
    forward=pgy_u_Forward
    if [[ "$backend" = llvm ]]; then
        suffix=ll
        runtime=("$work/runtime.o")
        forward=Forward
    fi
    for case in operands match nested; do
        input="$work/$case.$suffix"
        fixture=tests/ownership/temporary_string.pgy
        host=()
        if [[ "$case" = nested ]]; then
            fixture=tests/ownership/nested_string_result.pgy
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
            # Mutate the emitted exit cleanup, leaving reuse and producer code intact.
            # Require the specific fault, never just a nonzero process status.
            for fault in leak double; do
                bad="$work/$case-$backend-$fault"
                awk -v fault="$fault" '
                    /for .*\+\+i\) free\(__pgy_local_strings\[i\]\);$/ ||
                    /call void @free\(ptr %local\.retire[0-9]*\)$/ {
                        ++changed
                        if (fault == "leak") next
                        print
                    }
                    { print }
                    END { if (!changed) exit 1 }
                ' "$input" >"$bad.$suffix"
                clang "${flags[@]}" "$bad.$suffix" "${runtime[@]}" -lm -o "$bad"
                rc=0
                timeout 15 "$bad" >"$bad.out" 2>"$bad.err" || rc=$?
                if [[ "$fault" == leak ]]; then
                    [[ "$rc" == 86 ]]
                    grep -Fq 'ERROR: LeakSanitizer: detected memory leaks' "$bad.err"
                    cmp "$work/$case.expected" "$bad.out"
                else
                    [[ "$rc" != 0 && "$rc" != 124 ]]
                    grep -Fq 'ERROR: AddressSanitizer: attempting double-free' "$bad.err"
                fi
                echo "[temporary-string] $backend $fault control detected (exit $rc)"
            done
        fi
    done
done
echo "[temporary-string] native C and LLVM output + ASan/UBSan/LSan PASS ($work)"
