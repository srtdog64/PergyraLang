#!/usr/bin/env bash
# A local text that was made here is released on every way out of its life
# on native C and native LLVM, a replaced one right after the store, and a
# temporary one after the call that reads it. LeakSanitizer has to report
# nothing, and has to report each kind again once its releases are taken out.
set -euo pipefail
cd "$(dirname "$0")/../.."
pgy="${PGY_BIN:-$PWD/bin/pgy}"
mkdir -p .tmp
work=$(mktemp -d .tmp/local-text-release.XXXXXX)
flags=(-O0 -g -fwrapv -fno-strict-aliasing -pthread -fno-omit-frame-pointer
       -fsanitize=address,undefined -fno-sanitize-recover=undefined -Isrc -Isrc/runtime -Wno-unused-value)
clang "${flags[@]}" -DPGY_LLVM_ENABLED -c src/runtime/pgy_runtime_lib.c -o "$work/runtime.o"
export ASAN_OPTIONS=detect_leaks=1:halt_on_error=1
export LSAN_OPTIONS=use_stacks=0:use_registers=0:exitcode=86
source=tests/ownership/local_text_release.pgy
printf '%s\n' 446 1107 607 35 plain plain none-x 8 3 cxxxxx ablater 1 end. end.. abc/c '<N4!><K!>N4!!' 50 t0 'a!a!bt2' 62 >"$work/expected"
"$pgy" "$source" --native-pipeline --backend=c --emit-c -o "$work/c.c"
"$pgy" "$source" --native-pipeline --backend=llvm --emit-llvm -o "$work/plain.ll"
opt -passes=forceattrs,verify -force-attribute=sanitize_address -S "$work/plain.ll" -o "$work/llvm.ll"
# Releases at the end of a life, after a store in place, and after a call.
sed '/^ *pgy_string_release(&/d' "$work/c.c" >"$work/c-life.c"
sed 's/pgy_string_release(&_pgy_replaced[_0-9]*);//' "$work/c.c" >"$work/c-store.c"
sed 's/free((void \*)__pgy_[a-z]*_[0-9_]*);//g' "$work/c.c" >"$work/c-call.c"
sed '/^ *call void @free(/d' "$work/llvm.ll" >"$work/llvm-every.ll"
programs=(c c-life c-store c-call)
for name in "${programs[@]}"; do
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
for name in c-life c-store c-call llvm-every; do
    rc=0
    timeout 30 "$work/$name" >/dev/null 2>"$work/$name.err" || rc=$?
    [[ "$rc" == 86 ]]
    grep -q "LeakSanitizer: detected memory leaks" "$work/$name.err"
done
echo "[local-text-release] C and LLVM output + ASan/UBSan/LSan PASS, each release removed: refused ($work)"
