#!/usr/bin/env bash
# Fingerprinted parser-tool build owner shared by parser parity and bootstrap.

# v3: the parser tool is built through --native-pipeline and fingerprints the
# complete source set with a bounded batch of sha256sum processes. It is bootstrap
# scaffolding -- codegen_bootstrap.sh uses it to produce the AST that seeds
# gen0 -- so it has to exist before the self-host driver does. The schema bump
# invalidates caches from the delegated build so the two never mix.
PARSER_TOOL_CACHE_SCHEMA="pgy.selfhost.parser-tool-build.v3-batched-native"

parser_tool_sha256_file() {
    sha256sum "$1" | cut -d' ' -f1
}

parser_tool_source_set_fingerprint() {
    local cache_dir="$1"
    local fingerprint_input="$cache_dir/source_set_fingerprint.txt"
    local source_paths="$cache_dir/source_set_paths.bin"
    local source_hash
    local source_path

    find "$ROOT_DIR/src/self_hosted" -type f -name '*.pgy' -print0 \
        | LC_ALL=C sort -z >"$source_paths"
    if [[ ! -s "$source_paths" ]]; then
        echo "[self-host-parser-build] empty parser source-set fingerprint" >&2
        return 1
    fi
    : >"$fingerprint_input"
    while read -r source_hash source_path; do
        source_path="${source_path#\*}"
        printf '%s\t%s\n' "${source_path#"$ROOT_DIR"/}" "$source_hash"
    done < <(xargs -0 sha256sum <"$source_paths") >"$fingerprint_input"
    parser_tool_sha256_file "$fingerprint_input"
}

pgy_selfhost_compile_parser_tool() {
    local label="$1"
    local source="$2"
    local backend="$3"
    local output="$4"
    local compile_log="$5"
    local cache_dir="$ROOT_DIR/.tmp/self_hosted/parser"
    local shared_bin="$cache_dir/main_${backend}.exe"
    local stamp="$cache_dir/main_${backend}.build.key"
    local compiler_exec
    local source_rel
    local source_set
    local build_key
    local output_hash

    mkdir -p "$cache_dir" "$(dirname "$output")" "$(dirname "$compile_log")"
    compiler_exec="$(pgy_path_for_bash_tool "$PGY")"
    source_rel="${source#"$ROOT_DIR"/}"
    if command -v sha256sum >/dev/null 2>&1; then
        source_set="$(parser_tool_source_set_fingerprint "$cache_dir")"
        build_key="$PARSER_TOOL_CACHE_SCHEMA|backend=$backend|source-set=$source_set|source=${source#"$ROOT_DIR"/}|source-hash=$(parser_tool_sha256_file "$source")|compiler-executable=$(parser_tool_sha256_file "$PGY")"
        # Bind the input key to the bytes produced by the last successful build.
        # Legacy input-only stamps and damaged outputs both require a rebuild.
        if [[ -f "$shared_bin" && -f "$stamp" ]] \
            && output_hash="$(parser_tool_sha256_file "$shared_bin")" \
            && [[ "$output_hash" =~ ^[0-9a-f]{64}$ ]] \
            && printf '%s|output-sha256=%s\n' "$build_key" "$output_hash" | cmp -s - "$stamp"; then
            if [[ "$output" != "$shared_bin" ]]; then
                cp -f "$shared_bin" "$output" || return $?
            fi
            echo "[$label] reusing fingerprinted parser backend=$backend"
            return 0
        fi
    else
        build_key=""
    fi

    if [[ -f "$stamp" ]]; then rm -f "$stamp" || return $?; fi
    if ! (cd "$ROOT_DIR" && "$compiler_exec" \
        "$source_rel" \
        --native-pipeline \
        --backend="$backend" \
        -o "$(pgy_path_for_compiler "$PGY" "$shared_bin")" \
        >"$compile_log" 2>&1); then
        return 1
    fi
    # Publish the stamp only after the requested output has been delivered.
    if [[ "$output" != "$shared_bin" ]]; then
        cp -f "$shared_bin" "$output" || return $?
    fi
    if [[ -n "$build_key" ]]; then
        output_hash="$(parser_tool_sha256_file "$shared_bin")" || return 1
        [[ "$output_hash" =~ ^[0-9a-f]{64}$ ]] || return 1
        printf '%s|output-sha256=%s\n' "$build_key" "$output_hash" >"$stamp" || {
            local write_status=$?
            if [[ -f "$stamp" ]]; then rm -f "$stamp"; fi
            return "$write_status"
        }
    fi
}
