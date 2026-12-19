#!/usr/bin/env bash
# Log of a String flushes stdout after its line on native (pgy_log_string),
# so a runtime warning a later call writes to stderr lands after that line
# when stdout and stderr share one file. Native's Int and Bool Logs only
# print: their lines wait in the stdout buffer and land after such a warning.
# Each program below logs Strings, Ints and Bools around calls that warn on
# stderr (IntentActiveName with an index past the active count). Every leg
# runs with stdout and stderr in one file, and must write the bytes native C
# writes: native LLVM, the general emitter's C and LLVM from the installed
# driver's MIR, and the public default C and LLVM routes.
# Before 2026-12-19 the general emitter's Log line functions did not flush,
# so its C and LLVM legs (and default LLVM) wrote each warning ahead of the
# Log lines before it.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths

LABEL="direct-mir-general-route-log-stderr-order"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
WORK_REL=".tmp/self_hosted/direct_mir_general_route_log_stderr_order"
WORK_DIR="$ROOT_DIR/$WORK_REL"
CC="${PGY_SELFHOST_CC:-gcc}"; CLANG="${PGY_SELFHOST_CLANG:-clang}"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1

rm -rf "$WORK_DIR"
mkdir -p "$WORK_DIR"

# Outside any Intent: every IntentActiveName call warns. A String that
# already ends with a line break and a fresh String result flush as well.
cat >"$WORK_DIR/plain.pgy" <<'PGY'
func Main() -> Void {
    Log("start");
    Log(7);
    Log(true);
    Log(IntentActiveName(1));
    let tail: String = "tail" + "\n";
    Log(tail);
    Log(IntentActiveName(2));
    Log(ToString(3) + " fresh");
    Log(IntentActiveName(3));
    Log("end");
}
PGY

# Inside one active Intent, index 1 is past the active count: the warning
# the 2026-12-16 report saw.
cat >"$WORK_DIR/intent.pgy" <<'PGY'
subject Probe {
    var hits: Int;

    action Hit(self) -> Bool {
        hits = hits + 1;
        Log("hit=" + ToString(hits));
        Log(hits);
        Log("outer=" + IntentActiveName(1));
        Log(false);
        return true;
    }
}

zone ProbeZone {
    subject slot probe: Probe
}

intent Observe(world: ProbeZone, probe: Probe) {
    exclusive;

    step observe {
        where: ProbeZone;
        using: world;
        who: probe;
        on: probe.Hit();
        expect: true;
    }

    success: true;
    failure: false;
}

func Main() -> Void {
    let probe = Probe(0);
    let world = ProbeZone(Clone(probe));
    Log("before");
    Log("ok=" + ToString(Observe(world, probe)));
    Log("after");
}
PGY

"$CLANG" -DPGY_LLVM_ENABLED -I"$ROOT_DIR/src" -I"$ROOT_DIR/src/runtime" \
    -c "$ROOT_DIR/src/runtime/pgy_runtime_lib.c" -o "$WORK_DIR/runtime.o" 2>/dev/null ||
    fail "runtime object did not compile"

# run_combined EXE OUT: stdout and stderr of EXE in one file, OUT.
run_combined() {
    local status=0
    "$1" </dev/null >"$2.raw" 2>&1 || status=$?
    [[ "$status" == 0 ]] || { cat "$2.raw" >&2; fail "$1 exited with $status"; }
    tr -d '\r' <"$2.raw" >"$2"
}

# expect_order NAME EXPECTED: native C writes EXPECTED (lines joined by
# "|"), and every other leg writes the same bytes.
expect_order() {
    local name="$1" expected="$2" leg written
    for leg in c llvm; do
        (cd "$ROOT_DIR" && "$PGY" "$WORK_REL/$name.pgy" --native-pipeline --backend=$leg \
            -o "$WORK_REL/$name-native-$leg.exe" &&
            "$PGY" "$WORK_REL/$name.pgy" --backend=$leg -o "$WORK_REL/$name-default-$leg.exe") \
            >"$WORK_DIR/$name-$leg.compile.log" 2>&1 ||
            { cat "$WORK_DIR/$name-$leg.compile.log" >&2; fail "native or default $leg did not compile $name"; }
    done
    (cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$WORK_REL/$name.pgy" -o "$WORK_REL/$name.mir.json" &&
        "$DRIVER" --mir-json-backend=c "$WORK_REL/$name.mir.json" -o "$WORK_REL/$name-general.c" &&
        "$DRIVER" --mir-json-backend=llvm "$WORK_REL/$name.mir.json" -o "$WORK_REL/$name-general.ll") \
        >"$WORK_DIR/$name-general.log" 2>&1 || { cat "$WORK_DIR/$name-general.log" >&2; fail "general route did not emit $name"; }
    ! grep -Fq 'CODEGEN ERROR' "$WORK_DIR/$name-general.c" "$WORK_DIR/$name-general.ll" || fail "general route refused $name"
    (cd "$ROOT_DIR" && "$CC" -x c -std=c11 -O0 -D_POSIX_C_SOURCE=200809L -Isrc -Isrc/runtime -pthread \
        "$WORK_REL/$name-general.c" -o "$WORK_REL/$name-general-c.exe" -lm) \
        >"$WORK_DIR/$name-general-c.compile.log" 2>&1 || fail "general C of $name did not compile"
    "$CLANG" -O0 -x ir "$WORK_DIR/$name-general.ll" -x none "$WORK_DIR/runtime.o" -pthread -lm \
        -o "$WORK_DIR/$name-general-llvm.exe" >"$WORK_DIR/$name-general-llvm.compile.log" 2>&1 ||
        fail "general LLVM of $name did not compile"
    run_combined "$WORK_DIR/$name-native-c.exe" "$WORK_DIR/$name-native-c.out"
    written="$(tr '\n' '|' <"$WORK_DIR/$name-native-c.out" | sed 's/|$//')"
    [[ "$written" == "$expected" ]] || fail "native C wrote '$written' for $name, not '$expected'"
    for leg in native-llvm general-c general-llvm default-c default-llvm; do
        run_combined "$WORK_DIR/$name-$leg.exe" "$WORK_DIR/$name-$leg.out"
        cmp -s "$WORK_DIR/$name-native-c.out" "$WORK_DIR/$name-$leg.out" ||
            { diff -u "$WORK_DIR/$name-native-c.out" "$WORK_DIR/$name-$leg.out" >&2 || true
              fail "$leg writes $name's Log lines and warnings in another order than native"; }
    done
    echo "[$LABEL] $name: six legs write native's order"
}

warning() { echo "[pgy][intent] active_entry_by_index: invalid index $1 (count=$2)"; }

expect_order plain "start|$(warning 1 0)|7|true||tail|$(warning 2 0)||3 fresh|$(warning 3 0)||end"
expect_order intent "before|hit=1|$(warning 1 1)|1|outer=|false|ok=true|after"
echo "[$LABEL] PASS"
