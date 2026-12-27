#!/usr/bin/env bash
# Test protocol only: exact observed refusal reasons from existing owners.
owned_collection_refusal_reason() {
    case "$1" in
        flip-final)
            printf '%s' 'CODEGEN ERROR: direct MIR scalar CFG program routine admission stage is invalid: stage=collection_ownership_transition ordinal=0 block=-1 row=-1 source=owned-flow binding=22 live-terminal block=0 state=4' ;;
        flip-final-live|delete-drop)
            printf '%s' 'CODEGEN ERROR: direct MIR scalar CFG program routine admission stage is invalid: stage=collection_ownership_transition ordinal=0 block=-1 row=-1 source=owned-flow binding=22 retired-terminal block=0 state=2' ;;
        wrong-receipt-op)
            printf '%s' 'CODEGEN ERROR: direct MIR scalar CFG program routine admission stage is invalid: stage=collection_ownership_transition ordinal=0 block=-1 row=-1 source=tracked-receipt operation=4 expected=3 receipt=2' ;;
        wrong-receipt-root)
            printf '%s' 'CODEGEN ERROR: direct MIR scalar CFG program routine admission stage is invalid: stage=collection_ownership_transition ordinal=0 block=-1 row=-1 source=tracked-receipt operation=4 expected=3 receipt=3' ;;
        wrong-receipt-source)
            printf '%s' 'CODEGEN ERROR: direct MIR scalar CFG program routine admission stage is invalid: stage=collection_ownership_transition ordinal=0 block=-1 row=-1 source=receipt-plan' ;;
        receiptless-second-drop)
            printf '%s' 'CODEGEN ERROR: direct MIR scalar CFG program routine admission stage is invalid: stage=collection_ownership_transition ordinal=0 block=-1 row=-1 source=owned-flow binding=22 block-output block=0' ;;
        duplicate-drop|duplicate-definition)
            printf '%s' 'MIR-LOWER ERROR: MIR instruction identities are missing or duplicated' ;;
        missing-declaration)
            printf '%s' 'CODEGEN ERROR: direct MIR scalar CFG instruction LocalRef coverage is invalid' ;;
        wrong-declaration-role)
            printf '%s' 'CODEGEN ERROR: direct MIR scalar CFG LocalRef declaration role or owner is invalid' ;;
        wrong-declaration)
            printf '%s' 'CODEGEN ERROR: direct MIR scalar CFG value type plan rejected: stage=declaration-conflict local=keys type=' ;;
        wrong-operand-type|malformed-type-angle|malformed-type-comma|unknown-source-type|unknown-map-value-type)
            printf '%s' 'CODEGEN ERROR: direct MIR scalar CFG value type plan rejected: stage=declaration-conflict local=values type=' ;;
        wrong-producer)
            printf '%s' 'CODEGEN ERROR: direct MIR scalar CFG program expression admission is invalid: stage=leaf-operand node=0 row=2 source=AST_LET_DECL' ;;
        coherent-wrong-key-type|wrong-key-argument)
            printf '%s' 'CODEGEN ERROR: direct MIR scalar CFG program expression admission is invalid: stage=builtin-call node=5 row=1 source=AST_CALL' ;;
        coherent-wrong-value-type|wrong-value-argument)
            printf '%s' 'CODEGEN ERROR: direct MIR scalar CFG program expression admission is invalid: stage=builtin-call node=7 row=1 source=AST_CALL' ;;
        wrong-call-arity)
            printf '%s' 'CODEGEN ERROR: direct MIR scalar CFG program expression admission is invalid: stage=graph-root-mapping node=5 row=1 source=AST_CALL' ;;
        wrong-call-identity)
            printf '%s' 'CODEGEN ERROR: direct MIR scalar CFG program expression admission is invalid: stage=direct-call node=3 row=2 source=AST_LET_DECL' ;;
        *) return 1 ;;
    esac
}

owned_collection_refusal_ready() {
    local mode="$1" status="$2" output="$3" errors="$4" expected
    [[ -f "$output" && -f "$errors" && ! -s "$errors" && "$status" == 1 ]] || return 1
    expected="$(owned_collection_refusal_reason "$mode")" || return 1
    [[ "$(tr -d '\r' <"$output")" == "$expected" ]]
}

