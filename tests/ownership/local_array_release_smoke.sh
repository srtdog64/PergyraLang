#!/usr/bin/env bash
# A local value that owns storage is released on every way out of its life on
# native C and native LLVM: Arrays of numbers, of records and of values that
# hold storage themselves, Slices of them, classes, Option, Result and enum
# values, what a loop or a case names and its body changes, what an assigned
# parameter holds and an inout one gives back, what an own one was given, what
# goes to a function with its last use, the keys of a map and the fields of
# subjects. LeakSanitizer has to report
# nothing, and has to report the storage again once the release calls are
# taken out.
set -euo pipefail
cd "$(dirname "$0")/../.."
pgy="${PGY_BIN:-$PWD/bin/pgy}"
mkdir -p .tmp
work=$(mktemp -d .tmp/local-array-release.XXXXXX)
flags=(-O0 -g -fwrapv -fno-strict-aliasing -pthread -fno-omit-frame-pointer
       -fsanitize=address,undefined -fno-sanitize-recover=undefined -Isrc -Isrc/runtime -Wno-unused-value)
clang "${flags[@]}" -DPGY_LLVM_ENABLED -c src/runtime/pgy_runtime_lib.c -o "$work/runtime.o"
export ASAN_OPTIONS=detect_leaks=1:halt_on_error=1
export LSAN_OPTIONS=use_stacks=0:use_registers=0:exitcode=86
programs=0
check_release() {
    local source=$1 expected=$2 out="$work/$(basename "$1" .pgy)" name rc
    "$pgy" "$source" --native-pipeline --backend=c --emit-c -o "$out-c.c"
    "$pgy" "$source" --native-pipeline --backend=llvm --emit-llvm -o "$out-plain.ll"
    opt -passes=forceattrs,verify -force-attribute=sanitize_address -S "$out-plain.ll" -o "$out-llvm.ll"
    sed '/^ *pgy_\(array_drop\|drop_values*\)_[A-Za-z_]*(&_pgy_ssa_/d' "$out-c.c" >"$out-c-kept.c"
    sed '/^ *call void @pgy_[a-z_]*\(array_drop\|drop_value\)[A-Za-z_]*(/d' "$out-llvm.ll" >"$out-llvm-kept.ll"
    clang "${flags[@]}" "$out-c.c" -lm -o "$out-c" &
    clang "${flags[@]}" "$out-c-kept.c" -lm -o "$out-c-kept" &
    clang "${flags[@]}" "$out-llvm.ll" "$work/runtime.o" -lm -o "$out-llvm" &
    clang "${flags[@]}" "$out-llvm-kept.ll" "$work/runtime.o" -lm -o "$out-llvm-kept" &
    for job in $(jobs -p); do wait "$job"; done
    for name in c llvm; do
        [[ "$(timeout 30 "$out-$name" | paste -sd'|')" == "$expected" ]]
        rc=0
        timeout 30 "$out-$name-kept" >/dev/null 2>"$out-$name-kept.err" || rc=$?
        [[ "$rc" == 86 ]]
        grep -q "LeakSanitizer: detected memory leaks" "$out-$name-kept.err"
    done
    programs=$((programs + 1))
}
check_release tests/ownership/local_array_release.pgy 1398011
check_release tests/ownership/local_record_array_release.pgy ok
check_release tests/ownership/local_slice_argument_release.pgy ok
check_release tests/ownership/local_part_array_release.pgy \
    'w10|w0|w2|none|u0xu0u1xu1u2xu2|13|u1xu1soloxu1z4y4u1solo|17|ab|156|w0w1changed43|r021other21|15'
check_release tests/ownership/local_class_release.pgy \
    'w104w41|w104w41w150w502|494|w100w107|w101w108|w102w109|zzw4w109w42|w4new|w108w104|w109w160|w104w161|w161w612|w160w602|w104w42|changedw161|w4|m1q5kp5|km11|7q78|xx|1|2|5'
check_release tests/ownership/local_parameter_release.pgy \
    'w0|0|w0|0|w3|0||1|w3|0|w3|0|w3|0|w6|0|w6|0||1|w6|0|w6|0|0,0,90|1,2,91|2,4,92|3,4,93|4,5,94|w0,g0,0,g0,x0|w1,g1,1,g1,x11|w2,g2,2,g2,x22|t3,b3,3,b3+,x33|t4,b4,4,b4+,x44|w0!0/2/w7|w1!+0/2/w7|w3!++1/3/w7w2|w4!+++2/3/w7w3'
