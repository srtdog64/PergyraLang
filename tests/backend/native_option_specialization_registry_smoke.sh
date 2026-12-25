#!/usr/bin/env bash
# Native Option registry scale and exact symbol identity. Never execute
# the collision fixtures, even if a backend unexpectedly accepts them.
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths
LABEL=native-option-specialization-registry
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
fail() { echo "[$LABEL] $*; evidence=${WORK:-not-created}" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY"
cd "$ROOT_DIR"
mkdir -p .tmp
WORK="$(mktemp -d "$ROOT_DIR/.tmp/native-option-specializations.XXXXXX")"
REL="${WORK#"$ROOT_DIR/"}"
run() { timeout 60 "$@"; }

# Use distinct scalar enums rather than unrelated ownership, generic or
# Result admission. Repeated signature, return, call and alias uses must
# not create multiple registry entries for the same concrete source type.
generate() {
    local n="$1" alias_mode="$2" i k
    for ((i=0; i<n; i++)); do
        printf -v k '%03d' "$i"
        printf 'enum Payload%s { Value%s }\n' "$k" "$k"
    done
    if [[ "$alias_mode" == alias ]]; then printf 'type AliasPayload = Payload000\n'; fi
    for ((i=0; i<n; i++)); do
        printf -v k '%03d' "$i"
        cat <<PGY
func Pick$k(seed: Int) -> Option<Payload$k> {
    if seed == 0 { return Some(Value$k); }
    return None;
}
func Score$k(value: Option<Payload$k>) -> Int {
    match value {
        case Some(payload):
            match payload {
                case Value$k: return $((i+1));
            }
        case None: return -1;
    }
}
PGY
    done
    if [[ "$alias_mode" == alias ]]; then
        cat <<'PGY'
func AliasPick() -> Option<AliasPayload> {
    return Some(Value000);
}
PGY
    fi
    cat <<'PGY'
func Main() -> Void {
    var total: Int = 0;
PGY
    for ((i=0; i<n; i++)); do
        printf -v k '%03d' "$i"
        printf '    total = total + Score%s(Pick%s(0)) + Score%s(Pick%s(1));\n' "$k" "$k" "$k" "$k"
    done
    printf '    Log(total);\n'
    if [[ "$alias_mode" == alias ]]; then
        printf '    Log(Score000(AliasPick()));\n}\n'
    else
        printf '    Log(Score000(Pick000(0)));\n}\n'
    fi
}

# Shared exact emission gate. Alias and runtime fixtures use the same
# native MIR, deterministic C, specialization count/dedup and LLVM checks.
emit_exact() {
    local stem="$1" n="$2" pass i k
    run "$PGY" --native-pipeline --mir-json "$REL/$stem.pgy" >"$WORK/$stem.mir.json" 2>"$WORK/$stem.mir.log" ||
        fail "native MIR refused valid fixture $n"
    [[ -s "$WORK/$stem.mir.json" ]] || fail "native MIR missing for $n"
    for pass in first second; do
        run "$PGY" --native-pipeline "$REL/$stem.pgy" --emit-c -o "$REL/$stem.$pass.c" >"$WORK/$stem.$pass.log" 2>&1 ||
            fail "native C emission refused $n ($pass)"
    done
    cmp -s "$WORK/$stem.first.c" "$WORK/$stem.second.c" || fail "nondeterministic C emission $n"
    [[ "$(grep -c '^PGY_OPTION_DEFINE(Payload[0-9][0-9][0-9], ' "$WORK/$stem.first.c")" == "$n" ]] ||
        fail "specialization count drift for $n"
    for ((i=0; i<n; i++)); do
        printf -v k '%03d' "$i"
        [[ "$(grep -Fc "PGY_OPTION_DEFINE(Payload$k, " "$WORK/$stem.first.c")" == 1 ]] ||
            fail "missing or duplicate Payload$k for $n"
    done
    ! grep -Fq 'PGY_OPTION_DEFINE(AliasPayload,' "$WORK/$stem.first.c" || fail "transparent alias emitted another ABI"
    run "$PGY" --native-pipeline "$REL/$stem.pgy" --backend=llvm --emit-llvm -o "$REL/$stem.ll" >"$WORK/$stem.llvm.log" 2>&1 ||
        fail "native LLVM emission refused $n"
    [[ -s "$WORK/$stem.ll" ]] || fail "native LLVM artifact missing for $n"
}

# 32 was the old implementation ceiling; 33 crosses it; 65 forces another
# growth. Native-admitted runtime positives do not contain aliases, so a
# separate nominal typedef ordering defect cannot mask registry scale.
for n in 31 32 33 65; do
    stem="option-$n"
    generate "$n" direct >"$WORK/$stem.pgy"
    emit_exact "$stem" "$n"
    printf '%s\n1\n' "$((n*(n+1)/2-n))" >"$WORK/$stem.expected"
    for backend in c llvm; do
        run "$PGY" --native-pipeline "$REL/$stem.pgy" "--backend=$backend" -o "$REL/$stem-$backend.exe" >"$WORK/$stem-$backend.build.log" 2>&1 ||
            fail "$backend build refused native-admitted fixture $n"
        run "$WORK/$stem-$backend.exe" >"$WORK/$stem-$backend.raw" 2>"$WORK/$stem-$backend.run.err" ||
            fail "$backend runtime failure $n"
        [[ ! -s "$WORK/$stem-$backend.run.err" ]] || fail "$backend runtime stderr $n"
        tr -d '\r' <"$WORK/$stem-$backend.raw" >"$WORK/$stem-$backend.run"
        cmp -s "$WORK/$stem.expected" "$WORK/$stem-$backend.run" || fail "$backend runtime output drift $n"
    done
done

# Retain the exact original alias fixture as emit-only admission/dedup proof.
# Native C typedef ordering for enum aliases is separately tracked; this
# gate makes no runtime claim for it and does not enshrine that failure.
generate 31 alias >"$WORK/option-alias-31.pgy"
emit_exact option-alias-31 31

cat >"$WORK/collision.pgy" <<'PGY'
enum Pair_Name { CollisionLeft }
enum Pair__Name { CollisionRight }
func Left() -> Option<Pair_Name> { return Some(CollisionLeft); }
func Right() -> Option<Pair__Name> { return Some(CollisionRight); }
func Main() -> Void {
    Log(IsSome(Left()));
    Log(IsSome(Right()));
}
PGY
cat >"$WORK/runtime-collision.pgy" <<'PGY'
enum Int_ { DistinctInt }
func Other() -> Option<Int_> { return Some(DistinctInt); }
func Main() -> Void { Log(IsSome(Other())); }
PGY
for stem in collision runtime-collision; do
    run "$PGY" --native-pipeline --mir-json "$REL/$stem.pgy" >"$WORK/$stem.mir.json" 2>"$WORK/$stem.mir.log" ||
        fail "native MIR did not establish distinct source types for $stem"
    [[ -s "$WORK/$stem.mir.json" ]] || fail "missing collision MIR $stem"
    if run "$PGY" --native-pipeline "$REL/$stem.pgy" --emit-c -o "$REL/$stem.c" >"$WORK/$stem.log" 2>&1; then
        fail "C silently merged distinct types in $stem"
    else rc=$?; fi
    [[ "$rc" == 1 && ! -e "$WORK/$stem.c" ]] || fail "C wrong refusal/publication $stem: $rc"
    grep -Fq 'Option<T> specialization suffix collision:' "$WORK/$stem.log" ||
        fail "C missing exact suffix collision diagnostic $stem"
done
echo "[$LABEL] PASS: 31/32/33/65 distinct Option types, dedup, deterministic C, native C/LLVM parity, emit-only enum alias dedup and two collisions"
