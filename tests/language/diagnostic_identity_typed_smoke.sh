#!/usr/bin/env bash
# diagnostic_identity_typed_smoke.sh
#
# Negative gate for the diagnostic.catalog SoT row: a native diagnostic's
# code, stage and position are data from the failing owner (lexer, parser,
# module loader), never recovered from message text.
#   (1) a syntax error in a file whose name contains an AIR catalog code is
#       stage parse, PGY_PARSE_SYNTAX, at the failing token;
#   (2) a missing import whose name contains a parse catalog code is
#       stage module_load with no code;
#   (3) lexical errors are PGY_LEX_INVALID_TOKEN at the error token in the
#       CLI, including one whose message contains the word "line";
#   (4) the LSP reports a lexical error as PGY_LEX_INVALID_TOKEN;
#   (5) the driver JSON emitter refuses a lex/parse stage failure that has
#       no catalog code.
# Text recovery accepted (1) as an AIR invariant failure, (2) as a parse
# error, (3) with a null location, and (4) as PGY_PARSE_SYNTAX.

set -euo pipefail

# Subject of this gate: the native pipeline's diagnostic identity. The
# compiler runs in-process, not through the installed self-host driver.
# See docs/release/152_validation_isolation_policy.md.
PGY_NATIVE_PIPELINE=1
export PGY_NATIVE_PIPELINE

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
PGY="${PGY_BIN:-$ROOT_DIR/bin/pgy}"
PGY_LSP="${PGY_LSP_BIN:-$ROOT_DIR/bin/pgy-lsp}"
UNIT="${PGY_DRIVER_DIAG_IDENTITY_UNIT:-}"
for candidate in PGY PGY_LSP; do
    path="${!candidate}"
    if [[ "$path" != *.exe && -x "${path}.exe" ]]; then
        printf -v "$candidate" '%s' "${path}.exe"
    fi
done
fail() {
    echo "[diag-identity] FAIL: $*" >&2
    exit 1
}
[[ -x "$PGY" ]] || fail "missing compiler binary: $PGY"
[[ -x "$PGY_LSP" ]] || fail "missing LSP binary: $PGY_LSP"
[[ -n "$UNIT" && -x "$UNIT" ]] || fail "missing driver diagnostic unit: ${UNIT:-unset}"
PY_BIN="$(command -v python3 || command -v python || true)"
[[ -n "$PY_BIN" ]] || fail "python is required"

pgy_prepend_windows_runtime_paths

TMP_BASE="${TMPDIR:-${TEMP:-/tmp}}"
WORK_DIR="$(mktemp -d "${TMP_BASE%/}/pgy_diag_identity.XXXXXX")"
trap 'rm -rf "$WORK_DIR"' EXIT

# compile_json NAME: compile WORK_DIR/NAME with JSON diagnostics; the
# compile must fail. stderr lands in WORK_DIR/NAME.err.
compile_json() {
    local name="$1"
    if (cd "$WORK_DIR" && "$PGY" "$(pgy_path_for_compiler "$PGY" "$WORK_DIR/$name")" \
            --backend=c --error-format=json \
            -o "$(pgy_path_for_compiler "$PGY" "$WORK_DIR/out.exe")") \
            >"$WORK_DIR/$name.out" 2>"$WORK_DIR/$name.err" </dev/null; then
        fail "$name compiled"
    fi
}

# expect_one NAME EXPECTED_JSON: the JSON array on stderr holds exactly one
# diagnostic whose fields other than message equal EXPECTED_JSON.
expect_one() {
    "$PY_BIN" - "$WORK_DIR/$1.err" "$1" "$2" <<'PY'
import json, re, sys
path, label, expected = sys.argv[1], sys.argv[2], json.loads(sys.argv[3])
raw = open(path, encoding="utf-8").read()
start = re.search(r"\[\s*\{", raw)
end = raw.rfind("]")
if start is None or end < start.start():
    raise SystemExit(f"[diag-identity] FAIL: {label}: no JSON array: {raw[:300]!r}")
data = json.loads(raw[start.start():end + 1])
if len(data) != 1:
    raise SystemExit(f"[diag-identity] FAIL: {label}: {len(data)} diagnostics: {data}")
actual = {k: v for k, v in data[0].items() if k != "message"}
if actual != expected:
    raise SystemExit(f"[diag-identity] FAIL: {label}:\n  expected {expected}\n  actual   {actual}")
print(f"[diag-identity] {label}: ok")
PY
}

# (1) An AIR code in the path must not become the diagnostic's identity.
printf 'func Main() -> Void {\n    let x: Int = ;\n}\n' \
    >"$WORK_DIR/PGY_AIR_INVARIANT_INVALID_probe.pgy"
