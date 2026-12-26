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
# A borrowed String and an independent clone must diverge on the same
# mutation. A refusal from the parser or a different binding is a failure.
for mutation in 'MapSet(m, 1, "new")' 'MapRemove(m, 1)'; do
    name="${mutation%%(*}"
    for mode in loan copy; do
        read_value='MapGet(m, 1)'
        if [[ "$mode" == copy ]]; then read_value="Clone($read_value)"; fi
        path="$work/$name-$mode"
        cat >"$path.pgy" <<EOF
func Main() -> Void {
    var m: HashMap<Int, String> = MapNew();
    MapSet(m, 1, "old");
    let saved: String = $read_value;
    $mutation;
    Log(saved);
}
EOF
        if [[ "$mode" == copy ]]; then
            check "$path.pgy" $'old\n'
            continue
        fi
        for backend in c llvm; do
            rc=0
            "$pgy" "$path.pgy" --native-pipeline "--backend=$backend" "--emit-$backend" \
                --error-format=json -o "$path.$backend" >"$path.$backend.log" 2>&1 || rc=$?
            [[ "$rc" == 1 && ! -e "$path.$backend" ]]
            python3 - "$path.$backend.log" <<'PY'
import json, sys
with open(sys.argv[1], encoding="utf-8") as stream:
    errors = [d for d in json.load(stream) if d["severity"] == "error"]
if len(errors) != 1 or errors[0]["code"] != "PGY_SEM_BORROW_ESCAPE" or errors[0]["location"] != {"line":6,"column":9}:
    raise SystemExit(f"Expected the invalidated MapGet view at its read, got {errors}")
PY
        done
    done
done
for op in push set pop; do
    check "tests/concept_semantics/hashmap/map_keys_shallow_$op.pgy" ""
done
echo "[local-map] C and LLVM output + ASan/UBSan/LSan PASS ($work)"
