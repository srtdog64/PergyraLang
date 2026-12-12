#!/usr/bin/env bash
# Sealed MIR member reads (src/self_hosted/mir_lower/program_sealed_member_read_owner.pgy).
# - Every sealed read of every routine and instruction member agrees with the
#   full text scan it replaces, on MIR from both producers of each program.
#   The programs are small on purpose: the natively built probe copies the
#   whole document while it indexes declarations, so its memory grows with
#   the document's size times its declaration count.
# - A seal that disagrees with the text (a "blocks" end, an instruction object
#   end) changes the answer when verification is off, and stops the compile
#   when it is on.
# - A container record (src/self_hosted/lib/json_container_match.pgy) whose
#   "blocks" array close or block object close disagrees with the text
#   changes the answer when verification is off, and stops the compile when
#   it is on.
# - Routine instance call lookups through the inventory's syntax-id index
#   agree with the ordinal scan; an emptied index misses the scanned ordinal
#   when verification is off and stops the compile when it is on.
# - The entry signature, the identity cells and the inventory carry the
#   digest their full check proved at birth. Rebuilt with content that check
#   refuses but with the seal kept, each still reads ready when verification
#   is off (the read compares the seal, not the content) while its copy
#   without the seal is refused; with verification on the read stops the
#   compile.
# - The installed driver's verification mode (--verify-reuse) replays every
#   sealed jump, indexed read and fact seal and leaves the C and LLVM
#   artifacts of each program unchanged.
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths
LABEL="sealed-member-read"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
PROBE_SOURCE="tests/self_hosted/parity/fixture/sealed_member_read_probe.pgy"
# Arrays and borrows; a generic instance; intents with headers; intent value
# arguments; a resource slot with runtime call ABI rows; owned Array<String>
# local references.
PROGRAMS=(
    tests/self_hosted/fixtures/direct_mir_array_int_readonly_ref.pgy
    tests/self_hosted/fixtures/direct_mir_generic_struct_instance.pgy
    tests/concept_semantics/intent_predicates/header_success_observed.pgy
    tests/self_hosted/fixtures/llvm_intent_value_argument_abi.pgy
    tests/self_hosted/fixtures/resource_slot_general_route.pgy
    tests/self_hosted/fixtures/direct_mir_owned_array_string_bypass_exit.pgy
)
fail() { echo "[$LABEL] $*" >&2; exit 1; }
for binary in "$DRIVER" "$PGY"; do pgy_require_runnable_binary_here "$LABEL" "$binary" || exit 1; done
mkdir -p "$ROOT_DIR/.tmp/self_hosted"
WORK_DIR="$(mktemp -d "$ROOT_DIR/.tmp/self_hosted/sealed-member-read.XXXXXX")"
WORK_REL="${WORK_DIR#"$ROOT_DIR/"}"
echo "[$LABEL] evidence: $WORK_REL"

(cd "$ROOT_DIR" && "$PGY" --native-pipeline "$PROBE_SOURCE" --backend=c \
    -o "$WORK_REL/probe.exe") >"$WORK_DIR/probe.compile.log" 2>&1 || {
    cat "$WORK_DIR/probe.compile.log" >&2; fail "probe compilation failed"; }

