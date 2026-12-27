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
            tests/self_hosted/fixtures/mir_json_writer_escape_surface.pgy \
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
    "$driver" --emit-c-artifact-verified "$path" "$p.source.c"
    if [[ $path == *fallback_let_then* ]]; then cmp "$p.replay.c" "$p.source.c"; fi
done
python3 - "$p" "$work" <<'PY'
from pathlib import Path
import sys
base, work = sys.argv[1], Path(sys.argv[2])
raw = Path(base+'.pgym').read_bytes()
json = Path(base+'.json').read_bytes()
assert raw[:5] == b'PGYM\x01' and len(raw) < len(json)
def number(n):
    buf = bytearray(5)
    for i in reversed(range(5)):
        n, rem = divmod(n,127)
        buf[i] = 1+rem
    assert n == 0
    return bytes(buf)
assert raw[5:10] == number(len(json))
def frame(data):
    h = (17*131+len(data)) % (1<<28)
    for x in data:
        h = (h*131+x) % (1<<28)
    return raw[:5]+number(len(data))+number((1<<30)+h)+data
cases = dict(version=raw[:4]+b'\x02'+raw[5:], short=raw[:13], truncated=raw[:-1],
    extra=raw+b'x', nul=raw+b'\0junk', extent=raw[:5]+b'\x7f'*5+raw[10:],
    damaged=raw[:-1]+b'!', schema=frame(json.replace(b'pgy.mir.v1',b'pgy.mir.v0',1)))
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
    refuse "input is not a pgy.mir.v1" "$out" "$mode" "$work/schema"
    refuse "invalid MIR binary frame" "$out" "$mode" "$p.json"
    refuse "input is not a pgy.mir.v1" "$out" "--mir-json-backend=$backend" "$p.pgym"
done
refuse "full driver MIR production requires pressure observation" "$work/unobserved" \
    --emit-mir-binary-verified src/self_hosted/compiler/driver/driver_bootstrap_main.pgy
echo "MIR binary parity and refusal controls passed ($work)"