check_release tests/ownership/local_slice_record_release.pgy \
    'pa27|u!:p,u0,p1,q2,ug34qp|e!:p,e0,p12badp|4nn!:u,n0,u12|5nn!:u,n0,u12n!:u,n0,u12|j!:m,j01je!:f,je01|l011;l122;l233;l344;|ix61;iy72;ix63.iy72.|oy2|2|w0/13|w1/13|w2/13|l3/3|m|l4/4|a'
check_release tests/ownership/local_object_release.pgy \
    'w4w5w3|w4w3w6w7w5|w9w10w8|w6w5w61|w61w62w60|w9|w12w21w22w20|w20w31w32w30|l4|x|w3w4|w5|w6|w7|w8'
check_release tests/ownership/unnamed_object_release.pgy \
    '4|w5w8|w101|w11|w13w15|3|w20|w13w15w0w30w1w31w2w32|w21w2|2'
check_release tests/ownership/action_object_release.pgy \
    'a1aao1aao1a!aao2|b1bbo1bbo1b!bbo4|end'
check_release tests/ownership/world_member_release.pgy \
    '14start0|start0g3t1|t1m1g2|nonep1b.|fresh1m1|m1L0L0L2L2205|L2d1?d2?'
check_release tests/ownership/method_string_result.pgy ok
check_release tests/ownership/local_option_result_release.pgy \
    'f3g|f3|a1x1|none|too long: abcd?|6|too long: qwer5a13|first0_v2_|r1|r2|r1|ok|r1|r2|e1.|e2.'
check_release tests/ownership/local_enum_release.pgy \
    'q9|b2|nones1|b2|dot|w1|p22|p33|h44|y3dotdotlong long1!|y3|k4|dot|2a1|2b2|2a1|4a1|w02|w0|w0w11|w0w1|w0w1w20|w0w1w2|w0w1w2|w0w1w27|idle|own1|tu1|hi1|a1b1a|a3y2yx|none|q|qqr|newqqr|a|1|none|3|in14|in15|no2|dot|t3|w1|h44|set2|h44'
check_release tests/ownership/inout_value_release.pgy \
    '2|k1|3|k23|static|4|b1|x1|r5r5y1|w8w8|9|6|10|9|w40|2|w40w3|r7zq7|5|9|x!yy!|a1xa1xxk2|a1xxx|a1xxxxk2|a1xxxxx|o1qo1qo1qqo1qq|o1qqqqqo1qqqqq|r4'
check_release tests/ownership/changed_element_release.pgy \
    '1111|2r1s1|1111|2z0s1p0|2z1s2p1|22r1s12r2s2|82r1s14|2r3s3in|3r1s1|2r3s3in|2r3|3r2s2|2r1s12r2s22r3s3|2r1s1p8|2r2s2p8|3r2s2p82r2s2|55'
check_release tests/ownership/manual_drop_release.pgy '3|w1!|gone|w3-|w2|3|w6|5|1'
check_release tests/ownership/own_and_keys_release.pgy \
    'a0k0|b0c0!|2|2|t0r0s0|g0p0|m0|m0?|o01|h00|a1k1|b1c1!|2|2|t1r1s1|g1p1|m1|m1?|o11|h11|a2k2|b2c2!|2|2|t2r2s2|g2p2|m2|m2?|o21|h22'
check_release tests/ownership/named_field_release.pgy \
    't0t10t0|k0t0t00|zt0t0|zt0t0|t00|t02|wt0|t1t11t1|k1t1t11|zt1t1|zt1t1|t11|t12|wt1|t2t12t2|k2t2t22|zt2t2|zt2t2|t22|t22|wt2|t0t0bt0t0t0t0|1|ct0|t1t1bt0t0t1bt1t1t0t0t1t1|2|ct1|t2t2bt0t0t1bt1t1t2bt2t2t0t0t1t1t2t2|3|ct2'
check_release tests/ownership/list_getter_release.pgy \
    'a0b/t0y/t0/a0bc0/5|a0bc0|t0|c0!|a0bc0/a0bc0z0|a1b/t1y/t1/a1bc1/5|a1bc1|t1|c1!|t1|a1bc1/a1bc1z1|a2b/t2y/t2/a2bc2/5|a2bc2|t2|c2!|t2|a2bc2/a2bc2z2'
