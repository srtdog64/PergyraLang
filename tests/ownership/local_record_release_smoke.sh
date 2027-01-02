#!/usr/bin/env bash
# A record that was made here is released by its fields on every way out of
# its life on native C and native LLVM, what a store replaces right after the
# store, and a value no name takes at the end of its statement. LeakSanitizer
# has to report nothing, and has to report each kind again once its releases
# are taken out.
set -euo pipefail
cd "$(dirname "$0")/../.."
pgy="${PGY_BIN:-$PWD/bin/pgy}"
mkdir -p .tmp
work=$(mktemp -d .tmp/local-record-release.XXXXXX)
flags=(-O0 -g -fwrapv -fno-strict-aliasing -pthread -fno-omit-frame-pointer
       -fsanitize=address,undefined -fno-sanitize-recover=undefined -Isrc -Isrc/runtime -Wno-unused-value)
clang "${flags[@]}" -DPGY_LLVM_ENABLED -c src/runtime/pgy_runtime_lib.c -o "$work/runtime.o"
export ASAN_OPTIONS=detect_leaks=1:halt_on_error=1
export LSAN_OPTIONS=use_stacks=0:use_registers=0:exitcode=86
source=tests/ownership/local_record_release.pgy
printf '%s\n' 152 40 4243 freshpicked 'd?+?' 'c!' 1308 'ab!' 0 'abcdef!' 6 709 'main!new' \
    14 'v!w5' 'z5!!' 16 'v!w6' 'z5!!!' 'p!' 'p!/7' 'g3!' 'g6!guard' 234 >"$work/expected"
"$pgy" "$source" --native-pipeline --backend=c --emit-c -o "$work/c.c"
"$pgy" "$source" --native-pipeline --backend=llvm --emit-llvm -o "$work/plain.ll"
opt -passes=forceattrs,verify -force-attribute=sanitize_address -S "$work/plain.ll" -o "$work/llvm.ll"
# Releases at the end of a life, after a store in place, and of unnamed values.
sed '/^ *pgy_drop_value_[A-Za-z]*(&_pgy_ssa_/d' "$work/c.c" >"$work/c-life.c"
sed 's/pgy_[a-zA-Z_]*(&_pgy_replaced[_0-9]*);//' "$work/c.c" >"$work/c-store.c"
sed '/^ *pgy_[a-zA-Z_]*(&__pgy_value_[0-9]*);/d' "$work/c.c" >"$work/c-unnamed.c"
sed '/^ *call void @free(/d; /^ *call void @pgy_array_drop_/d' "$work/llvm.ll" >"$work/llvm-every.ll"
for name in c c-life c-store c-unnamed; do
    clang "${flags[@]}" "$work/$name.c" -lm -o "$work/$name" &
done
for name in llvm llvm-every; do
    clang "${flags[@]}" "$work/$name.ll" "$work/runtime.o" -lm -o "$work/$name" &
done
for job in $(jobs -p); do wait "$job"; done
for name in c llvm; do
    timeout 30 "$work/$name" >"$work/$name.out"
    cmp "$work/expected" "$work/$name.out"
done
for name in c-life c-store c-unnamed llvm-every; do
    rc=0
    timeout 30 "$work/$name" >/dev/null 2>"$work/$name.err" || rc=$?
    [[ "$rc" == 86 ]]
    grep -q "LeakSanitizer: detected memory leaks" "$work/$name.err"
done
echo "[local-record-release] C and LLVM output + ASan/UBSan/LSan PASS, each release removed: refused ($work)"