compile_json PGY_AIR_INVARIANT_INVALID_probe.pgy
expect_one PGY_AIR_INVARIANT_INVALID_probe.pgy \
    '{"severity":"error","stage":"parse","layer":"syntax","code":"PGY_PARSE_SYNTAX","cause_ir":"parse:unexpected_token","fix_source":"check-syntax","location":{"line":2,"column":18}}'

# (2) A loader refusal stays module_load whatever the missing path spells.
printf 'import "PGY_PARSE_SYNTAX_absent.pgy";\nfunc Main() -> Void { Log(1); }\n' \
    >"$WORK_DIR/missing_import.pgy"
compile_json missing_import.pgy
expect_one missing_import.pgy \
    '{"severity":"error","stage":"module_load","layer":"unknown","location":null}'
grep -Fq "cannot open" "$WORK_DIR/missing_import.pgy.err" ||
    fail "missing import lost its loader message"

# (3) Lexical errors at the error token, in the CLI.
printf 'func Main() -> Void {\n    ~\n}\n' >"$WORK_DIR/lex_tilde.pgy"
compile_json lex_tilde.pgy
expect_one lex_tilde.pgy \
    '{"severity":"error","stage":"lex","layer":"syntax","code":"PGY_LEX_INVALID_TOKEN","cause_ir":"lex:invalid_token","fix_source":"remove-or-escape-character","location":{"line":2,"column":6}}'
printf 'func Main() -> Void {\n    let s: String = """abc\n}\n' \
    >"$WORK_DIR/lex_multiline.pgy"
compile_json lex_multiline.pgy
expect_one lex_multiline.pgy \
    '{"severity":"error","stage":"lex","layer":"syntax","code":"PGY_LEX_INVALID_TOKEN","cause_ir":"lex:invalid_token","fix_source":"remove-or-escape-character","location":{"line":4,"column":1}}'

# (4) The native LSP publishes the parser's typed first error.
"$PGY_LSP" --native-pipeline --dump-diagnostics \
    "$(pgy_path_for_compiler "$PGY_LSP" "$WORK_DIR/lex_tilde.pgy")" \
    >"$WORK_DIR/lsp.out" 2>"$WORK_DIR/lsp.err" </dev/null ||
    fail "native LSP diagnostics dump failed: $(head -c 300 "$WORK_DIR/lsp.err")"
"$PY_BIN" - "$WORK_DIR/lsp.out" <<'PY'
import json, sys
note = json.loads(open(sys.argv[1], encoding="utf-8").read())
published = note["params"]["diagnostics"]
if len(published) != 1:
    raise SystemExit(f"[diag-identity] FAIL: LSP lex: {published}")
diag = published[0]
got = (diag.get("code"), diag.get("data", {}).get("cause_ir"),
       diag.get("data", {}).get("fix_source"), diag["range"]["start"]["line"])
want = ("PGY_LEX_INVALID_TOKEN", "lex:invalid_token",
        "remove-or-escape-character", 1)
if got != want:
    raise SystemExit(f"[diag-identity] FAIL: LSP lex: expected {want}, got {got}")
print("[diag-identity] lsp-lex: ok")
PY

# (5) The emitter refuses an uncoded lex/parse failure.
if ! "$UNIT" >"$WORK_DIR/unit.out" 2>"$WORK_DIR/unit.err"; then
    cat "$WORK_DIR/unit.out" >&2
    fail "driver diagnostic identity unit failed"
fi
"$PY_BIN" - "$WORK_DIR/unit.err" <<'PY'
import json, sys
rows = [json.loads(line) for line in open(sys.argv[1], encoding="utf-8")
        if line.startswith("[")]
if len(rows) != 4 or any(len(row) != 1 for row in rows):
    raise SystemExit(f"[diag-identity] FAIL: emitter rows: {rows}")
refused = {"severity": "error", "stage": "driver", "layer": "driver",
           "cause_ir": "driver:diagnostic:identity_missing",
           "fix_source": "report-compiler-bug", "location": None}
for row, message in ((rows[0][0], "probe: uncoded parse failure"),
                     (rows[1][0], "probe: uncoded lex failure")):
    if {k: v for k, v in row.items() if k != "message"} != refused \
            or row.get("message") != message:
        raise SystemExit(f"[diag-identity] FAIL: uncoded failure published: {row}")
coded = rows[2][0]
if coded.get("stage") != "parse" or coded.get("code") != "PGY_PARSE_SYNTAX" \
        or coded.get("location") != {"line": 3, "column": 4}:
    raise SystemExit(f"[diag-identity] FAIL: coded parse failure: {coded}")
loader = rows[3][0]
if loader.get("stage") != "module_load" or "code" in loader:
    raise SystemExit(f"[diag-identity] FAIL: loader failure: {loader}")
print("[diag-identity] emitter-refusal: ok")
PY

echo "[diag-identity] typed diagnostic identity ok"
