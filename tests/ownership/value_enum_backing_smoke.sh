#!/usr/bin/env bash
# A copied value can outlive a source array. A stored descriptor cannot.
set -euo pipefail
cd "$(dirname "$0")/../.."
pgy="${PGY_BIN:-$PWD/bin/pgy}"
mkdir -p .tmp
work=$(mktemp -d .tmp/value-enum.XXXXXX)
fixtures=tests/cases/function_param_flow_summary
printf 'VALUE ENUM PASS\n' >"$work/expected"
for backend in c llvm; do
    "$pgy" tests/ownership/value_enum_backing.pgy --native-pipeline "--backend=$backend" \
        -o "$work/$backend"
    "$work/$backend" >"$work/$backend.out"
    cmp "$work/expected" "$work/$backend.out"
    "$pgy" "$fixtures/enum_formal_matched_payload_grown_landed_valid.pgy" --native-pipeline \
        "--backend=$backend" -o "$work/grown-$backend"
    [[ "$("$work/grown-$backend")" == 8 ]]
    for pair in enum_payload_constructor_ref_field_uncopyable_owner_changed:PGY_SEM_BORROW_ESCAPE; do
        name=${pair%:*}
        log="$work/$name-$backend"
        status=0
        "$pgy" "$fixtures/$name"_invalid.pgy --native-pipeline "--backend=$backend" \
            "--emit-$backend" --error-format=json -o "$log.artifact" >"$log.out" 2>"$log.err" || status=$?
        if [[ $status != 1 || -e "$log.artifact" ]] || ! grep -Fq "${pair#*:}" "$log.out" "$log.err"; then
            echo "Expected ownership refusal for $name on $backend ($work)" >&2
            exit 1
        fi
    done
done
echo "[value-enum] scalar projection, copied payload and retained borrow PASS ($work)"
