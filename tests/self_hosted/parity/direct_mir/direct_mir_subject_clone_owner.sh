#!/usr/bin/env bash
# `Clone` of a subject on the general direct-MIR route: a fresh identity
# cell takes a copy of each field (a String field through its Clone), so the
# copy, the original and a zone slot built from a copy change independently.
# A zone copy owns fresh slot cells and copies an active outcome payload.
# An Intent step copies the participant into its placed slot, chosen by slot
# identity among two subject slots, and writes it back; the other slot keeps
# its value. Both direct backends print native's output and retire the copied
# backing. A payload enum read from a cell may cross a call or be returned;
# the returned one is copied out of the frame and its text is never freed, so
# the leak of those programs is listed.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
source "$ROOT_DIR/tests/self_hosted/parity/emitted_c_runtime_header_owner.sh"
source "$ROOT_DIR/tests/self_hosted/parity/linked_runtime_compile_profile_owner.sh"
pgy_selfhost_select_linked_runtime_compile_profile
pgy_prepend_windows_runtime_paths

LABEL="self-host-direct-mir-subject-clone"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
CC="${PGY_SELFHOST_CC:-gcc}"
CLANG="${PGY_SELFHOST_CLANG:-clang}"
WORK_REL=".tmp/self_hosted/direct_mir_subject_clone"
WORK_DIR="$ROOT_DIR/$WORK_REL"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
command -v "$CC" >/dev/null 2>&1 || fail "missing C compiler: $CC"
command -v "$CLANG" >/dev/null 2>&1 || fail "missing LLVM compiler: $CLANG"

