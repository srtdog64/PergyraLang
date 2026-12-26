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
printf '42\n320\nrev 320\n' >"$work/expected"
for backend in c llvm; do
    input="$work/program.c"
    runtime=()
    if [[ "$backend" = llvm ]]; then
        input="$work/program.ll"
        runtime=("$work/runtime.o")
    fi
    "$pgy" tests/ownership/temporary_string.pgy --native-pipeline "--backend=$backend" \
        "--emit-$backend" -o "$input"
    clang "${flags[@]}" "$input" "${runtime[@]}" -lm -o "$work/program-$backend"
    ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
    LSAN_OPTIONS=use_stacks=0:use_registers=0:exitcode=86 \
        timeout 15 "$work/program-$backend" >"$work/$backend.out"
    cmp "$work/expected" "$work/$backend.out"
done
echo "[temporary-string] native C and LLVM output + ASan/UBSan/LSan PASS ($work)"
