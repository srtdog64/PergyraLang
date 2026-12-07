#!/usr/bin/env bash
# Owns residual MIR ASSIGN target/value graph carriage and fail-closed checks.
pgy_selfhost_verify_driver_rung2_assign_instruction_graph() {
    local backend="$1"
    local base="$2"
    local native_mir_json="$3"
    local self_mir_json="$4"
    local driver_bin="$6"
    local lane missing_graph oracle_canonical target value
    if [[ "$base" == "array_index_assign" ]]; then
        target="nums[1]"
        value="9"
    elif [[ "$base" == "array_literal_assignment" ]]; then
        target="nums"
        value="[4, 5, 6]"
    else
        return 0
    fi

    grep -Fq '"kind":"assign"' "$native_mir_json" || {
        echo "[self-host-parity:driver-rung2] $backend native residual assignment fact was lost" >&2
        exit 1
    }
    grep -Fq "\"expr0\":\"$target\",\"expr0_graph\":{" "$native_mir_json" || {
        echo "[self-host-parity:driver-rung2] $backend native assignment target graph was lost" >&2
        exit 1
    }
    grep -Fq "\"expr1\":\"$value\",\"expr1_graph\":{" "$native_mir_json" || {
        echo "[self-host-parity:driver-rung2] $backend native assignment value graph was lost" >&2
        exit 1
    }
    grep -Fq '"kind":"def"' "$self_mir_json" || {
        echo "[self-host-parity:driver-rung2] $backend self assignment SSA definition was lost" >&2
        exit 1
    }
    grep -Fq "\"expr0\":\"$value\",\"expr0_graph\":{" "$self_mir_json" || {
        echo "[self-host-parity:driver-rung2] $backend self assignment value graph was lost" >&2
        exit 1
    }
    grep -Fq "\"expr1\":\"$target\",\"expr1_graph\":{" "$self_mir_json" || {
        echo "[self-host-parity:driver-rung2] $backend self assignment target graph was lost" >&2
        exit 1
    }

    # The native document reaches the consumer through the oracle
    # canonicalizer, as everywhere in this rung: the residual store becomes
    # the self producer's definition row (value in expr0, target in expr1)
    # with both graphs, and the surrounding rung consumes that document and
    # compares its C. The consumer has one assignment form, not a second
    # residual one. Fail-closed coverage is the graph mutations below.
    oracle_canonical="$BUILD_DIR/${base}_${backend}.oracle.canonical.mir.json"
    grep -Fq "\"expr0\":\"$value\",\"expr0_graph\":{" "$oracle_canonical" &&
        grep -Fq "\"expr1\":\"$target\",\"expr1_graph\":{" "$oracle_canonical" || {
        echo "[self-host-parity:driver-rung2] $backend canonical native assignment lost its value or target graph" >&2
        exit 1
    }

    for lane in expr0 expr1; do
        missing_graph="$BUILD_DIR/${base}_${backend}.native-missing-${lane}-graph.mir.json"
        sed "s/\"${lane}_graph\"/\"${lane}_graph_removed\"/g" \
            "$native_mir_json" >"$missing_graph"
        if (cd "$ROOT_DIR" && "$driver_bin" --canonicalize-mir-json \
            "$(pgy_selfhost_path_relative_to_root "$missing_graph")" \
            >"$missing_graph.out" 2>"$missing_graph.err"); then
            echo "[self-host-parity:driver-rung2] $backend native assignment accepted missing $lane graph" >&2
            exit 1
        fi
        grep -Fq "MIR instruction expression graph is missing or invalid" \
            "$missing_graph.err" "$missing_graph.out" || {
            echo "[self-host-parity:driver-rung2] $backend native assignment $lane diagnostic drifted" >&2
            cat "$missing_graph.out" "$missing_graph.err" >&2
            exit 1
        }
    done
}
