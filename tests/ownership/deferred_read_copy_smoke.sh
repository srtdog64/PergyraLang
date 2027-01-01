#!/usr/bin/env bash
# A deferred body reads its values where the routine leaves, after every
# change written below the `defer`. A value it reads, or one another name
# still holds while the body changes or releases the storage, has to be a
# copy. The checker walked the body where it is written, so native shared
# the storage and the body read freed memory. Each program runs under ASan on
# native C and native LLVM and prints what the source means.
set -euo pipefail
cd "$(dirname "$0")/../.."
pgy="${PGY_BIN:-$PWD/bin/pgy}"
mkdir -p .tmp
work=$(mktemp -d .tmp/deferred-read-copy.XXXXXX)
flags=(-O0 -g -w -fwrapv -fno-strict-aliasing -pthread -fno-omit-frame-pointer -fsanitize=address -Isrc -Isrc/runtime)
clang "${flags[@]}" -DPGY_LLVM_ENABLED -c src/runtime/pgy_runtime_lib.c -o "$work/runtime.o"
export ASAN_OPTIONS=detect_leaks=0:halt_on_error=1
D=tests/self_hosted/parity/fixture/deferred_change
R=tests/self_hosted/parity/fixture/deferred_read
F=tests/cases/function_param_flow_summary
# program|expected stdout, one line per word
programs=(
    "$D/copy|1 1"
    "$D/member_copy|1 1"
    "$D/rebound|3 3"
    "$D/shared_definition|3 3"
    "$D/boxed_definition|3 3"
    "$D/stored_in_out_after_exit|1"
    "$R/reads_only|one! one onex one 1"
    "$F/defer_array_drop_block_kept_copied_valid|41"
    "$F/defer_array_drop_reader_then_keep_copied_valid|41"
    "$F/defer_array_drop_return_keep_copied_valid|41"
    "$F/defer_own_handoff_cleanup_kept_copied_valid|41"
    "$F/defer_owned_strings_return_constructor_copied_valid|ab"
)
check() {
    local path="${1%%|*}" expected="${1#*|}" name backend actual
    name=$(basename "$path")
    "$pgy" "$path.pgy" --native-pipeline --emit-c -o "$work/$name.c" >"$work/$name.log" 2>&1
    "$pgy" "$path.pgy" --native-pipeline --backend=llvm --emit-llvm -o "$work/$name.plain.ll" >>"$work/$name.log" 2>&1
    opt -passes=forceattrs,verify -force-attribute=sanitize_address -S "$work/$name.plain.ll" -o "$work/$name.ll"
    clang "${flags[@]}" "$work/$name.c" -lm -o "$work/$name.c.exe"
    clang "${flags[@]}" "$work/$name.ll" "$work/runtime.o" -lm -o "$work/$name.llvm.exe"
    for backend in c llvm; do
        actual=$(timeout 30 "$work/$name.$backend.exe" 2>"$work/$name.$backend.err" | tr '\n' ' ' | sed 's/ *$//') ||
            { head -5 "$work/$name.$backend.err" >&2; echo "$name ($backend) failed ($work)" >&2; return 1; }
        [[ "$actual" == "$expected" ]] ||
            { echo "$name ($backend) printed '$actual', expected '$expected' ($work)" >&2; return 1; }
    done
}
jobs=()
for program in "${programs[@]}"; do check "$program" & jobs+=($!); done
for job in "${jobs[@]}"; do wait "$job"; done
echo "[deferred-read-copy] ${#programs[@]} programs on C and LLVM under ASan PASS ($work)"
