#!/usr/bin/env bash
# Two processes per replay. No format detection, including on empty or
# malformed input. Preserve the previous output even on late failure.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
source tests/pgy_binary_path_helpers.sh
pgy_prepend_windows_runtime_paths
driver="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$PWD/bin/pgy-self-driver}")"
mkdir -p .tmp/self_hosted
work="$(mktemp -d .tmp/self_hosted/mir-binary.XXXXXXXX)"
fail() { printf 'MIR binary: %s\n' "$*" >&2; exit 1; }
refuse() {
    local expected="$1" output="$2"; shift 2
    printf '%s' sentinel > "$output"
    if "$driver" "$@" -o "$output" >"$work/refusal.log" 2>&1; then fail "accepted $*"; fi
    grep -Fq "$expected" "$work/refusal.log" || { cat "$work/refusal.log" >&2; fail "wrong refusal for $*"; }
    printf '%s' sentinel | cmp - "$output" || fail "replaced $output on refusal"
}
for path in tests/self_hosted/parity/fixture/tagged_value/fallback_let_then_{none,some}.pgy \
            tests/self_hosted/parity/fixture/tagged_value/{character_return_push,borrowed_option_return}.pgy \
            tests/self_hosted/fixtures/mir_json_writer_escape_surface.pgy \
            tests/self_hosted/fixtures/direct_mir_{intent_child_clauses,intent_state_writeback}.pgy \
            tests/self_hosted/fixtures/direct_mir_{generic_struct_instance,destructure_split_temporary}.pgy \
            tests/self_hosted/fixtures/direct_mir_cell_clone_lent_outcome.pgy \
            tests/self_hosted/parity/fixture/tagged_value/{option_match_payload_owned,record_with_text_payload,result_record_array_grown}.pgy \
            tests/self_hosted/fixtures/mir_member_literal_markers.pgy \
            tests/self_hosted/fixtures/domain_runtime_zone_sync_zero.pgy \
            src/self_hosted/mir_lower/fixture/let_log.pgy; do
    p="$work/$(basename "$path" .pgy)"
    "$driver" --emit-mir-json-verified "$path" -o "$p.json"
    "$driver" --emit-mir-binary-verified "$path" -o "$p.pgym"
    "$driver" --emit-mir-binary-verified "$path" --verify-reuse -o "$p.check"
    cmp "$p.pgym" "$p.check"
    for backend in c llvm; do
        "$driver" "--mir-json-backend=$backend" "$p.json" -o "$p.reference.$backend"
        "$driver" "--mir-binary-backend=$backend" "$p.pgym" --verify-reuse -o "$p.replay.$backend"
        cmp "$p.reference.$backend" "$p.replay.$backend"
    done
    "$driver" --emit-source-llvm-ir-verified "$path" -o "$p.source.llvm"
    cmp "$p.source.llvm" "$p.replay.llvm"
    # From source these programs still take the AST route on C, which spells
    # them differently. The list ends with that route.
    case "$(basename "$path" .pgy)" in
        mir_json_writer_escape_surface | direct_mir_intent_* | direct_mir_generic_struct_instance | \
        option_match_payload_owned | record_with_text_payload | mir_member_literal_markers | \
        domain_runtime_zone_sync_zero | let_log) continue ;;
    esac
    "$driver" --emit-c-artifact-verified "$path" "$p.source.c"
    cmp "$p.replay.c" "$p.source.c"
done
python3 tests/self_hosted/parity/mir/mir_binary_projection_compare.py "$work"
python3 - "$p" "$work" <<'PY'
from pathlib import Path
import sys
base, work = sys.argv[1], Path(sys.argv[2])
raw = Path(base+'.pgym').read_bytes()
json = Path(base+'.json').read_bytes()
sys.path.insert(0, 'tests/self_hosted/parity/mir')
from mir_binary_projection_compare import fields, frame
payload = raw[15:]
assert b'pgy.mir.v1' in payload and payload.startswith(b'(!')
cases = dict(version=raw[:4]+b'\x01'+raw[5:], short=raw[:13], truncated=raw[:-1],
    extra=raw+b'x', nul=raw+b'\0junk', extent=raw[:5]+b'\x7f'*5+raw[10:],
    damaged=raw[:-1]+b'!', schema=frame(payload.replace(b'pgy.mir.v1',b'pgy.mir.v0',1)),
    wrapped=frame(json), field=frame(payload[:2]+b'~~'+payload[4:]),
    wrong_end=frame(payload[:-1]+b'>'), digits=frame(payload.replace(b'+?', b'+??', 1)),
    escape=frame(payload.replace(b'pgy.mir.v1',b'pgy\rXmir.v1',1)),
    bare=payload)
# The map-birth extension is text-only in this transport revision.
extension_payload = payload.replace(b'pgy.mir.v1', b'pgy.mir.v1+map-storage-birth.1', 1)
assert extension_payload != payload and extension_payload.endswith(b')')
cases['map_birth_extension'] = frame(extension_payload)
# A raw spelling is not a registered packed field selector.
cases['map_birth_raw_key'] = frame(extension_payload[:-1] + b';\tmap_storage_birth_receipts\t=<>)')
# Change the type of a present zero while preserving a valid digest and record shape.
for key in ('loop_flow_summary_count', 'resource_flow_symbol_count', 'iteration_type_fact_count'):
    a, b = divmod(fields.index(key), 64)
    tag = b'!' + bytes((a + 63, b + 63)) + b'\t='
    assert payload.count(tag + b'+?') == 1
    cases[key] = frame(payload.replace(tag + b'+?', tag + b'\t0\t', 1))
assert all(buf != raw for buf in cases.values())
for key, data in cases.items():
    (work/key).write_bytes(data)
PY
for backend in c llvm; do
    mode="--mir-binary-backend=$backend"
    out="$work/out.$backend"
    for item in short nul; do refuse "invalid MIR binary frame" "$out" "$mode" "$work/$item"; done
    refuse "unsupported MIR binary version" "$out" "$mode" "$work/version"
    refuse "truncated MIR binary data" "$out" "$mode" "$work/truncated"
    refuse "trailing MIR binary data" "$out" "$mode" "$work/extra"
    refuse "MIR binary integer out of range" "$out" "$mode" "$work/extent"
    refuse "MIR binary payload mismatch" "$out" "$mode" "$work/damaged"
    for item in wrapped field wrong_end digits escape map_birth_raw_key; do
        refuse "invalid MIR binary records" "$out" "$mode" "$work/$item"
    done
    refuse "stage=range_facts" "$out" "$mode" "$work/loop_flow_summary_count"
    for item in resource_flow_symbol_count iteration_type_fact_count; do
        refuse "direct MIR scalar program route rejected" "$out" "$mode" "$work/$item"
    done
    refuse "input is not a pgy.mir.v1" "$out" "--mir-json-backend=$backend" "$work/bare"
    refuse "input is not a pgy.mir.v1" "$out" "$mode" "$work/schema"
    refuse "input is not an admitted MIR text schema" "$out" "$mode" "$work/map_birth_extension"
    refuse "invalid MIR binary frame" "$out" "$mode" "$p.json"
    refuse "input is not a pgy.mir.v1" "$out" "--mir-json-backend=$backend" "$p.pgym"
done
refuse "full driver MIR production requires pressure observation" "$work/unobserved" \
    --emit-mir-binary-verified src/self_hosted/compiler/driver/driver_bootstrap_main.pgy
echo "MIR binary parity and refusal controls passed ($work)"