owned_collection_refusal_selftest() {
    local work="$1" mode output="$1/protocol.out" errors="$1/protocol.err"
    : >"$errors"
    for mode in flip-final flip-final-live delete-drop receiptless-second-drop wrong-receipt-op wrong-receipt-root wrong-receipt-source duplicate-drop duplicate-definition missing-declaration wrong-declaration-role wrong-declaration wrong-operand-type wrong-producer malformed-type-angle malformed-type-comma unknown-source-type unknown-map-value-type coherent-wrong-key-type wrong-key-argument coherent-wrong-value-type wrong-value-argument wrong-call-arity wrong-call-identity; do
        owned_collection_refusal_reason "$mode" >"$output"
        owned_collection_refusal_ready "$mode" 1 "$output" "$errors" || return 1
    done
    owned_collection_refusal_reason delete-drop >"$output"
    for status in 0 2 124 139; do
        if owned_collection_refusal_ready delete-drop "$status" "$output" "$errors"; then return 1; fi
    done
    if owned_collection_refusal_ready missing-declaration 1 "$output" "$errors"; then return 1; fi
    if owned_collection_refusal_ready unknown-mode 1 "$output" "$errors"; then return 1; fi
    if owned_collection_refusal_ready delete-drop 1 "$work/absent" "$errors"; then return 1; fi
    printf '%s\n' 'CODEGEN ERROR: unrelated failure' >"$output"
    if owned_collection_refusal_ready delete-drop 1 "$output" "$errors"; then return 1; fi
    : >"$output"
    if owned_collection_refusal_ready delete-drop 1 "$output" "$errors"; then return 1; fi
    printf '%s\n' false >"$output"
    if owned_collection_refusal_ready delete-drop 0 "$output" "$errors"; then return 1; fi
    owned_collection_refusal_reason delete-drop >"$output"
    printf '%s\n' 'unexpected stderr' >"$errors"
    if owned_collection_refusal_ready delete-drop 1 "$output" "$errors"; then return 1; fi
    : >"$errors"
    printf '\nextra output\n' >>"$output"
    if owned_collection_refusal_ready delete-drop 1 "$output" "$errors"; then return 1; fi
}

# Separate extension-only diagnostic; old V1 reason policy above is unchanged.
owned_collection_map_birth_type_mode() {
    case "$1" in
        wrong-operand-type|malformed-type-angle|malformed-type-comma|unknown-source-type|unknown-map-value-type|coherent-wrong-key-type|coherent-wrong-value-type) return 0 ;;
        *) return 1 ;;
    esac
}
owned_collection_map_birth_refusal_reason() {
    local scope="$1" mode="$2"
    if [[ "$scope" == direct && "$mode" == legacy-crossing ]]; then
        printf '%s' 'CODEGEN ERROR: map storage birth extension is required for this probe mode'
    elif [[ "$scope" == reader && "$mode" == legacy-unproved ]]; then
        printf '%s' 'collection ownership probe rejected collection_cleanup'
    elif owned_collection_map_birth_type_mode "$mode"; then
        case "$scope" in
            direct) printf '%s' 'CODEGEN ERROR: direct MIR scalar program route rejected: owner=map-storage-birth-routine stage=collection_cleanup routine=0 name=Main parameter=-1 type= carriage=' ;;
            reader) printf '%s' 'collection ownership probe rejected collection_cleanup' ;;
            *) return 1 ;;
        esac
    else
        return 1
    fi
}
owned_collection_map_birth_refusal_ready() {
    local scope="$1" mode="$2" status="$3" output="$4" errors="$5" expected
    [[ -f "$output" && -f "$errors" && ! -s "$errors" && "$status" == 1 ]] || return 1
    expected="$(owned_collection_map_birth_refusal_reason "$scope" "$mode")" || return 1
    # Exact one line; unlike shell substitution this rejects extra blank lines.
    cmp -s <(printf '%s\n' "$expected") <(sed 's/\r$//' "$output")
}
owned_collection_map_birth_refusal_selftest() {
    local work="$1" scope mode output="$1/map-protocol.out" errors="$1/map-protocol.err" status
    : >"$errors"
    for scope in direct reader; do
        for mode in wrong-operand-type malformed-type-angle malformed-type-comma unknown-source-type unknown-map-value-type coherent-wrong-key-type coherent-wrong-value-type; do
            owned_collection_map_birth_refusal_reason "$scope" "$mode" >"$output"
            printf '\n' >>"$output"
            owned_collection_map_birth_refusal_ready "$scope" "$mode" 1 "$output" "$errors" || return 1
        done
    done
    for scope in direct reader; do
        mode=legacy-crossing; [[ "$scope" != reader ]] || mode=legacy-unproved
        owned_collection_map_birth_refusal_reason "$scope" "$mode" >"$output"
        printf '\n' >>"$output"
        owned_collection_map_birth_refusal_ready "$scope" "$mode" 1 "$output" "$errors" || return 1
    done
    for status in 0 2 124 139; do
        if owned_collection_map_birth_refusal_ready reader legacy-unproved "$status" "$output" "$errors"; then return 1; fi
    done
    if owned_collection_map_birth_refusal_ready direct unknown-mode 1 "$output" "$errors"; then return 1; fi
    if owned_collection_map_birth_refusal_ready unknown wrong-operand-type 1 "$output" "$errors"; then return 1; fi
    if owned_collection_map_birth_refusal_ready reader legacy-unproved 1 "$work/no-map-output" "$errors"; then return 1; fi
    printf '\n' >>"$output"
    if owned_collection_map_birth_refusal_ready reader legacy-unproved 1 "$output" "$errors"; then return 1; fi
    printf '%s\n' 'unrelated failure' >"$output"
    if owned_collection_map_birth_refusal_ready reader legacy-unproved 1 "$output" "$errors"; then return 1; fi
    : >"$output"
    if owned_collection_map_birth_refusal_ready reader legacy-unproved 1 "$output" "$errors"; then return 1; fi
    owned_collection_map_birth_refusal_reason reader legacy-unproved >"$output"
    printf '\n' >>"$output"
    printf '%s\n' 'unexpected stderr' >"$errors"
    if owned_collection_map_birth_refusal_ready reader legacy-unproved 1 "$output" "$errors"; then return 1; fi
    : >"$errors"
}
