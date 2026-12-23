#!/usr/bin/env bash
# One GraphPlan carriage of a borrowed-static Array<String> through a call.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
source "$ROOT_DIR/tests/self_hosted/parity/emitted_c_runtime_header_owner.sh"
pgy_prepend_windows_runtime_paths
LABEL="self-host-one-mir-string-array-index-return"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
CC="${CC:-gcc}"
CLANG="${PGY_SELFHOST_CLANG:-clang}"
PYTHON_BIN="${PYTHON_BIN:-$(command -v python3 || command -v python || true)}"
mkdir -p "$ROOT_DIR/.tmp/self_hosted"
WORK_DIR="$(mktemp -d "$ROOT_DIR/.tmp/self_hosted/one_mir_string_array_index_return.XXXXXX")"
WORK_REL="${WORK_DIR#"$ROOT_DIR/"}"
SOURCE_REL="src/self_hosted/codegen/fixture/string_array_index_return.pgy"

fail() { echo "[$LABEL] $*" >&2; exit 1; }

[[ -x "$DRIVER" ]] || fail "current-source self-host driver is unavailable"
[[ -n "$PYTHON_BIN" ]] || fail "python is required"
command -v "$CC" >/dev/null || fail "C compiler is unavailable"
command -v "$CLANG" >/dev/null || fail "clang is unavailable"

# Source-size policy belongs to self_hosted_component_contract_smoke.sh;
# this gate owns executable MIR admission and C/LLVM parity only.

(cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$SOURCE_REL" \
    -o "$WORK_REL/program.json") >"$WORK_DIR/producer.out" \
    2>"$WORK_DIR/producer.err" || fail "current producer rejected source"
mir_sha="$(sha256sum "$WORK_DIR/program.json" | cut -d' ' -f1 | tr '[:lower:]' '[:upper:]')"
[[ -s "$WORK_DIR/program.json" ]] || fail "producer published no admitted MIR"
"$PYTHON_BIN" "$ROOT_DIR/tests/self_hosted/parity/one_mir/one_mir_string_array_index_return_mutations.py" \
    "$WORK_DIR/program.json" "$WORK_DIR"

project() {
    local input="$1" stem="$2" target="$3" suffix="$4" code=0
    rm -f "$WORK_DIR/$stem.$suffix"
    (cd "$ROOT_DIR" && "$DRIVER" "--mir-json-backend=$target" \
        "$WORK_REL/$input.json" -o "$WORK_REL/$stem.$suffix") \
        >"$WORK_DIR/$stem.$target.out" 2>"$WORK_DIR/$stem.$target.err" || code=$?
    [[ "$code" -ne 0 ]] && return "$code"
    ! grep -Fq 'CODEGEN ERROR' "$WORK_DIR/$stem.$target.out" \
        "$WORK_DIR/$stem.$target.err"
}

goods=(program display-only routine-order semantic past-end)
bads=(bad-param-type bad-param-carriage bad-param-pass bad-param-abi-required \
    bad-param-layout bad-local-layout bad-call-target bad-call-argument \
    bad-return-type bad-index-negative bad-index-topology bad-literal-spine)
for target in c llvm; do
    suffix=c; [[ "$target" == llvm ]] && suffix=ll
    for good in "${goods[@]}"; do
        stem="$good"; [[ "$good" == program ]] && stem=base
        project "$good" "$stem" "$target" "$suffix" || fail "$target rejected $good"
    done
    cmp -s "$WORK_DIR/base.$suffix" "$WORK_DIR/display-only.$suffix" || \
        fail "$target display-only mutation changed the artifact"
    cmp -s "$WORK_DIR/base.$suffix" "$WORK_DIR/routine-order.$suffix" || \
        fail "$target routine order changed the artifact"
    ! cmp -s "$WORK_DIR/base.$suffix" "$WORK_DIR/semantic.$suffix" || \
        fail "$target semantic mutation did not change the artifact"
    for bad in "${bads[@]}"; do
        if project "$bad" "$bad" "$target" "$suffix"; then
            fail "$target accepted $bad"
        fi
        [[ ! -e "$WORK_DIR/$bad.$suffix" ]] || fail "$target published $bad"
    done
done

build() {
    local stem="$1"
    local command=("$CC" -std=c11 "$WORK_DIR/$stem.c")
    if pgy_selfhost_emitted_c_uses_runtime_headers "$WORK_DIR/$stem.c"; then
        command+=("-I$ROOT_DIR/src" "-I$ROOT_DIR/src/runtime" -pthread)
    fi
    command+=(-o "$WORK_DIR/$stem-c.exe")
    "${command[@]}" >"$WORK_DIR/$stem-c.compile" 2>&1 ||
        fail "$stem C did not compile"
    # The IR's checked element access panics through the runtime library, so
    # it links against that library as `pgy --backend=llvm` does.
    if [[ ! -f "$WORK_DIR/runtime.o" ]]; then
        "$CC" -std=c11 -D_POSIX_C_SOURCE=200809L -D_XOPEN_SOURCE=700 -fwrapv \
            -fno-strict-aliasing -DPGY_INTENT_OBSERVABILITY_ENABLED=0 -DPGY_LLVM_ENABLED \
            -I "$ROOT_DIR/src" -c "$ROOT_DIR/src/runtime/pgy_runtime_lib.c" \
            -o "$WORK_DIR/runtime.o" >"$WORK_DIR/runtime.compile" 2>&1 ||
            fail "runtime library did not compile"
    fi
    "$CLANG" -x ir "$WORK_DIR/$stem.ll" -x none "$WORK_DIR/runtime.o" -pthread -lm \
        -o "$WORK_DIR/$stem-llvm.exe" \
        >"$WORK_DIR/$stem-llvm.compile" 2>&1 || fail "$stem LLVM did not compile"
}

compile_run() {
    local stem="$1" expected="$2"
    build "$stem"
    "$WORK_DIR/$stem-c.exe" | tr -d '\r' >"$WORK_DIR/$stem-c.run"
    "$WORK_DIR/$stem-llvm.exe" | tr -d '\r' >"$WORK_DIR/$stem-llvm.run"
    cmp -s "$WORK_DIR/$stem-c.run" "$WORK_DIR/$stem-llvm.run" || \
        fail "$stem C/LLVM stdout differs"
    printf '%b' "$expected" >"$WORK_DIR/$stem.expected"
    cmp -s "$WORK_DIR/$stem-c.run" "$WORK_DIR/$stem.expected" || \
        fail "$stem stdout differs from expectation"
}

compile_run base 'one\n'
compile_run semantic 'blue\n'
# No rule compares the callee's index with the length of one caller's literal:
# the element read stops the program, as native does on the same source.
build past-end
for leg in c llvm; do
    code=0
    "$WORK_DIR/past-end-$leg.exe" >"$WORK_DIR/past-end-$leg.run" 2>"$WORK_DIR/past-end-$leg.err" || code=$?
    [[ "$code" -ne 0 && ! -s "$WORK_DIR/past-end-$leg.run" ]] || fail "past-end $leg did not stop"
    grep -Fq 'class=out-of-bounds' "$WORK_DIR/past-end-$leg.err" || fail "past-end $leg stopped for another reason"
done
! grep -Fq 'pgy_as_drop_owned(&pgy_local_' "$WORK_DIR/base.c" || \
    fail "C deep-dropped borrowed literal elements"
! grep -Fq 'call void @pgy_as_drop_owned(ptr %pgy.local.' "$WORK_DIR/base.ll" || \
    fail "LLVM deep-dropped borrowed literal elements"
grep -Fq 'pgy_scalar_routine_1(pgy_local_0)' "$WORK_DIR/base.c" || \
    fail "C lost aggregate-by-value call carriage"
grep -Fq '@pgy.scalar.routine.1(%pgy.array.string' "$WORK_DIR/base.ll" || \
    fail "LLVM lost aggregate-by-value call carriage"
final_sha="$(sha256sum "$WORK_DIR/program.json" | cut -d' ' -f1 | tr '[:lower:]' '[:upper:]')"
[[ "$final_sha" == "$mir_sha" ]] || fail "projection mutated admitted MIR"

echo "[$LABEL] Array<String> call/index/borrowed-result projection ok"
