#!/usr/bin/env bash
# Copy-landed collection fixtures are runtime positives (decision
# 2026-10-23): each compiles on native and the default C route and prints its
# declared output and status with no ASan or UBSan error. LeakSanitizer is
# on: each program's leak is listed with its exact size and any other leak
# fails. Default LLVM runs them the same way. The self-host front end lands
# no Clone for four of them (the record hand-off gap): their storage has two
# holders, so no exit releases it. The original-index variants read the
# element the landed Clone kept out of range, so every route stops at the
# index check.
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
source "$ROOT_DIR/tests/self_hosted/parity/linked_runtime_compile_profile_owner.sh"
pgy_selfhost_select_linked_runtime_compile_profile
pgy_prepend_windows_runtime_paths

LABEL="collection-copy-landing-execution"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
CC="${PGY_SELFHOST_CC:-gcc}"
CLANG="${PGY_SELFHOST_CLANG:-clang}"
FIXTURES="tests/self_hosted/parity/fixture/collection_field_lifetime"
WORK_REL=".tmp/self_hosted/collection_copy_landing_execution"
WORK_DIR="$ROOT_DIR/$WORK_REL"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1
command -v "$CC" >/dev/null 2>&1 || fail "missing C compiler: $CC"
command -v "$CLANG" >/dev/null 2>&1 || fail "missing LLVM compiler: $CLANG"
mkdir -p "$WORK_DIR"
rm -rf "${WORK_DIR:?}"/*

source "$ROOT_DIR/tests/ownership/sanitizer_liveness_controls.bash"

pgy_lsan_calibrate "$WORK_DIR" c "$CC" detect_leaks=1:halt_on_error=1 use_stacks=0:use_registers=0:exitcode=0 0 -fsanitize=address,undefined || fail "C sanitizer liveness calibration failed"
pgy_lsan_calibrate "$WORK_DIR" llvm "$CLANG" detect_leaks=1:halt_on_error=1 use_stacks=0:use_registers=0:exitcode=0 0 -fsanitize=address || fail "LLVM sanitizer liveness calibration failed"

runtime_object="$WORK_DIR/pgy-runtime-lib.o"
"$CLANG" "${PGY_SELFHOST_RUNTIME_C_COMPILE_FLAGS[@]}" -I"$ROOT_DIR/src" -I"$ROOT_DIR/src/runtime" \
    -c "$ROOT_DIR/src/runtime/pgy_runtime_lib.c" -o "$runtime_object" >"$WORK_DIR/runtime.log" 2>&1 ||
    { cat "$WORK_DIR/runtime.log" >&2; fail "runtime object did not compile"; }

# name|status|stdout lines joined by '/'|default C leak|default LLVM leak.
# A leak is LeakSanitizer's summary; '-' is none.
CASES=(
    "exclusive_branch_loop_return_landed_positive|1||106 byte(s) leaked in 7 allocation(s).|32 byte(s) leaked in 1 allocation(s)."
    "exclusive_copy_landing_call_crossed_landed_positive|0|4|94 byte(s) leaked in 6 allocation(s).|70 byte(s) leaked in 5 allocation(s)."
    "exclusive_copy_landing_same_field_landed_positive|0|5|127 byte(s) leaked in 7 allocation(s).|103 byte(s) leaked in 6 allocation(s)."
    "exclusive_copy_landing_whole_result_landed_positive|0|3|92 byte(s) leaked in 5 allocation(s).|68 byte(s) leaked in 4 allocation(s)."
    "exclusive_inout_repeat_shared_alias_landed_positive|5|x|106 byte(s) leaked in 7 allocation(s).|106 byte(s) leaked in 7 allocation(s)."
    "exclusive_nested_copy_grown_read_landed_positive|0|5|-|-"
    "exclusive_nested_copy_prefix_read_landed_positive|0|5|-|-"
    "exclusive_return_after_growth_landed_positive|1||106 byte(s) leaked in 7 allocation(s).|32 byte(s) leaked in 1 allocation(s)."
    "exclusive_return_loop_after_growth_landed_positive|1||72 byte(s) leaked in 6 allocation(s).|32 byte(s) leaked in 1 allocation(s)."
    "exclusive_scalar_set_holder_growth_landed_positive|0|a/3|110 byte(s) leaked in 7 allocation(s).|70 byte(s) leaked in 5 allocation(s)."
    "indexed_string_fresh_borrowed_element_landed_positive|0|true|41 byte(s) leaked in 2 allocation(s).|41 byte(s) leaked in 2 allocation(s)."
    "owned_element_literal_escape_landed_positive|2||3 byte(s) leaked in 1 allocation(s).|3 byte(s) leaked in 1 allocation(s)."
    "owned_element_push_escape_landed_positive|2||-|-"
    "map_payload_clone_string_positive|3||284 byte(s) leaked in 6 allocation(s).|-"
    "exclusive_scalar_set_holder_positive|0|a/3|142 byte(s) leaked in 8 allocation(s).|66 byte(s) leaked in 3 allocation(s)."
    "exclusive_nested_copy_grown_read_original_index_panic|134||-|-"
    "exclusive_nested_copy_prefix_read_original_index_panic|134||-|-"
)

# run_sanitized LEG EXE LEAK STATUS SOURCE: run under ASan and UBSan with leak detection
# (exit status kept); compare LeakSanitizer's summary with LEAK.
run_sanitized() {
    local leg="$1" exe="$2" expected_leak="$3" expected_status="$4" source_path="$5" status=0 leak
    ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 LSAN_OPTIONS=use_stacks=0:use_registers=0:exitcode=0 \
        timeout 30 "$exe" </dev/null >"$WORK_DIR/$leg.raw" 2>"$WORK_DIR/$leg.err" || status=$?
    tr -d '\r' <"$WORK_DIR/$leg.raw" >"$WORK_DIR/$leg.out"
    printf '%s\n' "$status" >"$WORK_DIR/$leg.status"
    ! grep -Eq 'ERROR: AddressSanitizer|runtime error:' "$WORK_DIR/$leg.err" ||
        { cat "$WORK_DIR/$leg.err" >&2; fail "$leg reported a memory error"; }
    leak="$(pgy_lsan_exact_summary "$WORK_DIR/$leg.err")" ||
        { cat "$WORK_DIR/$leg.err" >&2; fail "invalid sanitizer report"; }
    [[ -n "$leak" ]] || leak=-
    if [[ "$leak" != "$expected_leak" ]]; then
        # Keep the exact leak oracle. This branch runs only on an existing failure.
        local name="${leg%-default-*}" artifact="$WORK_DIR/$leg.exe"
        case "$leg" in
            *-default-c) artifact="$WORK_DIR/$name-default.c" ;;
            *-default-llvm) artifact="$WORK_DIR/$name-default.asan.ll" ;;
        esac
        python3 - "$WORK_DIR" "$leg" "$exe" "$artifact" "$expected_status" <<'PYRETENTION' >&2 || true
import filecmp
import hashlib
import pathlib
import re
import sys
work, leg, exe, artifact, expected_status = sys.argv[1:]
work, exe, artifact = pathlib.Path(work), pathlib.Path(exe), pathlib.Path(artifact)
for path in (exe, artifact, work / (leg + ".out"), work / (leg + ".err"),
             work / (leg + ".status"), work / "expected.out"):
    digest = hashlib.sha256()
    with path.open("rb") as source:
        for chunk in iter(lambda: source.read(65536), b""): digest.update(chunk)
    print(f"copy-landing diagnostic {path.name}: bytes={path.stat().st_size} sha256={digest.hexdigest()}")
print("copy-landing diagnostic stdout_matches=" +
      str(filecmp.cmp(work / (leg + ".out"), work / "expected.out", shallow=False)))
print("copy-landing diagnostic expected_status=" + expected_status +
      " actual_status=" + (work / (leg + ".status")).read_text().strip())
report = work / (leg + ".err")
with report.open("rb") as stream:
    prefix = stream.read(8192)
    stream.seek(max(0, report.stat().st_size - 8192))
    suffix = stream.read(8192)
print("copy-landing diagnostic sanitizer prefix=" + repr(prefix))
if report.stat().st_size > len(prefix):
    print("copy-landing diagnostic sanitizer suffix=" + repr(suffix))
if artifact.suffix == ".c":
    pattern = re.escape(artifact.name.encode()) + rb":(\d+)"
    rows = sorted({int(row) for row in re.findall(pattern, prefix + suffix) if int(row) > 0})[:8]
    selected = {line for row in rows for line in range(max(1, row - 2), row + 3)}
    with artifact.open("r", encoding="utf-8", errors="replace") as text:
        for line, value in enumerate(text, 1):
            if line in selected:
                print(f"copy-landing diagnostic generated C:{line}: {value[:512].rstrip()}")
            if selected and line >= max(selected): break
PYRETENTION
        # Export the separately verified source MIR only for this failing fixture.
        # It is a diagnostic oracle, not proof of the emitted packed carrier.
        if (cd "$ROOT_DIR" && timeout 20 "$DRIVER" --emit-mir-json-verified "$source_path" \
                -o "$WORK_REL/$name.failure.mir.json") >"$WORK_DIR/$name.failure.mir.log" 2>&1; then
            python3 - "$WORK_DIR/$name.failure.mir.json" <<'PYOWNER' >&2 || true
import hashlib
import json
import pathlib
import sys
path = pathlib.Path(sys.argv[1])
if path.stat().st_size > 2 * 1024 * 1024:
    print(f"copy-landing diagnostic MIR too large for bounded detail: {path.stat().st_size}")
    raise SystemExit(0)
data = path.read_bytes()
print(f"copy-landing diagnostic MIR bytes={len(data)} sha256={hashlib.sha256(data).hexdigest()}")
document = json.loads(data)
def capture_graphs(row):
    result = {}
    for key, graph in row.items():
        if key.endswith("_graph") and isinstance(graph, dict):
            nodes = graph.get("nodes", [])
            result[key] = {"root": graph.get("root"), "node_count": len(nodes), "nodes": nodes[:24]}
    return result
details = []
for routine in document.get("routines", []):
    record = {key: routine.get(key) for key in ("name", "source_syntax_id", "return_type", "params", "parameters",
              "collection_ownership_facts", "call_handoff")}
    record["blocks"] = []
    for block in routine.get("blocks", []):
        item = {key: value for key, value in block.items() if key != "instructions" and not key.endswith("_graph")}
        item.update(capture_graphs(block))
        item["instructions"] = []
        for row in block.get("instructions", []):
            instruction = {key: row.get(key) for key in ("kind", "arg0", "result", "expr0", "uses",
                           "collection_ownership_receipt", "collection_cleanup", "runtime_call_abi")}
            instruction.update(capture_graphs(row))
            item["instructions"].append(instruction)
        record["blocks"].append(item)
    details.append(record)
print("copy-landing diagnostic MIR ownership and exits=" + json.dumps(details, ensure_ascii=True)[:16384])
PYOWNER
        else
            printf 'copy-landing diagnostic MIR export unavailable\n' >&2
            head -c 4096 "$WORK_DIR/$name.failure.mir.log" >&2
        fi
        fail "$leg leak '$leak' differs from the listed '$expected_leak'"
    fi
}

check_leg() {
    local leg="$1" status="$2"
    cmp -s "$WORK_DIR/expected.out" "$WORK_DIR/$leg.out" ||
        { diff "$WORK_DIR/expected.out" "$WORK_DIR/$leg.out" >&2 || true; fail "$leg printed other output"; }
    [[ "$(cat "$WORK_DIR/$leg.status")" == "$status" ]] ||
        fail "$leg exited $(cat "$WORK_DIR/$leg.status"), expected $status"
}

# A declaration with no use in Main cannot change its element-ownership
# ruling. The literal may be normalized by a checked compiler copy, or the
# program may fail closed; an admitted lane must be clean and print the
# same value. Compare native and default C/LLVM, not one preferred route.
# Exact native public rendering of PGY_CODE_SEM_BORROW_ESCAPE from the
# owned-element mix branch, only for these five generated literal variants.
# The existing named-mixed control retains its independent refusal oracle.
metamorphic_native_literal_uniform_refusal() {
    local name="$1" lane="$2" status="$3" log="$4" line
    [[ "$lane" == native && "$status" == 1 ]] || return 1
    case "$name" in
        base|bag-suffix|grow-suffix) line=3 ;;
        bag-prefix|grow-prefix) line=4 ;;
        *) return 1 ;;
    esac
    local expected="[ERROR] $line:15 - ArrayPushOwnedString cannot mix an owned String into 'ns' without uniform element ownership."
    awk -v expected="$expected" '
        { sub(/\r$/, "") }
        /^\[ERROR\]/ { ++errors; if ($0 == expected) ++matches; }
        END { exit !(errors == 1 && matches == 1); }
    ' "$log"
}

metamorphic_uniformity_failure_receipt() {
    local name="$1" lane="$2" backend="$3" variant log last_byte
    [[ "$lane" == native && "$backend" == c &&
        ( "$name" == base || "$name" == grow-prefix ) ]] || return 0
    # These logs already exist from this exact gate. Never print arbitrary
    # diagnostics or source text from this opt-in numeric trace.
    for variant in base grow-prefix; do
        log="$WORK_DIR/metamorphic-$variant-native-c.compile.log"
        [[ -f "$log" ]] || continue
        printf '[%s] %s native C uniformity receipt (first 12 numeric rows)\n' "$LABEL" "$variant" >&2
        # AWK also accepts a final unterminated record. Check the actual last
        # byte, hold only one bounded row, and publish it only with a final LF.
        last_byte="$(tail -c 1 "$log" 2>/dev/null | od -An -tu1 2>/dev/null)" || continue
        LC_ALL=C awk -v BINMODE=3 -v last_byte="$last_byte" '
            BEGIN {
                schema["birth_no_routine"] = "binding init"
                schema["birth"] = "routine binding init shape origin elements return_owned owned_literal prior"
                schema["rule"] = "routine receiver binding fact origin elements disposition provisional"
                schema["push"] = "routine call receiver binding scoped fact origin elements disposition consumed shape value builtin_ok builtin stdlib callee value_binding kind owned source pending pending_source copy landed named named_admitted"
                schema["selection"] = "call kind general pending parameter_receiver parameter_admitted member value_copy"
                unsigned_keys = " routine binding init receiver scoped call value callee value_binding source pending_source builtin "
            }
            function emit_complete(row, fields, keys, n, width, rebuilt, valid, i, token, prefix, number, digits) {
                n = split(row, fields, " ")
                if (fields[1] != "[collection" || fields[2] != "uniformity]" || !(fields[3] in schema)) return
                width = split(schema[fields[3]], keys, " ")
                if (n != width + 3) return
                rebuilt = "[collection uniformity] " fields[3]
                valid = 1
                for (i = 1; i <= width; i++) {
                    token = fields[i+3]
                    prefix = keys[i] "="
                    if (substr(token, 1, length(prefix)) != prefix) { valid = 0; break }
                    number = substr(token, length(prefix)+1)
                    if (number !~ /^-?[0-9]+$/) { valid = 0; break }
                    digits = number
                    sub(/^-/, "", digits)
                    if (length(digits) > 10) { valid = 0; break }
                    if (index(unsigned_keys, " " keys[i] " ") != 0) {
                        if (number ~ /^-/ || number + 0 > 4294967295) { valid = 0; break }
                    } else if (number + 0 < -2147483648 || number + 0 > 2147483647) {
                        valid = 0; break
                    }
                    rebuilt = rebuilt " " token
                }
                if (valid && rebuilt == row && count++ < 12) print row
            }
            {
                if (NR > 1 && previous_bounded) emit_complete(previous)
                previous_bounded = length($0) <= 1024
                previous = previous_bounded ? $0 : ""
            }
            END {
                if (NR > 0 && previous_bounded && last_byte + 0 == 10) emit_complete(previous)
            }
        ' "$log" >&2
    done
}

METAMORPHIC_NATIVE_LEAVES_C="19 byte(s) leaked in 2 allocation(s)."
METAMORPHIC_NATIVE_LEAVES_LLVM="35 byte(s) leaked in 2 allocation(s)."
METAMORPHIC_AST_ROUTE_LEAVES="35 byte(s) leaked in 2 allocation(s)."

# A program that declares a record still takes the MIR to AST round trip on
# default C, which admits the push and leaves its storage. Remove this once
# default C has one route.
metamorphic_ast_route() {
    [[ "$1" == bag-* && "$2" == default && "$3" == c ]]
}
metamorphic_leg() {
    local name="$1" source="$2" lane="$3" backend="$4" required="$5"
    local leg="metamorphic-$name-$lane-$backend" extension flag status=0 summary
    if [[ "$backend" == c ]]; then extension=c; flag=--emit-c
    else extension=ll; flag=--emit-llvm
    fi
    local artifact="$WORK_DIR/$leg.$extension" exe="$WORK_DIR/$leg.exe"
    local -a command=("$PGY")
    [[ "$lane" != native ]] || command+=(--native-pipeline)
    command+=("$source" "--backend=$backend" "$flag" -o "$WORK_REL/$leg.$extension")
    local -a observe=()
    if [[ "$lane" == native && "$backend" == c &&
        ( "$name" == base || "$name" == grow-prefix ) ]]; then
        observe+=(PGY_DEBUG_COLLECTION_UNIFORMITY=1)
    fi
    (cd "$ROOT_DIR" && timeout 30 env -u PGY_NATIVE_PIPELINE -u PGY_DEBUG_COLLECTION_UNIFORMITY PGY_SELF_DRIVER_BIN="$DRIVER" PGY_DEBUG_PIPELINE_TIMING=1 "${observe[@]}" "${command[@]}") \
        >"$WORK_DIR/$leg.compile.log" 2>&1 || status=$?
    # The established public-route timing oracle excludes silent native
    # fallback on either acceptance or refusal.
    if [[ "$lane" == default ]] && grep -Fq '[pipeline timing]' "$WORK_DIR/$leg.compile.log"; then
        head -c 2048 "$WORK_DIR/$leg.compile.log" >&2
        fail "$leg retried the native pipeline"
    fi
    if [[ "$status" != 0 ]]; then
        [[ "$status" -lt 124 && ! -e "$artifact" ]] ||
            { head -c 4096 "$WORK_DIR/$leg.compile.log" >&2; fail "$leg crashed, timed out or published a refused artifact"; }
        if ! grep -Eq 'borrow_boundary_escape|An independent String push has no current owned-Array element proof|stage=collection_ownership_transition|direct MIR Array<String> (cleanup requires an admitted ownership row|exit cleanup lacks an ownership transfer proof|replacement requires its admitted ownership row)' \
            "$WORK_DIR/$leg.compile.log" &&
            ! metamorphic_native_literal_uniform_refusal "$name" "$lane" "$status" "$WORK_DIR/$leg.compile.log"; then
            head -c 4096 "$WORK_DIR/$leg.compile.log" >&2
            fail "$leg refused without an element-ownership diagnostic"
        fi
        printf 'refused\n' >"$WORK_DIR/$leg.decision"
        printf '[%s] %s: refused, status=%s, no artifact\n' "$LABEL" "$leg" "$status"
        return 0
    fi
    [[ -s "$artifact" ]] || fail "$leg accepted without an artifact"
    if [[ "$required" == refused ]]; then
        sha256sum "$artifact" >&2
        head -c 2048 "$WORK_DIR/$leg.compile.log" >&2
        fail "$leg accepted a named mixed literal without its current required ownership proof"
    fi
    if [[ "$backend" == c ]]; then
        timeout 45 "$CC" -x c -std=c11 -O0 -g -fsanitize=address,undefined -fno-omit-frame-pointer \
            -D_POSIX_C_SOURCE=200809L -I"$ROOT_DIR/src" -I"$ROOT_DIR/src/runtime" -pthread \
            "$artifact" -o "$exe" -lm >"$WORK_DIR/$leg.cc" 2>&1 ||
            { head -c 4096 "$WORK_DIR/$leg.cc" >&2; fail "$leg C artifact did not compile"; }
    else
        sed -E 's/^(define [^{]*\))([^{]*)\{[[:space:]]*$/\1\2 sanitize_address {/' \
            "$artifact" >"$WORK_DIR/$leg.asan.ll"
        timeout 45 "$CLANG" -g -O0 -fsanitize=address -x ir "$WORK_DIR/$leg.asan.ll" -x none "$runtime_object" \
            -pthread -lm -o "$exe" >"$WORK_DIR/$leg.cc" 2>&1 ||
            { head -c 4096 "$WORK_DIR/$leg.cc" >&2; fail "$leg LLVM artifact did not compile"; }
    fi
    status=0
    ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 LSAN_OPTIONS=use_stacks=0:use_registers=0:exitcode=0 \
        timeout 30 "$exe" </dev/null >"$WORK_DIR/$leg.raw" 2>"$WORK_DIR/$leg.err" || status=$?
    summary="$(pgy_lsan_exact_summary "$WORK_DIR/$leg.err")" ||
        { head -c 4096 "$WORK_DIR/$leg.err" >&2; fail "$leg invalid sanitizer report"; }
    tr -d '\r' <"$WORK_DIR/$leg.raw" >"$WORK_DIR/$leg.stdout"
    # The native compiler admits the literal but keeps its elements borrowed,
    # so the pushed copy and the array storage stay allocated. Any other
    # amount fails, zero included.
    local leaves=""
    if [[ "$lane" == native ]]; then
        leaves="$METAMORPHIC_NATIVE_LEAVES_C"
        [[ "$backend" == c ]] || leaves="$METAMORPHIC_NATIVE_LEAVES_LLVM"
    elif metamorphic_ast_route "$name" "$lane" "$backend"; then
        leaves="$METAMORPHIC_AST_ROUTE_LEAVES"
    fi
    [[ "$status" == 0 && "$summary" == "$leaves" && ( -n "$leaves" || ! -s "$WORK_DIR/$leg.err" ) ]] &&
        cmp -s "$WORK_DIR/metamorphic.expected" "$WORK_DIR/$leg.stdout" ||
        { metamorphic_uniformity_failure_receipt "$name" "$lane" "$backend" || true;
          head -c 4096 "$WORK_DIR/$leg.err" >&2; fail "$leg must print the expected value and leave '${leaves:-nothing}', left '${summary:-nothing}'"; }
    printf 'admitted\n' >"$WORK_DIR/$leg.decision"
    printf '[%s] %s: admitted, output matched, leaves %s\n' "$LABEL" "$leg" "${leaves:-nothing}"
}

metamorphic_collection_ownership() {
    cat >"$WORK_DIR/metamorphic-base.pgy" <<'PGY'
func Main() -> Void {
    var ns: Array<String> = ["a"];
    ArrayPush(ns, Concat("b", "c"));
    Log(ns[1]);
}
PGY
    printf 'struct Bag { n: Int; name: String; }\n' >"$WORK_DIR/metamorphic-bag.decl"
    printf 'func Grow(xs: Array<Int>) -> Array<Int> { return [1]; }\n' >"$WORK_DIR/metamorphic-grow.decl"
    local declaration
    for declaration in bag grow; do
        cat "$WORK_DIR/metamorphic-$declaration.decl" "$WORK_DIR/metamorphic-base.pgy" \
            >"$WORK_DIR/metamorphic-$declaration-prefix.pgy"
        cat "$WORK_DIR/metamorphic-base.pgy" "$WORK_DIR/metamorphic-$declaration.decl" \
            >"$WORK_DIR/metamorphic-$declaration-suffix.pgy"
    done
    printf 'bc\n' >"$WORK_DIR/metamorphic.expected"
    # One ruling per compiler over its ten lanes. The two compilers still
    # differ: native admits the program and the default routes refuse it.
    local name lane backend decision baseline drift=0
    for lane in native default; do
        baseline=""
        for name in base bag-prefix bag-suffix grow-prefix grow-suffix; do
            for backend in c llvm; do
                metamorphic_leg "$name" "$WORK_REL/metamorphic-$name.pgy" "$lane" "$backend" either
                decision="$(cat "$WORK_DIR/metamorphic-$name-$lane-$backend.decision")"
                if metamorphic_ast_route "$name" "$lane" "$backend"; then
                    [[ "$decision" == admitted ]] || drift=1
                    continue
                fi
                if [[ -z "$baseline" ]]; then baseline="$decision"; fi
                if [[ "$decision" != "$baseline" ]]; then
                    drift=1
                    printf '[%s] ruling drift: %s/%s/%s expected=%s actual=%s\n' \
                        "$LABEL" "$name" "$lane" "$backend" "$baseline" "$decision" >&2
                    head -c 2048 "$WORK_DIR/metamorphic-$name-$lane-$backend.compile.log" >&2
                fi
            done
        done
    done
    # The existing named mixed-literal source is deliberately outside the
    # current literal-only normalization contract. Keep that independent
    # fail-closed control even if all five literal variants become admissible.
    local named="tests/cases/function_param_flow_summary/mixed_string_array_literal_push_invalid.pgy"
    # The default routes still admit this one and leak its two fresh texts, so
    # only native has the refusal to hold.
    for backend in c llvm; do
        metamorphic_leg named-mixed "$named" native "$backend" refused
    done
    [[ "$drift" == 0 ]] || fail "irrelevant declaration or backend changed the literal ownership ruling"
    printf '[%s] metamorphic literal ruling is one per compiler outside the default C round trip; named mixed control refused on native C and LLVM\n' "$LABEL"
}
metamorphic_collection_ownership

llvm_runs=0
for row in "${CASES[@]}"; do
    IFS='|' read -r name status declared c_leak llvm_leak <<<"$row"
    source="$FIXTURES/$name.pgy"
    printf '%s' "$declared" | tr '/' '\n' >"$WORK_DIR/expected.out"
    [[ -z "$declared" ]] || printf '\n' >>"$WORK_DIR/expected.out"
    for backend in c llvm; do
        (cd "$ROOT_DIR" && env -u PGY_NATIVE_PIPELINE "$PGY" --native-pipeline "$source" \
            "--backend=$backend" -o "$WORK_REL/$name-native-$backend.exe") >"$WORK_DIR/$name-native-$backend.log" 2>&1 ||
            { cat "$WORK_DIR/$name-native-$backend.log" >&2; fail "native $backend refused $name"; }
        status_native=0
        timeout 30 "$WORK_DIR/$name-native-$backend.exe" </dev/null >"$WORK_DIR/$name-native-$backend.raw" 2>/dev/null ||
            status_native=$?
        tr -d '\r' <"$WORK_DIR/$name-native-$backend.raw" >"$WORK_DIR/$name-native-$backend.out"
        printf '%s\n' "$status_native" >"$WORK_DIR/$name-native-$backend.status"
        check_leg "$name-native-$backend" "$status"
    done
    (cd "$ROOT_DIR" && env -u PGY_NATIVE_PIPELINE PGY_SELF_DRIVER_BIN="$DRIVER" "$PGY" "$source" \
        --emit-c -o "$WORK_REL/$name-default.c") >"$WORK_DIR/$name-default-c.log" 2>&1 ||
        { cat "$WORK_DIR/$name-default-c.log" >&2; fail "default C refused $name"; }
    "$CC" -x c -std=c11 -O0 -g -fsanitize=address,undefined -fno-omit-frame-pointer \
        -D_POSIX_C_SOURCE=200809L -I"$ROOT_DIR/src" -I"$ROOT_DIR/src/runtime" -pthread \
        "$WORK_DIR/$name-default.c" -o "$WORK_DIR/$name-default-c.exe" -lm >"$WORK_DIR/$name-default-c.cc" 2>&1 ||
        { cat "$WORK_DIR/$name-default-c.cc" >&2; fail "default C artifact for $name did not compile"; }
    run_sanitized "$name-default-c" "$WORK_DIR/$name-default-c.exe" "$c_leak" "$status" "$source"
    check_leg "$name-default-c" "$status"
    llvm_status=0
    (cd "$ROOT_DIR" && env -u PGY_NATIVE_PIPELINE PGY_SELF_DRIVER_BIN="$DRIVER" "$PGY" "$source" \
        --backend=llvm --emit-llvm -o "$WORK_REL/$name-default.ll") >"$WORK_DIR/$name-default-llvm.log" 2>&1 ||
        llvm_status=$?
    [[ "$llvm_status" == 0 ]] || { tail -3 "$WORK_DIR/$name-default-llvm.log" >&2; fail "default LLVM refused $name"; }
    sed -E 's/^(define [^{]*\))([^{]*)\{[[:space:]]*$/\1\2 sanitize_address {/' \
        "$WORK_DIR/$name-default.ll" >"$WORK_DIR/$name-default.asan.ll"
    "$CLANG" -g -O0 -fsanitize=address -x ir "$WORK_DIR/$name-default.asan.ll" -x none "$runtime_object" \
        -pthread -lm -o "$WORK_DIR/$name-default-llvm.exe" >"$WORK_DIR/$name-default-llvm.cc" 2>&1 ||
        { cat "$WORK_DIR/$name-default-llvm.cc" >&2; fail "default LLVM artifact for $name did not compile"; }
    run_sanitized "$name-default-llvm" "$WORK_DIR/$name-default-llvm.exe" "$llvm_leak" "$status" "$source"
    check_leg "$name-default-llvm" "$status"
    llvm_runs=$((llvm_runs + 1))
done

echo "[$LABEL] PASS: ${#CASES[@]} programs equal to native on default C and $llvm_runs on default LLVM under ASan, leaks listed"
