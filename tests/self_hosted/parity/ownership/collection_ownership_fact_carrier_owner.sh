#!/usr/bin/env bash
# Stable collection ownership identity must survive native and installed
# self-host MIR production, and its Pergyra reader must reject malformed rows.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
source "$ROOT_DIR/tests/self_hosted/parity/direct_mir/direct_mir_owned_collection_refusal_protocol.sh"
pgy_prepend_windows_runtime_paths

LABEL="self-host-collection-ownership-carrier"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
SOURCE="tests/concept_semantics/hashmap/map_keys_owned_drop_valid.pgy"
EMPTY_SOURCE="tests/concept_semantics/hashmap/empty_string_array_fact_valid.pgy"
CLEANUP_SOURCE="tests/self_hosted/parity/fixture/loop_local_collection_cleanup_map_keys.pgy"
OWNED_LITERAL_SOURCE="tests/cases/function_param_flow_summary/array_slice_view_reader_valid.pgy"
MIXED_LITERAL_SOURCE="tests/concept_semantics/hashmap/owned_string_literal_mixed_borrow_unknown_valid.pgy"
UNKNOWN_SOURCE="tests/concept_semantics/hashmap/unknown_string_array_drop.pgy"
MOVE_SOURCE="tests/concept_semantics/hashmap/borrowed_string_array_shallow_copy.pgy"
NESTED_MEMBER_SOURCE="tests/self_hosted/parity/fixture/collection_ownership_nested_member_move_positive.pgy"
MEMBER_OWNED_LIVE_SOURCE="tests/self_hosted/parity/fixture/collection_ownership_member_owned_live_positive.pgy"
CALL_RESULT_SOURCE="tests/concept_semantics/hashmap/call_result_string_array_fact_valid.pgy"
OWNED_CALL_RESULT_SOURCE="tests/cases/function_param_flow_summary/array_result_owned_factory_deepdrop_valid.pgy"
UNKNOWN_FACT_SOURCE="$CALL_RESULT_SOURCE"
PROBE="tests/self_hosted/parity/fixture/collection_ownership_fact_reader_probe.pgy"
INDEXED_SOURCE="tests/concept_semantics/hashmap/indexed_string_array_set_receipt_valid.pgy"
FORMAL_RECEIPT_SOURCE="tests/self_hosted/parity/fixture/collection_ownership_formal_receipt_positive.pgy"
FIELD_FIXTURES="tests/self_hosted/parity/fixture/collection_field_lifetime"
# States the semantic verdict publishes after transitions, each with the
# origin|ownership|disposition triple its MIR row must carry.
STATE_SOURCES=(
    "$FIELD_FIXTURES/owned_string_literal_transfer_positive.pgy|formal-string-transfer|owned-elements|retired"
    "$FIELD_FIXTURES/owned_string_local_literal_transfer_positive.pgy|local-string-transfer|owned-elements|retired"
    "$FIELD_FIXTURES/aggregate_release_alternative_returns_positive.pgy|member-move|retired|retired"
    "$MEMBER_OWNED_LIVE_SOURCE|member-move|owned-elements|live"
    "$FIELD_FIXTURES/owned_result_forward_late_positive.pgy|call-result|owned-elements|retired"
    "tests/concept_semantics/hashmap/owned_call_result_branch_return_valid.pgy|call-result|retired|retired"
    # A local handed whole to a constructor keeps its element ownership and
    # releases nothing (decision 2026-11-15); the record releases it.
    "$FIELD_FIXTURES/exclusive_plain_alias_read_only_positive.pgy|borrowed-literal|borrowed-elements|handed-off"
    "$FIELD_FIXTURES/exclusive_thread_direct_push_positive.pgy|empty-literal|unknown|handed-off"
)
# The same hand-offs from the native producer (decision 2026-11-15). Native
# names the element ownership of a borrowed literal itself.
NATIVE_STATE_SOURCES=(
    "$FIELD_FIXTURES/exclusive_plain_alias_read_only_positive.pgy|borrowed-literal|borrowed-elements|handed-off"
    "$FIELD_FIXTURES/exclusive_thread_direct_push_positive.pgy|empty-literal|unknown|handed-off"
)
CC="${PGY_SELFHOST_CC:-gcc}"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1
mkdir -p "$ROOT_DIR/.tmp/self_hosted"
WORK_DIR="$(mktemp -d "$ROOT_DIR/.tmp/self_hosted/collection-ownership-carrier.XXXXXX")"
WORK_REL="${WORK_DIR#"$ROOT_DIR/"}"

(cd "$ROOT_DIR" && "$PGY" --test-native-mir-json-oracle "$SOURCE") \
    >"$WORK_DIR/native-legacy.json" 2>"$WORK_DIR/native-legacy.err" ||
    fail "ordinary native V1 MIR producer rejected the valid ownership fixture"
(cd "$ROOT_DIR" && "$PGY" --test-native-mir-json-map-storage-birth-oracle "$SOURCE") \
    >"$WORK_DIR/native.json" 2>"$WORK_DIR/native.err" ||
    fail "native MIR producer rejected the valid ownership fixture"
grep -Fxq '0 error(s), 0 warning(s)' "$WORK_DIR/native.err" ||
    fail "native MIR producer emitted diagnostics"
cmp -s "$WORK_DIR/native-legacy.err" "$WORK_DIR/native.err" || fail "native selector diagnostics differ"
python3 - "$WORK_DIR/native-legacy.json" "$WORK_DIR/native.json" <<'PYMIR'
import json,sys
with open(sys.argv[1],encoding="utf-8") as f: before=json.load(f)
with open(sys.argv[2],encoding="utf-8") as f: after=json.load(f)
assert before["schema"]=="pgy.mir.v1" and "map_storage_birth_receipts" not in before
assert after["schema"]=="pgy.mir.v1+map-storage-birth.1" and after["map_storage_birth_receipts"]
assert {k:v for k,v in after.items() if k not in ("schema","map_storage_birth_receipts")} == {k:v for k,v in before.items() if k!="schema"}
PYMIR
(cd "$ROOT_DIR" && "$PGY" --test-native-mir-json-oracle "$CLEANUP_SOURCE") \
    >"$WORK_DIR/native-cleanup.json" 2>"$WORK_DIR/native-cleanup.err" ||
    fail "ordinary native MIR producer rejected the loop-local MapKeys fixture"
(cd "$ROOT_DIR" && "$PGY" --test-native-mir-json-oracle "$EMPTY_SOURCE") \
    >"$WORK_DIR/native-empty.json" 2>"$WORK_DIR/native-empty.err" ||
    fail "native MIR producer rejected the empty-literal origin fixture"
grep -Fxq '0 error(s), 0 warning(s)' "$WORK_DIR/native-empty.err" ||
    fail "native empty MIR producer emitted diagnostics"
(cd "$ROOT_DIR" && "$PGY" --test-native-mir-json-oracle \
    "$OWNED_LITERAL_SOURCE") >"$WORK_DIR/native-owned-literal.json" \
    2>"$WORK_DIR/native-owned-literal.err" ||
    fail "native MIR producer rejected the owned-literal origin fixture"
grep -Fxq '0 error(s), 0 warning(s)' \
    "$WORK_DIR/native-owned-literal.err" ||
    fail "native owned-literal MIR producer emitted diagnostics"
(cd "$ROOT_DIR" && "$PGY" --test-native-mir-json-oracle \
    "$MIXED_LITERAL_SOURCE") >"$WORK_DIR/native-mixed-literal.json" \
    2>"$WORK_DIR/native-mixed-literal.err" ||
    fail "native MIR producer rejected the mixed-literal control"
grep -Fxq '0 error(s), 0 warning(s)' \
    "$WORK_DIR/native-mixed-literal.err" ||
    fail "native mixed-literal MIR producer emitted diagnostics"
(cd "$ROOT_DIR" && "$PGY" --test-native-mir-json-oracle "$UNKNOWN_FACT_SOURCE") \
    >"$WORK_DIR/native-unknown.json" 2>"$WORK_DIR/native-unknown.err" ||
    fail "native MIR producer rejected the unknown-origin control"