mkdir -p "$WORK_DIR"
rm -rf "${WORK_DIR:?}"/*
runtime_object="$WORK_DIR/pgy-runtime-lib.o"
"$CLANG" "${PGY_SELFHOST_RUNTIME_C_COMPILE_FLAGS[@]}" \
    -I"$ROOT_DIR/src" -I"$ROOT_DIR/src/runtime" \
    -c "$ROOT_DIR/src/runtime/pgy_runtime_lib.c" -o "$runtime_object" \
    >"$WORK_DIR/runtime.out" 2>"$WORK_DIR/runtime.err" || {
        cat "$WORK_DIR/runtime.err" >&2; fail "LLVM runtime object did not compile"; }

project() {
    local name="$1" backend="$2" mir_rel="$3" output_rel="$4"
    (cd "$ROOT_DIR" && "$DRIVER" "--mir-json-backend=$backend" "$mir_rel" -o "$output_rel") \
        >"$WORK_DIR/$name.$backend.out" 2>"$WORK_DIR/$name.$backend.err"
}

for source in tests/cases/function_param_flow_summary/receiver_of_intent_action_waits_valid.pgy \
    tests/cases/backend_compare/party_role_bind/main.pgy \
    tests/self_hosted/fixtures/direct_mir_subject_clone.pgy \
    tests/self_hosted/fixtures/direct_mir_zone_clone_option.pgy \
    tests/self_hosted/fixtures/direct_mir_intent_state_writeback.pgy \
    tests/concept_semantics/intent_predicates/header_success_placement_exact.pgy \
    tests/concept_semantics/intent_predicates/header_success_placement_unique.pgy \
    tests/self_hosted/fixtures/direct_mir_ambiguous_intent_child_clause.pgy \
    tests/self_hosted/fixtures/direct_mir_intent_child_clauses.pgy \
    tests/self_hosted/fixtures/direct_mir_cell_clone_returned_option.pgy \
    tests/self_hosted/fixtures/direct_mir_cell_clone_lent_outcome.pgy; do
    name="$(basename "$source" .pgy)"
    listed=""
    case "$name" in
        direct_mir_cell_clone_returned_option) listed='11 byte(s) leaked in 1 allocation(s).' ;;
        direct_mir_cell_clone_lent_outcome) listed='51 byte(s) leaked in 13 allocation(s).' ;;
    esac
    lsan=use_stacks=0:use_registers=0
    [[ -z "$listed" ]] || lsan="$lsan:exitcode=0"
    (cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$source" -o "$WORK_REL/$name.mir.json") \
        >"$WORK_DIR/$name.producer.out" 2>"$WORK_DIR/$name.producer.err" || {
            cat "$WORK_DIR/$name.producer.err" >&2; fail "$name: MIR production failed"; }
    (cd "$ROOT_DIR" && "$PGY" "$source" --native-pipeline --backend=c -o "$WORK_REL/$name.native.exe") \
        >"$WORK_DIR/$name.native.out" 2>&1 ||
        { cat "$WORK_DIR/$name.native.out" >&2; fail "$name: native compile failed"; }
    "$WORK_DIR/$name.native.exe" | tr -d '\r' >"$WORK_DIR/$name.expected"
    [[ -s "$WORK_DIR/$name.expected" ]] || fail "$name: native printed nothing"
    for backend in c llvm; do
        project "$name" "$backend" "$WORK_REL/$name.mir.json" "$WORK_REL/$name.$backend" || {
            cat "$WORK_DIR/$name.$backend.out" "$WORK_DIR/$name.$backend.err" >&2
            fail "$name: $backend projection refused"; }
        bin="$WORK_DIR/$name-$backend.exe"
        if [[ "$backend" == c ]]; then
            command=("$CC" -x c -std=c11 -fsanitize=address,undefined -fno-omit-frame-pointer "$ROOT_DIR/$WORK_REL/$name.c")
            if pgy_selfhost_emitted_c_uses_runtime_headers "$ROOT_DIR/$WORK_REL/$name.c"; then
                command+=("-I$ROOT_DIR/src" "-I$ROOT_DIR/src/runtime" -pthread)
            fi
            "${command[@]}" -lm -o "$bin" 2>"$WORK_DIR/$name.c.compile.err" ||
                { cat "$WORK_DIR/$name.c.compile.err" >&2; fail "$name: C artifact did not compile"; }
        else
            sed -E 's/^(define [^{]*\))([^{]*)\{[[:space:]]*$/\1\2 sanitize_address {/' \
                "$ROOT_DIR/$WORK_REL/$name.llvm" >"$WORK_DIR/$name.asan.ll"
            "$CLANG" -fsanitize=address -x ir "$WORK_DIR/$name.asan.ll" -x none "$runtime_object" -pthread -lm \
                -o "$bin" 2>"$WORK_DIR/$name.llvm.compile.err" ||
                { cat "$WORK_DIR/$name.llvm.compile.err" >&2; fail "$name: LLVM artifact did not compile"; }
        fi
        ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 LSAN_OPTIONS="$lsan" "$bin" 2>"$WORK_DIR/$name.$backend.run.err" |
            tr -d '\r' >"$WORK_DIR/$name.$backend.run" ||
            { cat "$WORK_DIR/$name.$backend.run.err" >&2; fail "$name: $backend run failed"; }
        cmp -s "$WORK_DIR/$name.expected" "$WORK_DIR/$name.$backend.run" || {
            diff "$WORK_DIR/$name.expected" "$WORK_DIR/$name.$backend.run" >&2 || true
            fail "$name: $backend output differs from native"; }
        leak="$(sed -n -E 's/^SUMMARY: AddressSanitizer: ([0-9]+ byte.*)$/\1/p' "$WORK_DIR/$name.$backend.run.err")"
        [[ "$leak" == "$listed" ]] || fail "$name: $backend leak '$leak' differs from the listed '$listed'"
    done
done

# Check the slot contract separately. The unused Host has no field reads.
(cd "$ROOT_DIR" && python3 tests/self_hosted/parity/direct_mir/direct_mir_cell_state_forged.py \
    --party-slots "$DRIVER" "$WORK_REL" main) || fail "party slot admission"

# The field-by-field projection reads a place. It must not evaluate a
# temporary constructor once per field.
source=tests/self_hosted/fixtures/direct_mir_zone_clone_refused.pgy
(cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$source" -o "$WORK_REL/zone.mir.json") \
    >"$WORK_DIR/zone.producer.out" 2>"$WORK_DIR/zone.producer.err" || {
        cat "$WORK_DIR/zone.producer.err" >&2; fail "zone: MIR production failed"; }
for backend in c llvm; do
    if project zone "$backend" "$WORK_REL/zone.mir.json" "$WORK_REL/zone.$backend"; then
        fail "$backend admitted the Clone of a zone temporary"
    fi
    [[ ! -e "$ROOT_DIR/$WORK_REL/zone.$backend" ]] || fail "$backend published the zone Clone program"
    grep -aq 'stage=record-clone-source' "$WORK_DIR/zone.$backend.out" "$WORK_DIR/zone.$backend.err" || {
        cat "$WORK_DIR/zone.$backend.out" "$WORK_DIR/zone.$backend.err" >&2
        fail "$backend refused the zone Clone before the general route"; }
done

for name in record element capture; do
    source="tests/self_hosted/fixtures/direct_mir_cell_clone_unproved_$name.pgy"
    (cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$source" -o "$WORK_REL/$name.mir.json") \
        >"$WORK_DIR/$name.producer.out" 2>"$WORK_DIR/$name.producer.err" || {
            cat "$WORK_DIR/$name.producer.err" >&2; fail "$name: MIR production failed"; }
    for backend in c llvm; do
        if project "$name" "$backend" "$WORK_REL/$name.mir.json" "$WORK_REL/$name.$backend"; then
            fail "$backend projected an unproved $name of a cell Clone loan"
        fi
        [[ ! -e "$ROOT_DIR/$WORK_REL/$name.$backend" ]] || fail "$backend published the unproved $name"
        grep -aq 'direct MIR cell Clone backing has an unproved use outside its frame' \
            "$WORK_DIR/$name.$backend.out" "$WORK_DIR/$name.$backend.err" || {
            cat "$WORK_DIR/$name.$backend.out" "$WORK_DIR/$name.$backend.err" >&2
            fail "$backend refused $name before proving the Clone extent"; }
    done
done

# A previously conflated phase must refuse before either backend publishes.
python3 - "$WORK_DIR/direct_mir_intent_child_clauses.mir.json" "$WORK_DIR/child.mir.json" <<'PY'
import json
import sys
from pathlib import Path

source, output = map(Path, sys.argv[1:])
mir = json.loads(source.read_bytes())
routine = next(row for row in mir["routines"] if row["name"] == "RequireChild")
call, = (row for block in routine["blocks"] for row in block["instructions"]
         if row.get("name") == "IntentEval" and row.get("arg0") == "child-intent")
call["arg0"] = "intent"
output.write_text(json.dumps(mir), encoding="utf-8")
PY
for backend in c llvm; do
    if project child "$backend" "$WORK_REL/child.mir.json" "$WORK_REL/child.$backend"; then
        fail "$backend inferred a verdict from an ambiguous child phase"
    fi
    [[ ! -e "$ROOT_DIR/$WORK_REL/child.$backend" ]] || fail "$backend published the ambiguous child program"
    grep -aq 'MIR intent phase carrier names an unknown phase' "$WORK_DIR/child.$backend.out" "$WORK_DIR/child.$backend.err" || {
        cat "$WORK_DIR/child.$backend.out" "$WORK_DIR/child.$backend.err" >&2
        fail "$backend refused the child before checking its phase contract"; }
done
echo "[$LABEL] PASS: subject and zone copies, Intent writeback and retirement, and unproved boundaries on C and LLVM"