# probe_checks NAME MIR: agreement, then a wrong blocks seal, a wrong
# instruction object seal and an emptied call index with verification off
# and on.
probe_checks() {
    local name="$1" mir="$2" out="$WORK_DIR/$1"
    (cd "$ROOT_DIR" && "$WORK_DIR/probe.exe" agree "$mir") >"$out.agree" 2>&1 || {
        cat "$out.agree" >&2; fail "$name: a sealed read differed from the text"; }
    reads="$(sed -n 's/^agree \([0-9][0-9]*\)$/\1/p' "$out.agree" | tr -d '\r')"
    [[ -n "$reads" && "$reads" -gt 0 ]] || fail "$name: the probe compared no reads"
    (cd "$ROOT_DIR" && "$WORK_DIR/probe.exe" corrupt "$mir" off) >"$out.off" 2>&1 || {
        cat "$out.off" >&2; fail "$name: a wrong seal gave the scanned answer"; }
    grep -Fq 'corrupt seal diverged' "$out.off" ||
        fail "$name: the unverified walk did not report its divergence"
    if (cd "$ROOT_DIR" && "$WORK_DIR/probe.exe" corrupt "$mir" on) >"$out.on" 2>&1; then
        fail "$name: verification admitted a wrong seal"
    fi
    grep -Fq 'sealed MIR value end differs from the text' "$out.on" ||
        fail "$name: verification stopped without naming the divergence"
    (cd "$ROOT_DIR" && "$WORK_DIR/probe.exe" corrupt-object "$mir" off) >"$out.object-off" 2>&1 || {
        cat "$out.object-off" >&2; fail "$name: a wrong object seal gave the proved answer"; }
    grep -Fq 'corrupt object seal diverged' "$out.object-off" ||
        fail "$name: the unverified object end did not report its divergence"
    if (cd "$ROOT_DIR" && "$WORK_DIR/probe.exe" corrupt-object "$mir" on) >"$out.object-on" 2>&1; then
        fail "$name: verification admitted a wrong object seal"
    fi
    grep -Fq 'sealed MIR instruction object differs from the text' "$out.object-on" ||
        fail "$name: verification stopped the object end without naming the divergence"
    for record in array object; do
        (cd "$ROOT_DIR" && "$WORK_DIR/probe.exe" "corrupt-record-$record" "$mir" off) \
            >"$out.record-$record-off" 2>&1 || {
            cat "$out.record-$record-off" >&2; fail "$name: a wrong $record record gave the scanned answer"; }
        grep -Fq 'corrupt record diverged' "$out.record-$record-off" ||
            fail "$name: the unverified $record record read did not report its divergence"
        if (cd "$ROOT_DIR" && "$WORK_DIR/probe.exe" "corrupt-record-$record" "$mir" on) \
            >"$out.record-$record-on" 2>&1; then
            fail "$name: verification admitted a wrong $record record"
        fi
        grep -Fq 'recorded container end differs from the text' "$out.record-$record-on" ||
            fail "$name: verification stopped the $record record read without naming the divergence"
        record_checks=$((record_checks + 1))
    done
    calls="$(sed -n 's/^calls \([0-9][0-9]*\)$/\1/p' "$out.agree" | tr -d '\r')"
    [[ -n "$calls" ]] || fail "$name: the probe did not report its call-index reads"
    (cd "$ROOT_DIR" && "$WORK_DIR/probe.exe" call-index "$mir" off) >"$out.call-off" 2>&1 || {
        cat "$out.call-off" >&2; fail "$name: an emptied call index gave the scanned answer"; }
    if grep -Fq 'call index diverged' "$out.call-off"; then
        if (cd "$ROOT_DIR" && "$WORK_DIR/probe.exe" call-index "$mir" on) >"$out.call-on" 2>&1; then
            fail "$name: verification admitted an emptied call index"
        fi
        grep -Fq 'routine instance call index differs from the ordinal scan' "$out.call-on" ||
            fail "$name: verification stopped the call lookup without naming the divergence"
        call_corruptions=$((call_corruptions + 1))
    else
        grep -Fq 'call index has no target' "$out.call-off" ||
            fail "$name: the unverified call lookup reported neither a divergence nor an absent target"
    fi
    for seal in signature:'routine signature seal differs from its full check'                 cells:'identity cell seal differs from its full check'                 inventory:'routine instance inventory seal differs from its full check'; do
        local fact="${seal%%:*}" message="${seal#*:}"
        (cd "$ROOT_DIR" && "$WORK_DIR/probe.exe" "seal-$fact" "$mir" off) >"$out.seal-$fact-off" 2>&1 || {
            cat "$out.seal-$fact-off" >&2; fail "$name: the $fact seal was not read or its unsealed copy was admitted"; }
        if grep -Fq 'no sealed facts' "$out.seal-$fact-off"; then continue; fi
        grep -Fq "seal-$fact read the seal; the unsealed copy was refused" "$out.seal-$fact-off" ||
            fail "$name: the $fact seal check reported nothing"
        if (cd "$ROOT_DIR" && "$WORK_DIR/probe.exe" "seal-$fact" "$mir" on) >"$out.seal-$fact-on" 2>&1; then
            fail "$name: verification admitted a changed $fact under its seal"
        fi
        grep -Fq "$message" "$out.seal-$fact-on" ||
            fail "$name: verification stopped the $fact read without naming the divergence"
        seal_checks=$((seal_checks + 1))
    done
    total_reads=$((total_reads + reads))
    total_calls=$((total_calls + calls))
}

