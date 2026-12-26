#!/usr/bin/env bash
# Leaks are test failures, including unreachable storage at process exit.
set -euo pipefail
cd "$(dirname "$0")/../.."
source tests/ownership/string_release_controls.bash
pgy="${PGY_BIN:-$PWD/bin/pgy}"
mkdir -p .tmp
work=$(mktemp -d .tmp/local-map.XXXXXX)
flags=(-O0 -g -fwrapv -fno-strict-aliasing -pthread -fno-omit-frame-pointer
       -fsanitize=address,undefined -fno-sanitize-recover=undefined -Isrc -Isrc/runtime)
clang "${flags[@]}" -DPGY_LLVM_ENABLED -c src/runtime/pgy_runtime_lib.c -o "$work/runtime.o"
export ASAN_OPTIONS=detect_leaks=1:halt_on_error=1
export LSAN_OPTIONS=use_stacks=0:use_registers=0:exitcode=86
check() {
    local source=$1 prefix="$work/$(basename "$1" .pgy)" expected=$2
    printf '%s' "$expected" >"$prefix.expected"
    "$pgy" "$source" --native-pipeline --backend=c --emit-c -o "$prefix.c"
    "$pgy" "$source" --native-pipeline --backend=llvm --emit-llvm -o "$prefix.ll"
    opt -passes=forceattrs,verify -force-attribute=sanitize_address -S "$prefix.ll" -o "$prefix.asan.ll"
    clang "${flags[@]}" "$prefix.c" -lm -o "$prefix-c"
    clang "${flags[@]}" "$prefix.asan.ll" "$work/runtime.o" -lm -o "$prefix-llvm"
    for backend in c llvm; do
        timeout 15 "$prefix-$backend" >"$prefix-$backend.out"
        cmp "$prefix.expected" "$prefix-$backend.out"
        local input="$prefix.c"
        if [[ "$backend" == llvm ]]; then input="$prefix.asan.ll"; fi
        case "$source" in
            */aggregate_map_storage.pgy) check_string_release_controls "$input" "$backend" "$prefix" leaves ;;
            */owned_map_return.pgy) check_string_release_controls "$input" "$backend" "$prefix" table ;;
        esac
    done
}
check tests/ownership/local_map_storage.pgy $'LOCAL MAP PASS iterations=1000\n'
check tests/ownership/local_map_escape.pgy $'MAP ESCAPE PASS\n'
check tests/ownership/owned_map_values.pgy $'OWNED MAP PASS iterations=1000\n'
check tests/ownership/owned_map_return.pgy $'saved\nlive\nliteral\n'
check tests/ownership/aggregate_map_storage.pgy $'TABLE PASS\n'
for op in push set pop; do
    check "tests/concept_semantics/hashmap/map_keys_shallow_$op.pgy" ""
done
echo "[local-map] C and LLVM output + ASan/UBSan/LSan PASS ($work)"