grep -Fxq '0 error(s), 0 warning(s)' "$WORK_DIR/native-unknown.err" ||
    fail "native unknown-origin producer emitted diagnostics"
(cd "$ROOT_DIR" && "$PGY" --test-native-mir-json-oracle "$MOVE_SOURCE") \
    >"$WORK_DIR/native-binding-move.json" \
    2>"$WORK_DIR/native-binding-move.err" ||
    fail "native MIR producer rejected the binding-move fixture"
grep -Fxq '0 error(s), 0 warning(s)' "$WORK_DIR/native-binding-move.err" ||
    fail "native binding-move producer emitted diagnostics"
(cd "$ROOT_DIR" && "$PGY" --test-native-mir-json-oracle \
    "$NESTED_MEMBER_SOURCE") >"$WORK_DIR/native-nested-member.json" \
    2>"$WORK_DIR/native-nested-member.err" ||
    fail "native MIR producer rejected the nested member-move fixture"
grep -Fxq '0 error(s), 0 warning(s)' \
    "$WORK_DIR/native-nested-member.err" ||
    fail "native nested member-move producer emitted diagnostics"

(cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$SOURCE" \
    -o "$WORK_REL/self.json") >"$WORK_DIR/self.out" \
    2>"$WORK_DIR/self.err" ||
    fail "installed self-host MIR producer rejected the valid ownership fixture"
[[ -s "$WORK_DIR/self.json" ]] || fail "installed self-host emitted no MIR"
(cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$EMPTY_SOURCE" \
    -o "$WORK_REL/self-empty.json") >"$WORK_DIR/self-empty.out" \
    2>"$WORK_DIR/self-empty.err" ||
    fail "installed self-host MIR producer rejected the empty-literal origin fixture"
[[ -s "$WORK_DIR/self-empty.json" ]] ||
    fail "installed self-host emitted no empty-ownership MIR"
(cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified \
    "$OWNED_LITERAL_SOURCE" -o "$WORK_REL/self-owned-literal.json") \
    >"$WORK_DIR/self-owned-literal.out" \
    2>"$WORK_DIR/self-owned-literal.err" ||
    fail "installed self-host rejected the owned-literal origin fixture"
[[ -s "$WORK_DIR/self-owned-literal.json" ]] ||
    fail "installed self-host emitted no owned-literal MIR"
(cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified \
    "$MIXED_LITERAL_SOURCE" -o "$WORK_REL/self-mixed-literal.json") \
    >"$WORK_DIR/self-mixed-literal.out" \
    2>"$WORK_DIR/self-mixed-literal.err" ||
    fail "installed self-host rejected the mixed-literal control"
[[ -s "$WORK_DIR/self-mixed-literal.json" ]] ||
    fail "installed self-host emitted no mixed-literal MIR"
(cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$MOVE_SOURCE" \
    -o "$WORK_REL/self-binding-move.json") \
    >"$WORK_DIR/self-binding-move.out" \
    2>"$WORK_DIR/self-binding-move.err" ||
    fail "installed self-host MIR producer rejected the binding-move fixture"
[[ -s "$WORK_DIR/self-binding-move.json" ]] ||
    fail "installed self-host emitted no binding-move MIR"
(cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified \
    "$NESTED_MEMBER_SOURCE" -o "$WORK_REL/self-nested-member.json") \
    >"$WORK_DIR/self-nested-member.out" \
    2>"$WORK_DIR/self-nested-member.err" || {
    cat "$WORK_DIR/self-nested-member.out" \
        "$WORK_DIR/self-nested-member.err" >&2
    fail "installed self-host rejected the nested member-move fixture"
}
[[ -s "$WORK_DIR/self-nested-member.json" ]] ||
    fail "installed self-host emitted no nested member-move MIR"
(cd "$ROOT_DIR" && "$DRIVER" --mir-json \
    "$WORK_REL/self-nested-member.json" \
    -o "$WORK_REL/self-nested-member.c") \
    >"$WORK_DIR/self-nested-member.read.out" \
    2>"$WORK_DIR/self-nested-member.read.err" || {
    cat "$WORK_DIR/self-nested-member.read.out" \
        "$WORK_DIR/self-nested-member.read.err" >&2
    fail "installed self-host MIR reader rejected the nested member path"
}
python3 - "$WORK_DIR/native-nested-member.json" \
    "$WORK_DIR/self-nested-member.json" <<'PY' ||
import json
import sys

for path in sys.argv[1:]:
    document = json.load(open(path, encoding="utf-8"))
    for routine_name, source_name in (
            ("NestedCollectionLength", None),
            ("NestedLocalCollectionLength", "holder")):
        routine = next(row for row in document["routines"]
                       if row.get("name") == routine_name)
        source_id = routine["params"][0]["source_syntax_id"]
        if source_name is not None:
            source_id = next(row["binding_syntax_id"]
                             for row in routine["source_locals"]
                             if row.get("name") == source_name)
        local_id = next(row["binding_syntax_id"]
                        for row in routine["source_locals"]
                        if row.get("name") == "values")
        rows = [row for row in routine.get("collection_ownership_facts") or []
                if row.get("origin") == "member-move" and
                row.get("source_binding_syntax_id") == source_id and
                row.get("binding_syntax_id") == local_id and
                isinstance(row.get("origin_syntax_id"), int) and
                row["origin_syntax_id"] > 0]
        if len(rows) != 1:
            raise SystemExit(
                f"{path}: {routine_name} member rows={len(rows)}")
PY
    fail "nested member path did not project one exact ownership row"
printf '%s\n' preserved:unknown >"$WORK_DIR/self-unknown.json"
if (cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$UNKNOWN_SOURCE" \
    -o "$WORK_REL/self-unknown.json") >"$WORK_DIR/self-unknown.out" \
    2>"$WORK_DIR/self-unknown.err"; then
    fail "installed self-host admitted an unknown-provenance deep drop"
fi
[[ "$(cat "$WORK_DIR/self-unknown.json")" == preserved:unknown ]] ||
    fail "unknown-provenance refusal replaced the prior artifact"
grep -Fq 'borrow_boundary_escape' \
    "$WORK_DIR/self-unknown.out" "$WORK_DIR/self-unknown.err" ||
    fail "unknown-provenance refusal lost its semantic diagnostic"
(cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified \
    "$CALL_RESULT_SOURCE" -o "$WORK_REL/self-call-result.json") \
    >"$WORK_DIR/self-call-result.out" 2>"$WORK_DIR/self-call-result.err" ||
    fail "installed self-host rejected the call-result provenance control"
[[ "$(grep -Fc '"origin":"call-result"' \
    "$WORK_DIR/self-call-result.json")" == 1 ]] ||
    fail "call-result provenance did not attach exactly once"
(cd "$ROOT_DIR" && "$PGY" --test-native-mir-json-oracle \
    "$OWNED_CALL_RESULT_SOURCE") >"$WORK_DIR/native-call-result-owned.json" \
    2>"$WORK_DIR/native-call-result-owned.err" ||
    fail "native MIR producer rejected the grounded owned call-result control"
(cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified \
    "$OWNED_CALL_RESULT_SOURCE" -o "$WORK_REL/self-call-result-owned.json") \
    >"$WORK_DIR/self-call-result-owned.out" \
    2>"$WORK_DIR/self-call-result-owned.err" ||
    fail "installed self-host rejected the grounded owned call-result control"

state_index=0
for state in "${STATE_SOURCES[@]}"; do
    IFS='|' read -r state_file state_origin state_ownership state_disposition <<<"$state"
    (cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$state_file" \
        -o "$WORK_REL/self-state-$state_index.json") \
        >"$WORK_DIR/self-state-$state_index.out" 2>"$WORK_DIR/self-state-$state_index.err" || {
        cat "$WORK_DIR/self-state-$state_index.out" "$WORK_DIR/self-state-$state_index.err" >&2
        fail "installed self-host MIR producer rejected the $state_origin $state_ownership state"
    }
    python3 - "$WORK_DIR/self-state-$state_index.json" "$state_origin" \
        "$state_ownership" "$state_disposition" <<'PY' ||
import json
import sys

document = json.load(open(sys.argv[1], encoding="utf-8"))
wanted = tuple(sys.argv[2:5])
rows = [(row["origin"], row["element_ownership"], row["disposition"])
        for routine in document["routines"]
        for row in routine.get("collection_ownership_facts") or []]
if wanted not in rows:
    raise SystemExit(f"no {wanted} row among {sorted(set(rows))}")
PY
        fail "$state_file lost its $state_origin $state_ownership $state_disposition row"
    # The installed driver's own MIR reader indexes every routine of it.
    (cd "$ROOT_DIR" && "$DRIVER" --mir-json "$WORK_REL/self-state-$state_index.json"         -o "$WORK_REL/self-state-$state_index.c")         >"$WORK_DIR/self-state-$state_index.read.out" 2>&1 || true
    if grep -Fq 'routine MIR fact index is incomplete' "$WORK_DIR/self-state-$state_index.read.out"; then
        cat "$WORK_DIR/self-state-$state_index.read.out" >&2
        fail "installed self-host reader refused the $state_origin $state_ownership row"
    fi
    state_index=$((state_index + 1))
done
state_index=0
for state in "${NATIVE_STATE_SOURCES[@]}"; do
    IFS='|' read -r state_file state_origin state_ownership state_disposition <<<"$state"
    (cd "$ROOT_DIR" && "$PGY" --test-native-mir-json-oracle "$state_file") \
        >"$WORK_DIR/native-state-$state_index.json" 2>"$WORK_DIR/native-state-$state_index.err" ||
        fail "native MIR producer rejected the $state_origin $state_ownership state"
    grep -Fxq '0 error(s), 0 warning(s)' "$WORK_DIR/native-state-$state_index.err" ||
        fail "native $state_origin state producer emitted diagnostics"
    python3 - "$WORK_DIR/native-state-$state_index.json" "$state_origin" \
        "$state_ownership" "$state_disposition" <<'PY' ||
import json
import sys

document = json.load(open(sys.argv[1], encoding="utf-8"))
wanted = tuple(sys.argv[2:5])
rows = [(row["origin"], row["element_ownership"], row["disposition"])
        for routine in document["routines"]
        for row in routine.get("collection_ownership_facts") or []]
if wanted not in rows:
    raise SystemExit(f"no {wanted} row among {sorted(set(rows))}")
PY
        fail "native $state_file lost its $state_origin $state_ownership $state_disposition row"
    state_index=$((state_index + 1))
done
(cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$INDEXED_SOURCE" \
    -o "$WORK_REL/self-indexed.json") >"$WORK_DIR/self-indexed.out" \
    2>"$WORK_DIR/self-indexed.err" || {
    cat "$WORK_DIR/self-indexed.out" "$WORK_DIR/self-indexed.err" >&2
    fail "installed self-host MIR producer lost the indexed assignment receipt"
}
python3 - "$WORK_DIR/self-indexed.json" <<'PY' ||
import json
import sys

document = json.load(open(sys.argv[1], encoding="utf-8"))
main = next(row for row in document["routines"] if row.get("name") == "Main")
binding = main["collection_ownership_facts"][0]["binding_syntax_id"]
receipts = [instruction for block in main["blocks"]
            for instruction in block["instructions"]
            if instruction.get("kind") == "def" and
            (instruction.get("collection_ownership_receipt") or {}).get("kind") == "shallow-mutation" and
            instruction["collection_ownership_receipt"].get("receiver_binding_syntax_id") == binding]
if len(receipts) != 1:
    raise SystemExit(f"assignment receipts: {len(receipts)}")
PY
    fail "the indexed assignment did not carry exactly one shallow-mutation receipt"

for producer in native self; do
    if [[ "$producer" == native ]]; then
        (cd "$ROOT_DIR" && "$PGY" --test-native-mir-json-oracle \
            "$FORMAL_RECEIPT_SOURCE") >"$WORK_DIR/formal-$producer.json" \
            2>"$WORK_DIR/formal-$producer.err" ||
            fail "native MIR producer rejected the formal receipt fixture"
    else
        (cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified \
            "$FORMAL_RECEIPT_SOURCE" \
            -o "$WORK_REL/formal-$producer.json") \
            >"$WORK_DIR/formal-$producer.out" \
            2>"$WORK_DIR/formal-$producer.err" ||
            fail "installed self-host rejected the formal receipt fixture"
    fi
done
python3 - "$WORK_DIR/formal-native.json" "$WORK_DIR/formal-self.json" <<'PY' ||
import json
import sys

for path in sys.argv[1:]:
    document = json.load(open(path, encoding="utf-8"))
    routine = next(row for row in document["routines"]
                   if row.get("name") == "AppendBorrowed")
    expected_ref = f"parameter:{routine['source_syntax_id']}:0"
    expected_binding = routine["params"][0]["source_syntax_id"]
    receipts = [instruction for block in routine["blocks"]
                for instruction in block["instructions"]
                if instruction.get("local_ref") == expected_ref and
                (instruction.get("collection_ownership_receipt") or {}).get("kind") ==
                    "owned-string-push" and
                instruction["collection_ownership_receipt"].get(
                    "receiver_binding_syntax_id") == expected_binding]
    if len(receipts) != 1:
        raise SystemExit(f"{path}: formal receipts={len(receipts)}")
PY
    fail "formal collection receipt did not attach to its parameter identity"

(cd "$ROOT_DIR" && "$PGY" "$PROBE" --native-pipeline --backend=c \
    -o "$WORK_REL/probe-native.exe") >"$WORK_DIR/probe-native.compile" 2>&1 || {
    tail -c 65536 "$WORK_DIR/probe-native.compile" >&2
    fail "native pipeline could not build the Pergyra carrier reader"
}
(cd "$ROOT_DIR" && env -u PGY_NATIVE_PIPELINE "$PGY" "$PROBE" \
    --backend=c -o "$WORK_REL/probe-self.exe") \
    >"$WORK_DIR/probe-self.compile" 2>&1 || {
    tail -c 65536 "$WORK_DIR/probe-self.compile" >&2
    fail "installed self-host could not build the Pergyra carrier reader"
}


# Independent routine-reader controls with the two already-built readers.
# Mutations are admitted/refused only; no malformed document is emitted/run.
owned_collection_map_birth_refusal_selftest "$WORK_DIR" || fail "map birth diagnostic protocol selftest failed"
MAP_BIRTH_SOURCE="$FIELD_FIXTURES/direct_owned_collection_retired_positive.pgy"
MAP_BIRTH_MUTATOR="tests/self_hosted/parity/direct_mir/direct_mir_owned_collection_execution_mutations.py"
(cd "$ROOT_DIR" && timeout 120 "$PGY" --test-native-mir-json-map-storage-birth-oracle "$MAP_BIRTH_SOURCE") \
    >"$WORK_DIR/map-birth-retired.json" 2>"$WORK_DIR/map-birth-retired.native.err" ||
    fail "native map birth reader control producer rejected"
grep -Fxq '0 error(s), 0 warning(s)' "$WORK_DIR/map-birth-retired.native.err" ||
    fail "native map birth reader control producer diagnostics"
python3 - "$WORK_DIR/map-birth-retired.json" <<'PYMIR'
import json,sys
with open(sys.argv[1],encoding="utf-8") as f: document=json.load(f)
assert document["schema"]=="pgy.mir.v1+map-storage-birth.1" and document["map_storage_birth_receipts"]
PYMIR
(cd "$ROOT_DIR" && sha256sum "$SOURCE" "$MAP_BIRTH_SOURCE" "$MAP_BIRTH_MUTATOR" "$PROBE" tests/self_hosted/parity/direct_mir/direct_mir_owned_collection_refusal_protocol.sh "$PGY" "$DRIVER" "$WORK_DIR/probe-native.exe" "$WORK_DIR/probe-self.exe") >"$WORK_DIR/map-birth-inputs.sha256"
sha256sum "$WORK_DIR/native-legacy.json" "$WORK_DIR/native.json" "$WORK_DIR/map-birth-retired.json" >"$WORK_DIR/typed-inputs.sha256"
for consumer in native self; do
    status=0
    (cd "$ROOT_DIR" && timeout 30 "$WORK_DIR/probe-$consumer.exe" "$WORK_REL/native-legacy.json") \
        >"$WORK_DIR/map-birth-$consumer-legacy-unproved.run" 2>"$WORK_DIR/map-birth-$consumer-legacy-unproved.err" || status=$?
    owned_collection_map_birth_refusal_ready reader legacy-unproved "$status" \
        "$WORK_DIR/map-birth-$consumer-legacy-unproved.run" "$WORK_DIR/map-birth-$consumer-legacy-unproved.err" ||
        fail "$consumer reader did not reject the original unproved V1 map cleanup"
    for mode in wrong-operand-type malformed-type-angle malformed-type-comma unknown-source-type unknown-map-value-type coherent-wrong-key-type coherent-wrong-value-type; do
        (cd "$ROOT_DIR" && timeout 30 "$WORK_DIR/probe-$consumer.exe" "$WORK_REL/map-birth-retired.json") \
            >"$WORK_DIR/map-birth-$consumer-$mode.baseline" 2>"$WORK_DIR/map-birth-$consumer-$mode.baseline.err" ||
            fail "$consumer reader rejected the real typed baseline before $mode"
        [[ -s "$WORK_DIR/map-birth-$consumer-$mode.baseline" && ! -s "$WORK_DIR/map-birth-$consumer-$mode.baseline.err" ]] ||
            fail "$consumer reader did not carry the typed baseline before $mode"
        tr -d '\r' <"$WORK_DIR/map-birth-$consumer-$mode.baseline" | grep -Eq ':map-keys-snapshot:retired:map-keys$' ||
            fail "$consumer reader lost the exact MapKeys ownership meaning before $mode"
        (cd "$ROOT_DIR" && python3 "$MAP_BIRTH_MUTATOR" "$WORK_DIR/map-birth-retired.json" "$mode" "$WORK_DIR/map-birth-$mode.json")
        sha256sum "$WORK_DIR/map-birth-$mode.json" >>"$WORK_DIR/typed-inputs.sha256"
        status=0
        (cd "$ROOT_DIR" && timeout 30 "$WORK_DIR/probe-$consumer.exe" "$WORK_REL/map-birth-$mode.json") \
            >"$WORK_DIR/map-birth-$consumer-$mode.run" 2>"$WORK_DIR/map-birth-$consumer-$mode.err" || status=$?
        owned_collection_map_birth_refusal_ready reader "$mode" "$status" \
            "$WORK_DIR/map-birth-$consumer-$mode.run" "$WORK_DIR/map-birth-$consumer-$mode.err" ||
            fail "$consumer reader did not preserve the exact early typed refusal for $mode"
    done
done
(cd "$ROOT_DIR" && sha256sum --quiet -c "$WORK_DIR/map-birth-inputs.sha256")
sha256sum --quiet -c "$WORK_DIR/typed-inputs.sha256"

for producer in native-call-result-owned self-call-result-owned; do
    for consumer in native self; do
        (cd "$ROOT_DIR" && "$WORK_DIR/probe-$consumer.exe" \
            "$WORK_REL/$producer.json") \
            >"$WORK_DIR/$producer-$consumer.out" \
            2>"$WORK_DIR/$producer-$consumer.err" || {
            cat "$WORK_DIR/$producer-$consumer.out" \
                "$WORK_DIR/$producer-$consumer.err" >&2
            fail "$consumer reader rejected grounded $producer MIR"
        }
        grep -Eq ':[1-9][0-9]*:0:owned-elements:retired:call-result$' \
            "$WORK_DIR/$producer-$consumer.out" ||
            fail "$consumer reader lost grounded $producer authority"
    done
done

for producer in native self; do
    for consumer in native self; do
        (cd "$ROOT_DIR" && "$WORK_DIR/probe-$consumer.exe" \
            "$WORK_REL/$producer.json") \
            >"$WORK_DIR/$producer-$consumer.out" \
            2>"$WORK_DIR/$producer-$consumer.err" || {
            cat "$WORK_DIR/$producer-$consumer.out" \
                "$WORK_DIR/$producer-$consumer.err" >&2
            printf '[%s] receipt producer=%s consumer=%s source=%s artifact=%s\n' "$LABEL" "$producer" "$consumer" "$SOURCE" "$WORK_REL/$producer.json" >&2
            fail "$consumer reader rejected $producer MIR"
        }
        tr -d '\r' <"$WORK_DIR/$producer-$consumer.out" \
            >"$WORK_DIR/$producer-$consumer.normalized"
    done
done

for evidence in native-native native-self self-native self-self; do
    row="$(cat "$WORK_DIR/$evidence.normalized")"
    [[ "$row" =~ ^[1-9][0-9]*:[1-9][0-9]*:[1-9][0-9]*:0:map-keys-snapshot:retired:map-keys$ ]] ||
        fail "$evidence has a malformed stable identity row: $row"
done
# Both Pergyra reader binaries must preserve every ID in one producer's
# namespace. The native and self-host parsers currently allocate different AST
# ID spaces, so cross-producer parity is the carried ownership meaning plus the
# reader-enforced local/routine joins, not accidental integer equality.
cmp -s "$WORK_DIR/native-native.normalized" \
    "$WORK_DIR/native-self.normalized" ||
    fail "native MIR identity changed between Pergyra reader builds"
cmp -s "$WORK_DIR/self-native.normalized" \
    "$WORK_DIR/self-self.normalized" ||
    fail "self-host MIR identity changed between Pergyra reader builds"
cut -d: -f4- "$WORK_DIR/native-native.normalized" \
    >"$WORK_DIR/native-meaning"
cut -d: -f4- "$WORK_DIR/self-native.normalized" \
    >"$WORK_DIR/self-meaning"
cmp -s "$WORK_DIR/native-meaning" "$WORK_DIR/self-meaning" || {
    diff -u "$WORK_DIR/native-meaning" "$WORK_DIR/self-meaning" >&2 || true
    fail "native/self-host collection ownership meaning drifted"
}

# Both reader builds admit every routine of each state artifact.
for consumer in native self; do
    for artifact in "$WORK_DIR"/self-state-*.json "$WORK_DIR"/native-state-*.json \
        "$WORK_DIR/self-indexed.json"; do
        (cd "$ROOT_DIR" && "$WORK_DIR/probe-$consumer.exe" "${artifact#"$ROOT_DIR/"}") \
            >"$artifact.$consumer.out" 2>"$artifact.$consumer.err" || true
        if grep -Fq 'collection ownership probe rejected' "$artifact.$consumer.out" "$artifact.$consumer.err"; then
            cat "$artifact.$consumer.out" "$artifact.$consumer.err" >&2
            fail "$consumer reader rejected $(basename "$artifact")"
        fi
    done
done

for producer in native-empty self-empty; do
    for consumer in native self; do
        (cd "$ROOT_DIR" && "$WORK_DIR/probe-$consumer.exe" \
            "$WORK_REL/$producer.json") \
            >"$WORK_DIR/$producer-$consumer.out" \
            2>"$WORK_DIR/$producer-$consumer.err" || {
            cat "$WORK_DIR/$producer-$consumer.out" \
                "$WORK_DIR/$producer-$consumer.err" >&2
            fail "$consumer reader rejected $producer MIR"
        }
        tr -d '\r' <"$WORK_DIR/$producer-$consumer.out" \
            >"$WORK_DIR/$producer-$consumer.normalized"
        row="$(cat "$WORK_DIR/$producer-$consumer.normalized")"
        [[ "$row" =~ ^[1-9][0-9]*:[1-9][0-9]*:[1-9][0-9]*:0:unknown:live:empty-literal$ ]] ||
            fail "$producer-$consumer lost the empty-literal origin: $row"
    done
done
cmp -s "$WORK_DIR/native-empty-native.normalized" \
    "$WORK_DIR/native-empty-self.normalized" ||
    fail "native empty MIR identity changed between Pergyra reader builds"
cmp -s "$WORK_DIR/self-empty-native.normalized" \
    "$WORK_DIR/self-empty-self.normalized" ||
    fail "self-host empty MIR identity changed between Pergyra reader builds"
cut -d: -f4- "$WORK_DIR/native-empty-native.normalized" \
    >"$WORK_DIR/native-empty-meaning"
cut -d: -f4- "$WORK_DIR/self-empty-native.normalized" \
    >"$WORK_DIR/self-empty-meaning"
cmp -s "$WORK_DIR/native-empty-meaning" \
    "$WORK_DIR/self-empty-meaning" ||
    fail "native/self-host empty-literal origin meaning drifted"

for producer in native-owned-literal self-owned-literal; do
    for consumer in native self; do
        (cd "$ROOT_DIR" && "$WORK_DIR/probe-$consumer.exe" \
            "$WORK_REL/$producer.json") \
            >"$WORK_DIR/$producer-$consumer.out" \
            2>"$WORK_DIR/$producer-$consumer.err" || {
            cat "$WORK_DIR/$producer-$consumer.out" \
                "$WORK_DIR/$producer-$consumer.err" >&2
            fail "$consumer reader rejected $producer MIR"
        }
        tr -d '\r' <"$WORK_DIR/$producer-$consumer.out" \
            >"$WORK_DIR/$producer-$consumer.normalized"
        row="$(cat "$WORK_DIR/$producer-$consumer.normalized")"
        [[ "$row" =~ ^[1-9][0-9]*:[1-9][0-9]*:[1-9][0-9]*:0:owned-elements:live:owned-literal$ ]] ||
            fail "$producer-$consumer lost the owned-literal authority: $row"
    done
done
cmp -s "$WORK_DIR/native-owned-literal-native.normalized" \
    "$WORK_DIR/native-owned-literal-self.normalized" ||
    fail "native owned-literal MIR identity changed between Pergyra readers"
cmp -s "$WORK_DIR/self-owned-literal-native.normalized" \
    "$WORK_DIR/self-owned-literal-self.normalized" ||
    fail "self-host owned-literal MIR identity changed between Pergyra readers"
cut -d: -f4- "$WORK_DIR/native-owned-literal-native.normalized" \
    >"$WORK_DIR/native-owned-literal-meaning"
cut -d: -f4- "$WORK_DIR/self-owned-literal-native.normalized" \
    >"$WORK_DIR/self-owned-literal-meaning"
cmp -s "$WORK_DIR/native-owned-literal-meaning" \
    "$WORK_DIR/self-owned-literal-meaning" ||
    fail "native/self-host owned-literal meaning drifted"

for producer in native-mixed-literal self-mixed-literal; do
    for consumer in native self; do
        (cd "$ROOT_DIR" && "$WORK_DIR/probe-$consumer.exe" \
            "$WORK_REL/$producer.json") \
            >"$WORK_DIR/$producer-$consumer.out" \
            2>"$WORK_DIR/$producer-$consumer.err" || {
            cat "$WORK_DIR/$producer-$consumer.out" \
                "$WORK_DIR/$producer-$consumer.err" >&2
            fail "$consumer reader rejected $producer MIR"
        }
        tr -d '\r' <"$WORK_DIR/$producer-$consumer.out" \
            >"$WORK_DIR/$producer-$consumer.normalized"
        row="$(cat "$WORK_DIR/$producer-$consumer.normalized")"
        [[ "$row" =~ ^[1-9][0-9]*:[1-9][0-9]*:[1-9][0-9]*:0:unknown:live:unknown$ ]] ||
            fail "$producer-$consumer granted authority to a mixed literal: $row"
    done
done
cmp -s "$WORK_DIR/native-mixed-literal-native.normalized" \
    "$WORK_DIR/native-mixed-literal-self.normalized" ||
    fail "native mixed-literal MIR identity changed between Pergyra readers"
cmp -s "$WORK_DIR/self-mixed-literal-native.normalized" \
    "$WORK_DIR/self-mixed-literal-self.normalized" ||
    fail "self-host mixed-literal MIR identity changed between Pergyra readers"
cut -d: -f4- "$WORK_DIR/native-mixed-literal-native.normalized" \
    >"$WORK_DIR/native-mixed-literal-meaning"
cut -d: -f4- "$WORK_DIR/self-mixed-literal-native.normalized" \
    >"$WORK_DIR/self-mixed-literal-meaning"
cmp -s "$WORK_DIR/native-mixed-literal-meaning" \
    "$WORK_DIR/self-mixed-literal-meaning" ||
    fail "native/self-host mixed-literal meaning drifted"

for producer in native-binding-move self-binding-move; do
    for consumer in native self; do
        (cd "$ROOT_DIR" && "$WORK_DIR/probe-$consumer.exe" \
            "$WORK_REL/$producer.json") \
            >"$WORK_DIR/$producer-$consumer.out" \
            2>"$WORK_DIR/$producer-$consumer.err" || {
            cat "$WORK_DIR/$producer-$consumer.out" \
                "$WORK_DIR/$producer-$consumer.err" >&2
            fail "$consumer reader rejected $producer MIR"
        }
        tr -d '\r' <"$WORK_DIR/$producer-$consumer.out" \
            >"$WORK_DIR/$producer-$consumer.normalized"
        move_rows=()
        while IFS= read -r move_row; do
            move_rows[${#move_rows[@]}]="$move_row"
        done <"$WORK_DIR/$producer-$consumer.normalized"
        [[ "${#move_rows[@]}" == 2 ]] ||
            fail "$producer-$consumer did not carry exactly two move rows"
        IFS=: read -r source_function source_binding source_origin \
            source_from source_ownership source_disposition source_kind \
            <<<"${move_rows[0]}"
        IFS=: read -r target_function target_binding target_origin \
            target_from target_ownership target_disposition target_kind \
            <<<"${move_rows[1]}"
        [[ "$source_function" == "$target_function" &&
            "$source_binding" =~ ^[1-9][0-9]*$ &&
            "$target_binding" =~ ^[1-9][0-9]*$ &&
            "$source_origin" =~ ^[1-9][0-9]*$ &&
            "$target_origin" =~ ^[1-9][0-9]*$ &&
            "$source_from" == 0 &&
            "$target_from" == "$source_binding" &&
            "$source_ownership" == borrowed-elements &&
            "$target_ownership" == borrowed-elements &&
            "$source_disposition" == retired &&
            "$target_disposition" == live &&
            "$source_kind" == borrowed-literal &&
            "$target_kind" == binding ]] ||
            fail "$producer-$consumer lost the exact binding-move relation"
    done
done
cmp -s "$WORK_DIR/native-binding-move-native.normalized" \
    "$WORK_DIR/native-binding-move-self.normalized" ||
    fail "native binding-move identity changed between Pergyra readers"
cmp -s "$WORK_DIR/self-binding-move-native.normalized" \
    "$WORK_DIR/self-binding-move-self.normalized" ||
    fail "self-host binding-move identity changed between Pergyra readers"

mkdir -p "$WORK_DIR/mutations"
python3 - "$WORK_DIR/native.json" "$WORK_DIR/native-empty.json" \
    "$WORK_DIR/native-owned-literal.json" "$WORK_DIR/native-unknown.json" \
    "$WORK_DIR/self-call-result.json" "$WORK_DIR/native-binding-move.json" \
    "$WORK_DIR/native-nested-member.json" "$WORK_DIR/mutations" \
    "$WORK_DIR/native-cleanup.json" <<'PY'
import copy
import json
import pathlib
import sys

source = pathlib.Path(sys.argv[1])
empty_source = pathlib.Path(sys.argv[2])
owned_literal_path = pathlib.Path(sys.argv[3])
unknown_path = pathlib.Path(sys.argv[4])
call_result_path = pathlib.Path(sys.argv[5])
move_path = pathlib.Path(sys.argv[6])
nested_member_path = pathlib.Path(sys.argv[7])
target = pathlib.Path(sys.argv[8])
cleanup_source = pathlib.Path(sys.argv[9])

def write_json(path, value):
    path.write_text(
        json.dumps(value, separators=(",", ":")) + "\n", encoding="utf-8")

document = json.loads(source.read_text(encoding="utf-8"))
mains = [row for row in document.get("routines", []) if row.get("name") == "Main"]
if len(mains) != 1:
    raise SystemExit(f"expected one Main routine, found {len(mains)}")
main_index = document["routines"].index(mains[0])
main = mains[0]
facts = main.get("collection_ownership_facts")
if main.get("collection_ownership_fact_count") != 1 or not isinstance(facts, list) or len(facts) != 1:
    raise SystemExit("baseline does not own exactly one collection row")
row = facts[0]
required = {
    "function_syntax_id", "binding_syntax_id", "origin_syntax_id",
    "source_binding_syntax_id", "element_ownership", "disposition", "origin",
}
if set(row) != required:
    raise SystemExit(f"baseline row fields drifted: {sorted(row)}")
if not any(local.get("binding_syntax_id") == row["binding_syntax_id"] and
           local.get("type") == "Array<String>" for local in main.get("source_locals", [])):
    raise SystemExit("baseline row does not join an Array<String> local")

def emit(name, mutate):
    candidate = copy.deepcopy(document)
    mutate(candidate["routines"][main_index])
    write_json(target / f"{name}.json", candidate)

emit("count_mismatch", lambda routine: routine.__setitem__(
    "collection_ownership_fact_count", 2))
emit("missing_count", lambda routine: routine.pop(
    "collection_ownership_fact_count"))
emit("missing_rows", lambda routine: routine.pop("collection_ownership_facts"))
emit("function_zero", lambda routine: routine["collection_ownership_facts"][0].__setitem__(
    "function_syntax_id", 0))
emit("binding_zero", lambda routine: routine["collection_ownership_facts"][0].__setitem__(
    "binding_syntax_id", 0))
emit("origin_zero", lambda routine: routine["collection_ownership_facts"][0].__setitem__(
    "origin_syntax_id", 0))

def self_source(routine):
    fact = routine["collection_ownership_facts"][0]
    fact["source_binding_syntax_id"] = fact["binding_syntax_id"]
    fact["origin"] = "binding"
    fact["disposition"] = "live"
emit("self_source", self_source)

emit("unknown_ownership", lambda routine: routine["collection_ownership_facts"][0].__setitem__(
    "element_ownership", "foreign"))
emit("unknown_disposition", lambda routine: routine["collection_ownership_facts"][0].__setitem__(
    "disposition", "forgotten"))
emit("unknown_origin", lambda routine: routine["collection_ownership_facts"][0].__setitem__(
    "origin", "foreign"))

def unknown_owned(routine):
    fact = routine["collection_ownership_facts"][0]
    fact["element_ownership"] = "owned-elements"
    fact["disposition"] = "live"
    fact["origin"] = "unknown"
    fact["source_binding_syntax_id"] = 0
emit("unknown_owned", unknown_owned)

def retired_unknown(routine):
    fact = routine["collection_ownership_facts"][0]
    fact["element_ownership"] = "unknown"
    fact["disposition"] = "retired"
    fact["origin"] = "unknown"
    fact["source_binding_syntax_id"] = 0
emit("retired_unknown", retired_unknown)

def retired_borrowed(routine):
    fact = routine["collection_ownership_facts"][0]
    fact["element_ownership"] = "borrowed-elements"
    fact["origin"] = "borrowed-literal"
emit("retired_borrowed", retired_borrowed)

def unknown_source(routine):
    fact = routine["collection_ownership_facts"][0]
    fact["source_binding_syntax_id"] = 999999
    fact["origin"] = "binding"
    fact["disposition"] = "live"
emit("unknown_source", unknown_source)

def wrong_local_type(routine):
    binding = routine["collection_ownership_facts"][0]["binding_syntax_id"]
    for local in routine["source_locals"]:
        if local["binding_syntax_id"] == binding:
            local["type"] = "Int"
emit("wrong_local_type", wrong_local_type)

def duplicate_row(routine):
    routine["collection_ownership_facts"].append(
        copy.deepcopy(routine["collection_ownership_facts"][0]))
    routine["collection_ownership_fact_count"] = 2
emit("duplicate_row", duplicate_row)

def forward_source(routine):
    fact = routine["collection_ownership_facts"][0]
    source_id = fact["binding_syntax_id"] + 1
    routine["source_locals"].append({
        "name": "later", "type": "Array<String>",
        "binding_syntax_id": source_id,
    })
    fact["source_binding_syntax_id"] = source_id
    fact["origin"] = "binding"
    fact["disposition"] = "live"
    later = copy.deepcopy(fact)
    later["binding_syntax_id"] = source_id
    later["origin_syntax_id"] += 1
    later["source_binding_syntax_id"] = 0
    later["origin"] = "map-keys"
    routine["collection_ownership_facts"].append(later)
    routine["collection_ownership_fact_count"] = 2
emit("forward_source", forward_source)

def ownership_mismatch(routine):
    target_row = routine["collection_ownership_facts"][0]
    source_id = target_row["binding_syntax_id"] + 1
    routine["source_locals"].append({
        "name": "source", "type": "Array<String>",
        "binding_syntax_id": source_id,
    })
    source_row = copy.deepcopy(target_row)
    source_row["binding_syntax_id"] = source_id
    source_row["origin_syntax_id"] += 1
    source_row["element_ownership"] = "owned-elements"
    source_row["disposition"] = "live"
    source_row["origin"] = "unknown"
    target_row["source_binding_syntax_id"] = source_id
    target_row["disposition"] = "live"
    target_row["origin"] = "binding"
    routine["collection_ownership_facts"] = [source_row, target_row]
    routine["collection_ownership_fact_count"] = 2
emit("ownership_mismatch", ownership_mismatch)

emit("fractional_binding", lambda routine: routine["collection_ownership_facts"][0].__setitem__(
    "binding_syntax_id", 1.5))

raw = json.dumps(document, separators=(",", ":"))
needle = '"origin":"map-keys"'
if raw.count(needle) != 1:
    raise SystemExit("cannot construct duplicate-field mutation")
(target / "duplicate_field.json").write_text(
    raw.replace(needle, '"origin":"map-keys","origin":"map-keys"', 1) + "\n",
    encoding="utf-8")

empty_document = json.loads(empty_source.read_text(encoding="utf-8"))
empty_mains = [
    row for row in empty_document.get("routines", [])
    if row.get("name") == "Main"
]
if len(empty_mains) != 1:
    raise SystemExit(
        f"expected one empty Main routine, found {len(empty_mains)}")
empty_facts = empty_mains[0].get("collection_ownership_facts")
if (empty_mains[0].get("collection_ownership_fact_count") != 1 or
        not isinstance(empty_facts, list) or len(empty_facts) != 1):
    raise SystemExit("empty baseline does not own exactly one collection row")
empty_owned_document = copy.deepcopy(empty_document)
empty_owned_main = next(
    row for row in empty_owned_document["routines"]
    if row.get("name") == "Main"
)
empty_owned_main["collection_ownership_facts"][0][
    "element_ownership"
] = "owned-elements"
write_json(target / "empty_literal_owned.json", empty_owned_document)

empty_graph_document = copy.deepcopy(empty_document)
empty_graph_main = next(
    row for row in empty_graph_document["routines"]
    if row.get("name") == "Main"
)
empty_binding = empty_graph_main["collection_ownership_facts"][0][
    "binding_syntax_id"
]
empty_ref = f"declaration:{empty_binding}:0"
empty_definitions = [
    instruction
    for block in empty_graph_main.get("blocks", [])
    for instruction in block.get("instructions", [])
    if instruction.get("local_ref") == empty_ref
]
if len(empty_definitions) != 1:
    raise SystemExit(
        f"empty baseline definition receipt count: {len(empty_definitions)}")
empty_graph = empty_definitions[0].get("expr0_graph")
if (not isinstance(empty_graph, dict) or
        len(empty_graph.get("nodes", [])) != 1 or
        empty_graph["nodes"][0].get("kind") != "array_literal"):
    raise SystemExit("empty baseline does not carry one literal graph")
empty_graph["nodes"][0]["kind"] = "leaf"
write_json(target / "empty_literal_graph_kind.json", empty_graph_document)

cleanup_document = json.loads(cleanup_source.read_text(encoding="utf-8"))

def is_keys_cleanup(instruction):
    return (instruction.get("kind") == "cleanup" and
            (instruction.get("collection_cleanup") or {}).get("kind") == 2)

cleanup_rows = [
    instruction
    for routine in cleanup_document["routines"]
    if routine.get("name") == "Main"
    for block in routine.get("blocks", [])
    for instruction in block.get("instructions", [])
    if is_keys_cleanup(instruction)]
if len(cleanup_rows) != 1:
    raise SystemExit(f"MapKeys baseline cleanup rows: {len(cleanup_rows)}")

def emit_cleanup(name, mutate):
    candidate = copy.deepcopy(cleanup_document)
    candidate_main = next(
        row for row in candidate["routines"] if row.get("name") == "Main")
    candidate_cleanup = next(
        instruction
        for block in candidate_main["blocks"]
        for instruction in block["instructions"]
        if is_keys_cleanup(instruction))
    mutate(candidate_main, candidate_cleanup)
    write_json(target / f"cleanup_{name}.json", candidate)

emit_cleanup("missing_object", lambda main, row: row.pop(
    "collection_cleanup"))
emit_cleanup("wrong_binding", lambda main, row: row[
    "collection_cleanup"].__setitem__(
        "binding_syntax_id",
        row["collection_cleanup"]["binding_syntax_id"] + 100000))
emit_cleanup("kind_zero", lambda main, row: row[
    "collection_cleanup"].__setitem__("kind", 0))
emit_cleanup("kind_three", lambda main, row: row[
    "collection_cleanup"].__setitem__("kind", 3))
emit_cleanup("wrong_target", lambda main, row: row[
    "collection_cleanup"].__setitem__("target", 0))
emit_cleanup("wrong_arg", lambda main, row: row.__setitem__(
    "arg0", "foreign.1"))
emit_cleanup("wrong_use", lambda main, row: row.__setitem__(
    "uses", ["foreign.1"]))

def cleanup_object_on_definition(main, cleanup):
    definition = next(
        instruction
        for block in main["blocks"]
        for instruction in block["instructions"]
        if instruction.get("kind") == "def")
    definition["collection_cleanup"] = copy.deepcopy(
        cleanup["collection_cleanup"])
emit_cleanup("object_on_definition", cleanup_object_on_definition)

owned_literal_document = json.loads(
    owned_literal_path.read_text(encoding="utf-8"))
owned_literal_mains = [
    row for row in owned_literal_document.get("routines", [])
    if row.get("name") == "Main"
]
if len(owned_literal_mains) != 1:
    raise SystemExit(
        f"expected one owned-literal Main, found {len(owned_literal_mains)}")
owned_literal_facts = owned_literal_mains[0].get(
    "collection_ownership_facts")
if (owned_literal_mains[0].get("collection_ownership_fact_count") != 1 or
        not isinstance(owned_literal_facts, list) or
        len(owned_literal_facts) != 1 or
        owned_literal_facts[0].get("origin") != "owned-literal" or
        owned_literal_facts[0].get("element_ownership") != "owned-elements"):
    raise SystemExit("owned-literal baseline does not own one exact row")

owned_literal_borrowed = copy.deepcopy(owned_literal_document)
owned_literal_borrowed_main = next(
    row for row in owned_literal_borrowed["routines"]
    if row.get("name") == "Main")
owned_literal_borrowed_main["collection_ownership_facts"][0][
    "element_ownership"] = "borrowed-elements"
write_json(target / "owned_literal_borrowed.json", owned_literal_borrowed)

owned_literal_foreign_source = copy.deepcopy(owned_literal_document)
owned_literal_foreign_source_main = next(
    row for row in owned_literal_foreign_source["routines"]
    if row.get("name") == "Main")
owned_literal_foreign_source_main["collection_ownership_facts"][0][
    "source_binding_syntax_id"] = 999999
write_json(
    target / "owned_literal_foreign_source.json",
    owned_literal_foreign_source)

unknown_document = json.loads(unknown_path.read_text(encoding="utf-8"))
unknown_mains = [
    row for row in unknown_document.get("routines", [])
    if row.get("name") == "Main"
]
if len(unknown_mains) != 1:
    raise SystemExit(
        f"expected one unknown Main routine, found {len(unknown_mains)}")
unknown_facts = unknown_mains[0].get("collection_ownership_facts")
if (unknown_mains[0].get("collection_ownership_fact_count") != 1 or
        not isinstance(unknown_facts, list) or len(unknown_facts) != 1 or
        unknown_facts[0].get("origin") != "unknown"):
    raise SystemExit("unknown baseline does not own one unknown row")
unknown_baseline_document = copy.deepcopy(unknown_document)
unknown_facts[0]["origin"] = "empty-literal"
write_json(target / "unknown_relabelled_empty.json", unknown_document)

unknown_alias_document = unknown_baseline_document
unknown_alias_main = next(
    row for row in unknown_alias_document["routines"]
    if row.get("name") == "Main")
source_fact = unknown_alias_main["collection_ownership_facts"][0]
alias_id = source_fact["binding_syntax_id"] + 100000
unknown_alias_main["source_locals"].append({
    "name": "forged_alias", "type": "Array<String>",
    "binding_syntax_id": alias_id,
})
alias_fact = copy.deepcopy(source_fact)
alias_fact["binding_syntax_id"] = alias_id
alias_fact["origin_syntax_id"] = alias_id
alias_fact["source_binding_syntax_id"] = source_fact["binding_syntax_id"]
alias_fact["origin"] = "binding"
unknown_alias_main["collection_ownership_facts"].append(alias_fact)
unknown_alias_main["collection_ownership_fact_count"] = 2
write_json(target / "unknown_binding_alias.json", unknown_alias_document)

borrowed_alias_document = copy.deepcopy(unknown_alias_document)
borrowed_main = next(
    row for row in borrowed_alias_document["routines"]
    if row.get("name") == "Main")
borrowed_facts = borrowed_main["collection_ownership_facts"]
borrowed_facts[0]["element_ownership"] = "borrowed-elements"
borrowed_facts[0]["origin"] = "borrowed-literal"
borrowed_facts[1]["element_ownership"] = "borrowed-elements"
write_json(target / "borrowed_binding_alias.json", borrowed_alias_document)

call_result_document = json.loads(call_result_path.read_text(encoding="utf-8"))
call_result_main = next(
    row for row in call_result_document.get("routines", [])
    if row.get("name") == "Main"
)
call_result_facts = call_result_main.get("collection_ownership_facts")
if (call_result_main.get("collection_ownership_fact_count") != 1 or
        not isinstance(call_result_facts, list) or
        len(call_result_facts) != 1 or
        call_result_facts[0].get("origin") != "call-result"):
    raise SystemExit("call-result baseline does not own one carried row")

call_result_unknown = copy.deepcopy(call_result_document)
unknown_main = next(
    row for row in call_result_unknown["routines"] if row.get("name") == "Main")
unknown_main["collection_ownership_facts"][0]["origin_syntax_id"] = 999999
write_json(target / "call_result_unknown_target.json", call_result_unknown)

call_result_wrong_return = copy.deepcopy(call_result_document)
wrong_main = next(
    row for row in call_result_wrong_return["routines"] if row.get("name") == "Main")
wrong_main["collection_ownership_facts"][0]["origin_syntax_id"] = \
    wrong_main["source_syntax_id"]
write_json(target / "call_result_wrong_return_target.json", call_result_wrong_return)

call_result_owned = copy.deepcopy(call_result_document)
owned_main = next(
    row for row in call_result_owned["routines"] if row.get("name") == "Main")
owned_main["collection_ownership_facts"][0]["element_ownership"] = \
    "owned-elements"
write_json(target / "call_result_owned_without_summary.json", call_result_owned)

move_document = json.loads(move_path.read_text(encoding="utf-8"))
move_mains = [
    row for row in move_document.get("routines", [])
    if row.get("name") == "Main"
]
if len(move_mains) != 1:
    raise SystemExit(f"expected one binding-move Main, found {len(move_mains)}")
move_main = move_mains[0]
move_facts = move_main.get("collection_ownership_facts")
if (move_main.get("collection_ownership_fact_count") != 2 or
        not isinstance(move_facts, list) or len(move_facts) != 2):
    raise SystemExit("binding-move baseline does not own exactly two rows")
move_source_fact = next(
    row for row in move_facts if row.get("disposition") == "retired")
move_target_fact = next(
    row for row in move_facts if row.get("origin") == "binding")
if (move_target_fact.get("source_binding_syntax_id") !=
        move_source_fact.get("binding_syntax_id")):
    raise SystemExit("binding-move baseline lost its source relation")
move_source_local = next(
    row for row in move_main["source_locals"]
    if row.get("binding_syntax_id") ==
    move_source_fact.get("binding_syntax_id"))
move_target_local = next(
    row for row in move_main["source_locals"]
    if row.get("binding_syntax_id") ==
    move_target_fact.get("binding_syntax_id"))

def move_main_in(document):
    return next(row for row in document["routines"] if row.get("name") == "Main")

def move_target_instruction(main):
    return next(
        instruction
        for block in main["blocks"]
        for instruction in block["instructions"]
        if instruction.get("kind") == "def" and
        instruction.get("arg0") == move_target_local["name"])

def emit_move(name, mutate):
    mutated = copy.deepcopy(move_document)
    mutate(move_main_in(mutated))
    write_json(target / f"binding_move_{name}.json", mutated)

emit_move("source_live", lambda main: main["collection_ownership_facts"][0].__setitem__(
    "disposition", "live"))
emit_move("wrong_source", lambda main: main["collection_ownership_facts"][1].__setitem__(
    "source_binding_syntax_id", move_target_fact["binding_syntax_id"]))

def remove_move_destination(main):
    main["collection_ownership_facts"] = [main["collection_ownership_facts"][0]]
    main["collection_ownership_fact_count"] = 1
emit_move("missing_destination", remove_move_destination)

def duplicate_move_destination(main):
    main["collection_ownership_facts"].append(
        copy.deepcopy(main["collection_ownership_facts"][1]))
    main["collection_ownership_fact_count"] = 3
emit_move("duplicate_destination", duplicate_move_destination)

emit_move("missing_use", lambda main: move_target_instruction(main).__setitem__(
    "uses", []))
emit_move("non_leaf_graph", lambda main: move_target_instruction(main)[
    "expr0_graph"]["nodes"][0].__setitem__("kind", "call"))

def duplicate_move_local_name(main):
    for local in main["source_locals"]:
        if local.get("binding_syntax_id") == move_target_fact["binding_syntax_id"]:
            local["name"] = move_source_local["name"]
emit_move("duplicate_local_name", duplicate_move_local_name)

emit_move("unknown_declaration_name", lambda main: move_target_instruction(main).__setitem__(
    "arg0", "missing_binding_move_local"))

nested_member_baseline = json.loads(
    nested_member_path.read_text(encoding="utf-8"))
for routine_name, mutation_name in (
        ("NestedCollectionLength", "nested_member_wrong_leaf_identity"),
        ("NestedLocalCollectionLength",
         "nested_local_member_wrong_leaf_identity")):
    nested_member_document = copy.deepcopy(nested_member_baseline)
    nested_member_routine = next(
        row for row in nested_member_document["routines"]
        if row.get("name") == routine_name)
    nested_member_facts = [
        row for row in nested_member_routine.get(
            "collection_ownership_facts") or []
        if row.get("origin") == "member-move"]
    if len(nested_member_facts) != 1:
        raise SystemExit(
            f"{routine_name} baseline rows: {len(nested_member_facts)}")
    nested_member_facts[0]["origin_syntax_id"] += 100000
    write_json(target / f"{mutation_name}.json", nested_member_document)

nested_local_missing_use = copy.deepcopy(nested_member_baseline)
nested_local_routine = next(
    row for row in nested_local_missing_use["routines"]
    if row.get("name") == "NestedLocalCollectionLength")
nested_local_definition = next(
    instruction
    for block in nested_local_routine["blocks"]
    for instruction in block["instructions"]
    if instruction.get("kind") == "def" and
    instruction.get("arg0") == "values")
nested_local_definition["uses"] = []
write_json(
    target / "nested_local_member_missing_use.json",
    nested_local_missing_use)

nested_local_wrong_source = copy.deepcopy(nested_member_baseline)
nested_local_routine = next(
    row for row in nested_local_wrong_source["routines"]
    if row.get("name") == "NestedLocalCollectionLength")
nested_local_fact = next(
    row for row in nested_local_routine.get(
        "collection_ownership_facts") or []
    if row.get("origin") == "member-move")
nested_local_fact["source_binding_syntax_id"] = next(
    row["binding_syntax_id"]
    for row in nested_local_routine["source_locals"]
    if row.get("name") == "cursor")
write_json(
    target / "nested_local_member_wrong_source_binding.json",
    nested_local_wrong_source)
PY

python3 - "$WORK_DIR/self-state-0.json" "$WORK_DIR/self-state-2.json" \
    "$WORK_DIR/mutations" <<'PY'
import copy
import json
import pathlib
import sys

transfer = json.loads(pathlib.Path(sys.argv[1]).read_text(encoding="utf-8"))
release = json.loads(pathlib.Path(sys.argv[2]).read_text(encoding="utf-8"))
target = pathlib.Path(sys.argv[3])

def mutate(document, name, select, change):
    candidate = copy.deepcopy(document)
    for routine in candidate["routines"]:
        for row in routine.get("collection_ownership_facts") or []:
            if select(row):
                change(row)
                (target / f"{name}.json").write_text(
                    json.dumps(candidate, separators=(",", ":")) + "\n", encoding="utf-8")
                return
    raise SystemExit(f"{name}: no row to mutate")

is_transfer = lambda row: row["origin"] == "formal-string-transfer"
is_released = lambda row: row["element_ownership"] == "retired" and row["origin"] == "member-move"
mutate(transfer, "transfer_source_mismatch", is_transfer,
       lambda row: row.__setitem__("source_binding_syntax_id", row["origin_syntax_id"] + 1))
mutate(transfer, "transfer_borrowed", is_transfer,
       lambda row: row.__setitem__("element_ownership", "borrowed-elements"))
mutate(release, "retired_ownership_live", is_released,
       lambda row: row.__setitem__("disposition", "live"))
mutate(release, "retired_borrowed_literal",
       lambda row: row["element_ownership"] == "retired" and row["origin"] == "empty-literal",
       lambda row: row.__setitem__("origin", "borrowed-literal"))
mutate(release, "borrowed_unknown_retired", lambda row: row["origin"] == "borrowed-literal",
       lambda row: row.update({"element_ownership": "unknown", "disposition": "retired"}))
PY

mutation_count=0
for mutation in "$WORK_DIR"/mutations/*.json; do
    mutation_count=$((mutation_count + 1))
    if (cd "$ROOT_DIR" && "$WORK_DIR/probe-self.exe" \
        "${mutation#"$ROOT_DIR/"}") \
        >"$mutation.out" 2>"$mutation.err"; then
        fail "self-host reader accepted mutation $(basename "$mutation")"
    fi
    expected_stage='collection_ownership_'
    if [[ "$(basename "$mutation")" == cleanup_* ]]; then
        expected_stage='collection_cleanup'
    fi
    grep -Fq "collection ownership probe rejected $expected_stage" \
        "$mutation.out" "$mutation.err" || {
        cat "$mutation.out" "$mutation.err" >&2
        fail "mutation $(basename "$mutation") did not fail at the ownership reader"
    }
done
[[ "$mutation_count" -ge 47 ]] ||
    fail "mutation corpus is incomplete: $mutation_count"

echo "[$LABEL] native/self-host producer-consumer parity and $mutation_count malformed-row refusals; 7 typed map mutations + original unproved V1 reader control per existing consumer PASS"