total_reads=0
total_calls=0
record_checks=0
seal_checks=0
call_corruptions=0
projected=0
for program in "${PROGRAMS[@]}"; do
    stem="$(basename "$program" .pgy)"
    (cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$program" -o "$WORK_REL/$stem.self.mir.json") \
        >"$WORK_DIR/$stem.self.mir.log" 2>&1 || {
        cat "$WORK_DIR/$stem.self.mir.log" >&2; fail "$stem: self-host MIR producer failed"; }
    (cd "$ROOT_DIR" && "$PGY" --native-pipeline --mir-json "$program") \
        >"$WORK_DIR/$stem.native.mir.json" 2>"$WORK_DIR/$stem.native.mir.err" || {
        cat "$WORK_DIR/$stem.native.mir.err" >&2; fail "$stem: native MIR producer failed"; }
    for producer in self native; do
        probe_checks "$stem.$producer" "$WORK_REL/$stem.$producer.mir.json"
    done
    # Verification never changes the outcome: the same exit status, and the
    # same artifact or the same refusal.
    for backend in c llvm; do
        statuses=()
        for mode in plain verify; do
            flags=()
            [[ "$mode" == verify ]] && flags=(--verify-reuse)
            status=0
            (cd "$ROOT_DIR" && "$DRIVER" "--mir-json-backend=$backend" "$WORK_REL/$stem.self.mir.json" \
                "${flags[@]}" -o "$WORK_REL/$stem.$mode.$backend") >"$WORK_DIR/$stem.$mode.$backend.log" 2>&1 ||
                status=$?
            statuses+=("$status")
        done
        [[ "${statuses[0]}" == "${statuses[1]}" ]] ||
            fail "$stem: $backend exit status ${statuses[0]} became ${statuses[1]} under --verify-reuse"
        if [[ "${statuses[0]}" == 0 ]]; then
            cmp -s "$WORK_DIR/$stem.plain.$backend" "$WORK_DIR/$stem.verify.$backend" ||
                fail "$stem: $backend artifact changed under --verify-reuse"
            projected=$((projected + 1))
        else
            diff <(grep -a 'ERROR' "$WORK_DIR/$stem.plain.$backend.log") \
                <(grep -a 'ERROR' "$WORK_DIR/$stem.verify.$backend.log") >/dev/null ||
                fail "$stem: $backend refusal changed under --verify-reuse"
        fi
    done
done
[[ "$projected" -gt 0 ]] || fail "no program projected, so no artifact was compared"
[[ "$seal_checks" -gt 0 ]] || fail "no fact seal was checked"
[[ "$record_checks" -gt 0 ]] || fail "no container record was checked"
[[ "$total_calls" -gt 0 && "$call_corruptions" -gt 0 ]] ||
    fail "no call-index lookup was compared or no emptied call index was caught"
echo "[$LABEL] ${#PROGRAMS[@]} programs, both producers: $total_reads reads and $total_calls call lookups agree; wrong seals diverge and verification stops them ($call_corruptions emptied call indexes)"
echo "[$LABEL] fact seals: $seal_checks changed facts read their seal with verification off and stop with it on"
echo "[$LABEL] container records: $record_checks wrong closes diverge with verification off and stop with it on"
echo "[$LABEL] ok: --verify-reuse leaves every outcome unchanged ($projected C/LLVM artifacts compared)"