check_release tests/ownership/given_record_release.pgy 'four!/5/5|b0|b1|b2|b3|b4|o1/1/1|x|o1/2/2|x|b1'
check_release tests/ownership/given_rows_release.pgy \
    't+++ n0r2 n1r2 n2r2|s n0r2 n1r2 n2r2|t+++ n0r2 n1r2 n2r2|s+ n0r2 n1r2 n2r2 pickedr2|s+ n0r2 n1r2 n2r2 pickedr2|5|m++ qr2 pickedr2'
check_release tests/ownership/given_fields_release.pgy \
    '0:a1,a1,|b2,|0:b2,a1,a1,|b2,|3:b2,a1,a1,|b2,1,k,|3:b2,a1,a1,b2,1,k,b2,1,k,||0|3:b2,a1,a1,b2,1,k,b2,1,k,v,|w,|3|6:b2,a1,a1,b2,1,k,b2,1,k,v,v,|w,1,k,w,'
check_release tests/ownership/given_nodes_release.pgy '4 4|7 5|7 2|8'
check_release tests/ownership/given_rebuilt_release.pgy \
    't3true3/3/3/1|a0|a1|a2|r0|r1|r2|t3true4/3/4/1|a0|a1|a2|more|r0|r1|r2|t3true3/3/3/1|a0|a1|a2|r0|r1|r2|t3true9/3/4/1|a0|a1|a2|more|r0|r1|r2|t3true4/3/4/1|a0|a1|a2|more|r0|r1|r2|emptyfalse10/3/5/1|a0|a1|a2|more|x|r0|r1|r2'
check_release tests/ownership/given_argument_part_release.pgy \
    't02:0,0|p0|q0|o0|t22:2,2|p2|q2|o2|t4:4,4|o4|p4|q4|t62:6,6|p6|q6|o6|t82:8,1|o8|t1010:11,10|p10|q10|o10|t121:14,12|p12|q12|o12|t12:12,12|p12|q12|o12|t14t14:14,14|p14|q14|o14|t1634:16,16|o16|o16|t12:1,1|p1|q1|o1|t32:2,3|p3|q3|o3|t5:5,5|o5|p5|q5|t72:7,7|p7|q7|o7|t92:9,1|o9|t1111:12,11|p11|q11|o11|t131:15,13|p13|q13|o13|t13:13,13|p13|q13|o13|t15t15:15,15|p15|q15|o15|t1734:17,17|o17|o17'
check_release tests/ownership/given_twice_release.pgy \
    't1t1|t222|p2|q2|p2|p33|p3|q3|t44|p4|q4|t5235|p5|q5|p5|p5'
check_release tests/ownership/given_through_view_release.pgy \
    'a12|w1x1|a1|b1|x|t1|w22|a2|b2|t2|w35|s|b3|t3|w4a4z4|t4|a4|b4|w58|i2|b5|t5'
check_release tests/ownership/given_last_copy_release.pgy \
    'w1w1w1w1w1w1w1w111|a1|b1|a1|a1|b1|a1|a1|a1|w2w220|a2|b2|p|w3w3q34|a3|b3|p|w3|w440|a4|b4|w550|a5|b5|w550|a5|b5|w6w6w6w661|a6|b6|a6|a6|b6|a6|w660|a6|b6'
check_release tests/ownership/looked_at_argument_release.pgy 'a1a1|b2a1|in3?|k7'
check_release tests/ownership/viewed_result_release.pgy '18|bcd2|new1a1|32|b5|none|6|ef3|ef3bcd2|a19|bcd2|q1'
check_release tests/ownership/cloned_string_list.pgy ok
check_release tests/cases/unknown_string_store/fresh_pushed_into_literal_valid.pgy 'a|bc|2'
check_release tests/ownership/matched_parameter_release.pgy '?|e|1|x|?'
check_release tests/ownership/changed_then_shown_release.pgy 'level|level'
check_release tests/ownership/parameter_list_reassigned_release.pgy 'd|eab1|q|e42'
check_release tests/ownership/arms_that_return_release.pgy \
    's4123|ab!z!|5|2|neg|13|5|2|zerot|12|5|1|t1|10|6|1|two2|7|109'
check_release tests/ownership/shown_change_release.pgy '7|20|8|8|9|10|7|20|8|8|9|11'
check_release tests/ownership/changing_getter_release.pgy \
    'a0a0c0|r0stv|a0!a0wa0!d0|a1a1c1|r1stv|a1!a1wa1!d1'
check_release tests/ownership/unnamed_copy_release.pgy 'h0w0h0|h1w1h1|h2w2h2'
echo "[local-array-release] $programs programs on C and LLVM, output + ASan/UBSan/LSan PASS, releases removed: refused ($work)"
