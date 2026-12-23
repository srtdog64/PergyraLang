#!/usr/bin/env bash
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
CC="${PGY_SELFHOST_CC:-gcc}"
CLANG="${PGY_SELFHOST_CLANG:-clang}"
cd "$ROOT_DIR"
pgy_require_runnable_binary_here option-long "$DRIVER"
pgy_require_runnable_binary_here option-long "$PGY"
mkdir -p .tmp
work="$(mktemp -d .tmp/option-long.XXXXXX)"
"$CC" -DPGY_LLVM_ENABLED -Isrc -Isrc/runtime -c src/runtime/pgy_runtime_lib.c -o "$work/runtime.o"
src=src/self_hosted/codegen/fixture/option_int_core.pgy
"$PGY" "$src" --native-pipeline --backend=c -o "$work/native.exe"
"$work/native.exe" >"$work/expected"
printf '7\n10\n0\n4294967297\n0\n' | cmp - "$work/expected"
"$DRIVER" --emit-mir-json-verified "$src" -o "$work/verified.mir.json"
for backend in c llvm; do
    "$DRIVER" "--mir-json-backend=$backend" "$work/verified.mir.json" -o "$work/verified.$backend"
done
"$CC" -x c -std=c11 -D_POSIX_C_SOURCE=200809L -Isrc -Isrc/runtime -pthread "$work/verified.c" -o "$work/c.exe" -lm
"$CLANG" -x ir "$work/verified.llvm" -x none "$work/runtime.o" -pthread -lm -o "$work/llvm.exe"
for backend in c llvm; do
    "$work/$backend.exe" >"$work/$backend.out"
    cmp "$work/expected" "$work/$backend.out"
done
PYTHONPATH="$ROOT_DIR/tests/self_hosted/parity/direct_mir" python3 - "$work" <<'PYMIR'
import copy
import json
import pathlib
import sys
from direct_mir_general_emitter_builtin_rows_mutations import graph_digest
from direct_mir_physical_record_return_mutations import layout_id
work = pathlib.Path(sys.argv[1])
baseline = json.loads((work / "verified.mir.json").read_text())
for name in ("narrow-layout", "element-width", "missing-layout", "wrong-tag"):
    document = copy.deepcopy(baseline)
    instructions = [i for r in document["routines"] for b in r["blocks"] for i in b["instructions"]]
    instruction = next(i for i in instructions if i.get("expr0") == "Some(4294967297L)")
    if name == "narrow-layout":
        wrong = next(i for i in instructions if i.get("abi_type_name") == "Option<Int>")
        instruction["abi_layout"] = wrong["abi_layout"]
        instruction["abi_layout_id"] = wrong["abi_layout_id"]
    elif name == "missing-layout":
        instruction["abi_layout_required"] = False
        instruction["abi_layout_id"] = 0
        instruction["abi_layout"] = None
    elif name == "wrong-tag":
        assert layout_id(instruction["abi_layout"]) == instruction["abi_layout_id"]
        instruction["abi_layout"]["primary_tag"] = 1
        instruction["abi_layout_id"] = layout_id(instruction["abi_layout"])
    else:
        graph = instruction["expr0_graph"]
        assert graph_digest(graph) == graph["digest"]
        node = next(n for n in graph["nodes"] if n["kind"] == "long_literal")
        node["kind"] = "integer_literal"
        for n in graph["nodes"]:
            n["text"] = n["text"].replace("4294967297L", "7")
        instruction["expr0"] = "Some(7)"
        graph["digest"] = graph_digest(graph)
    (work / f"{name}.mir.json").write_text(json.dumps(document), encoding="utf-8")
PYMIR
for name in narrow-layout element-width missing-layout wrong-tag; do
    for backend in c llvm; do
        if "$DRIVER" "--mir-json-backend=$backend" "$work/$name.mir.json" -o "$work/$name.$backend" >"$work/$name.$backend.log" 2>&1; then
            echo "$name unexpectedly admitted by $backend" >&2
            exit 1
        fi
        test ! -s "$work/$name.$backend"
    done
done
