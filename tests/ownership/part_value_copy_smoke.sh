#!/usr/bin/env bash
# A loop variable, a name a match case binds, what a getter returns and what
# a method takes from its receiver are values of their own. Native let all but
# the third share storage with the collection, the value taken apart or the
# object, so a change on either side showed through the other and storage
# freed by growth was read again. Each program runs under ASan on native C
# and native LLVM and prints what the source means. A text a call hands back
# outlives what the call stores over it.
set -euo pipefail
cd "$(dirname "$0")/../.."
pgy="${PGY_BIN:-$PWD/bin/pgy}"
mkdir -p .tmp
work=$(mktemp -d .tmp/part-value-copy.XXXXXX)
flags=(-O0 -g -w -fwrapv -fno-strict-aliasing -pthread -fno-omit-frame-pointer -fsanitize=address -Isrc -Isrc/runtime)
clang "${flags[@]}" -DPGY_LLVM_ENABLED -c src/runtime/pgy_runtime_lib.c -o "$work/runtime.o"
export ASAN_OPTIONS=detect_leaks=0:halt_on_error=1
programs=(loop_variable loop_changed_inside match_payload getter_result getter_option receiver_part argument_handed_back)
printf '%s\n' "kept 2 9" "skipped 1 4" >"$work/loop_variable.expected"
printf '%s\n' "inside 2" "inside 4" "call 2" "named 2" "nested 2 2" "texts a y" "texts b2 z1" >"$work/loop_changed_inside.expected"
printf '%s\n' "kept 9 2" "element 2" "field 2" "guarded 2" "result 2" "two 2 4" >"$work/match_payload.expected"
printf '%s\n' "fields 2 2 9" "elements 4 2 2" "texts a1 b2" >"$work/getter_result.expected"
printf '%s\n' "optional 2" >"$work/getter_option.expected"
printf '%s\n' 5 3 60 3 70 3 8 3 9 3 11 3 50 3 >"$work/receiver_part.expected"
printf '%s\n' w1w2 w2w3 w3 w4/w2 w5w6 w6w8w9 w8w10 w10w21 w30 >"$work/argument_handed_back.expected"
check() {
    local name="$1" source="tests/cases/part_value_copy/$1.pgy" backend
    "$pgy" "$source" --native-pipeline --emit-c -o "$work/$name.c" >"$work/$name.log" 2>&1
    "$pgy" "$source" --native-pipeline --backend=llvm --emit-llvm -o "$work/$name.plain.ll" >>"$work/$name.log" 2>&1
    opt -passes=forceattrs,verify -force-attribute=sanitize_address -S "$work/$name.plain.ll" -o "$work/$name.ll"
    clang "${flags[@]}" "$work/$name.c" -lm -o "$work/$name.c.exe"
    clang "${flags[@]}" "$work/$name.ll" "$work/runtime.o" -lm -o "$work/$name.llvm.exe"
    for backend in c llvm; do
        timeout 30 "$work/$name.$backend.exe" >"$work/$name.$backend.out" 2>"$work/$name.$backend.err" ||
            { head -5 "$work/$name.$backend.err" >&2; echo "$name ($backend) failed ($work)" >&2; return 1; }
        diff "$work/$name.expected" "$work/$name.$backend.out" >&2 || { echo "$name ($backend) differs ($work)" >&2; return 1; }
    done
}
jobs=()
for program in "${programs[@]}"; do check "$program" & jobs+=($!); done
for job in "${jobs[@]}"; do wait "$job"; done
echo "[part-value-copy] ${#programs[@]} programs on C and LLVM under ASan PASS ($work)"
