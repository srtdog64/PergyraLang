# Both callers build the same instrumented runtime and use the same flags.
# Mutate only exit cleanup in the emitted program. A cleared table can be
# dropped twice, so test double-free on the actual heap pointers it held.
check_string_release_controls() {
    local input=$1 backend=$2 prefix=$3 owner=$4
    local fault bad rc suffix=c
    local -a objects=() faults=(leak double)
    if [[ "$backend" == llvm ]]; then
        suffix=ll
        objects=("$work/runtime.o")
    fi
    if [[ "$owner" == table ]]; then faults=(leak); fi
    for fault in "${faults[@]}"; do
        bad="$prefix-$backend-$fault"
        awk -v fault="$fault" -v owner="$owner" '
            {
                leaf = /for .*\+\+i\) free\(__pgy_local_strings\[i\]\);$/ ||
                       /call void @free\(ptr %local\.retire[0-9]*\)$/
                table = /^[[:space:]]*pgy_map_drop_string\(&/ ||
                        /call void @pgy_map_drop_string_value_raw_export\(ptr /
                if ((owner == "leaves" && leaf) || (owner == "table" && table)) {
                    ++changed
                    if (fault == "leak") next
                    print
                }
                print
            }
            END { if (!changed) exit 1 }
        ' "$input" >"$bad.$suffix"
        clang "${flags[@]}" "$bad.$suffix" "${objects[@]}" -lm -o "$bad"
        rc=0
        timeout 15 "$bad" >"$bad.out" 2>"$bad.err" || rc=$?
        if [[ "$fault" == leak ]]; then
            [[ "$rc" == 86 ]]
            grep -Fq 'ERROR: LeakSanitizer: detected memory leaks' "$bad.err"
            cmp "$prefix.expected" "$bad.out"
        else
            [[ "$rc" != 0 && "$rc" != 124 ]]
            grep -Fq 'ERROR: AddressSanitizer: attempting double-free' "$bad.err"
        fi
        echo "[release-control] $prefix $backend $fault detected (exit $rc)"
    done
}
