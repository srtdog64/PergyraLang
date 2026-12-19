#!/usr/bin/env bash
# The installed driver says how an input file failed to read. ReadFile
# answers every failure with no text, so the MIR-JSON reader and the machine
# manifest reader ask FileExists, under the same runtime file policy, before
# they read.
#
# Executed MIR-JSON rows, on --mir-json-backend=c:
#   - a valid MIR given by its tree-relative path compiles (control);
#   - the same file given by an absolute path outside the working directory
#     does not open under the runtime file policy, and compiles once
#     PGY_IO_ALLOW_ABSOLUTE=1 admits the path, so the refusal is the policy;
#   - a missing file does not open;
#   - an empty file opens but reads no text;
#   - a directory fails the read with exit status 1, not a signal: the
#     ReadFile that the codegen seed emits stored through a null buffer.
# Executed machine manifest rows: a named manifest that does not open, or
# reads empty, is refused on --canonicalize-mir-json (which ignored it and
# exited 0) and on --emit-machine-manifest-verified; a valid copy of the
# installed manifest is admitted (control).
# The default C route emits the same ReadFile into user programs: a program
# that reads a directory prints what its native C build prints.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths

LABEL="driver-input-read-failure"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1
export PGY_SELF_DRIVER_BIN="$DRIVER"
MANIFEST="$(pgy_self_driver_machine_manifest_path "$DRIVER")"
[[ -s "$MANIFEST" ]] || fail "missing installed machine manifest: $MANIFEST"
# The rows below fix the runtime file policy they observe.
unset PGY_IO_ALLOW_ABSOLUTE PGY_IO_ROOT PGY_NATIVE_PIPELINE

