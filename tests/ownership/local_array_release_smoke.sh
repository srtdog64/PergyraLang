#!/usr/bin/env bash
# A local value that owns Array storage is released on every way out of its
# life on native C and native LLVM. LeakSanitizer has to report nothing, and
# has to report the storage again once the release calls are taken out.
set -euo pipefail
cd "$(dirname "$0")/../.."
pgy="${PGY_BIN:-$PWD/bin/pgy}"
mkdir -p .tmp
work=$(mktemp -d .tmp/local-array-release.XXXXXX)
flags=(-O0 -g -fwrapv -fno-strict-aliasing -pthread -fno-omit-frame-pointer
       -fsanitize=address,undefined -fno-sanitize-recover=undefined -Isrc -Isrc/runtime -Wno-unused-value)
clang "${flags[@]}" -DPGY_LLVM_ENABLED -c src/runtime/pgy_runtime_lib.c -o "$work/runtime.o"
export ASAN_OPTIONS=detect_leaks=1:halt_on_error=1
export LSAN_OPTIONS=use_stacks=0:use_registers=0:exitcode=86
source=tests/ownership/local_array_release.pgy
"$pgy" "$source" --native-pipeline --backend=c --emit-c -o "$work/c.c"
"$pgy" "$source" --native-pipeline --backend=llvm --emit-llvm -o "$work/plain.ll"
opt -passes=forceattrs,verify -force-attribute=sanitize_address -S "$work/plain.ll" -o "$work/llvm.ll"
sed '/^ *pgy_array_drop_[A-Za-z]*(&/d' "$work/c.c" >"$work/c-kept.c"
sed '/^ *call void @pgy_[a-z_]*array_drop[A-Za-z_]*(/d' "$work/llvm.ll" >"$work/llvm-kept.ll"
clang "${flags[@]}" "$work/c.c" -lm -o "$work/c" &
clang "${flags[@]}" "$work/c-kept.c" -lm -o "$work/c-kept" &
clang "${flags[@]}" "$work/llvm.ll" "$work/runtime.o" -lm -o "$work/llvm" &
clang "${flags[@]}" "$work/llvm-kept.ll" "$work/runtime.o" -lm -o "$work/llvm-kept" &
for job in $(jobs -p); do wait "$job"; done
for backend in c llvm; do
    [[ "$(timeout 30 "$work/$backend")" == 1398011 ]]
    rc=0
    timeout 30 "$work/$backend-kept" >/dev/null 2>"$work/$backend-kept.err" || rc=$?
    [[ "$rc" == 86 ]]
    grep -q "LeakSanitizer: detected memory leaks" "$work/$backend-kept.err"
done
echo "[local-array-release] C and LLVM output + ASan/UBSan/LSan PASS, releases removed: refused ($work)"