mkdir -p "$ROOT_DIR/.tmp/self_hosted"
WORK_DIR="$(mktemp -d "$ROOT_DIR/.tmp/self_hosted/driver_input_read_failure.XXXXXX")"
WORK_REL=".tmp/self_hosted/$(basename "$WORK_DIR")"
# The absolute-path rows need a file outside the tree; a TMPDIR inside the
# tree cannot hold it.
OUTSIDE_PARENT="${TMPDIR:-/tmp}"
case "$(cd "$OUTSIDE_PARENT" && pwd -P)/" in
    "$ROOT_DIR"/*) OUTSIDE_PARENT=/tmp ;;
esac
OUTSIDE_DIR="$(mktemp -d "$OUTSIDE_PARENT/pgy_driver_input_read_failure.XXXXXX")"
trap 'rm -rf "$OUTSIDE_DIR"' EXIT
OUTSIDE_DIR="$(cd "$OUTSIDE_DIR" && pwd -P)"
case "$OUTSIDE_DIR/" in
    "$ROOT_DIR"/*) fail "no directory outside the tree for the absolute-path rows: $OUTSIDE_DIR" ;;
esac
echo "[$LABEL] evidence: $WORK_REL"

MIR_PREFIX="MIR-LOWER ERROR: MIR-JSON file read failed: "
MIR_NOT_OPEN="${MIR_PREFIX}the path does not open under the runtime file policy: "
MIR_NO_TEXT="${MIR_PREFIX}the file opens but reads no text: "
MANIFEST_NOT_OPEN="machine manifest read failed: the path does not open under the runtime file policy: "
MANIFEST_NO_TEXT="machine manifest read failed: the file opens but reads no text: "

# run_case NAME COMMAND...: runs COMMAND from the tree root and keeps its
# exit status and its stdout and stderr, joined and without CR.
run_case() {
    local name="$1" rc
    shift
    set +e
    (cd "$ROOT_DIR" && "$@") >"$WORK_DIR/$name.out" 2>"$WORK_DIR/$name.err"
    rc=$?
    set -e
    printf '%s\n' "$rc" >"$WORK_DIR/$name.rc"
    cat "$WORK_DIR/$name.out" "$WORK_DIR/$name.err" | tr -d '\r' \
        >"$WORK_DIR/$name.log"
}

expect_admitted() {
    local name="$1"
    [[ "$(cat "$WORK_DIR/$name.rc")" == 0 ]] || {
        cat "$WORK_DIR/$name.log" >&2
        fail "$name: expected exit status 0"
    }
}

# expect_refused NAME LINE [ARTIFACT]: exit status 1, LINE printed as one
# whole line, and no artifact left at ARTIFACT.
expect_refused() {
    local name="$1" line="$2" artifact="${3:-}" rc
    rc="$(cat "$WORK_DIR/$name.rc")"
    [[ "$rc" == 1 ]] || {
        cat "$WORK_DIR/$name.log" >&2
        fail "$name: expected exit status 1, got $rc"
    }
    grep -Fxq -- "$line" "$WORK_DIR/$name.log" || {
        cat "$WORK_DIR/$name.log" >&2
        fail "$name: missing diagnostic line: $line"
    }
    [[ -z "$artifact" || ! -e "$ROOT_DIR/$artifact" ]] ||
        fail "$name: a refused read left an artifact: $artifact"
}

cat >"$WORK_DIR/control.pgy" <<'PGY'
func Main() -> Void {
    Log("input read control");
}
PGY
run_case emit "$DRIVER" --emit-mir-json-verified \
    "$WORK_REL/control.pgy" -o "$WORK_REL/control.mir.json"
expect_admitted emit
[[ -s "$WORK_DIR/control.mir.json" ]] || fail "control MIR was not written"

run_case relative "$DRIVER" --mir-json-backend=c \
    "$WORK_REL/control.mir.json" -o "$WORK_REL/relative.c"
expect_admitted relative
[[ -s "$WORK_DIR/relative.c" ]] || fail "control C was not written"

cp "$WORK_DIR/control.mir.json" "$OUTSIDE_DIR/control.mir.json"
ABSOLUTE="$(pgy_path_for_compiler "$DRIVER" "$OUTSIDE_DIR/control.mir.json")"
run_case absolute "$DRIVER" --mir-json-backend=c \
    "$ABSOLUTE" -o "$WORK_REL/absolute.c"
expect_refused absolute "$MIR_NOT_OPEN$ABSOLUTE" "$WORK_REL/absolute.c"
run_case absolute-allowed env PGY_IO_ALLOW_ABSOLUTE=1 "$DRIVER" \
    --mir-json-backend=c "$ABSOLUTE" -o "$WORK_REL/absolute-allowed.c"
expect_admitted absolute-allowed
cmp -s "$WORK_DIR/relative.c" "$WORK_DIR/absolute-allowed.c" ||
    fail "the admitted absolute path compiled to different C"

run_case missing "$DRIVER" --mir-json-backend=c \
    "$WORK_REL/missing.mir.json" -o "$WORK_REL/missing.c"
expect_refused missing "$MIR_NOT_OPEN$WORK_REL/missing.mir.json" \
    "$WORK_REL/missing.c"

: >"$WORK_DIR/empty.mir.json"
run_case empty "$DRIVER" --mir-json-backend=c \
    "$WORK_REL/empty.mir.json" -o "$WORK_REL/empty.c"
expect_refused empty "$MIR_NO_TEXT$WORK_REL/empty.mir.json" "$WORK_REL/empty.c"

# Whether a directory opens depends on the host, so either read failure is
# the answer; a crash is not.
mkdir "$WORK_DIR/directory.mir.json"
run_case directory "$DRIVER" --mir-json-backend=c \
    "$WORK_REL/directory.mir.json" -o "$WORK_REL/directory.c"
[[ "$(cat "$WORK_DIR/directory.rc")" == 1 ]] || {
    cat "$WORK_DIR/directory.log" >&2
    fail "directory: expected exit status 1, got $(cat "$WORK_DIR/directory.rc")"
}
grep -Fxq -e "$MIR_NOT_OPEN$WORK_REL/directory.mir.json" \
    -e "$MIR_NO_TEXT$WORK_REL/directory.mir.json" "$WORK_DIR/directory.log" || {
    cat "$WORK_DIR/directory.log" >&2
    fail "directory: missing read failure diagnostic"
}

cp "$MANIFEST" "$WORK_DIR/manifest.json"
run_case manifest-control "$DRIVER" --canonicalize-mir-json \
    "$WORK_REL/control.mir.json" --machine-manifest-json "$WORK_REL/manifest.json"
expect_admitted manifest-control
run_case manifest-missing "$DRIVER" --canonicalize-mir-json \
    "$WORK_REL/control.mir.json" \
    --machine-manifest-json "$WORK_REL/missing-manifest.json"
expect_refused manifest-missing \
    "$MANIFEST_NOT_OPEN$WORK_REL/missing-manifest.json"
: >"$WORK_DIR/empty-manifest.json"
run_case manifest-empty "$DRIVER" --canonicalize-mir-json \
    "$WORK_REL/control.mir.json" \
    --machine-manifest-json "$WORK_REL/empty-manifest.json"
expect_refused manifest-empty "$MANIFEST_NO_TEXT$WORK_REL/empty-manifest.json"
run_case manifest-artifact-missing "$DRIVER" --emit-machine-manifest-verified \
    "$WORK_REL/missing-manifest.json"
expect_refused manifest-artifact-missing \
    "$MANIFEST_NOT_OPEN$WORK_REL/missing-manifest.json"

cat >"$WORK_DIR/read_directory.pgy" <<'PGY'
func Main() -> Void {
    Log("directory exists: " + ToString(FileExists("directory.mir.json")));
    Log("directory text length: " + ToString(StringLength(ReadFile("directory.mir.json"))));
}
PGY
suffix=""
[[ "$PGY" == *.exe ]] && suffix=".exe"
for route in native default; do
    flags=(--backend=c)
    [[ "$route" == native ]] && flags=(--native-pipeline --backend=c)
    run_case "read-directory-build-$route" "$PGY" "$WORK_REL/read_directory.pgy" \
        "${flags[@]}" -o "$WORK_REL/read_directory_$route$suffix"
    expect_admitted "read-directory-build-$route"
    set +e
    (cd "$WORK_DIR" && "./read_directory_$route$suffix") \
        >"$WORK_DIR/read-directory-$route.raw" 2>&1
    rc=$?
    set -e
    [[ "$rc" == 0 ]] || {
        cat "$WORK_DIR/read-directory-$route.raw" >&2
        fail "read-directory: the $route C program exited with $rc"
    }
    tr -d '\r' <"$WORK_DIR/read-directory-$route.raw" \
        >"$WORK_DIR/read-directory-$route.out"
done
cmp -s "$WORK_DIR/read-directory-native.out" "$WORK_DIR/read-directory-default.out" || {
    diff "$WORK_DIR/read-directory-native.out" "$WORK_DIR/read-directory-default.out" >&2 || true
    fail "read-directory: the default C route differs from native C"
}

echo "[$LABEL] policy refusal, missing, empty and directory MIR input and unreadable manifest reads are refused with distinct reasons, and default C reads a directory as native C does: PASS"
